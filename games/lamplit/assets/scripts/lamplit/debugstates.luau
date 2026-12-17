-- LAMPLIT debug states for screenshots (--debug-state NAME, see main.cpp): canned games
-- at different points of play. NAME is "state[/tab[/notation]]", e.g. "late/stats/sci".
-- "playtest" is not a state but a scripted new player (scripts/lamplit/playtest.luau).

local B = require("scripts/lamplit/balance")
local store = require("scripts/lamplit/store")
local Econ = require("scripts/lamplit/econ")
local Actions = require("scripts/lamplit/ui/actions")
local View = require("scripts/lamplit/ui/refresh")
local Playtest = require("scripts/lamplit/playtest")

local Debug = {}

local function apply(name)
    store.S = Econ.newState()
    local S = store.S
    Econ.dirty()
    if name == "early" then
        S.owned[1] = 6
        S.owned[2] = 1
        S.strikes = 31
        S.glow = big(87)
        S.runGlow = big(640)
        S.lifetimeGlow = big(640)
        S.bestRunGlow = big(640)
        S.upgrades.steady_hand = B.UP_BY_ID.steady_hand and true or nil
        S.playTime = 300
        S.runTime = 300
    elseif name == "mid" or name == "away" then
        Econ.autoplay(18 * 60, 10)
        S.buyMode = 10
    elseif name == "late" then
        -- Seventh night, Embers in the 1e290s: Glow well past 1e308.
        local owned = { 520, 470, 430, 380, 330, 270, 210, 160 }
        for i = 1, B.NT do
            S.owned[i] = owned[i] or 100
        end
        for _, u in B.UPGRADES do
            S.upgrades[u.id] = true
        end
        for _, u in B.EMBER_UPS do
            S.emberUps[u.id] = true
        end
        Econ.dirty()
        S.embers = big("4.2e291")
        S.embersTotal = big("6.0e291")
        S.dawns = 7
        S.strikes = 18452
        S.buyMode = 0
        S.autoBuy = true -- the lamplighter's wisp is out on the quay
        S.glow = Econ.rate() * 5400
        S.runGlow = S.glow * 3
        S.bestRunGlow = S.runGlow
        S.lifetimeGlow = S.glow * 40
        S.bestRate = Econ.rate()
        S.playTime = 9 * 86400 + 5 * 3600
        S.runTime = 3 * 3600
    elseif name == "dawn" then
        Econ.autoplay(40 * 60, 10)
    elseif name == "playtest" then
        Playtest.start()
    elseif name ~= "" then
        log.warn("lamplit: unknown debug state '" .. name .. "'")
    end
    Econ.dirty()
end

function Debug.apply(spec: string)
    local name, tab, notation = string.match(spec, "^([^/]*)/?([^/]*)/?(.*)$")
    apply(name or "")
    if notation and notation ~= "" then
        store.S.notation = notation
    end
    Actions.sync()
    if tab and tab ~= "" then
        Actions.selectTab(tab)
    end
    if name == "away" then
        local counted, gained, capped = Econ.applyOffline(3 * 3600 + 12 * 60)
        View.showAway(counted, gained, capped)
        View.refresh(true)
    end
end

return Debug
