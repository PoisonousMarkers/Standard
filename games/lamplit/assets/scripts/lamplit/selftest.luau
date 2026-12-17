-- LAMPLIT selftest (--selftest, the "gameplay: lamplit" test): checks the number helpers
-- and the formulas, plays the economy (hours of it in fast-forward), buys max at huge
-- numbers, calls a Dawn, migrates a save of the first version, saves and loads the data-
-- only slot (every field, bigs past 1e308), and checks offline progress and its cap with
-- a moved wall clock. Prints SELFTEST PASSED / SELFTEST FAILED: ... and quits with 0 / 1.
--
-- Saves and loads happen at the end of a frame, so the test is a little state machine:
-- Selftest.update runs one phase per frame, Selftest.onLoaded follows each load.

local B = require("scripts/lamplit/balance")
local store = require("scripts/lamplit/store")
local Econ = require("scripts/lamplit/econ")
local Persist = require("scripts/lamplit/persist")
local Session = require("scripts/lamplit/session")
local Kit = require("scripts/lamplit/ui/kit")
local Actions = require("scripts/lamplit/ui/actions")
local Sound = require("scripts/lamplit/sound")
local View = require("scripts/lamplit/ui/refresh")

local Selftest = {}

local T: any = { phase = "", failures = {}, checks = 0, waited = 0 }

local function check(cond, what)
    T.checks += 1
    if not cond then
        table.insert(T.failures, what)
        log.error("lamplit selftest: " .. what)
    end
    return cond
end

local function near(a, b, tol)
    a, b = big(a), big(b)
    if big.eq(a, b) then
        return true
    end
    local diff = big.max(a - b, b - a)
    return big.le(diff, big.max(a, b) * tol)
end

local function count(t)
    local n = 0
    for _ in t do
        n += 1
    end
    return n
end

local N = Kit.N

local function finish()
    time.setWallClockOffset(0)
    T.phase = "done"
    if #T.failures == 0 then
        log.info(`lamplit selftest: all {T.checks} checks passed`)
        print("SELFTEST PASSED")
        app.quit(0)
    else
        print("SELFTEST FAILED: " .. table.concat(T.failures, "; "))
        app.quit(1)
    end
end

-- Waits for a requested load; fails after a few frames.
local function await(phase)
    T.phase = phase
    T.waited = 0
end

--------------------------------------------------------------------------- pure checks

local function testMath()
    check(fmt.number(0) == "0", "fmt 0")
    check(fmt.number(1234) == "1,234", "fmt 1234 -> " .. fmt.number(1234))
    check(fmt.number(1.5e6) == "1.50M", "fmt 1.5e6 -> " .. fmt.number(1.5e6))
    check(fmt.number(big("1.5e400"), "sci") == "1.50e400", "fmt sci 1.5e400 -> " .. fmt.number(big("1.5e400"), "sci"))
    check(fmt.number(big("2.5e37"), "short") == "25.00aa", "fmt short 2.5e37 -> " .. fmt.number(big("2.5e37")))
    check(fmt.number(big("1.2e400"), "eng") == "12.00e399", "fmt eng -> " .. fmt.number(big("1.2e400"), "eng"))
    check(fmt.duration(3 * 3600 + 12 * 60) == "3h 12m" and fmt.duration(14 * 3600) == "14h", "duration")
    local a = big("1e300") * big("1e300")
    check(math.abs(a:log10() - 600) < 1e-9, "big mul past 1e308")
    check(big.gt(a, big("9e599")) and big.lt(a, big("2e600")), "big compare")
    check(big.gt(a, 1e300) and big.lt(5, a) and not big.lt(a, 5), "big vs number compare")
    local x = big("3.14159e512")
    check(big.eq(big(x:tostring()), x), "big string round trip")
    local sum, c = big(0), big(10)
    for _ = 1, 25 do
        sum = sum + c
        c = c * 1.07
    end
    check(near(big.sumGeometric(10, 1.07, 25), sum, 1e-9), "sumGeometric")
    check(big.maxAffordable(sum, 10, 1.07) == 25, "maxAffordable exact")
    check(big.maxAffordable(sum - 1, 10, 1.07) == 24, "maxAffordable just short")
    -- JSON (data.decode) and bigs through data.encode.
    local j = data.decode('{"a": [1, 2.5e3, "x\\n\\u00e9"], "b": true, "c": {"d": null, "e": -0.5}}')
    check(j.a[2] == 2500 and j.a[3] == "x\né" and j.b == true and j.c.e == -0.5, "json decode")
    local back = data.decode(data.encode({ v = big("7.25e1234") }))
    check(big.isbig(back.v) and big.eq(back.v, big("7.25e1234")), "big through data.encode / decode")
    -- Balance sanity.
    check(B.ok and B.NT == 8 and #B.UPGRADES > 0 and #B.EMBER_UPS > 0, "balance loaded (" .. B.NT .. " tiers)")
    for _, u in B.UPGRADES do
        check(big.gt(big(u.cost), 0), "upgrade cost " .. u.id)
    end
    -- Milestones (match_pot: x2 at 10, 25, 50, then x3 every milestone_every from 50).
    local every = B.GEN[1].milestone_every
    local m9, next9 = Econ.milestones(1, 9)
    local m10, next10 = Econ.milestones(1, 10)
    local m50, next50 = Econ.milestones(1, 50)
    local mFar = Econ.milestones(1, 50 + 2 * every)
    check(big.eq(m9, 1) and next9 == 10, "milestones at 9")
    check(big.eq(m10, 2) and next10 == 25, "milestones at 10")
    check(big.eq(m50, 8) and next50 == 50 + every, "milestones at 50 -> " .. N(m50) .. ", next " .. next50)
    check(big.eq(mFar, 72), "milestones two repeats past 50 -> " .. N(mFar))
end

--------------------------------------------------------------------------- economy

local function testEconomy()
    store.S = Econ.newState()
    Econ.dirty()
    local S = store.S
    -- Strikes and the first lamp.
    for _ = 1, 10 do
        Econ.strike()
    end
    check(big.eq(S.glow, 10), "10 strikes give 10 Glow (" .. N(S.glow) .. ")")
    S.glow = big(B.GEN[1].base_cost)
    check(Econ.buy(1) and S.owned[1] == 1 and big.eq(S.glow, 0), "buy the first Match Pot")
    check(near(Econ.rate(), B.GEN[1].base_gps, 1e-9), "one Match Pot rate")
    check(Econ.tierUnlocked(2) and not Econ.tierUnlocked(3), "unlocks follow owned lamps")
    check(near(Econ.strikeValue(), 1 + B.raw.strike.per_lamp_owned, 1e-9), "strike grows with lamps")
    -- Buy modes: x10 costs the geometric sum; a click on the UI button buys.
    S.glow = big(1e6)
    Actions.setBuyMode(10)
    local n, cost = Econ.buyAmount(1)
    check(n == 10 and near(cost, big.sumGeometric(Econ.nextCost(1), B.GEN[1].cost_ratio, 10), 1e-9), "x10 cost")
    Actions.selectTab("lamps")
    Kit.UI.buy_1:click()
    check(S.owned[1] == 11, "UI buy x10 (owned " .. S.owned[1] .. ")")
    check((Sound.played.buy or 0) >= 1 and (Sound.played.milestone or 0) >= 1, "the buy chimes, and the bell at 10 owned")
    Actions.setBuyMode(0)
    local before = big(S.glow)
    local nMax, costMax = Econ.buyAmount(1)
    check(Econ.buy(1) and big.lt(S.glow, Econ.nextCost(1)) and near(before - costMax, S.glow, 1e-9), "buy max " .. nMax)
    Actions.setBuyMode(1)
    -- An upgrade from the Upgrades tab.
    local up = B.UP_BY_ID.sulfur_heads or B.UPGRADES[2]
    S.glow = big(up.cost)
    local r0 = Econ.rate()
    check(Econ.buyUpgrade(up) and S.upgrades[up.id], "buy upgrade " .. up.id)
    check(not Econ.buyUpgrade(up), "an upgrade can't be bought twice")
    if up.id == "sulfur_heads" then
        check(near(Econ.rate(), r0 * 2, 1e-9), "Sulfur Heads doubles Match Pots")
    end
    -- Twenty minutes of play.
    Econ.autoplay(20 * 60, 10)
    check(S.owned[3] > 0, "reached Oil Lamps in 20 min (" .. table.concat(S.owned, ",") .. ")")
    check(count(S.upgrades) >= 4, "bought upgrades: " .. count(S.upgrades))
    -- Embers formula: floor(k * (runGlow / threshold)^exponent).
    local p = B.raw.prestige
    local keep = S.runGlow
    S.runGlow = big(p.threshold) * 100
    check(big.eq(Econ.pendingEmbers(), math.floor(p.k * 100 ^ p.exponent)), "pending Embers formula")
    S.runGlow = big(p.min_run_glow) * 0.5
    check(big.eq(Econ.pendingEmbers(), 0), "no Embers under min_run_glow")
    S.runGlow = keep
    -- Play on until a Dawn pays at least 2 Embers, then call it.
    local guard = 0
    while big.lt(Econ.pendingEmbers(), 2) and guard < 40 do
        Econ.autoplay(300, 10)
        guard += 1
    end
    local gain = Econ.pendingEmbers()
    T.dawnMinutes = 20 + guard * 5
    check(big.ge(gain, 2), "Embers reachable (" .. N(gain) .. " after " .. T.dawnMinutes .. " min)")
    local rateBefore = Econ.rate()
    local ok = Econ.dawn()
    check(ok and big.eq(S.embers, gain) and big.eq(S.embersTotal, gain) and S.dawns == 1, "Dawn grants Embers")
    check(Econ.totalOwned() == 0 and big.eq(S.glow, 0) and big.eq(S.runGlow, 0) and next(S.upgrades) == nil, "Dawn resets the night")
    check(big.gt(S.lifetimeGlow, 0) and big.gt(S.bestRunGlow, 0), "lifetime stats survive Dawn")
    check(big.lt(Econ.rate(), rateBefore), "rate reset by Dawn")
    S.owned[1] = 1
    check(near(Econ.rate(), big(B.GEN[1].base_gps) * (big(1) + gain * p.bonus_per_ember), 1e-9), "Ember bonus applies")
    S.owned[1] = 0
    -- The cheapest Ember upgrade (granted the Embers if the run didn't make enough).
    local cheapest = nil
    for _, u in B.EMBER_UPS do
        if Econ.unlockHolds(u.unlock) and (cheapest == nil or big.lt(big(u.cost), big(cheapest.cost))) then
            cheapest = u
        end
    end
    if check(cheapest ~= nil, "an Ember upgrade is available") then
        if big.lt(S.embers, big(cheapest.cost)) then
            S.embers = big(cheapest.cost)
        end
        local e0 = S.embers
        check(Econ.buyEmberUpgrade(cheapest) and near(S.embers, e0 - big(cheapest.cost), 1e-9), "buy Ember upgrade " .. cheapest.id)
    end
    log.info(string.format("lamplit selftest: first Dawn after ~%d simulated minutes, %s Embers", T.dawnMinutes, N(S.embersTotal)))
end

--------------------------------------------------------------------------- sound

local function closeTo(a, b)
    return type(a) == "number" and type(b) == "number" and math.abs(a - b) < 1e-4
end

local function sameSettings(a, b)
    for _, k in Sound.SLIDERS do
        if not closeTo(a[k], b[k]) then
            return false
        end
    end
    return a.muted == b.muted
end

-- The settings' encoding, how they reach the buses and the Settings tab, and that every
-- sound file loads (when there is an audio device: SDL_AUDIO_DRIVER=dummy gives one).
local function testSound()
    local d = Sound.decode(nil)
    check(sameSettings(d, Sound.DEFAULTS), "no sound settings -> the defaults")
    local odd = Sound.decode({ master = 5, music = -1, sfx = "loud", ambience = 0 / 0, muted = "yes" })
    check(odd.master == 1 and odd.music == 0 and odd.sfx == Sound.DEFAULTS.sfx and odd.ambience == Sound.DEFAULTS.ambience and odd.muted == false,
        "broken sound settings are clamped / defaulted")
    local mine = { master = 0.35, music = 0.15, sfx = 0.65, ambience = 0.45, muted = true }
    check(sameSettings(Sound.decode(data.decode(data.encode(Sound.encode(mine)))), mine), "sound settings JSON round trip")
    -- Applied to the buses (position^2) and shown on the Settings tab.
    Sound.set("music", 0.5)
    Sound.set("sfx", 0.3)
    Sound.set("muted", false)
    check(closeTo(audio.busVolume("music"), 0.25), "music slider -> music bus " .. audio.busVolume("music"))
    check(closeTo(audio.busVolume("sfx"), 0.09) and closeTo(audio.busVolume("voice"), 0.09), "effects slider -> sfx and voice (UI) buses")
    check(sameSettings(Sound.decode(save.get(Sound.KEY, nil)), Sound.settings), "sound settings kept in the save globals")
    Actions.selectTab("settings")
    View.refresh(true)
    check(closeTo(Kit.UI.vol_music:value(), 0.5) and Kit.cache.volv_music == "50%", "the music slider shows 50%")
    check(Kit.UI.muteToggle:value() < 0.5, "the mute toggle is off")
    Actions.setSound("muted", true)
    check(Kit.UI.muteToggle:value() >= 0.5 and Sound.settings.muted, "mute from the Settings tab")
    Actions.setSound("muted", false)
    Actions.selectTab("lamps")
    -- A Reset keeps them (they are the player's, not the night's).
    local before = table.clone(Sound.settings)
    local st = store.S
    store.S = Econ.newState()
    Econ.dirty()
    check(sameSettings(Sound.settings, before), "a new night keeps the sound settings")
    store.S = st
    Econ.dirty()
    -- Every file plays (a silent voice), if the engine has an audio device at all.
    local probe = audio.play3D("sounds/ui_hover.wav", vec3(0, 0, 0), { spatial = false, volume = 0 })
    if probe == nil then
        log.warn("lamplit selftest: no audio device, the sound files were not played (try SDL_AUDIO_DRIVER=dummy)")
    else
        -- The rate limit: a second "can't afford" right away is refused (cooldown).
        check(Sound.play("cantAfford") ~= nil and Sound.play("cantAfford") == nil, "Sound.play and its cooldown")
        local files = { "sounds/ui_hover.wav", "sounds/ui_click.wav", "sounds/lamp_on.wav", "sounds/music_night.wav", "sounds/harbour_ambience.wav" }
        for _, ev in Sound.EVENTS do
            for _, path in ev.paths or { ev.path } do
                table.insert(files, path)
            end
        end
        for _, path in files do
            local id = audio.play3D(path, vec3(0, 0, 0), { spatial = false, volume = 0 })
            check(id ~= nil, "sound plays: " .. path)
            if id then
                audio.stop(id)
            end
        end
    end
end

-- Buy max far past 1e308: the count is exact (the next one doesn't fit, all of them do)
-- and the price is paid.
local function testBuyMaxHuge()
    store.S = Econ.newState()
    Econ.dirty()
    local S = store.S
    S.embers = big("1e400")
    S.buyMode = 0
    for _, budget in { "1e400", "1e5000", "3.3e1000000" } do
        for _, i in { 1, 8 } do
            S.owned[i] = 0
            S.glow = big(budget)
            local ratio = B.GEN[i].cost_ratio
            local first = Econ.nextCost(i)
            local n, cost = Econ.buyAmount(i)
            local what = `buy max {B.GEN[i].id} with {budget}`
            check(n > 0 and big.le(cost, S.glow), what .. ": affordable (" .. n .. ")")
            check(big.gt(big.sumGeometric(first, ratio, n + 1), S.glow), what .. ": one more doesn't fit")
            local before = S.glow
            check(Econ.buy(i) and S.owned[i] == n, what .. ": owned " .. S.owned[i])
            check(near(S.glow, before - cost, 1e-9) and big.ge(S.glow, 0), what .. ": paid")
            check(big.lt(S.glow, Econ.nextCost(i)), what .. ": the next one is out of reach")
            local r = Econ.rate()
            check(big.gt(r, 0) and r:log10() < math.huge, what .. ": rate " .. N(r))
        end
    end
    check(string.find(fmt.number(big("3.3e1000000"), "sci"), "e1000000") ~= nil, "fmt at 1e1000000")
end

-- Offline: nothing under min_seconds, capped above the cap, the cap grows with upgrades.
local function testOfflineRules()
    store.S = Econ.newState()
    Econ.dirty()
    local S = store.S
    S.owned[1] = 10
    local o = B.raw.offline
    check(Econ.applyOffline(o.min_seconds - 1) == 0, "no offline Glow under min_seconds")
    local cap, eff = Econ.offlineRules()
    check(cap == o.cap_seconds and eff == o.efficiency, "base offline rules")
    local g0 = S.glow
    local counted, gained, capped = Econ.applyOffline(3 * 86400)
    check(counted == cap and capped, "offline cap (" .. counted .. " s)")
    check(near(gained, Econ.rate() * (cap * eff), 1e-9) and near(S.glow, g0 + gained, 1e-9), "offline Glow at the cap")
    local c2, _, capped2 = Econ.applyOffline(cap - 100)
    check(c2 == cap - 100 and not capped2, "offline under the cap counts all of it")
    -- Every upgrade that adds to the cap.
    local add, effAdd = 0, 0
    for _, list in { { B.UPGRADES, S.upgrades }, { B.EMBER_UPS, S.emberUps } } do
        for _, u in list[1] do
            for _, e in u.effects or {} do
                if e.type == "offline_cap_add" then
                    list[2][u.id] = true
                    add += e.value
                elseif e.type == "offline_efficiency_add" then
                    list[2][u.id] = true
                    effAdd += e.value
                end
            end
        end
    end
    Econ.dirty()
    local cap2, eff2 = Econ.offlineRules()
    check(add > 0 and cap2 == o.cap_seconds + add, "offline cap with upgrades: " .. fmt.duration(cap2))
    check(eff2 == math.min(o.max_efficiency, o.efficiency + effAdd), "offline efficiency with upgrades")
end

--------------------------------------------------------------------------- saves

-- A save of the first version: one string, bigs as text, owned by id, an upgrade id
-- that no longer exists (dropped).
local function legacyString(lastSeen)
    T.legacyUps = { B.UPGRADES[1].id, B.UPGRADES[3].id }
    T.legacyEup = B.EMBER_UPS[1].id
    table.sort(T.legacyUps)
    return "v=1;glow=1.5e400;runGlow=2.25e401;lifetimeGlow=9.87654321e450;bestRunGlow=2.25e401;bestRate=3.5e398;"
        .. "embers=4.2e291;embersTotal=6e291;dawns=7;strikes=18452;playTime=795600.5;runTime=10800;notation=sci;"
        .. "buyMode=0;autoBuy=false;lastSeen="
        .. lastSeen
        .. ";owned=match_pot:520,candle_shelf:470,oil_lamp:430,street_lamp:380,lantern_row:330,beacon:270,lighthouse:210,star_kiln:160"
        .. ";upgrades="
        .. T.legacyUps[1]
        .. ",retired_upgrade,"
        .. T.legacyUps[2]
        .. ";emberUps="
        .. T.legacyEup
end

local function testLegacy()
    check(Persist.fromLegacy("glow=5") == nil and Persist.fromLegacy(nil) == nil, "not a legacy save")
    -- Decoding.
    local st, lastSeen = Persist.fromLegacy(legacyString(1797487604))
    if not check(st ~= nil, "legacy save decodes") then
        return
    end
    check(lastSeen == 1797487604, "legacy lastSeen")
    check(big.eq(st.glow, big("1.5e400")) and big.eq(st.lifetimeGlow, big("9.87654321e450")) and big.eq(st.embers, big("4.2e291")), "legacy bigs")
    check(st.owned[1] == 520 and st.owned[8] == 160 and st.dawns == 7 and st.strikes == 18452, "legacy counts")
    check(st.notation == "sci" and st.buyMode == 0 and st.autoBuy == false and st.playTime == 795600.5, "legacy settings")
    check(count(st.upgrades) == 2 and st.upgrades[T.legacyUps[1]] and st.emberUps[T.legacyEup], "legacy upgrades (unknown ids dropped)")
    -- The start-up path: main.cpp hands the old string over, there is no slot yet.
    save.delete(Persist.SLOT)
    save.set(Persist.LEGACY_KEY, legacyString(os.time() - 7200))
    local how = Session.resume()
    check(how == "migrated", "start-up migrates the old save (" .. how .. ")")
    check(save.get(Persist.LEGACY_KEY, nil) == nil, "the old save is read once")
    check(store.S.owned[5] == 330 and big.eq(store.S.embersTotal, big("6e291")), "migrated state in place")
    check(big.ge(store.S.glow, big("1.5e400")) and Kit.UI.away:visible() and string.find(Kit.cache.awayBody or "", "2h") ~= nil,
        "migrated save gets its offline progress (" .. tostring(Kit.cache.awayBody) .. ")")
    T.phase = "migrated" -- Persist.save() runs at the end of this frame
end

local function testMigrated()
    check(save.exists(Persist.SLOT), "the migrated save was written")
    local info = save.info(Persist.SLOT)
    check(info ~= nil and info.dataOnly and info.summary == Persist.SUMMARY, "data-only slot '" .. Persist.SLOT .. "'")
    local g = save.get(Persist.KEY, nil)
    check(type(g) == "table" and g.version == Persist.VERSION and big.isbig(g.glow), "structured state in the save globals")
    check(save.get("lamplit.view", nil) ~= nil, "the harbour view is published again after a save")
    Kit.UI.away:hide("none")
end

-- Every field set to something distinctive, bigs far past 1e308.
local function richState()
    local S = Econ.newState()
    S.glow = big("1.234567890123456e400")
    S.runGlow = big("2.5e401")
    S.lifetimeGlow = big("7.77e4321")
    S.bestRunGlow = big("3.25e401")
    S.bestRate = big("9.99e399")
    S.embers = big("4.5e350")
    S.embersTotal = big("8.125e351")
    for i = 1, B.NT do
        S.owned[i] = 1000 + 37 * i
    end
    S.upgrades[B.UPGRADES[2].id] = true
    S.upgrades[B.UPGRADES[#B.UPGRADES].id] = true
    S.emberUps[B.EMBER_UPS[2].id] = true
    S.dawns = 12
    S.strikes = 98765
    S.playTime = 12345.678
    S.runTime = 2345.5
    S.notation = "eng"
    S.buyMode = 100
    S.autoBuy = false
    return S
end

-- Every field of the state (as Econ.newState() lists them, so a field the save forgets is
-- caught); `glowDelta` is the offline Glow added to glow, runGlow and lifetimeGlow.
local function sameState(a, b, what, glowDelta: any?)
    local d = glowDelta or big(0)
    local function ids(set)
        local out = {}
        for id in set do
            table.insert(out, id)
        end
        table.sort(out)
        return table.concat(out, ",")
    end
    for k, v in Econ.newState() do
        if big.isbig(v) then
            local want = b[k]
            if k == "glow" or k == "runGlow" or k == "lifetimeGlow" then
                want = want + d
            elseif k == "bestRunGlow" then
                want = big.max(want, b.runGlow + d)
            end
            local ok = if big.eq(d, 0) then big.eq(a[k], want) else near(a[k], want, 1e-12)
            check(ok, `{what}: {k} {fmt.number(a[k], "sci", 6)} vs {fmt.number(want, "sci", 6)}`)
        elseif k == "owned" then
            check(table.concat(a.owned, ",") == table.concat(b.owned, ","), what .. ": owned")
        elseif k == "upgrades" or k == "emberUps" then
            check(ids(a[k]) == ids(b[k]), `{what}: {k} {ids(a[k])} vs {ids(b[k])}`)
        else
            check(a[k] == b[k], `{what}: {k} {tostring(a[k])} vs {tostring(b[k])}`)
        end
    end
end

local function startRoundTrip()
    local rich = richState()
    -- In memory first: encode -> JSON text -> decode.
    local again = Persist.decode(data.decode(data.encode(Persist.encode(rich))))
    if check(again ~= nil, "decode of an encoded state") then
        sameState(again, rich, "JSON round trip")
    end
    check(Persist.decode({ glow = 1 }) == nil and Persist.decode("x") == nil, "a save without a version is refused")
    T.rich = rich -- compared with what the loads bring back (the running state is replaced)
    T.sound = { master = 0.35, music = 0.15, sfx = 0.65, ambience = 0.45, muted = true }
    for k, v in T.sound do
        Sound.set(k, v)
    end
    store.S = Persist.decode(Persist.encode(rich)) -- a copy, so nothing can touch `rich`
    Econ.dirty()
    Actions.sync()
    Persist.save()
    T.phase = "saved"
end

local function afterSave()
    local info = save.info(Persist.SLOT)
    check(info ~= nil and info.dataOnly, "saved data-only")
    local ts = save.timestamp(Persist.SLOT)
    check(ts ~= nil and math.abs(os.time() - ts) <= 2, "save timestamp is now")
    -- Wreck the running game and the sound settings, then load (no time away: nothing offline).
    store.S = Econ.newState()
    Econ.dirty()
    for k, v in Sound.DEFAULTS do
        Sound.set(k, v)
    end
    check(save.load(Persist.SLOT), "save.load")
    await("load:same")
end

-- After each load (Game.onLoad).
function Selftest.onLoaded(counted, gained, capped)
    T.loaded = { counted = counted, gained = gained, capped = capped }
    if string.sub(T.phase, 1, 5) == "load:" then
        T.phase = "check:" .. string.sub(T.phase, 6)
    end
end

local function checkLoad(kind)
    local r = T.loaded
    if not check(r ~= nil and r.counted ~= nil, "the load put a state in place (" .. kind .. ")") then
        finish()
        return
    end
    T.loaded = nil
    local _, eff = Econ.offlineRules()
    if kind == "same" then
        check(r.counted == 0 and not Kit.UI.away:visible(), "no offline progress right after saving")
        sameState(store.S, T.rich, "save/load")
        check(sameSettings(Sound.settings, T.sound), "sound settings save/load")
        check(closeTo(audio.busVolume("music"), Sound.gain(T.sound.music)) and closeTo(audio.busVolume("master"), Sound.gain(T.sound.master)),
            "loaded sound settings are applied to the buses")
        View.refresh(true)
        check(closeTo(Kit.UI.vol_ambience:value(), T.sound.ambience) and Kit.UI.muteToggle:value() >= 0.5, "the Settings tab shows the loaded sound settings")
        check(Kit.cache.glow == N(store.S.glow), "the screen shows the loaded Glow")
        -- An hour later.
        time.setWallClockOffset(3600)
        save.load(Persist.SLOT)
        await("load:hour")
    elseif kind == "hour" then
        check(math.abs(r.counted - 3600) <= 3 and not r.capped, "offline seconds " .. r.counted .. ", expected about 3600")
        local rate = Econ.rate()
        check(near(r.gained, rate * (r.counted * eff), 1e-9), "offline Glow " .. N(r.gained))
        sameState(store.S, T.rich, "after an hour away", r.gained)
        check(Kit.UI.away:visible() and string.find(Kit.cache.awayBody or "", "1h") ~= nil, "'While you were away' shows the hour")
        Kit.UI.away:hide("none")
        -- Three days later: the cap.
        time.setWallClockOffset(3 * 86400)
        save.load(Persist.SLOT)
        await("load:days")
    elseif kind == "days" then
        local cap = Econ.offlineRules()
        check(r.counted == cap and r.capped, "offline capped at " .. fmt.duration(cap) .. " (counted " .. r.counted .. ")")
        check(near(r.gained, Econ.rate() * (cap * eff), 1e-9), "capped offline Glow")
        check(string.find(Kit.cache.awayBody or "", "the most it can") ~= nil, "the popup says the cap was hit")
        time.setWallClockOffset(0)
        finish()
    end
end

--------------------------------------------------------------------------- driver

function Selftest.active()
    return T.phase ~= "" and T.phase ~= "done"
end

function Selftest.begin()
    T.phase = "start"
end

-- Once a frame while the test runs.
function Selftest.update()
    local phase = T.phase
    if phase == "start" then
        testMath()
        testEconomy()
        testBuyMaxHuge()
        testOfflineRules()
        testSound()
        testLegacy() -- -> "migrated" (a save is written at the end of this frame)
        if T.phase == "start" then
            finish()
        end
    elseif phase == "migrated" then
        testMigrated()
        startRoundTrip() -- -> "saved"
    elseif phase == "saved" then
        afterSave() -- -> "load:same"
    elseif string.sub(phase, 1, 6) == "check:" then
        checkLoad(string.sub(phase, 7))
    elseif string.sub(phase, 1, 5) == "load:" then
        T.waited += 1
        if T.waited > 5 then
            check(false, "the save never loaded (" .. phase .. ")")
            finish()
        end
    end
end

return Selftest
