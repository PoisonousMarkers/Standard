-- LAMPLIT economy: state, production, buying, upgrades, Dawn, offline progress and the
-- auto-buyer, exactly as DESIGN.md writes the formulas. Works on store.S (see store.luau).
--
-- Glow, Embers and prices are `big` (they pass 1e308 late in the game). Luau compares a
-- big only with another big: mixed comparisons go through big.lt / le / gt / ge / eq.

local B = require("scripts/lamplit/balance")
local store = require("scripts/lamplit/store")

local Econ = {}

-- A fresh game: nothing lit, nothing earned.
function Econ.newState(): any
    local owned = {}
    for i = 1, B.NT do
        owned[i] = 0
    end
    return {
        glow = big(0), -- spendable
        runGlow = big(0), -- made this night (Embers come from this)
        lifetimeGlow = big(0),
        bestRunGlow = big(0),
        bestRate = big(0),
        embers = big(0), -- unspent: they are the bonus
        embersTotal = big(0), -- ever earned
        owned = owned, -- per tier
        upgrades = {}, -- id -> true (this night)
        emberUps = {}, -- id -> true (kept)
        dawns = 0,
        strikes = 0,
        playTime = 0,
        runTime = 0,
        notation = (B.raw and B.raw.defaults and B.raw.defaults.notation) or "short",
        buyMode = 1, -- 1, 10, 100 or 0 (= max)
        autoBuy = true,
    }
end

-- Effect totals of the bought upgrades, cached until something is bought (Econ.dirty).
-- Also keyed on the state table itself, so a loaded or new state never sees stale totals.
local modsVersion, modsCache, modsCacheVersion, modsCacheState = 0, nil, -1, nil

function Econ.dirty()
    modsVersion += 1
end

function Econ.mods()
    local S = store.S
    if modsCacheVersion == modsVersion and modsCacheState == S and modsCache then
        return modsCache
    end
    local m: any = {
        genMult = {},
        allMult = 1,
        strikeMult = 1,
        strikeGpsPct = B.raw.strike.gps_pct or 0,
        costMult = 1,
        offlineCapAdd = 0,
        offlineEffAdd = 0,
        autoBuyer = false,
        emberBonusAdd = 0,
        emberGainMult = 1,
        startGlow = 0,
        keepOwned = {}, -- tier -> fraction
        keepUpgrades = {}, -- id -> true
    }
    for i = 1, B.NT do
        m.genMult[i] = 1
    end
    local function apply(e)
        local t = e.type
        if t == "generator_mult" then
            local i = B.GEN_INDEX[e.target]
            if i then
                m.genMult[i] *= e.value
            end
        elseif t == "all_mult" then
            m.allMult *= e.value
        elseif t == "strike_mult" then
            m.strikeMult *= e.value
        elseif t == "strike_gps_pct" then
            m.strikeGpsPct += e.value
        elseif t == "cost_mult" then
            m.costMult *= e.value
        elseif t == "offline_cap_add" then
            m.offlineCapAdd += e.value
        elseif t == "offline_efficiency_add" then
            m.offlineEffAdd += e.value
        elseif t == "auto_buyer" then
            m.autoBuyer = true
        elseif t == "ember_bonus_add" then
            m.emberBonusAdd += e.value
        elseif t == "ember_gain_mult" then
            m.emberGainMult *= e.value
        elseif t == "start_glow" then
            m.startGlow = math.max(m.startGlow, e.value)
        elseif t == "keep_owned" then
            local i = B.GEN_INDEX[e.target]
            if i then
                m.keepOwned[i] = math.max(m.keepOwned[i] or 0, e.fraction or 1)
            end
        elseif t == "keep_upgrades" then
            for _, id in e.ids do
                m.keepUpgrades[id] = true
            end
        else
            log.warn("lamplit: unknown upgrade effect '" .. tostring(t) .. "'")
        end
    end
    for id in S.upgrades do
        for _, e in B.UP_BY_ID[id] and B.UP_BY_ID[id].effects or {} do
            apply(e)
        end
    end
    for id in S.emberUps do
        for _, e in B.EUP_BY_ID[id] and B.EUP_BY_ID[id].effects or {} do
            apply(e)
        end
    end
    modsCache, modsCacheVersion, modsCacheState = m, modsVersion, S
    return m
end

function Econ.emberBonus()
    return B.raw.prestige.bonus_per_ember + Econ.mods().emberBonusAdd
end

-- 1 + bonus * unspent Embers (with `embers` instead of the current count if given).
function Econ.emberMult(embers: any?)
    return big(1) + (embers or store.S.embers) * Econ.emberBonus()
end

-- Milestones of tier i at n owned: the multiplier, the next mark and its multiplier, and
-- the mark reached last.
function Econ.milestones(i, n)
    local ms = B.raw.milestones
    local every = B.GEN[i].milestone_every or ms.repeat_every_default
    local mult = big(1)
    local prev, nextAt, nextMult = 0, nil, nil
    for _, t in ms.thresholds do
        if n >= t.owned then
            mult = mult * t.mult
            prev = t.owned
        elseif nextAt == nil then
            nextAt, nextMult = t.owned, t.mult
        end
    end
    local reps = math.max(0, (n - ms.repeat_from) // every)
    if n >= ms.repeat_from then
        mult = mult * big.pow(ms.repeat_mult, reps)
        prev = ms.repeat_from + reps * every
    end
    if nextAt == nil then
        nextAt = ms.repeat_from + (reps + 1) * every
        nextMult = ms.repeat_mult
    end
    return mult, nextAt, nextMult, prev
end

-- Glow per second of tier i at `n` owned (default: owned now).
function Econ.tierRate(i, n: number?, em: any?)
    local count = n or store.S.owned[i]
    if count <= 0 then
        return big(0)
    end
    local m = Econ.mods()
    local ms = Econ.milestones(i, count)
    return big(B.GEN[i].base_gps) * count * ms * (m.genMult[i] * m.allMult) * (em or Econ.emberMult())
end

function Econ.rate()
    local em = Econ.emberMult()
    local total = big(0)
    for i = 1, B.NT do
        total = total + Econ.tierRate(i, nil, em)
    end
    return total
end

function Econ.totalOwned()
    local n = 0
    for i = 1, B.NT do
        n += store.S.owned[i]
    end
    return n
end

function Econ.strikeValue(rate: any?)
    local st = B.raw.strike
    local m = Econ.mods()
    local v = big(st.base + st.per_lamp_owned * Econ.totalOwned()) * m.strikeMult
    if st.apply_ember_bonus then
        v = v * Econ.emberMult()
    end
    local pct = m.strikeGpsPct
    if pct > 0 then
        v = v + (rate or Econ.rate()) * pct
    end
    return v
end

function Econ.gain(amount)
    local S = store.S
    S.glow = S.glow + amount
    S.runGlow = S.runGlow + amount
    S.lifetimeGlow = S.lifetimeGlow + amount
    if big.gt(S.runGlow, S.bestRunGlow) then
        S.bestRunGlow = S.runGlow
    end
end

function Econ.tick(dt)
    local S = store.S
    local r = Econ.rate()
    if big.gt(r, S.bestRate) then
        S.bestRate = r
    end
    Econ.gain(r * dt)
    S.playTime += dt
    S.runTime += dt
end

function Econ.strike()
    store.S.strikes += 1
    local v = Econ.strikeValue()
    Econ.gain(v)
    return v
end

-- Price of the next one of tier i.
function Econ.nextCost(i)
    local g = B.GEN[i]
    return big(g.base_cost) * Econ.mods().costMult * big.pow(g.cost_ratio, store.S.owned[i])
end

-- What the buy mode buys of tier i now: count and cost (Max: count 0 when nothing fits).
function Econ.buyAmount(i)
    local S = store.S
    local g = B.GEN[i]
    local first = Econ.nextCost(i)
    local n = S.buyMode
    if n == 0 then
        n = big.maxAffordable(S.glow, first, g.cost_ratio)
        if n == 0 then
            return 0, first
        end
    end
    return n, big.sumGeometric(first, g.cost_ratio, n)
end

function Econ.buyN(i, n)
    local S = store.S
    if n <= 0 then
        return false
    end
    local cost = big.sumGeometric(Econ.nextCost(i), B.GEN[i].cost_ratio, n)
    if big.lt(S.glow, cost) then
        return false
    end
    S.glow = S.glow - cost
    S.owned[i] += n
    return true
end

function Econ.buy(i)
    local n = Econ.buyAmount(i)
    return Econ.buyN(i, n)
end

function Econ.unlockHolds(u)
    if u == nil then
        return true
    end
    local S = store.S
    local t = u.type
    if t == nil or t == "always" then
        return true
    elseif t == "owned" then
        local i = B.GEN_INDEX[u.target]
        return i ~= nil and S.owned[i] >= u.value
    elseif t == "total_owned" then
        return Econ.totalOwned() >= u.value
    elseif t == "run_glow" then
        return big.ge(S.runGlow, big(u.value))
    elseif t == "dawns" then
        return S.dawns >= u.value
    elseif t == "embers_total" then
        return big.ge(S.embersTotal, big(u.value))
    end
    log.warn("lamplit: unknown unlock type '" .. tostring(t) .. "'")
    return false
end

function Econ.tierUnlocked(i)
    return store.S.owned[i] > 0 or Econ.unlockHolds(B.GEN[i].unlock)
end

function Econ.buyUpgrade(u)
    local S = store.S
    if S.upgrades[u.id] or not Econ.unlockHolds(u.unlock) then
        return false
    end
    local cost = big(u.cost)
    if big.lt(S.glow, cost) then
        return false
    end
    S.glow = S.glow - cost
    S.upgrades[u.id] = true
    Econ.dirty()
    return true
end

function Econ.buyEmberUpgrade(u)
    local S = store.S
    if S.emberUps[u.id] or not Econ.unlockHolds(u.unlock) then
        return false
    end
    local cost = big(u.cost)
    if big.lt(S.embers, cost) then
        return false
    end
    S.embers = S.embers - cost
    S.emberUps[u.id] = true
    Econ.dirty()
    return true
end

-- Embers a Dawn would give now.
function Econ.pendingEmbers()
    local S = store.S
    local p = B.raw.prestige
    if big.lt(S.runGlow, p.min_run_glow) then
        return big(0)
    end
    return (big(p.k * Econ.mods().emberGainMult) * big.pow(S.runGlow / p.threshold, p.exponent)):floor()
end

function Econ.canDawn()
    return big.ge(Econ.pendingEmbers(), 1)
end

-- Whether a Dawn now at least doubles the Ember brightness (the UI's "worth it" mark).
function Econ.dawnWorthIt()
    local pending = Econ.pendingEmbers()
    local now = Econ.emberMult()
    return big.ge(Econ.emberMult(store.S.embers + pending), now * 2)
end

-- Run Glow needed for one more Ember than `pending`:
-- threshold * ((pending + 1) / (k * gainMult)) ^ (1 / exponent).
function Econ.nextEmberAt(pending)
    local p = B.raw.prestige
    return big(p.threshold) * big.pow((pending + 1) / (p.k * Econ.mods().emberGainMult), 1 / p.exponent)
end

function Econ.dawn()
    local S = store.S
    local pending = Econ.pendingEmbers()
    if big.lt(pending, 1) then
        return false, pending
    end
    local m = Econ.mods()
    S.embers = S.embers + pending
    S.embersTotal = S.embersTotal + pending
    S.dawns += 1
    for i = 1, B.NT do
        S.owned[i] = math.floor(S.owned[i] * (m.keepOwned[i] or 0))
    end
    local kept = {}
    for id in S.upgrades do
        if m.keepUpgrades[id] then
            kept[id] = true
        end
    end
    S.upgrades = kept
    S.glow = big(m.startGlow)
    S.runGlow = big(0)
    S.runTime = 0
    Econ.dirty()
    return true, pending
end

-- Offline cap (seconds) and efficiency (0..1) with the bought upgrades.
function Econ.offlineRules()
    local o = B.raw.offline
    local m = Econ.mods()
    return o.cap_seconds + m.offlineCapAdd, math.min(o.max_efficiency, o.efficiency + m.offlineEffAdd)
end

-- Grants the Glow of `seconds` away (capped, at the offline efficiency). Returns the
-- seconds counted, the Glow gained and whether the cap was hit.
function Econ.applyOffline(seconds)
    if seconds < B.raw.offline.min_seconds then
        return 0, big(0), false
    end
    local cap, eff = Econ.offlineRules()
    local counted = math.min(seconds, cap)
    local gained = Econ.rate() * (counted * eff)
    Econ.gain(gained)
    return counted, gained, seconds > cap
end

-- The best single purchase for the auto-buyer: the lowest cost per Glow/s gained, buying
-- one or up to the next milestone. Returns tier, count (nil if nothing is affordable).
function Econ.bestPurchase()
    local S = store.S
    local em = Econ.emberMult()
    local bestScore, bestI, bestN = nil, nil, nil
    for i = 1, B.NT do
        if Econ.tierUnlocked(i) then
            local n = S.owned[i]
            local now_ = Econ.tierRate(i, n, em)
            local first = Econ.nextCost(i)
            local _, nextAt = Econ.milestones(i, n)
            for _, k in { 1, nextAt - n } do
                if k >= 1 then
                    local cost = big.sumGeometric(first, B.GEN[i].cost_ratio, k)
                    if big.le(cost, S.glow) then
                        local delta = Econ.tierRate(i, n + k, em) - now_
                        if big.gt(delta, 0) then
                            local score = cost / delta
                            if bestScore == nil or big.lt(score, bestScore) then
                                bestScore, bestI, bestN = score, i, k
                            end
                        end
                    end
                end
            end
        end
    end
    return bestI, bestN
end

function Econ.autoBuy(maxBuys: number?)
    local bought = 0
    for _ = 1, maxBuys or 50 do
        local i, n = Econ.bestPurchase()
        if i == nil or not Econ.buyN(i, n) then
            break
        end
        bought += 1
    end
    return bought
end

-- A simple player for the selftest and the debug states: strikes 3 times a second, buys
-- every affordable upgrade, then the best-payback lamps.
function Econ.autoplay(seconds, step: number?)
    local S = store.S
    local dt = step or 10
    local t = 0
    while t < seconds do
        local strikes = 3 * dt
        S.strikes += strikes
        Econ.gain(Econ.strikeValue() * strikes)
        for _, u in B.UPGRADES do
            if not S.upgrades[u.id] and Econ.unlockHolds(u.unlock) and big.ge(S.glow, big(u.cost)) then
                Econ.buyUpgrade(u)
            end
        end
        Econ.autoBuy(50)
        Econ.tick(dt)
        t += dt
    end
end

return Econ
