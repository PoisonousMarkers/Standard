-- LAMPLIT UI actions: what the buttons do, and putting a loaded state in place.

local store = require("scripts/lamplit/store")
local Econ = require("scripts/lamplit/econ")
local Persist = require("scripts/lamplit/persist")
local Harbour = require("scripts/lamplit/harbour")
local Kit = require("scripts/lamplit/ui/kit")
local View = require("scripts/lamplit/ui/refresh")

local Actions = {}

Actions.TABS = { "lamps", "upgrades", "dawn", "stats", "settings" }
Actions.BUY_MODES = { 1, 10, 100, 0 }
Actions.NOTATIONS = { "short", "sci", "eng" }

function Actions.selectTab(name)
    Kit.tab = name
    for _, t in Actions.TABS do
        Kit.UI["page_" .. t]:setVisible(t == name)
    end
    Kit.highlight("tab_", Actions.TABS, name)
    View.refresh(true)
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
    Kit.setText("strikeFloat", "+" .. Kit.N(v))
    Kit.UI.strikeFloat:show("slideUp", 0.12)
    Kit.floatTimer = 0.45
    Harbour.publish()
    View.refresh(false)
end

function Actions.buyTier(i)
    if Econ.buy(i) then
        Harbour.publish()
        View.refresh(true)
    end
end

function Actions.buyUpgrade(u, ember)
    local ok = if ember then Econ.buyEmberUpgrade(u) else Econ.buyUpgrade(u)
    if ok then
        Kit.toast(u.name .. " bought")
        View.refresh(true)
    end
end

function Actions.askDawn()
    local S = store.S
    local pending = Econ.pendingEmbers()
    Kit.confirm(
        "Call the Dawn?",
        "Lamps, this night's upgrades and all Glow go out. You gain <color=#ff7a45><b>"
            .. Kit.embers(pending)
            .. "</b></color>: brightness x"
            .. Kit.N(Econ.emberMult())
            .. " → x"
            .. Kit.N(Econ.emberMult(S.embers + pending))
            .. ".",
        "Call the Dawn",
        function()
            local ok, g = Econ.dawn()
            if ok then
                Harbour.publish()
                Kit.toast("Dawn breaks: +" .. Kit.embers(g))
                Actions.selectTab("lamps")
            end
        end
    )
end

function Actions.saveNow()
    Persist.save()
    Kit.toast("Saved")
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
