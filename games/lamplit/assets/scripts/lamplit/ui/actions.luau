-- LAMPLIT UI actions: what the buttons do, and putting a loaded state in place.

local store = require("scripts/lamplit/store")
local Econ = require("scripts/lamplit/econ")
local Persist = require("scripts/lamplit/persist")
local Harbour = require("scripts/lamplit/harbour")
local Kit = require("scripts/lamplit/ui/kit")
local View = require("scripts/lamplit/ui/refresh")
local Sound = require("scripts/lamplit/sound")

local Actions = {}

Actions.TABS = { "lamps", "upgrades", "dawn", "stats", "settings" }
Actions.BUY_MODES = { 1, 10, 100, 0 }
Actions.NOTATIONS = { "short", "sci", "eng" }

-- A tab button: the page turn sound, then the tab.
function Actions.clickTab(name)
    if Kit.tab ~= name then
        Sound.play("tab")
    end
    Actions.selectTab(name)
end

function Actions.selectTab(name)
    Kit.tab = name
    for _, t in Actions.TABS do
        Kit.UI["page_" .. t]:setVisible(t == name)
    end
    Kit.highlight("tab_", Actions.TABS, name)
    View.refresh(true)
end

-- Folds the side panel away (the harbour takes the whole screen; the camera follows the
-- stage's width) or brings it back.
Kit.panelShown = true
function Actions.togglePanel()
    local UI = Kit.UI
    Kit.panelShown = not Kit.panelShown
    if Kit.panelShown then
        UI.sideWrap:show("slideLeft", 0.22)
    else
        UI.sideWrap:hide("slideRight", 0.22)
    end
    UI.panelToggle:setText(if Kit.panelShown then "\u{203A}" else "\u{2039}")
    UI.panelToggle:set({ tooltip = if Kit.panelShown then "Hide the panel and watch the harbour (H)" else "Show the panel (H)" })
    Sound.play("tab")
end

function Actions.setBuyMode(n)
    store.S.buyMode = n
    Kit.highlight("mode_", Actions.BUY_MODES, n)
    View.refresh(true)
end

function Actions.setNotation(n)
    store.S.notation = n
    Kit.highlight("not_", Actions.NOTATIONS, n)
    View.refresh(true)
end

-- The buttons, the screen and the harbour follow store.S (after it was replaced).
function Actions.sync()
    Harbour.newSession()
    Actions.setBuyMode(store.S.buyMode)
    Actions.setNotation(store.S.notation)
    Harbour.publish()
    View.refresh(true)
end

function Actions.strike()
    local v = Econ.strike()
    Sound.play("strike")
    Kit.setText("strikeFloat", "+" .. Kit.N(v))
    Kit.UI.strikeFloat:show("slideUp", 0.12)
    Kit.floatTimer = 0.45
    Harbour.publish()
    View.refresh(false)
end

-- Purchase sounds for lamp tiers whose counts went from `before` to the current state:
-- a chime pitched by the highest tier bought (a bigger one for a big purchase) and a
-- bell if any of them reached a milestone.
function Actions.purchaseSounds(before, auto: boolean?)
    local S = store.S
    local top, total, milestone = 0, 0, false
    for i = 1, #S.owned do
        local n = S.owned[i] - (before[i] or 0)
        if n > 0 then
            top, total = i, total + n
            local _, _, _, prevBefore = Econ.milestones(i, before[i] or 0)
            local _, _, _, prevAfter = Econ.milestones(i, S.owned[i])
            milestone = milestone or prevAfter > prevBefore
        end
    end
    if total == 0 then
        return
    end
    Sound.bought(top, total >= 100 or (not auto and S.buyMode == 0 and total > 1), auto)
    if milestone then
        Sound.play(if auto then "autoMilestone" else "milestone")
    end
end

function Actions.buyTier(i)
    local before = table.clone(store.S.owned)
    if Econ.buy(i) then
        Actions.purchaseSounds(before)
        Harbour.publish()
        View.refresh(true)
    else
        Sound.play("cantAfford")
    end
end

function Actions.buyUpgrade(u, ember)
    local ok = if ember then Econ.buyEmberUpgrade(u) else Econ.buyUpgrade(u)
    if ok then
        Sound.play("upgrade")
        Kit.toast(u.name .. " bought")
        View.refresh(true)
    else
        Sound.play("cantAfford")
    end
end

function Actions.askDawn()
    local S = store.S
    local pending = Econ.pendingEmbers()
    Kit.confirm(
        "Call the Dawn?",
        "Glow, lamps and this night's upgrades go out. Embers, Ember upgrades and stats stay.\nYou gain <color=#ff7a45><b>"
            .. Kit.embers(pending)
            .. "</b></color>: brightness x"
            .. Kit.N(Econ.emberMult())
            .. " → x"
            .. Kit.N(Econ.emberMult(S.embers + pending))
            .. "."
            .. (if Econ.dawnWorthIt() then "" else "\n<color=#8d96aa>A longer night would give more.</color>"),
        "Call the Dawn",
        function()
            local ok, g = Econ.dawn()
            if ok then
                Sound.play("dawn") -- main.cpp ducks the music while the sky brightens
                Harbour.publish()
                Kit.toast("Dawn breaks: +" .. Kit.embers(g))
                Actions.selectTab("lamps")
            end
        end
    )
end

-- A sound setting from the Settings tab (slider position 0..1, or the mute toggle).
function Actions.setSound(key, value)
    local old = Sound.settings[key]
    Sound.set(key, value)
    if key == "sfx" and type(old) == "number" and math.abs(old - value) > 1e-4 then
        Sound.play("preview") -- hear the new level
    end
    View.refreshSound()
end

function Actions.saveNow()
    Kit.toast(if Persist.save() then "Saved" else "Not saved: the save is from a newer LAMPLIT")
end

function Actions.reset()
    store.S = Econ.newState()
    Econ.dirty()
    Persist.save()
    Actions.sync()
    Actions.selectTab("lamps")
    Kit.toast("A new night begins")
end

function Actions.askReset()
    Kit.confirm("Reset everything?", "All Glow, lamps, upgrades, Embers and stats are lost for good.", "Reset", function()
        Kit.confirm("Really?", "There is no undo. The harbour goes dark.", "Yes, reset", Actions.reset)
    end)
end

-- Puts a loaded state in place and grants the Glow of `awaySeconds` away (capped, see
-- Econ.applyOffline), showing "While you were away" if it counted. Returns the seconds
-- counted, the Glow gained and whether the cap was hit.
function Actions.restore(st, awaySeconds)
    store.S = st
    Econ.dirty()
    local counted, gained, capped = Econ.applyOffline(awaySeconds)
    Actions.sync()
    View.showAway(counted, gained, capped)
    return counted, gained, capped
end

return Actions
