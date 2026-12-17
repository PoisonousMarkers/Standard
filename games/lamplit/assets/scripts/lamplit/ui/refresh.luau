-- LAMPLIT UI: fills the screen from the game state. refresh(false) updates the open tab
-- (10 times a second), refresh(true) every tab; showAway opens "While you were away".

local B = require("scripts/lamplit/balance")
local store = require("scripts/lamplit/store")
local Econ = require("scripts/lamplit/econ")
local Kit = require("scripts/lamplit/ui/kit")
local Sound = require("scripts/lamplit/sound")

local C, N, setText, setEnabled, setShown = Kit.C, Kit.N, Kit.setText, Kit.setEnabled, Kit.setShown

local View = {}

local function lamps(rate, em)
    local S = store.S
    local UI = Kit.UI
    local m = Econ.mods()
    local firstLocked = true
    for i = 1, B.NT do
        local unlocked = Econ.tierUnlocked(i)
        -- The first locked tier shows as a silhouette, the rest stay hidden.
        local silhouette = not unlocked and firstLocked
        if not unlocked then
            firstLocked = false
        end
        setShown("row_" .. i, unlocked or silhouette)
        setShown("buy_" .. i, unlocked)
        setShown("msrow_" .. i, unlocked)
        local iconName = if unlocked then B.GEN[i].id else "lock"
        if Kit.cache["icon_" .. i] ~= iconName then
            Kit.cache["icon_" .. i] = iconName
            UI["icon_" .. i]:set({ image = "ui/icon_" .. iconName .. ".png" })
        end
        if silhouette then
            setText("name_" .. i, "???")
            setText("owned_" .. i, "")
            setText("info_" .. i, "Light " .. Kit.withArticle(B.GEN[i - 1].name) .. " to see what waits in the dark.")
        elseif unlocked then
            local owned = S.owned[i]
            local n, cost = Econ.buyAmount(i)
            local can = n > 0 and big.ge(S.glow, cost)
            setText("name_" .. i, B.GEN[i].name)
            setText("owned_" .. i, tostring(owned))
            local tr = Econ.tierRate(i, owned, em)
            local share = ""
            if big.gt(rate, 0) and owned > 0 then
                share = string.format("  ·  %d%%", math.floor((tr / rate):tonumber() * 100 + 0.5))
            end
            local msMult, nextAt, nextMult, prev = Econ.milestones(i, owned)
            local each = big(B.GEN[i].base_gps) * msMult * (m.genMult[i] * m.allMult) * em
            setText("info_" .. i, "Each " .. N(each) .. "/s  ·  Total " .. N(tr) .. "/s" .. share)
            UI["ms_" .. i]:setValue((owned - prev) / math.max(1, nextAt - prev))
            setText("msl_" .. i, "x" .. nextMult .. " at " .. nextAt .. "  (" .. (nextAt - owned) .. " to go)")
            local label = if S.buyMode == 0 then "Max " .. math.max(n, 1) else "Buy x" .. n
            setText("buy_" .. i, label .. "\n<color=" .. (can and C.amber or C.faint) .. "><b>" .. N(cost) .. "</b></color>")
            setEnabled("buy_" .. i, can)
        end
    end
end

local function upgrades()
    local S = store.S
    local bought, boughtNames = 0, {}
    for _, u in B.UPGRADES do
        local has = S.upgrades[u.id] == true
        if has then
            bought += 1
            table.insert(boughtNames, u.name)
        end
        -- Listed once unlocked, until bought this night; bought ones collapse into a line.
        local vis = not has and Econ.unlockHolds(u.unlock)
        setShown("up_" .. u.id, vis)
        if vis then
            local can = big.ge(S.glow, big(u.cost))
            setText("up_btn_" .. u.id, "<color=" .. (can and C.amber or C.faint) .. "><b>" .. N(big(u.cost)) .. "</b></color>")
            setEnabled("up_btn_" .. u.id, can)
        end
    end
    setText("upCount", bought .. " / " .. #B.UPGRADES .. " bought this night")
    if bought > 0 then
        setText("upBought", "Bought: " .. table.concat(boughtNames, ", "))
    else
        setText("upBought", "Upgrades appear here as the harbour grows.")
    end
end

local function dawn(em)
    local S = store.S
    local pending = Econ.pendingEmbers()
    local p = B.raw.prestige
    setText("dawnEmbers", N(S.embers))
    setText("dawnBonus", "+" .. Kit.pct(Econ.emberBonus()) .. " brightness each  ·  x" .. N(em))
    setText("dawnGain", "+" .. N(pending))
    setText("dawnMult", "brightness x" .. N(em) .. " → x" .. N(Econ.emberMult(S.embers + pending)))
    if big.lt(S.runGlow, p.min_run_glow) then
        setText("dawnRun", "Glow this night: " .. N(S.runGlow) .. "  ·  the first Ember comes at " .. N(p.min_run_glow))
    else
        setText("dawnRun", "Glow this night: " .. N(S.runGlow) .. "  ·  next Ember at " .. N(Econ.nextEmberAt(pending)))
    end
    setEnabled("dawnBtn", big.ge(pending, 1))
    for _, u in B.EMBER_UPS do
        local id = "eup_btn_" .. u.id
        if S.emberUps[u.id] then
            setText(id, "<color=" .. C.good .. ">Bought</color>")
            setEnabled(id, false)
            if Kit.cache["bg_eup_" .. u.id] ~= "done" then
                Kit.cache["bg_eup_" .. u.id] = "done"
                Kit.UI["eup_" .. u.id]:set({ background = C.rowLocked })
            end
        else
            local can = big.ge(S.embers, big(u.cost))
            setText(id, "<color=" .. (can and C.ember or C.faint) .. "><b>" .. Kit.embers(u.cost) .. "</b></color>")
            setEnabled(id, can)
        end
    end
end

local function stats(rate)
    local S = store.S
    setText("st_rate", N(rate))
    setText("st_best", N(S.bestRate))
    setText("st_run", N(S.runGlow))
    setText("st_bestRun", N(S.bestRunGlow))
    setText("st_total", N(S.lifetimeGlow))
    setText("st_strikes", N(S.strikes))
    setText("st_strikeVal", N(Econ.strikeValue(rate)))
    setText("st_dawns", tostring(S.dawns))
    setText("st_embers", N(S.embersTotal))
    setText("st_runTime", fmt.duration(S.runTime))
    setText("st_playTime", fmt.duration(S.playTime))
    local parts = {}
    for i = 1, B.NT do
        if S.owned[i] > 0 then
            table.insert(parts, B.GEN[i].name .. " " .. S.owned[i])
        end
    end
    setText("st_lamps", if #parts > 0 then table.concat(parts, "  ·  ") else "None lit yet.")
end

-- The sound controls follow Sound.settings (after a load, or a change elsewhere).
function View.refreshSound()
    local UI = Kit.UI
    if UI.vol_master == nil then
        return
    end
    local s = Sound.settings
    for _, k in Sound.SLIDERS do
        local node = UI["vol_" .. k]
        if math.abs(node:value() - s[k]) > 1e-4 then
            node:setValue(s[k])
        end
        setText("volv_" .. k, math.floor(s[k] * 100 + 0.5) .. "%")
    end
    if (UI.muteToggle:value() >= 0.5) ~= s.muted then
        UI.muteToggle:setValue(s.muted and 1 or 0)
    end
end

local function settings()
    View.refreshSound()
    local S = store.S
    local cap, eff = Econ.offlineRules()
    setText("offlineInfo", string.format("Lamps burn on while you're away: %d%% for up to %s.", math.floor(eff * 100 + 0.5), fmt.duration(cap)))
    local unlocked = Econ.mods().autoBuyer
    setShown("autoRow", unlocked)
    if unlocked and (Kit.UI.autoToggle:value() >= 0.5) ~= S.autoBuy then
        Kit.UI.autoToggle:setValue(S.autoBuy and 1 or 0)
    end
end

-- Updates the screen from the state. `full` also refreshes the tabs that aren't open.
function View.refresh(full: boolean?)
    local S = store.S
    if S == nil or Kit.UI.lamplit == nil then
        return
    end
    local rate = Econ.rate()
    local em = Econ.emberMult()
    setText("glow", N(S.glow))
    setText("rate", "+" .. N(rate) .. " Glow / s")
    setShown("embersRow", big.gt(S.embers, 0))
    if big.gt(S.embers, 0) then
        setText("embersHud", Kit.embers(S.embers) .. "  ·  brightness x" .. N(em))
    end
    setText("strike", "Strike a match\n<size=22><color=" .. C.amber .. ">+" .. N(Econ.strikeValue(rate)) .. " Glow</color></size>")
    local tab = Kit.tab
    if tab == "lamps" or full then
        lamps(rate, em)
    end
    if tab == "upgrades" or full then
        upgrades()
    end
    if tab == "dawn" or full then
        dawn(em)
    end
    if tab == "stats" or full then
        stats(rate)
    end
    if tab == "settings" or full then
        settings()
    end
end

-- Only the big number (every frame; the rest at 10 Hz).
function View.refreshGlow()
    if store.S and Kit.UI.glow then
        setText("glow", N(store.S.glow))
    end
end

-- "While you were away": `seconds` counted, Glow `gained`, `capped` if the cap was hit.
function View.showAway(seconds, gained, capped)
    if seconds <= 0 then
        return
    end
    local cap, eff = Econ.offlineRules()
    setText("awayBody", "The harbour burned on for " .. fmt.duration(seconds) .. (capped and " (the most it can)" or "") .. " and gathered")
    setText("awayGain", "+" .. N(gained) .. " Glow")
    setText("awayNote", string.format("Away, lamps burn at %d%% for up to %s.", math.floor(eff * 100 + 0.5), fmt.duration(cap)))
    Kit.UI.away:show("fade", 0.25)
    Kit.UI.awayOk:focus()
    Sound.play("welcome")
end

return View
