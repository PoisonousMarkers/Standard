-- LAMPLIT: the "Game" entity's script (src/main.cpp creates the entity). The game itself
-- is in scripts/lamplit/:
--   balance.luau      data/balance.json, indexed
--   store.luau        where the running state lives (survives hot reload)
--   econ.luau         the economy (DESIGN.md formulas)
--   persist.luau      the save format (structured save globals, version 2; version 1 import)
--   session.luau      load / migrate / new game at start
--   harbour.luau      what the C++ diorama shows (lamps lit per tier, Dawns, strikes)
--   ui/kit.luau       colours, widget registry, helpers
--   ui/build.luau     the screen
--   ui/refresh.luau   filling it in, "While you were away"
--   ui/actions.luau   what the buttons do
--   sound.luau        sound effects and the sound settings (music / ambience: main.cpp)
--   debugstates.luau  canned games for screenshots (--debug-state)
--   playtest.luau     a scripted new player that plays through the UI (--debug-state playtest)
--   selftest.luau     --selftest
--
-- main.cpp passes the mode in two save globals, read once here and removed:
--   lamplit.mode  "play" | "selftest" | "debug"     lamplit.debug  the debug state's name
-- and, once, LEGACY_KEY with the game string of a save from the first version.

local B = require("scripts/lamplit/balance")
local store = require("scripts/lamplit/store")
local Econ = require("scripts/lamplit/econ")
local Persist = require("scripts/lamplit/persist")
local Session = require("scripts/lamplit/session")
local Harbour = require("scripts/lamplit/harbour")
local Kit = require("scripts/lamplit/ui/kit")
local Build = require("scripts/lamplit/ui/build")
local View = require("scripts/lamplit/ui/refresh")
local Actions = require("scripts/lamplit/ui/actions")
local Debug = require("scripts/lamplit/debugstates")
local Selftest = require("scripts/lamplit/selftest")
local Sound = require("scripts/lamplit/sound")
local Playtest = require("scripts/lamplit/playtest")

local Game = {}

local autosaveTimer = 0
local autoBuyTimer = 0
local autoBuyLeft = 0
local refreshClock = 0

function Game.start(self)
    if not store.started then
        store.mode = save.get("lamplit.mode", "play")
        store.debugState = save.get("lamplit.debug", "")
        save.set("lamplit.mode", nil)
        save.set("lamplit.debug", nil)
    end
    local mode = store.mode
    if mode ~= "play" then
        -- The selftest and the debug states fast-forward hours of play in one call.
        script.setBudget(10)
    end
    if not B.ok then
        log.error("lamplit: no balance data, the game can't start")
        if mode == "selftest" then
            print("SELFTEST FAILED: data/balance.json did not load")
            app.quit(1)
        end
        return
    end
    -- A hot reload runs start again: the state in store.S carries on.
    store.S = store.S or Econ.newState()
    Econ.dirty()
    Sound.load() -- the player's volumes (a loaded save brings its own: Game.onLoad)
    Build.buildUi()
    Harbour.publish()
    if not store.started then
        store.started = true
        if mode == "selftest" then
            Selftest.begin()
        elseif mode == "debug" then
            Debug.apply(store.debugState)
        else
            Session.resume()
        end
    end
    View.refresh(true)
end

-- The slot was loaded (data-only save): its globals are in place, `self` is new.
function Game.onLoad(self)
    if not B.ok then
        return
    end
    Sound.load()
    local counted, gained, capped = Session.loaded()
    if store.mode == "selftest" then
        Selftest.onLoaded(counted, gained, capped)
    end
end

function Game.update(self, dt)
    if store.S == nil or Kit.UI.lamplit == nil then
        return -- no balance data
    end
    Harbour.publish()
    if Selftest.active() then
        Selftest.update()
        return
    end
    if Playtest.active() then
        Playtest.update(dt)
    end
    local UI = Kit.UI
    if input.pressed("Space") and not UI.confirm:visible() and not UI.away:visible() then
        Actions.strike()
    end
    if input.pressed("H") and not UI.confirm:visible() and not UI.away:visible() then
        Actions.togglePanel()
    end
    Econ.tick(dt)
    -- Auto-buyer: up to 50 purchases every interval, spread at 5 a frame (each one scores
    -- every tier with big-number maths; 50 at once is a 15 ms hitch).
    if Econ.mods().autoBuyer and store.S.autoBuy then
        autoBuyTimer += dt
        if autoBuyTimer >= B.raw.auto_buyer.interval_seconds then
            autoBuyTimer = 0
            autoBuyLeft = 50
        end
        if autoBuyLeft > 0 then
            local want = math.min(5, autoBuyLeft)
            local before = table.clone(store.S.owned)
            local n = Econ.autoBuy(want)
            autoBuyLeft = if n < want then 0 else autoBuyLeft - n
            if n > 0 then
                Actions.purchaseSounds(before, true)
                Harbour.publish()
                View.refresh(true)
            end
        end
    else
        autoBuyLeft = 0
    end
    if store.mode == "play" then
        autosaveTimer += dt
        if autosaveTimer >= B.raw.autosave_seconds then
            autosaveTimer = 0
            Persist.save()
        end
    end
    Kit.tickTimers(dt)
    refreshClock += dt
    if refreshClock >= 0.1 then
        refreshClock = 0
        View.refresh(false)
    else
        View.refreshGlow() -- the big number every frame, the rest at 10 Hz
    end
end

-- Right before every save: the state goes into the save globals; the harbour view is
-- presentation and stays out of the save (published again at the next update).
function Game.onSave(self)
    if store.S == nil then
        return
    end
    Persist.store(store.S)
    Harbour.withdraw()
end

-- The app is closing: save (written before it exits).
function Game.onQuit(self)
    if store.S ~= nil and store.mode == "play" then
        Persist.save()
    end
end

return Game
