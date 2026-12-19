-- LAMPLIT playtest (--debug-state playtest [--shots DIR]): a new player, scripted. It
-- starts a new night and plays it through the real UI: every action is a mouse click on
-- a widget or a key press, turned into SDL input events by main.cpp (runBot), so hover,
-- press, focus, Esc and scrolling go through the engine exactly as for a person. It
-- strikes at a human rate, buys the best-value lamp, opens the Upgrades tab when one is
-- affordable, switches to Max later, calls the first Dawn through its confirmation,
-- buys an Ember upgrade, visits Settings and Stats, tries keyboard navigation and Esc,
-- and comes back after three hours away. Screenshots are taken on the way
-- ("shot:<name>"), and whatever looks wrong is printed as "PLAYTEST PROBLEM: ...".
-- Ends with "PLAYTEST PASSED" / "PLAYTEST FAILED" and app.quit(0 / 1).
--
-- Game time runs faster than real time (Playtest.speed, ramping up as the night goes
-- on), so the hour of play to the first Dawn fits in about a thousand frames; the
-- player's own pace (strikes per second, a decision every few frames) is in game time.

local B = require("scripts/lamplit/balance")
local store = require("scripts/lamplit/store")
local Econ = require("scripts/lamplit/econ")
local Persist = require("scripts/lamplit/persist")
local Kit = require("scripts/lamplit/ui/kit")
local Actions = require("scripts/lamplit/ui/actions")

local Playtest = {}

local P: any = { co = nil, t = 0, frame = 0, speed = 8, problems = {}, notes = {}, shots = 0 }

local function problem(what)
    table.insert(P.problems, what)
    print("PLAYTEST PROBLEM: " .. what)
end

local function note(what)
    print(string.format("PLAYTEST [%5.0fs game, frame %4d] %s", P.t, P.frame, what))
end

local function send(cmd)
    local q = save.get("lamplit.bot", nil) or {}
    table.insert(q, cmd)
    save.set("lamplit.bot", q)
end

local function frames(n)
    for _ = 1, n do
        coroutine.yield()
    end
    local err = save.get("lamplit.botError", nil)
    if err then
        save.set("lamplit.botError", nil)
        problem("bot: " .. tostring(err))
    end
end

-- A mouse click on a widget, and the frames until the UI has handled it: main.cpp sends
-- the press next frame, the UI sees it the frame after, and the release (the click) one
-- frame later. `pause` adds frames on top.
local function click(id, pause: number?)
    send("click:" .. id)
    frames(3 + (pause or 0))
end

-- A key press (seen by the UI two frames later; released the frame after).
local function key(name, pause: number?)
    send("key:" .. name)
    frames(3 + (pause or 0))
end

local function shot(name)
    P.shots += 1
    send("shot:" .. name)
    note("screenshot " .. name)
    frames(2)
end

local function tab(name)
    if Kit.tab ~= name then
        click("tab_" .. name)
        if Kit.tab ~= name then
            problem("clicking the " .. name .. " tab didn't open it")
        end
    end
end

-- The cheapest affordable upgrade that the Upgrades tab lists, or nil.
local function affordableUpgrade()
    local S = store.S
    for _, u in B.UPGRADES do
        if not S.upgrades[u.id] and Econ.unlockHolds(u.unlock) and big.ge(S.glow, big(u.cost)) then
            return u
        end
    end
    return nil
end

-- The lamp a careful player buys: the best Glow/s per Glow, at the current buy amount.
local function lampToBuy()
    local i = Econ.bestPurchase()
    if i == nil then
        return nil
    end
    local n, cost = Econ.buyAmount(i)
    -- ...and only once its button shows it (the screen refreshes 10 times a second).
    if n > 0 and big.ge(store.S.glow, cost) and Kit.enabled("buy_" .. i) then
        return i
    end
    return nil
end

local lastStrike = -1
local firstUpgradeShot = false
local maxMode = false

-- One decision: an upgrade, a lamp, or a match.
local function act()
    local S = store.S
    local u = affordableUpgrade()
    if u and Kit.UI.tab_upgrades_badge:visible() then -- the tab's badge says so
        tab("upgrades")
        frames(6) -- the list refreshes
        if not firstUpgradeShot then
            firstUpgradeShot = true
            frames(8)
            shot("03_first_upgrade")
        end
        local before = S.upgrades[u.id]
        if not Kit.enabled("up_btn_" .. u.id) then
            problem(u.name .. " is affordable but its button is disabled")
        end
        click("up_btn_" .. u.id)
        if not S.upgrades[u.id] and not before then
            problem("clicking " .. u.name .. "'s button didn't buy it")
        else
            note("bought upgrade " .. u.name)
        end
        tab("lamps")
        return
    end
    local i = lampToBuy()
    if i then
        tab("lamps")
        local owned = S.owned[i]
        click("buy_" .. i)
        if S.owned[i] <= owned then
            problem("clicking Buy on " .. B.GEN[i].name .. " bought nothing")
        elseif owned == 0 then
            note("first " .. B.GEN[i].name)
        end
        return
    end
    if P.t - lastStrike >= 0.25 then
        lastStrike = P.t
        local before = S.strikes
        click("strike")
        if S.strikes ~= before + 1 then
            problem("a click on Strike struck " .. (S.strikes - before) .. " matches")
        end
    else
        frames(1)
    end
end

local function play()
    frames(40) -- the harbour fades in
    if not Kit.UI.hint:visible() then
        problem("a new player gets no hint what to do")
    end
    shot("01_first_look")
    -- The first match and the first lamp.
    local struck0 = store.S.strikes
    click("strike")
    if store.S.strikes ~= struck0 + 1 then
        problem("the Strike button doesn't strike")
    end
    shot("02_first_strike") -- the "+N" floats up, the quay flashes
    while P.t < 30 do
        act()
    end
    shot("04_after_30s")
    note(`after 30 s: {Kit.N(store.S.glow)} Glow, owned {table.concat(store.S.owned, ",")}`)

    -- The rest of the night, faster, until the first Dawn is possible.
    local midShot = false
    -- A player who follows the Dawn tab's badge waits until a Dawn doubles the brightness.
    local function dawnReady()
        return Econ.canDawn() and Econ.dawnWorthIt()
    end
    while not dawnReady() and P.t < 3 * 3600 do
        P.speed = math.clamp(P.t / 2, 8, 900)
        if not maxMode and P.t > 8 * 60 then
            maxMode = true
            click("mode_0")
            if store.S.buyMode ~= 0 then
                problem("the Max button didn't switch the buy mode")
            end
            note("switched to Buy Max")
        end
        if not midShot and (store.S.owned[5] > 0 or P.t > 20 * 60) then
            midShot = true
            P.speed = 1
            tab("lamps")
            frames(90) -- let the new lamps fade in
            shot("05_lamps_mid")
            -- H folds the panel away: the harbour takes the screen; H brings it back.
            key("H", 40)
            if Kit.UI.sideWrap:visible() then
                problem("H didn't fold the side panel away")
            end
            frames(60) -- the camera eases into the wider framing
            shot("05b_harbour_view")
            click("panelToggle", 30)
            if not Kit.UI.sideWrap:visible() then
                problem("the panel's edge button didn't bring the panel back")
            end
        end
        act()
    end
    P.speed = 1
    if not dawnReady() then
        problem("no Dawn worth calling after three hours of play")
        return
    end
    if not Kit.UI.tab_dawn_badge:visible() then
        problem("the Dawn tab doesn't show that a Dawn is ready")
    end
    note(`Dawn possible after {fmt.duration(P.t)}: {Kit.N(Econ.pendingEmbers())} Embers pending, owned {table.concat(store.S.owned, ",")}`)
    frames(30)
    shot("06_dawn_ready") -- the Dawn tab should say it's ready
    tab("dawn")
    frames(20)
    shot("07_dawn_tab")
    click("dawnBtn", 12)
    if not Kit.UI.confirm:visible() then
        problem("the Dawn button didn't ask for confirmation")
    end
    shot("08_dawn_confirm")
    -- Esc on the confirmation cancels it.
    key("Escape", 15)
    if Kit.UI.confirm:visible() then
        problem("Esc doesn't close the Dawn confirmation")
    end
    if store.S.dawns ~= 0 then
        problem("Esc on the Dawn confirmation called the Dawn")
    end
    click("dawnBtn", 12)
    local pending = Econ.pendingEmbers()
    click("confirmOk")
    if store.S.dawns ~= 1 or not big.eq(store.S.embers, pending) then
        problem("confirming the Dawn didn't grant " .. Kit.N(pending) .. " Embers")
    end
    frames(120) -- the sky at its palest
    shot("09_dawn_breaks")
    frames(260) -- night again
    shot("10_after_dawn")
    -- An Ember upgrade.
    tab("dawn")
    local cheapest = nil
    for _, eu in B.EMBER_UPS do
        if Econ.unlockHolds(eu.unlock) and big.ge(store.S.embers, big(eu.cost)) and (cheapest == nil or big.lt(big(eu.cost), big(cheapest.cost))) then
            cheapest = eu
        end
    end
    if cheapest then
        click("eup_btn_" .. cheapest.id, 10)
        if not store.S.emberUps[cheapest.id] then
            problem("clicking " .. cheapest.name .. " didn't buy it")
        end
        shot("11_ember_upgrade")
    else
        note("no Ember upgrade affordable after the first Dawn")
    end
    -- A minute of the second night.
    tab("lamps")
    local t0 = P.t
    P.speed = 10
    while P.t < t0 + 60 do
        act()
    end
    P.speed = 1
    -- Settings and stats.
    tab("settings")
    frames(10)
    shot("12_settings")
    tab("stats")
    frames(10)
    shot("13_stats")
    -- Keyboard: Tab moves a visible focus, arrows move it, Enter activates.
    key("Tab")
    key("Tab")
    local f1 = ui.focused()
    key("Down")
    local f2 = ui.focused()
    if f1 == nil then
        problem("Tab doesn't focus anything")
    elseif f2 == nil then
        problem("Down after Tab lost the focus")
    end
    frames(10)
    shot("14_keyboard_focus")
    -- Space strikes (the Strike button's tooltip says so), also after clicking a button.
    tab("lamps")
    local s0 = store.S.strikes
    local tab0 = Kit.tab
    key("Space", 1)
    if store.S.strikes ~= s0 + 1 then
        problem(`Space didn't strike (strikes {s0} -> {store.S.strikes}, tab {tab0} -> {Kit.tab})`)
    end
    -- Reset asks twice, and Esc backs out.
    tab("settings")
    click("reset", 10)
    if not Kit.UI.confirm:visible() then
        problem("Reset didn't ask for confirmation")
    end
    shot("15_reset_confirm")
    key("Escape", 15)
    if Kit.UI.confirm:visible() then
        problem("Esc doesn't close the Reset confirmation")
    end
    if store.S.dawns ~= 1 then
        problem("the game was reset by Esc")
    end
    -- Esc with nothing open does nothing harmful.
    key("Escape", 5)
    if store.S.dawns ~= 1 then
        problem("Esc with nothing open changed the game")
    end
    -- Rapid clicks on Strike: every click counts once.
    tab("lamps")
    local r0 = store.S.strikes
    for _ = 1, 10 do
        click("strike")
    end
    if store.S.strikes ~= r0 + 10 then
        problem(`10 quick clicks struck {store.S.strikes - r0} matches`)
    end
    -- Three hours and twelve minutes away.
    Persist.save()
    frames(3)
    time.setWallClockOffset(3 * 3600 + 12 * 60)
    local ok, why = save.load(Persist.SLOT)
    if not ok then
        problem("the playtest's save doesn't load: " .. tostring(why))
    end
    frames(30)
    if not Kit.UI.away:visible() then
        problem("no 'While you were away' after 3 h away")
    end
    shot("16_away")
    key("Escape", 15)
    if Kit.UI.away:visible() then
        problem("Esc doesn't close 'While you were away'")
    end
    time.setWallClockOffset(0)
end

function Playtest.start()
    store.S = Econ.newState()
    Econ.dirty()
    Actions.sync()
    Actions.selectTab("lamps")
    P.co = coroutine.create(play)
    P.active = true
    note("a new night, through the UI")
end

function Playtest.active()
    return P.active == true
end

-- Every frame, before the game's own update (which ticks the economy by dt). The extra
-- game time is paced per frame (at most 1/60 s of real time times the speed), so a slow
-- machine or a frame that stalls doesn't skip the player's decisions in big jumps.
function Playtest.update(dt)
    P.frame += 1
    local extra = math.min(dt, 1 / 60) * (P.speed - 1)
    P.t += dt + extra
    if extra > 0 then
        Econ.tick(extra)
    end
    local ok, err = coroutine.resume(P.co)
    if not ok then
        problem("the playtest script failed: " .. tostring(err))
    end
    if coroutine.status(P.co) == "dead" then
        P.active = false
        time.setWallClockOffset(0)
        note(`done: {P.shots} screenshots, {#P.problems} problems`)
        print(if #P.problems == 0 then "PLAYTEST PASSED" else "PLAYTEST FAILED: " .. table.concat(P.problems, "; "))
        app.quit(if #P.problems == 0 then 0 else 1)
    end
end

return Playtest
