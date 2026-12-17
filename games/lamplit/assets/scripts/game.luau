-- LAMPLIT: the whole game (economy, UI, saving, offline progress, selftest).
--
-- Attached to the "Game" entity by src/main.cpp. Numbers come from data/balance.json and
-- the formulas from DESIGN.md (both owned by the design agent). One file for now because
-- Luau has no `require` yet; the sections below (SHIM, BALANCE, ECON, SAVE, UI,
-- SELFTEST/DEBUG, HOOKS) are written so they can be split into scripts/econ.luau,
-- scripts/ui.luau, ... once `require` lands.
--
-- State lives in the module-level table S (not in `self`): a save load replaces `self`
-- with a new table, while UI callbacks keep pointing at module locals. `self.blob` holds
-- the serialised S (plain strings and numbers) for save games and hot reload.
--
-- Talking to main.cpp (save globals, the only channel today):
--   in : lamplit.mode ("play" | "selftest" | "debug"), lamplit.debug (debug state name),
--        lamplit.balance (text of data/balance.json), lamplit.state (the saved game)
--   out: lamplit.owned.<tier 1..8>, lamplit.dawns, lamplit.strikes (lighting),
--        lamplit.request = "reload" (re-read the save slot), lamplit.exit (selftest result)

--==========================================================================================
-- SHIM: stand-ins for engine APIs from the LAMPLIT contract that don't exist yet.
-- Delete each block once the engine provides the real thing (the names match the contract).
--==========================================================================================

-- big: arbitrary-magnitude numbers as {m = mantissa in [1, 10), e = exponent}.
local big = big
if big == nil then
    local Big = {}
    Big.__index = Big
    local function mk(m, e)
        return setmetatable({ m = m, e = e }, Big)
    end
    local ZERO = mk(0, 0)
    local function norm(m, e)
        if m == 0 or m ~= m then
            return ZERO
        end
        if m == math.huge or m == -math.huge then
            return mk(m > 0 and 1 or -1, 1e15) -- "infinite": keeps comparisons sane
        end
        local s = math.floor(math.log10(math.abs(m)))
        m = m / 10 ^ s
        e = e + s
        local a = math.abs(m)
        if a >= 10 then
            m /= 10
            e += 1
        elseif a < 1 then
            m *= 10
            e -= 1
        end
        return mk(m, e)
    end
    local function isbig(v)
        return type(v) == "table" and getmetatable(v) == Big
    end
    local function parse(s: string)
        local ms, es = string.match(s, "^%s*([%-%+]?[%d%.]+)[eE]([%-%+]?%d+)%s*$")
        if ms then
            return norm(tonumber(ms) :: number, tonumber(es) :: number)
        end
        local n = tonumber(s)
        if n == nil then
            error("big: can't parse '" .. s .. "'")
        end
        return norm(n, 0)
    end
    local function B(x): any
        if isbig(x) then
            return x
        end
        local t = type(x)
        if t == "number" then
            return norm(x, 0)
        elseif t == "string" then
            return parse(x)
        elseif t == "table" and type(x.m) == "number" and type(x.e) == "number" then
            return norm(x.m, x.e) -- a saved {m, e} that lost its metatable
        end
        error("big: expected a number, string or big (got " .. t .. ")")
    end
    local function add(a, b)
        a, b = B(a), B(b)
        if a.m == 0 then
            return b
        end
        if b.m == 0 then
            return a
        end
        if a.e < b.e then
            a, b = b, a
        end
        local d = b.e - a.e
        if d < -17 then
            return a
        end
        return norm(a.m + b.m * 10 ^ d, a.e)
    end
    local function neg(a)
        a = B(a)
        return mk(-a.m, a.e)
    end
    local function mul(a, b)
        a, b = B(a), B(b)
        return norm(a.m * b.m, a.e + b.e)
    end
    local function div(a, b)
        a, b = B(a), B(b)
        if b.m == 0 then
            error("big: division by zero")
        end
        return norm(a.m / b.m, a.e - b.e)
    end
    local function log10(a)
        a = B(a)
        if a.m <= 0 then
            return -math.huge
        end
        return math.log10(a.m) + a.e
    end
    local function pow(a, p)
        a = B(a)
        if isbig(p) then
            p = p:tonumber()
        end
        if p == 0 then
            return mk(1, 0)
        end
        if a.m == 0 then
            return ZERO
        end
        local sign = 1
        if a.m < 0 then
            sign = (p % 2 == 1) and -1 or 1
        end
        local l = p * (math.log10(math.abs(a.m)) + a.e)
        local e = math.floor(l)
        return norm(sign * 10 ^ (l - e), e)
    end
    local function cmp(a, b)
        a, b = B(a), B(b)
        local sa = a.m > 0 and 1 or (a.m < 0 and -1 or 0)
        local sb = b.m > 0 and 1 or (b.m < 0 and -1 or 0)
        if sa ~= sb then
            return sa < sb and -1 or 1
        end
        if sa == 0 then
            return 0
        end
        if a.e ~= b.e then
            local r = a.e > b.e and 1 or -1
            return sa > 0 and r or -r
        end
        if a.m == b.m then
            return 0
        end
        return a.m > b.m and 1 or -1
    end
    function Big.log10(a)
        return log10(a)
    end
    function Big.floor(a)
        if a.e >= 16 or a.m == 0 then
            return a
        end
        if a.e < 0 then
            return a.m < 0 and mk(-1, 0) or ZERO
        end
        return norm(math.floor(a.m * 10 ^ a.e + 1e-9), 0)
    end
    function Big.tonumber(a)
        if a.e > 308 then
            return a.m > 0 and math.huge or -math.huge
        end
        return a.m * 10 ^ a.e
    end
    function Big.tostring(a)
        if a.m == 0 then
            return "0"
        end
        return string.format("%.15ge%d", a.m, a.e)
    end
    function Big.mantissa(a)
        return a.m
    end
    function Big.exponent(a)
        return a.e
    end
    Big.__add = add
    Big.__sub = function(a, b)
        return add(a, neg(b))
    end
    Big.__mul = mul
    Big.__div = div
    Big.__pow = pow
    Big.__unm = neg
    Big.__eq = function(a, b)
        return cmp(a, b) == 0
    end
    Big.__lt = function(a, b)
        return cmp(a, b) < 0
    end
    Big.__le = function(a, b)
        return cmp(a, b) <= 0
    end
    Big.__tostring = Big.tostring

    local lib = {}
    lib.new = function(m, e)
        return norm(m, e)
    end
    lib.zero = ZERO
    lib.isbig = isbig
    lib.pow = pow
    lib.log10 = log10
    lib.eq = function(a, b)
        return cmp(a, b) == 0
    end
    lib.lt = function(a, b)
        return cmp(a, b) < 0
    end
    lib.le = function(a, b)
        return cmp(a, b) <= 0
    end
    lib.gt = function(a, b)
        return cmp(a, b) > 0
    end
    lib.ge = function(a, b)
        return cmp(a, b) >= 0
    end
    lib.max = function(a, b)
        return cmp(a, b) >= 0 and B(a) or B(b)
    end
    lib.min = function(a, b)
        return cmp(a, b) <= 0 and B(a) or B(b)
    end
    -- Cost of n items when the first costs `base` and each next one `ratio` times more.
    lib.sumGeometric = function(base, ratio, n)
        if n <= 0 then
            return ZERO
        end
        return mul(base, div(add(pow(ratio, n), -1), ratio - 1))
    end
    -- How many such items `budget` buys.
    lib.maxAffordable = function(budget, base, ratio)
        if cmp(budget, base) < 0 then
            return 0
        end
        local x = add(div(mul(budget, ratio - 1), base), 1)
        local n = math.floor(log10(x) / math.log10(ratio) + 1e-9)
        while n > 0 and cmp(lib.sumGeometric(base, ratio, n), budget) > 0 do
            n -= 1
        end
        return n
    end
    big = setmetatable(lib, {
        __call = function(_, x)
            return B(x)
        end,
    })
end

-- fmt: number and duration formatting.
local fmt = fmt
if fmt == nil then
    local SUFFIX = { "", "K", "M", "B", "T", "Qa", "Qi", "Sx", "Sp", "Oc", "No", "Dc" }
    local LETTERS = "abcdefghijklmnopqrstuvwxyz"
    local function suffix(idx)
        if idx < #SUFFIX then
            return SUFFIX[idx + 1]
        end
        local k = idx - #SUFFIX -- 0 -> "aa"
        local a, b = k // 26, k % 26
        if a >= 26 then
            return nil
        end
        return string.sub(LETTERS, a + 1, a + 1) .. string.sub(LETTERS, b + 1, b + 1)
    end
    local function trim(s: string)
        if string.find(s, "%.") then
            s = string.gsub(s, "0+$", "")
            s = string.gsub(s, "%.$", "")
        end
        return s
    end
    local function commas(n: number)
        local s = tostring(math.floor(n))
        local out = string.reverse((string.gsub(string.reverse(s), "(%d%d%d)", "%1,")))
        return (string.gsub(out, "^,", ""))
    end
    local function fixed(mant, digits)
        return string.format("%." .. digits .. "f", mant)
    end
    fmt = {}
    function fmt.number(x, notation, digits)
        notation = notation or "short"
        digits = digits or 2
        local b = big(x)
        local m, e = b:mantissa(), b:exponent()
        if m == 0 then
            return "0"
        end
        local sign = m < 0 and "-" or ""
        m = math.abs(m)
        if e < 6 then
            local n = m * 10 ^ e
            if n < 10 then
                return sign .. trim(fixed(n, digits))
            elseif n < 1000 then
                return sign .. trim(fixed(n, 1))
            end
            return sign .. commas(n + 1e-9)
        end
        if notation == "sci" then
            local s = fixed(m, digits)
            if tonumber(s) :: number >= 10 then
                s, e = fixed(m / 10, digits), e + 1
            end
            return sign .. s .. "e" .. e
        end
        local e3 = (e // 3) * 3
        local mant = m * 10 ^ (e - e3)
        local s = fixed(mant, digits)
        if tonumber(s) :: number >= 1000 then
            e3 += 3
            s = fixed(mant / 1000, digits)
        end
        if notation == "eng" then
            return sign .. s .. "e" .. e3
        end
        local suf = suffix(e3 // 3)
        if suf == nil then
            return fmt.number(b, "sci", digits)
        end
        return sign .. s .. suf
    end
    function fmt.duration(seconds)
        seconds = math.max(0, math.floor(seconds))
        local d, h, m, s = seconds // 86400, (seconds // 3600) % 24, (seconds // 60) % 60, seconds % 60
        -- Two units, the smaller one left out when it is zero ("14h", "3h 12m").
        local function two(a, ua, b, ub)
            return if b > 0 then string.format("%d%s %d%s", a, ua, b, ub) else string.format("%d%s", a, ua)
        end
        if d > 0 then
            return two(d, "d", h, "h")
        elseif h > 0 then
            return two(h, "h", m, "m")
        elseif m > 0 then
            return two(m, "m", s, "s")
        end
        return string.format("%ds", s)
    end
end

-- Save slots. The game state travels as one string global, "lamplit.state" (written in
-- onSave, so it is in every save). Loading reads only the slot's globals - never the
-- world snapshot - so a later build with a different harbour still loads old saves:
--   load    main.cpp copies the slot's globals in before start() (no save.load(slot) yet)
--           or on request ("lamplit.request" = "reload"), then calls Game.onSlotLoaded.
--   save    save.quicksave() (the contract's save.save(slot) once it exists).
local SLOT = "quicksave"
local Saves = {}
function Saves.save()
    if save.save then
        save.save(SLOT, "Lamplit")
    else
        save.quicksave()
    end
end
function Saves.reload()
    save.set("lamplit.request", "reload")
end

-- Wall clock (os.time exists today; kept behind a function for tests).
local function now(): number
    return os.time()
end


-- data.load: JSON files from the assets folder. Until the engine has it, main.cpp hands
-- over the text of data/balance.json as the string global "lamplit.balance" and this
-- small decoder reads it.
local data = data
if data == nil then
    local function decode(str: string): any
        local pos = 1
        local function fail(what)
            error(string.format("json: %s at character %d", what, pos))
        end
        local function ws()
            pos = string.find(str, "[^ \t\r\n]", pos) or (#str + 1)
        end
        local ESC = { n = "\n", t = "\t", r = "\r", b = "\b", f = "\f", ['"'] = '"', ["\\"] = "\\", ["/"] = "/" }
        local function str_(): string
            pos += 1 -- opening quote
            local out = {}
            while true do
                local c = string.sub(str, pos, pos)
                if c == '"' then
                    pos += 1
                    return table.concat(out)
                elseif c == "\\" then
                    local n = string.sub(str, pos + 1, pos + 1)
                    if n == "u" then
                        table.insert(out, utf8.char(tonumber(string.sub(str, pos + 2, pos + 5), 16) :: number))
                        pos += 6
                    else
                        table.insert(out, ESC[n] or n)
                        pos += 2
                    end
                elseif c == "" then
                    fail("unterminated string")
                else
                    local s, e = string.find(str, '^[^"\\]+', pos)
                    table.insert(out, string.sub(str, s :: number, e :: number))
                    pos = (e :: number) + 1
                end
            end
        end
        local value
        function value(): any
            ws()
            local c = string.sub(str, pos, pos)
            if c == "{" then
                local t = {}
                pos += 1
                ws()
                if string.sub(str, pos, pos) == "}" then
                    pos += 1
                    return t
                end
                while true do
                    ws()
                    if string.sub(str, pos, pos) ~= '"' then
                        fail("expected a key")
                    end
                    local k = str_()
                    ws()
                    if string.sub(str, pos, pos) ~= ":" then
                        fail("expected ':'")
                    end
                    pos += 1
                    t[k] = value()
                    ws()
                    local d = string.sub(str, pos, pos)
                    pos += 1
                    if d == "}" then
                        return t
                    elseif d ~= "," then
                        fail("expected ',' or '}'")
                    end
                end
            elseif c == "[" then
                local t = {}
                pos += 1
                ws()
                if string.sub(str, pos, pos) == "]" then
                    pos += 1
                    return t
                end
                while true do
                    table.insert(t, value())
                    ws()
                    local d = string.sub(str, pos, pos)
                    pos += 1
                    if d == "]" then
                        return t
                    elseif d ~= "," then
                        fail("expected ',' or ']'")
                    end
                end
            elseif c == '"' then
                return str_()
            elseif string.sub(str, pos, pos + 3) == "true" then
                pos += 4
                return true
            elseif string.sub(str, pos, pos + 4) == "false" then
                pos += 5
                return false
            elseif string.sub(str, pos, pos + 3) == "null" then
                pos += 4
                return nil
            end
            local s, e = string.find(str, "^-?%d+%.?%d*[eE]?[-+]?%d*", pos)
            if not s then
                fail("unexpected '" .. c .. "'")
            end
            pos = (e :: number) + 1
            return tonumber(string.sub(str, s :: number, e :: number))
        end
        local v = value()
        ws()
        if pos <= #str then
            fail("trailing characters")
        end
        return v
    end
    data = {
        decode = decode,
        load = function(path: string)
            if path ~= "data/balance.json" then
                error("data.load stand-in only knows data/balance.json")
            end
            local text = save.get("lamplit.balance", nil)
            if text == nil then
                error("data/balance.json was not handed over by main.cpp")
            end
            return decode(text)
        end,
    }
end

--==========================================================================================
-- BALANCE: assets/data/balance.json (design agent; formulas in DESIGN.md).
--==========================================================================================

local BAL: any = nil
local GEN: any = {} -- generators in tier order
local NT = 0
local GEN_INDEX = {} -- id -> tier index
local UPGRADES: any = {}
local EMBER_UPS: any = {}
local UP_BY_ID = {}
local EUP_BY_ID = {}

local function loadBalance()
    local ok, raw = pcall(data.load, "data/balance.json")
    if not ok or type(raw) ~= "table" then
        log.error("lamplit: can't load data/balance.json: " .. tostring(raw))
        return false
    end
    BAL = raw
    GEN = raw.generators
    NT = #GEN
    for i, g in GEN do
        GEN_INDEX[g.id] = i
    end
    UPGRADES = raw.upgrades
    EMBER_UPS = raw.ember_upgrades
    for _, u in UPGRADES do
        UP_BY_ID[u.id] = u
    end
    for _, u in EMBER_UPS do
        EUP_BY_ID[u.id] = u
    end
    return true
end
local balanceOk = loadBalance()

--==========================================================================================
-- ECON: state, production, buying, upgrades, Dawn, offline progress (DESIGN.md formulas).
--==========================================================================================

local S: any = nil -- game state, see newState()

local function newState()
    local owned = {}
    for i = 1, NT do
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
        owned = owned,
        upgrades = {}, -- id -> true (this night)
        emberUps = {}, -- id -> true (kept)
        dawns = 0,
        strikes = 0,
        playTime = 0,
        runTime = 0,
        notation = (BAL and BAL.defaults and BAL.defaults.notation) or "short",
        buyMode = 1, -- 1, 10, 100 or 0 (= max)
        autoBuy = true,
        lastSeen = now(),
    }
end

local Econ = {}

-- Effect totals of the bought upgrades, cached until something is bought (modsVersion).
-- Also keyed on S itself, so swapping in a loaded or new state can't serve stale totals.
local modsVersion, modsCache, modsCacheVersion, modsCacheState = 0, nil, -1, nil
local function dirty()
    modsVersion += 1
end

function Econ.mods()
    if modsCacheVersion == modsVersion and modsCacheState == S and modsCache then
        return modsCache
    end
    local m = {
        genMult = {},
        allMult = 1,
        strikeMult = 1,
        strikeGpsPct = BAL.strike.gps_pct or 0,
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
    for i = 1, NT do
        m.genMult[i] = 1
    end
    local function apply(e)
        local t = e.type
        if t == "generator_mult" then
            local i = GEN_INDEX[e.target]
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
            local i = GEN_INDEX[e.target]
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
        for _, e in UP_BY_ID[id] and UP_BY_ID[id].effects or {} do
            apply(e)
        end
    end
    for id in S.emberUps do
        for _, e in EUP_BY_ID[id] and EUP_BY_ID[id].effects or {} do
            apply(e)
        end
    end
    modsCache, modsCacheVersion, modsCacheState = m, modsVersion, S
    return m
end

function Econ.emberBonus()
    return BAL.prestige.bonus_per_ember + Econ.mods().emberBonusAdd
end

-- 1 + bonus * unspent Embers (with `embers` instead of the current count if given).
function Econ.emberMult(embers)
    return big(1) + (embers or S.embers) * Econ.emberBonus()
end

-- Milestones: multiplier at n owned, and the next one (at, mult) with the previous mark.
function Econ.milestones(i, n)
    local ms = BAL.milestones
    local every = GEN[i].milestone_every or ms.repeat_every_default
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
function Econ.tierRate(i, n, em)
    n = n or S.owned[i]
    if n <= 0 then
        return big(0)
    end
    local m = Econ.mods()
    local ms = Econ.milestones(i, n)
    return big(GEN[i].base_gps) * n * ms * (m.genMult[i] * m.allMult) * (em or Econ.emberMult())
end

function Econ.rate()
    local em = Econ.emberMult()
    local total = big(0)
    for i = 1, NT do
        total = total + Econ.tierRate(i, nil, em)
    end
    return total
end

function Econ.totalOwned()
    local n = 0
    for i = 1, NT do
        n += S.owned[i]
    end
    return n
end

function Econ.strikeValue(rate)
    local st = BAL.strike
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
    S.glow = S.glow + amount
    S.runGlow = S.runGlow + amount
    S.lifetimeGlow = S.lifetimeGlow + amount
    if big.gt(S.runGlow, S.bestRunGlow) then
        S.bestRunGlow = S.runGlow
    end
end

function Econ.tick(dt)
    local r = Econ.rate()
    if big.gt(r, S.bestRate) then
        S.bestRate = r
    end
    Econ.gain(r * dt)
    S.playTime += dt
    S.runTime += dt
end

function Econ.strike()
    S.strikes += 1
    local v = Econ.strikeValue()
    Econ.gain(v)
    return v
end

-- Price of the next one of tier i.
function Econ.nextCost(i)
    local g = GEN[i]
    return big(g.base_cost) * Econ.mods().costMult * big.pow(g.cost_ratio, S.owned[i])
end

-- What the buy mode buys of tier i now: count and cost (Max: count 0 when nothing fits).
function Econ.buyAmount(i)
    local g = GEN[i]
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
    if n <= 0 then
        return false
    end
    local cost = big.sumGeometric(Econ.nextCost(i), GEN[i].cost_ratio, n)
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

local function unlockHolds(u)
    if u == nil then
        return true
    end
    local t = u.type
    if t == nil or t == "always" then
        return true
    elseif t == "owned" then
        local i = GEN_INDEX[u.target]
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
Econ.unlockHolds = unlockHolds

function Econ.tierUnlocked(i)
    return S.owned[i] > 0 or unlockHolds(GEN[i].unlock)
end

function Econ.buyUpgrade(u)
    if S.upgrades[u.id] or not unlockHolds(u.unlock) then
        return false
    end
    local cost = big(u.cost)
    if big.lt(S.glow, cost) then
        return false
    end
    S.glow = S.glow - cost
    S.upgrades[u.id] = true
    dirty()
    return true
end

function Econ.buyEmberUpgrade(u)
    if S.emberUps[u.id] or not unlockHolds(u.unlock) then
        return false
    end
    local cost = big(u.cost)
    if big.lt(S.embers, cost) then
        return false
    end
    S.embers = S.embers - cost
    S.emberUps[u.id] = true
    dirty()
    return true
end

-- Embers a Dawn would give now.
function Econ.pendingEmbers()
    local p = BAL.prestige
    if big.lt(S.runGlow, p.min_run_glow) then
        return big(0)
    end
    return (big(p.k * Econ.mods().emberGainMult) * big.pow(S.runGlow / p.threshold, p.exponent)):floor()
end

function Econ.canDawn()
    return big.ge(Econ.pendingEmbers(), 1)
end

function Econ.dawn()
    local pending = Econ.pendingEmbers()
    if big.lt(pending, 1) then
        return false, pending
    end
    local m = Econ.mods()
    S.embers = S.embers + pending
    S.embersTotal = S.embersTotal + pending
    S.dawns += 1
    for i = 1, NT do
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
    dirty()
    return true, pending
end

function Econ.offlineRules()
    local o = BAL.offline
    local m = Econ.mods()
    return o.cap_seconds + m.offlineCapAdd, math.min(o.max_efficiency, o.efficiency + m.offlineEffAdd)
end

-- Grants the Glow of `seconds` away (capped, at the offline efficiency). Returns the
-- seconds counted, the Glow gained and whether the cap was hit.
function Econ.applyOffline(seconds)
    if seconds < BAL.offline.min_seconds then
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
    local em = Econ.emberMult()
    local bestScore, bestI, bestN = nil, nil, nil
    for i = 1, NT do
        if Econ.tierUnlocked(i) then
            local n = S.owned[i]
            local now_ = Econ.tierRate(i, n, em)
            local first = Econ.nextCost(i)
            local _, nextAt = Econ.milestones(i, n)
            for _, k in { 1, nextAt - n } do
                if k >= 1 then
                    local cost = big.sumGeometric(first, GEN[i].cost_ratio, k)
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

function Econ.autoBuy(maxBuys)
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
function Econ.autoplay(seconds, step)
    step = step or 10
    local t = 0
    while t < seconds do
        local strikes = 3 * step
        S.strikes += strikes
        Econ.gain(Econ.strikeValue() * strikes)
        for _, u in UPGRADES do
            if not S.upgrades[u.id] and unlockHolds(u.unlock) and big.ge(S.glow, big(u.cost)) then
                Econ.buyUpgrade(u)
            end
        end
        Econ.autoBuy(50)
        Econ.tick(step)
        t += step
    end
end

--==========================================================================================
-- SAVE: S <-> one string (save global "lamplit.state") and a plain table (self.blob).
--==========================================================================================

local Save = {}

local function enc(b)
    b = big(b)
    if b:mantissa() == 0 then
        return "0"
    end
    return string.format("%.17ge%d", b:mantissa(), b:exponent())
end

local BIG_FIELDS = { "glow", "runGlow", "lifetimeGlow", "bestRunGlow", "bestRate", "embers", "embersTotal" }
local PLAIN_FIELDS = { "dawns", "strikes", "playTime", "runTime", "notation", "buyMode", "autoBuy", "lastSeen" }

function Save.encode(st)
    local out: any = { version = 1, owned = {}, upgrades = {}, emberUps = {} }
    for _, k in BIG_FIELDS do
        out[k] = enc(st[k])
    end
    for _, k in PLAIN_FIELDS do
        out[k] = st[k]
    end
    for i = 1, NT do
        out.owned[GEN[i].id] = st.owned[i] -- by id: survives reordered tiers
    end
    for id in st.upgrades do
        table.insert(out.upgrades, id)
    end
    for id in st.emberUps do
        table.insert(out.emberUps, id)
    end
    table.sort(out.upgrades)
    table.sort(out.emberUps)
    return out
end

function Save.decode(blob)
    local st = newState()
    if type(blob) ~= "table" then
        return st
    end
    for _, k in BIG_FIELDS do
        if blob[k] ~= nil then
            st[k] = big(blob[k])
        end
    end
    for _, k in PLAIN_FIELDS do
        if blob[k] ~= nil then
            st[k] = blob[k]
        end
    end
    if type(blob.owned) == "table" then
        for id, n in blob.owned do
            local i = GEN_INDEX[id]
            if i then
                st.owned[i] = n
            end
        end
    end
    for _, id in blob.upgrades or {} do
        if UP_BY_ID[id] then
            st.upgrades[id] = true
        end
    end
    for _, id in blob.emberUps or {} do
        if EUP_BY_ID[id] then
            st.emberUps[id] = true
        end
    end
    return st
end

-- "v=1;glow=1.5e400;...;owned=match_pot:3,candle_shelf:1;upgrades=a,b;emberUps=c"
function Save.toString(st)
    local e = Save.encode(st)
    local parts = { "v=1" }
    for _, k in BIG_FIELDS do
        table.insert(parts, k .. "=" .. e[k])
    end
    for _, k in PLAIN_FIELDS do
        table.insert(parts, k .. "=" .. tostring(e[k]))
    end
    local owned = {}
    for i = 1, NT do
        table.insert(owned, GEN[i].id .. ":" .. st.owned[i])
    end
    table.insert(parts, "owned=" .. table.concat(owned, ","))
    table.insert(parts, "upgrades=" .. table.concat(e.upgrades, ","))
    table.insert(parts, "emberUps=" .. table.concat(e.emberUps, ","))
    return table.concat(parts, ";")
end

function Save.fromString(str: string)
    local blob: any = { owned = {}, upgrades = {}, emberUps = {} }
    for k, v in string.gmatch(str, "([%w_]+)=([^;]*)") do
        if k == "owned" then
            for id, n in string.gmatch(v, "([%w_]+):(%d+)") do
                blob.owned[id] = tonumber(n)
            end
        elseif k == "upgrades" or k == "emberUps" then
            for id in string.gmatch(v, "[^,]+") do
                table.insert(blob[k], id)
            end
        elseif v == "true" or v == "false" then
            blob[k] = v == "true"
        elseif table.find(PLAIN_FIELDS, k) then
            blob[k] = if tonumber(v) ~= nil then tonumber(v) else v
        else
            blob[k] = v
        end
    end
    return Save.decode(blob)
end

-- Tells the C++ scene what to light (see main.cpp: lamplit.owned.<tier>, .dawns, .strikes).
local published = {}
function Save.publish()
    for i = 1, NT do
        if published[i] ~= S.owned[i] then
            published[i] = S.owned[i]
            save.set("lamplit.owned." .. i, S.owned[i])
        end
    end
    for _, k in { "dawns", "strikes" } do
        if published[k] ~= S[k] then
            published[k] = S[k]
            save.set("lamplit." .. k, S[k] % 1000000)
        end
    end
end

--==========================================================================================
-- UI (the engine's retained UI, built once; refresh() updates texts at 10 Hz)
--==========================================================================================

local C = {
    amber = "#ffb347",
    amberSoft = "#ffd59a",
    text = "#f3ead8",
    dim = "#8d96aa",
    faint = "#5d6578",
    row = "#101a2ee0",
    rowLocked = "#0a0f1a70",
    button = "#1c2a44",
    tabOn = "#3a2a14",
    good = "#a8e07a",
    ember = "#ff7a45",
}

local UI: any = {}
local uiText = {} -- node id -> last text (skip redundant setText calls)
local uiEnabled = {}
local uiShown = {}
local currentTab = "lamps"
local toastTimer = 0
local floatTimer = 0
local confirmAction: (() -> ())? = nil

local function N(n)
    return fmt.number(n, S and S.notation or "short")
end

-- "1 Ember", "2 Embers", "1.5K Embers".
local function embers(n)
    n = big(n)
    return N(n) .. (big.eq(n, 1) and " Ember" or " Embers")
end

-- "a Candle Shelf", "an Oil Lamp".
local function withArticle(name)
    return (string.find(name, "^[AEIOUaeiou]") and "an " or "a ") .. name
end

local function pct(x)
    return N(big(x) * 100) .. "%"
end

local function setText(id, text)
    if uiText[id] ~= text then
        uiText[id] = text
        UI[id]:setText(text)
    end
end
local function setEnabled(id, on)
    if uiEnabled[id] ~= on then
        uiEnabled[id] = on
        UI[id]:setEnabled(on)
    end
end
local function setShown(id, on)
    if uiShown[id] ~= on then
        uiShown[id] = on
        UI[id]:setVisible(on)
    end
end

-- Creates a widget and remembers it by id in UI.
local function W(kind, props)
    local n = ui[kind](props)
    if props.id then
        UI[props.id] = n
    end
    return n
end

-- Icons and frames from tools/make_icons.py (assets/ui).
local function icon(name, size, props)
    local p = props or {}
    p.image = "ui/icon_" .. name .. ".png"
    p.width = size
    p.height = size
    p.blocksInput = false
    return W("image", p)
end

-- The picture for an upgrade: the lamp it brightens, else what kind of effect it has.
local EFFECT_ICONS = {
    strike_mult = "strike",
    strike_gps_pct = "strike",
    all_mult = "glow",
    start_glow = "glow",
    cost_mult = "upgrades",
    keep_upgrades = "upgrades",
    offline_cap_add = "moon",
    offline_efficiency_add = "moon",
    auto_buyer = "settings",
    ember_bonus_add = "ember",
    ember_gain_mult = "ember",
}
local function upgradeIcon(u, ember)
    local e = u.effects and u.effects[1]
    if e and e.target and GEN_INDEX[e.target] then
        return e.target
    end
    return (e and EFFECT_ICONS[e.type]) or (ember and "ember" or "upgrades")
end

local ROW_FRAME = { image = "ui/row_frame.png", slice = 16, sliceScale = 0.75 }
local function framed(props)
    for k, v in ROW_FRAME do
        props[k] = v
    end
    props.background = props.background or "#ffffffff"
    return props
end

local function toast(text)
    setText("toast", text)
    UI.toast:show("slideUp", 0.2)
    toastTimer = 2.4
end

local function confirm(title, body, okText, action)
    UI.confirmTitle:setText(title)
    UI.confirmBody:setText(body)
    UI.confirmOk:setText(okText)
    confirmAction = action
    UI.confirm:show("fade", 0.15)
    UI.confirmCancel:focus()
end

local refresh -- forward

-- A row of buttons where one is selected (tabs, buy amount, notation).
local function highlight(prefix, values, selected)
    for _, v in values do
        local on = v == selected
        UI[prefix .. v]:set({ background = on and C.tabOn or C.button, hoverBackground = on and "#4a3618" or "#2a3d60", color = on and C.amber or C.text })
        local label = UI[prefix .. v .. "_label"]
        if label then
            label:set({ color = on and C.amber or C.text })
        end
    end
end

local function selectTab(name)
    currentTab = name
    for _, t in { "lamps", "upgrades", "dawn", "stats", "settings" } do
        UI["page_" .. t]:setVisible(t == name)
    end
    highlight("tab_", { "lamps", "upgrades", "dawn", "stats", "settings" }, name)
    refresh(true)
end

local function setBuyMode(n)
    S.buyMode = n
    highlight("mode_", { 1, 10, 100, 0 }, n)
    refresh(true)
end

local function setNotation(n)
    S.notation = n
    highlight("not_", { "short", "sci", "eng" }, n)
    refresh(true)
end

local function doStrike()
    local v = Econ.strike()
    setText("strikeFloat", "+" .. N(v))
    UI.strikeFloat:show("slideUp", 0.12)
    floatTimer = 0.45
    Save.publish()
    refresh(false)
end

local function tierRow(i)
    local g = GEN[i]
    return W("node", framed({
        id = "row_" .. i,
        direction = "row",
        align = "center",
        gap = 14,
        padding = { 12, 12, 14, 12 },
        children = {
            icon(g.id, 68, { id = "icon_" .. i }),
            W("node", {
                width = "fill",
                gap = 5,
                children = {
                    W("node", {
                        direction = "row",
                        align = "end",
                        gap = 10,
                        children = {
                            W("label", { id = "name_" .. i, text = g.name, fontSize = 26, bold = true, width = "fill" }),
                            W("label", { id = "owned_" .. i, text = "0", fontSize = 26, bold = true, color = C.amber }),
                        },
                    }),
                    W("label", { id = "info_" .. i, text = "", fontSize = 19, color = C.dim }),
                    W("node", {
                        id = "msrow_" .. i,
                        direction = "row",
                        align = "center",
                        gap = 10,
                        children = {
                            W("progress", { id = "ms_" .. i, width = "fill", height = 10 }),
                            W("label", { id = "msl_" .. i, text = "", fontSize = 17, color = C.dim, width = 170, textAlign = "right" }),
                        },
                    }),
                },
            }),
            W("button", {
                id = "buy_" .. i,
                text = "Buy",
                width = 210,
                height = 76,
                fontSize = 20,
                padding = { 8, 6 },
                tooltip = g.flavour,
                onClick = function()
                    if Econ.buy(i) then
                        Save.publish()
                        refresh(true)
                    end
                end,
            }),
        },
    }))
end

local function upgradeRow(u, ember)
    local prefix = ember and "eup_" or "up_"
    return W("node", framed({
        id = prefix .. u.id,
        direction = "row",
        align = "center",
        gap = 14,
        padding = { 12, 10, 12, 10 },
        children = {
            icon(upgradeIcon(u, ember), 48),
            W("node", {
                width = "fill",
                gap = 3,
                children = {
                    W("label", { text = u.name, fontSize = 23, bold = true }),
                    W("label", { text = u.description, fontSize = 18, color = C.dim }),
                },
            }),
            W("button", {
                id = prefix .. "btn_" .. u.id,
                text = "",
                width = 200,
                height = 58,
                fontSize = 19,
                padding = { 8, 4 },
                onClick = function()
                    local ok = if ember then Econ.buyEmberUpgrade(u) else Econ.buyUpgrade(u)
                    if ok then
                        toast(u.name .. " bought")
                        refresh(true)
                    end
                end,
            }),
        },
    }))
end

local function statLine(id, label)
    return W("node", framed({
        direction = "row",
        align = "center",
        padding = { 16, 7 },
        children = {
            W("label", { text = label, fontSize = 20, color = C.dim, width = "fill" }),
            W("label", { id = id, text = "", fontSize = 20, bold = true, color = C.text }),
        },
    }))
end

local function tabButton(name, label, iconName)
    return W("button", {
        id = "tab_" .. name,
        text = "",
        width = "fill",
        height = 54,
        padding = { 6, 6 },
        direction = "row",
        justify = "center",
        align = "center",
        gap = 6,
        onClick = function()
            selectTab(name)
        end,
        children = {
            icon(iconName, 26),
            W("label", { id = "tab_" .. name .. "_label", text = label, fontSize = 20, bold = true }),
        },
    })
end

local function smallButton(id, label, width, onClick)
    return W("button", { id = id, text = label, width = width, height = 44, fontSize = 19, padding = { 6, 4 }, onClick = onClick })
end

local function heading(text, width)
    return W("label", { text = text, fontSize = 30, bold = true, color = C.text, width = width or "auto" })
end

local function card(children)
    return W("node", framed({ width = "fill", padding = { 18, 12 }, gap = 2, children = children }))
end

local function settingRow(children)
    return W("node", framed({ direction = "row", align = "center", gap = 8, padding = { 16, 10 }, children = children }))
end

local function backdrop(id, panel)
    return W("node", {
        id = id,
        anchor = "topleft",
        width = "100%",
        height = "100%",
        background = "#02040ab0",
        blocksInput = true,
        modal = true,
        visible = false,
        onBack = function()
            UI[id]:hide("fade")
        end,
        children = { panel },
    })
end

local function resetGame()
    S = newState()
    dirty()
    Save.publish()
    Saves.save()
    setBuyMode(1)
    setNotation(S.notation)
    selectTab("lamps")
    toast("A new night begins")
end

local function buildUi()
    -- A previous instance (hot reload) leaves its UI behind: start over.
    local old = ui.find("lamplit")
    if old then
        old:remove()
    end
    UI = {}
    uiText, uiEnabled, uiShown = {}, {}, {}

    local rows = {}
    for i = 1, NT do
        rows[i] = tierRow(i)
    end
    local upRows = {}
    for _, u in UPGRADES do
        table.insert(upRows, upgradeRow(u, false))
    end
    table.insert(upRows, W("label", { id = "upBought", text = "", fontSize = 17, color = C.faint, margin = { 4, 6, 4, 0 } }))
    local emberRows = {}
    for _, u in EMBER_UPS do
        table.insert(emberRows, upgradeRow(u, true))
    end

    W("node", {
        id = "lamplit",
        width = "100%",
        height = "100%",
        children = {
            -- Glow display, top left over the harbour.
            W("panel", {
                id = "hud",
                anchor = "topleft",
                offset = { 28, 26 },
                padding = { 30, 18, 34, 22 },
                minWidth = 470,
                children = {
                    W("node", {
                        direction = "row",
                        align = "center",
                        gap = 12,
                        children = {
                            W("image", { image = "ui/logo.png", width = 150, height = 42, preserveAspect = true, blocksInput = false }),
                            W("label", { text = "THE NIGHT HARBOUR", fontSize = 15, bold = true, color = C.faint, margin = { 0, 6, 0, 0 } }),
                        },
                    }),
                    W("node", {
                        direction = "row",
                        align = "center",
                        gap = 12,
                        children = {
                            icon("glow", 74),
                            W("label", { id = "glow", text = "0", fontSize = 76, bold = true, color = C.amber }),
                            W("label", { text = "Glow", fontSize = 28, color = C.amberSoft, margin = { 0, 22, 0, 0 } }),
                        },
                    }),
                    W("label", { id = "rate", text = "", fontSize = 26, color = C.text, margin = { 86, 0, 0, 0 } }),
                    W("node", {
                        id = "embersRow",
                        direction = "row",
                        align = "center",
                        gap = 8,
                        margin = { 80, 6, 0, 0 },
                        children = {
                            icon("ember", 30),
                            W("label", { id = "embersHud", text = "", fontSize = 20, color = C.ember }),
                        },
                    }),
                },
            }),
            -- Strike button, bottom left, with the "+X" that floats up from it.
            W("label", { id = "strikeFloat", anchor = "bottomleft", offset = { 60, -150 }, text = "", fontSize = 30, bold = true, color = C.amber, visible = false }),
            W("button", {
                id = "strike",
                anchor = "bottomleft",
                offset = { 28, -28 },
                width = 420,
                height = 112,
                fontSize = 30,
                text = "Strike a match",
                tooltip = "Click, or press Space, to make Glow by hand.",
                padding = { 96, 8, 20, 8 },
                onClick = doStrike,
                children = { icon("strike", 66, { anchor = "left", offset = { -74, 0 } }) },
            }),
            W("label", { id = "toast", anchor = "bottom", offset = { -380, -48 }, text = "", fontSize = 22, color = C.amberSoft, visible = false }),
            -- Side panel with the tabs.
            W("node", {
                anchor = "topright",
                width = 820,
                height = "100%",
                padding = { 0, 24, 24, 24 },
                children = {
                    W("panel", {
                        id = "side",
                        width = "fill",
                        height = "fill",
                        padding = 18,
                        gap = 14,
                        children = {
                            W("node", {
                                direction = "row",
                                gap = 8,
                                children = {
                                    tabButton("lamps", "Lamps", "street_lamp"),
                                    tabButton("upgrades", "Upgrades", "upgrades"),
                                    tabButton("dawn", "Dawn", "dawn"),
                                    tabButton("stats", "Stats", "stats"),
                                    tabButton("settings", "Settings", "settings"),
                                },
                            }),
                            -- Lamps
                            W("node", {
                                id = "page_lamps",
                                height = "fill",
                                gap = 12,
                                children = {
                                    W("node", {
                                        direction = "row",
                                        align = "center",
                                        gap = 8,
                                        children = {
                                            heading("Lamps", "fill"),
                                            W("label", { text = "Buy", fontSize = 19, color = C.dim, margin = { 0, 0, 6, 0 } }),
                                            smallButton("mode_1", "x1", 74, function()
                                                setBuyMode(1)
                                            end),
                                            smallButton("mode_10", "x10", 74, function()
                                                setBuyMode(10)
                                            end),
                                            smallButton("mode_100", "x100", 84, function()
                                                setBuyMode(100)
                                            end),
                                            smallButton("mode_0", "Max", 84, function()
                                                setBuyMode(0)
                                            end),
                                        },
                                    }),
                                    W("scroll", { id = "lampList", height = "fill", gap = 10, padding = { 0, 0, 12, 0 }, children = rows }),
                                },
                            }),
                            -- Upgrades
                            W("node", {
                                id = "page_upgrades",
                                height = "fill",
                                gap = 12,
                                visible = false,
                                children = {
                                    W("node", {
                                        direction = "row",
                                        align = "end",
                                        children = {
                                            heading("Upgrades", "fill"),
                                            W("label", { id = "upCount", text = "", fontSize = 19, color = C.dim }),
                                        },
                                    }),
                                    W("scroll", { id = "upList", height = "fill", gap = 8, padding = { 0, 0, 12, 0 }, children = upRows }),
                                },
                            }),
                            -- Dawn
                            W("node", {
                                id = "page_dawn",
                                height = "fill",
                                gap = 12,
                                visible = false,
                                children = {
                                    heading("Dawn"),
                                    W("label", {
                                        text = "When the night grows long, call the Dawn: the lamps go out and the night's Glow cools into <color=#ff7a45><b>Embers</b></color>. Every unspent Ember makes all lamps brighter, for good.",
                                        fontSize = 19,
                                        color = C.dim,
                                    }),
                                    W("node", {
                                        direction = "row",
                                        gap = 12,
                                        children = {
                                            card({
                                                W("node", { direction = "row", align = "center", gap = 8, children = {
                                                    icon("ember", 30),
                                                    W("label", { text = "Embers", fontSize = 18, color = C.dim }),
                                                } }),
                                                W("label", { id = "dawnEmbers", text = "", fontSize = 34, bold = true, color = C.ember }),
                                                W("label", { id = "dawnBonus", text = "", fontSize = 18, color = C.dim }),
                                            }),
                                            card({
                                                W("node", { direction = "row", align = "center", gap = 8, children = {
                                                    icon("dawn", 30),
                                                    W("label", { text = "Dawn now gives", fontSize = 18, color = C.dim }),
                                                } }),
                                                W("label", { id = "dawnGain", text = "", fontSize = 34, bold = true, color = C.amber }),
                                                W("label", { id = "dawnMult", text = "", fontSize = 18, color = C.dim }),
                                            }),
                                        },
                                    }),
                                    W("label", { id = "dawnRun", text = "", fontSize = 18, color = C.dim, textAlign = "center" }),
                                    W("button", {
                                        id = "dawnBtn",
                                        text = "Call the Dawn",
                                        height = 62,
                                        fontSize = 24,
                                        onClick = function()
                                            local pending = Econ.pendingEmbers()
                                            confirm(
                                                "Call the Dawn?",
                                                "Lamps, this night's upgrades and all Glow go out. You gain <color=#ff7a45><b>"
                                                    .. embers(pending)
                                                    .. "</b></color>: brightness x"
                                                    .. N(Econ.emberMult())
                                                    .. " → x"
                                                    .. N(Econ.emberMult(S.embers + pending))
                                                    .. ".",
                                                "Call the Dawn",
                                                function()
                                                    local ok, g = Econ.dawn()
                                                    if ok then
                                                        Save.publish()
                                                        toast("Dawn breaks: +" .. embers(g))
                                                        selectTab("lamps")
                                                    end
                                                end
                                            )
                                        end,
                                    }),
                                    W("node", {
                                        direction = "row",
                                        align = "end",
                                        margin = { 0, 6, 0, 0 },
                                        children = {
                                            W("label", { text = "Ember upgrades", fontSize = 24, bold = true, width = "fill" }),
                                            W("label", { text = "Spending Embers lowers your bonus", fontSize = 17, color = C.faint }),
                                        },
                                    }),
                                    W("scroll", { id = "emberList", height = "fill", gap = 8, padding = { 0, 0, 12, 0 }, children = emberRows }),
                                },
                            }),
                            -- Stats
                            W("node", {
                                id = "page_stats",
                                height = "fill",
                                gap = 7,
                                visible = false,
                                children = {
                                    heading("Stats"),
                                    statLine("st_rate", "Glow per second"),
                                    statLine("st_best", "Highest Glow per second"),
                                    statLine("st_run", "Glow this night"),
                                    statLine("st_bestRun", "Best night"),
                                    statLine("st_total", "Glow, all time"),
                                    statLine("st_strikes", "Matches struck"),
                                    statLine("st_strikeVal", "Glow per strike"),
                                    statLine("st_dawns", "Dawns called"),
                                    statLine("st_embers", "Embers earned"),
                                    statLine("st_runTime", "This night"),
                                    statLine("st_playTime", "Time lit, all time"),
                                    W("label", { text = "Lamps", fontSize = 20, bold = true, margin = { 0, 6, 0, 0 } }),
                                    W("label", { id = "st_lamps", text = "", fontSize = 18, color = C.dim }),
                                },
                            }),
                            -- Settings
                            W("node", {
                                id = "page_settings",
                                height = "fill",
                                gap = 12,
                                visible = false,
                                children = {
                                    heading("Settings"),
                                    settingRow({
                                        W("label", { text = "Number notation", fontSize = 21, width = "fill" }),
                                        smallButton("not_short", "1.23M", 110, function()
                                            setNotation("short")
                                        end),
                                        smallButton("not_sci", "1.23e6", 110, function()
                                            setNotation("sci")
                                        end),
                                        smallButton("not_eng", "1.23e6 eng", 140, function()
                                            setNotation("eng")
                                        end),
                                    }),
                                    W("node", {
                                        id = "autoRow",
                                        visible = false,
                                        children = {
                                            settingRow({
                                                W("toggle", {
                                                    id = "autoToggle",
                                                    text = "Auto-buyer: buys the best-value lamp every second",
                                                    width = "fill",
                                                    fontSize = 21,
                                                    onChange = function(v)
                                                        S.autoBuy = v >= 0.5
                                                    end,
                                                }),
                                            }),
                                        },
                                    }),
                                    settingRow({
                                        W("label", { text = "Autosaves every 30 s and when you quit.", fontSize = 21, width = "fill" }),
                                        smallButton("saveNow", "Save now", 150, function()
                                            Saves.save()
                                            toast("Saved")
                                        end),
                                    }),
                                    settingRow({ W("label", { id = "offlineInfo", text = "", fontSize = 21, width = "fill" }) }),
                                    settingRow({
                                        W("label", { text = "Start over from the first match.", fontSize = 21, color = C.dim, width = "fill" }),
                                        smallButton("reset", "Reset", 150, function()
                                            confirm("Reset everything?", "All Glow, lamps, upgrades, Embers and stats are lost for good.", "Reset", function()
                                                confirm("Really?", "There is no undo. The harbour goes dark.", "Yes, reset", resetGame)
                                            end)
                                        end),
                                    }),
                                },
                            }),
                        },
                    }),
                },
            }),
            -- "While you were away" popup.
            backdrop(
                "away",
                W("panel", {
                    anchor = "center",
                    offset = { -400, 0 },
                    width = 640,
                    padding = { 40, 32 },
                    gap = 14,
                    children = {
                        W("node", { direction = "row", justify = "center", children = { icon("moon", 84) } }),
                        W("label", { text = "While you were away", fontSize = 34, bold = true, color = C.amber, textAlign = "center" }),
                        W("label", { id = "awayBody", text = "", fontSize = 22, textAlign = "center" }),
                        W("label", { id = "awayGain", text = "", fontSize = 48, bold = true, color = C.amber, textAlign = "center" }),
                        W("label", { id = "awayNote", text = "", fontSize = 18, color = C.dim, textAlign = "center" }),
                        W("button", {
                            id = "awayOk",
                            text = "Back to the lamps",
                            height = 58,
                            margin = { 0, 8, 0, 0 },
                            onClick = function()
                                UI.away:hide("fade")
                            end,
                        }),
                    },
                })
            ),
            -- Confirmation dialog.
            backdrop(
                "confirm",
                W("panel", {
                    anchor = "center",
                    width = 600,
                    padding = { 36, 28 },
                    gap = 14,
                    children = {
                        W("label", { id = "confirmTitle", text = "", fontSize = 30, bold = true, color = C.amber }),
                        W("label", { id = "confirmBody", text = "", fontSize = 21 }),
                        W("node", {
                            direction = "row",
                            gap = 12,
                            margin = { 0, 8, 0, 0 },
                            children = {
                                W("button", {
                                    id = "confirmCancel",
                                    text = "Cancel",
                                    width = "fill",
                                    height = 54,
                                    onClick = function()
                                        UI.confirm:hide("fade")
                                    end,
                                }),
                                W("button", {
                                    id = "confirmOk",
                                    text = "OK",
                                    width = "fill",
                                    height = 54,
                                    onClick = function()
                                        UI.confirm:hide("fade")
                                        local f = confirmAction
                                        confirmAction = nil
                                        if f then
                                            f()
                                        end
                                    end,
                                }),
                            },
                        }),
                    },
                })
            ),
        },
    })
    selectTab(currentTab)
    setBuyMode(S.buyMode)
    setNotation(S.notation)
end

-- Updates the UI from S. `full` also refreshes the tabs that aren't open.
function refresh(full)
    local rate = Econ.rate()
    local em = Econ.emberMult()
    setText("glow", N(S.glow))
    setText("rate", "+" .. N(rate) .. " Glow / s")
    setShown("embersRow", big.gt(S.embers, 0))
    if big.gt(S.embers, 0) then
        setText("embersHud", embers(S.embers) .. "  ·  brightness x" .. N(em))
    end
    setText("strike", "Strike a match\n<size=22><color=" .. C.amber .. ">+" .. N(Econ.strikeValue(rate)) .. " Glow</color></size>")

    if currentTab == "lamps" or full then
        local m = Econ.mods()
        local firstLocked = true
        for i = 1, NT do
            local unlocked = Econ.tierUnlocked(i)
            -- The first locked tier shows as a silhouette, the rest stay hidden.
            local silhouette = not unlocked and firstLocked
            if not unlocked then
                firstLocked = false
            end
            setShown("row_" .. i, unlocked or silhouette)
            setShown("buy_" .. i, unlocked)
            setShown("msrow_" .. i, unlocked)
            local iconName = if unlocked then GEN[i].id else "lock"
            if uiText["icon_" .. i] ~= iconName then
                uiText["icon_" .. i] = iconName
                UI["icon_" .. i]:set({ image = "ui/icon_" .. iconName .. ".png" })
            end
            if silhouette then
                setText("name_" .. i, "???")
                setText("owned_" .. i, "")
                setText("info_" .. i, "Light " .. withArticle(GEN[i - 1].name) .. " to see what waits in the dark.")
            elseif unlocked then
                local owned = S.owned[i]
                local n, cost = Econ.buyAmount(i)
                local can = n > 0 and big.ge(S.glow, cost)
                setText("name_" .. i, GEN[i].name)
                setText("owned_" .. i, tostring(owned))
                local tr = Econ.tierRate(i, owned, em)
                local share = ""
                if big.gt(rate, 0) and owned > 0 then
                    share = string.format("  ·  %d%%", math.floor((tr / rate):tonumber() * 100 + 0.5))
                end
                local msMult, nextAt, nextMult, prev = Econ.milestones(i, owned)
                local each = big(GEN[i].base_gps) * msMult * (m.genMult[i] * m.allMult) * em
                setText("info_" .. i, "Each " .. N(each) .. "/s  ·  Total " .. N(tr) .. "/s" .. share)
                UI["ms_" .. i]:setValue((owned - prev) / math.max(1, nextAt - prev))
                setText("msl_" .. i, "x" .. nextMult .. " at " .. nextAt .. "  (" .. (nextAt - owned) .. " to go)")
                local label = if S.buyMode == 0 then "Max " .. math.max(n, 1) else "Buy x" .. n
                setText("buy_" .. i, label .. "\n<color=" .. (can and C.amber or C.faint) .. "><b>" .. N(cost) .. "</b></color>")
                setEnabled("buy_" .. i, can)
            end
        end
    end

    if currentTab == "upgrades" or full then
        local bought, boughtNames = 0, {}
        for _, u in UPGRADES do
            local has = S.upgrades[u.id] == true
            if has then
                bought += 1
                table.insert(boughtNames, u.name)
            end
            -- Listed once unlocked, until bought this night; bought ones collapse into a line.
            local vis = not has and unlockHolds(u.unlock)
            setShown("up_" .. u.id, vis)
            if vis then
                local can = big.ge(S.glow, big(u.cost))
                setText("up_btn_" .. u.id, "<color=" .. (can and C.amber or C.faint) .. "><b>" .. N(big(u.cost)) .. "</b></color>")
                setEnabled("up_btn_" .. u.id, can)
            end
        end
        setText("upCount", bought .. " / " .. #UPGRADES .. " bought this night")
        if bought > 0 then
            setText("upBought", "Bought: " .. table.concat(boughtNames, ", "))
        else
            setText("upBought", "Upgrades appear here as the harbour grows.")
        end
    end

    if currentTab == "dawn" or full then
        local pending = Econ.pendingEmbers()
        local p = BAL.prestige
        setText("dawnEmbers", N(S.embers))
        setText("dawnBonus", "+" .. pct(Econ.emberBonus()) .. " brightness each  ·  x" .. N(em))
        setText("dawnGain", "+" .. N(pending))
        setText("dawnMult", "brightness x" .. N(em) .. " → x" .. N(Econ.emberMult(S.embers + pending)))
        if big.lt(S.runGlow, p.min_run_glow) then
            setText("dawnRun", "Glow this night: " .. N(S.runGlow) .. "  ·  the first Ember comes at " .. N(p.min_run_glow))
        else
            -- Run Glow for one more Ember: threshold * ((pending + 1) / (k * gainMult)) ^ (1 / exponent)
            local need = big(p.threshold) * big.pow((pending + 1) / (p.k * Econ.mods().emberGainMult), 1 / p.exponent)
            setText("dawnRun", "Glow this night: " .. N(S.runGlow) .. "  ·  next Ember at " .. N(need))
        end
        setEnabled("dawnBtn", big.ge(pending, 1))
        for _, u in EMBER_UPS do
            local id = "eup_btn_" .. u.id
            if S.emberUps[u.id] then
                setText(id, "<color=" .. C.good .. ">Bought</color>")
                setEnabled(id, false)
                if uiText["bg_eup_" .. u.id] ~= "done" then
                    uiText["bg_eup_" .. u.id] = "done"
                    UI["eup_" .. u.id]:set({ background = C.rowLocked })
                end
            else
                local can = big.ge(S.embers, big(u.cost))
                setText(id, "<color=" .. (can and C.ember or C.faint) .. "><b>" .. embers(u.cost) .. "</b></color>")
                setEnabled(id, can)
            end
        end
    end

    if currentTab == "stats" or full then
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
        for i = 1, NT do
            if S.owned[i] > 0 then
                table.insert(parts, GEN[i].name .. " " .. S.owned[i])
            end
        end
        setText("st_lamps", if #parts > 0 then table.concat(parts, "  ·  ") else "None lit yet.")
    end

    if currentTab == "settings" or full then
        local cap, eff = Econ.offlineRules()
        setText("offlineInfo", string.format("Lamps burn on while you're away: %d%% for up to %s.", math.floor(eff * 100 + 0.5), fmt.duration(cap)))
        local unlocked = Econ.mods().autoBuyer
        setShown("autoRow", unlocked)
        if unlocked and (UI.autoToggle:value() >= 0.5) ~= S.autoBuy then
            UI.autoToggle:setValue(S.autoBuy and 1 or 0)
        end
    end
end

local function showAway(seconds, gained, capped)
    if seconds <= 0 then
        return
    end
    local _, eff = Econ.offlineRules()
    setText("awayBody", "The harbour burned on for " .. fmt.duration(seconds) .. (capped and " (the most it can)" or "") .. " and gathered")
    setText("awayGain", "+" .. N(gained) .. " Glow")
    local cap = Econ.offlineRules()
    setText("awayNote", string.format("Away, lamps burn at %d%% for up to %s.", math.floor(eff * 100 + 0.5), fmt.duration(cap)))
    UI.away:show("fade", 0.25)
    UI.awayOk:focus()
end

--==========================================================================================
-- SELFTEST and DEBUG STATES
--==========================================================================================

local mode = "play"
local restore: (any) -> () -- defined below
local lastRestore: any = { counted = 0, gained = big(0), capped = false }
local debugState = ""
local Test: any = { phase = "", failures = {}, snapshot = nil }

local function check(cond, what)
    if not cond then
        table.insert(Test.failures, what)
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

local function finishTest()
    if #Test.failures == 0 then
        log.info("lamplit selftest: all checks passed")
        save.set("lamplit.exit", "pass")
    else
        save.set("lamplit.exit", table.concat(Test.failures, "; "))
    end
    Test.phase = "done"
end

local function count(t)
    local n = 0
    for _ in t do
        n += 1
    end
    return n
end

-- Pure checks of the number helpers, the JSON reader and the formulas.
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
    local x = big("3.14159e512")
    check(big.eq(big(enc(x)), x), "big encode round trip")
    local sum, c = big(0), big(10)
    for _ = 1, 25 do
        sum = sum + c
        c = c * 1.07
    end
    check(near(big.sumGeometric(10, 1.07, 25), sum, 1e-9), "sumGeometric")
    check(big.maxAffordable(sum, 10, 1.07) == 25, "maxAffordable exact")
    check(big.maxAffordable(sum - 1, 10, 1.07) == 24, "maxAffordable just short")
    -- JSON reader.
    local j = data.decode('{"a": [1, 2.5e3, "x\\n\\u00e9"], "b": true, "c": {"d": null, "e": -0.5}}')
    check(j.a[2] == 2500 and j.a[3] == "x\né" and j.b == true and j.c.e == -0.5, "json decode")
    -- Balance sanity.
    check(NT == 8 and #UPGRADES > 0 and #EMBER_UPS > 0, "balance loaded (" .. NT .. " tiers)")
    for _, u in UPGRADES do
        check(big.gt(big(u.cost), 0), "upgrade cost " .. u.id)
    end
    -- Milestones (match_pot: x2 at 10, 25, 50, then x3 every milestone_every from 50).
    local every = GEN[1].milestone_every
    local m9, next9 = Econ.milestones(1, 9)
    local m10, next10 = Econ.milestones(1, 10)
    local m50, next50 = Econ.milestones(1, 50)
    local mFar = Econ.milestones(1, 50 + 2 * every)
    check(big.eq(m9, 1) and next9 == 10, "milestones at 9")
    check(big.eq(m10, 2) and next10 == 25, "milestones at 10")
    check(big.eq(m50, 8) and next50 == 50 + every, "milestones at 50 -> " .. N(m50) .. ", next " .. next50)
    check(big.eq(mFar, 72), "milestones two repeats past 50 -> " .. N(mFar))
end

local verifyLoad -- below

local function runSelftestPhase()
    if Test.phase == "start" then
        S = newState()
        testMath()
        -- Strikes and the first lamp.
        for _ = 1, 10 do
            Econ.strike()
        end
        check(big.eq(S.glow, 10), "10 strikes give 10 Glow (" .. N(S.glow) .. ")")
        S.glow = big(GEN[1].base_cost)
        check(Econ.buy(1) and S.owned[1] == 1 and big.eq(S.glow, 0), "buy the first Match Pot")
        check(near(Econ.rate(), GEN[1].base_gps, 1e-9), "one Match Pot rate")
        check(Econ.tierUnlocked(2) and not Econ.tierUnlocked(3), "unlocks follow owned lamps")
        check(near(Econ.strikeValue(), 1 + BAL.strike.per_lamp_owned, 1e-9), "strike grows with lamps")
        -- Buy modes: x10 costs the geometric sum; a click on the UI button buys.
        S.glow = big(1e6)
        setBuyMode(10)
        local n, cost = Econ.buyAmount(1)
        check(n == 10 and near(cost, big.sumGeometric(Econ.nextCost(1), GEN[1].cost_ratio, 10), 1e-9), "x10 cost")
        refresh(true)
        UI.buy_1:click()
        check(S.owned[1] == 11, "UI buy x10 (owned " .. S.owned[1] .. ")")
        setBuyMode(0)
        local before = big(S.glow)
        local nMax, costMax = Econ.buyAmount(1)
        check(Econ.buy(1) and big.lt(S.glow, Econ.nextCost(1)) and near(before - costMax, S.glow, 1e-9), "buy max " .. nMax)
        setBuyMode(1)
        -- An upgrade from the Upgrades tab.
        local up = UP_BY_ID.sulfur_heads or UPGRADES[2]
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
        local str = Save.toString(S)
        check(Save.toString(Save.fromString(str)) == str, "state string round trip")
        -- Embers formula: floor(k * (runGlow / threshold)^exponent).
        local p = BAL.prestige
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
        Test.dawnMinutes = 20 + guard * 5
        check(big.ge(gain, 2), "Embers reachable (" .. N(gain) .. " after " .. Test.dawnMinutes .. " min)")
        local rateBefore = Econ.rate()
        local ok = Econ.dawn()
        check(ok and big.eq(S.embers, gain) and big.eq(S.embersTotal, gain) and S.dawns == 1, "Dawn grants Embers")
        check(Econ.totalOwned() == 0 and big.eq(S.glow, 0) and big.eq(S.runGlow, 0) and next(S.upgrades) == nil, "Dawn resets the night")
        check(big.gt(S.lifetimeGlow, 0) and big.gt(S.bestRunGlow, 0), "lifetime stats survive Dawn")
        check(big.lt(Econ.rate(), rateBefore), "rate reset by Dawn")
        S.owned[1] = 1
        check(near(Econ.rate(), big(GEN[1].base_gps) * (big(1) + gain * p.bonus_per_ember), 1e-9), "Ember bonus applies")
        S.owned[1] = 0
        -- The cheapest Ember upgrade (granted the Embers if the run didn't make enough).
        local cheapest = nil
        for _, u in EMBER_UPS do
            if unlockHolds(u.unlock) and (cheapest == nil or big.lt(big(u.cost), big(cheapest.cost))) then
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
        -- Offline rules: nothing under min_seconds, capped above the cap.
        check(Econ.applyOffline(BAL.offline.min_seconds - 1) == 0, "no offline Glow under min_seconds")
        Econ.autoplay(600, 10)
        local cap = Econ.offlineRules()
        local counted, _, capped = Econ.applyOffline(3 * 86400)
        check(counted == cap and capped, "offline cap (" .. counted .. " s)")
        Save.publish()
        -- Save with a pretend quit time an hour ago, then wreck the state and reload.
        Test.awaySeconds = 3600
        Test.snapshot = Save.encode(S)
        Test.rate = Econ.rate()
        Test.fakeLastSeen = now() - Test.awaySeconds
        Test.savedAt = now()
        Saves.save()
        Test.phase = "saved"
    elseif Test.phase == "saved" then
        S = newState()
        Test.phase = "loading"
        Saves.reload()
    elseif Test.phase == "loaded" then
        verifyLoad(lastRestore.counted, lastRestore.gained)
    elseif Test.phase == "loading" then
        Test.frames = (Test.frames or 0) + 1
        if Test.frames > 5 then
            check(false, "the save never loaded (onSlotLoaded not called)")
            finishTest()
        end
    end
end

-- Runs on the update after the reload in selftest mode.
function verifyLoad(counted, gained)
    local snap = Test.snapshot
    local st = Save.encode(S)
    for id, n in snap.owned do
        check(st.owned[id] == n, "owned " .. id .. " restored")
    end
    check(st.embers == snap.embers and st.embersTotal == snap.embersTotal, "Embers restored")
    check(table.concat(st.upgrades, ",") == table.concat(snap.upgrades, ","), "upgrades restored")
    check(table.concat(st.emberUps, ",") == table.concat(snap.emberUps, ","), "Ember upgrades restored")
    check(st.strikes == snap.strikes and st.dawns == snap.dawns, "counters restored")
    -- Offline progress: an hour away, plus the real seconds the save and load took.
    local _, eff = Econ.offlineRules()
    local expected = Test.awaySeconds + (now() - Test.savedAt)
    check(math.abs(counted - expected) <= 2, "offline seconds " .. counted .. ", expected about " .. expected)
    check(near(gained, Test.rate * (counted * eff), 1e-6), "offline Glow " .. N(gained))
    check(near(S.glow, big(snap.glow) + gained, 1e-9), "Glow after offline: " .. N(S.glow))
    check(UI.away:visible(), "the 'while you were away' popup is shown")
    log.info(string.format("lamplit selftest: first Dawn after ~%d simulated minutes, %s Embers, rate %s/s", Test.dawnMinutes or -1, N(S.embersTotal), N(Econ.rate())))
    finishTest()
end

local function applyDebugState(name)
    S = newState()
    dirty()
    if name == "early" then
        S.owned[1] = 6
        S.owned[2] = 1
        S.strikes = 31
        S.glow = big(87)
        S.runGlow = big(640)
        S.lifetimeGlow = big(640)
        S.bestRunGlow = big(640)
        S.upgrades.steady_hand = UP_BY_ID.steady_hand and true or nil
        S.playTime = 300
        S.runTime = 300
    elseif name == "mid" or name == "away" then
        Econ.autoplay(18 * 60, 10)
        S.buyMode = 10
        if name == "away" then
            local counted, gained, capped = Econ.applyOffline(3 * 3600 + 12 * 60)
            showAway(counted, gained, capped)
        end
    elseif name == "late" then
        -- Seventh night, Embers in the 1e290s: Glow well past 1e308.
        local owned = { 520, 470, 430, 380, 330, 270, 210, 160 }
        for i = 1, NT do
            S.owned[i] = owned[i] or 100
        end
        for _, u in UPGRADES do
            S.upgrades[u.id] = true
        end
        for _, u in EMBER_UPS do
            S.emberUps[u.id] = true
        end
        dirty()
        S.embers = big("4.2e291")
        S.embersTotal = big("6.0e291")
        S.dawns = 7
        S.strikes = 18452
        S.buyMode = 0
        S.glow = Econ.rate() * 5400
        S.runGlow = S.glow * 3
        S.bestRunGlow = S.runGlow
        S.lifetimeGlow = S.glow * 40
        S.bestRate = Econ.rate()
        S.playTime = 9 * 86400 + 5 * 3600
        S.runTime = 3 * 3600
    elseif name == "dawn" then
        Econ.autoplay(40 * 60, 10)
    end
    dirty()
    Save.publish()
end

-- Puts a saved state in place (a Save.toString string or a Save.encode table) and grants
-- the offline progress since it was saved.
restore = function(saved)
    S = if type(saved) == "string" then Save.fromString(saved) else Save.decode(saved)
    dirty()
    local away = now() - (S.lastSeen or now())
    local counted, gained, capped = Econ.applyOffline(away)
    lastRestore = { counted = counted, gained = gained, capped = capped }
    S.lastSeen = now()
    setBuyMode(S.buyMode)
    setNotation(S.notation)
    Save.publish()
    refresh(true)
    showAway(counted, gained, capped)
end

--==========================================================================================
-- HOOKS
--==========================================================================================

local Game = {}
local autosaveTimer = 0
local publishTimer = 0
local autoBuyTimer = 0
local autoBuyLeft = 0
local refreshClock = 0

function Game.start(self)
    mode = save.get("lamplit.mode", "play")
    debugState = save.get("lamplit.debug", "")
    if not balanceOk then
        log.error("lamplit: no balance data, the game can't start")
        if mode == "selftest" then
            save.set("lamplit.exit", "data/balance.json did not load")
        end
        return
    end
    -- Hot reload keeps self.blob; a fresh start has none.
    S = if self.blob then Save.decode(self.blob) else newState()
    dirty()
    buildUi()
    Save.publish()
    local saved = save.get("lamplit.state", nil)
    if mode == "selftest" then
        Test.phase = "start"
    elseif mode == "debug" then
        -- "late", "late/upgrades" (opens a tab too), "late/lamps/sci" (and sets the notation).
        local name, tab, notation = string.match(debugState, "^([^/]*)/?([^/]*)/?(.*)$")
        applyDebugState(name or "")
        if notation and notation ~= "" then
            S.notation = notation
        end
        setBuyMode(S.buyMode)
        setNotation(S.notation)
        if tab and tab ~= "" then
            selectTab(tab)
        end
    elseif saved and not self.blob then
        restore(saved) -- main.cpp read the slot's globals before we started
    end
    refresh(true)
end

-- main.cpp re-read the slot's globals (after Saves.reload()).
function Game.onSlotLoaded(self)
    local saved = save.get("lamplit.state", nil)
    if saved == nil then
        log.warn("lamplit: the save has no game state")
        return
    end
    restore(saved)
    if mode == "selftest" and Test.phase == "loading" then
        Test.phase = "loaded"
    end
end

function Game.update(self, dt)
    if S == nil or UI.lamplit == nil then
        return -- no balance data
    end
    if Test.phase ~= "" and Test.phase ~= "done" then
        runSelftestPhase()
        return
    end
    if input.pressed("Space") and not UI.confirm:visible() and not UI.away:visible() then
        doStrike()
    end
    Econ.tick(dt)
    -- Auto-buyer: up to 50 purchases every interval, spread at 5 a frame (each one scores
    -- every tier with big-number maths; 50 at once is a 15 ms hitch).
    if Econ.mods().autoBuyer and S.autoBuy then
        autoBuyTimer += dt
        if autoBuyTimer >= BAL.auto_buyer.interval_seconds then
            autoBuyTimer = 0
            autoBuyLeft = 50
        end
        if autoBuyLeft > 0 then
            local n = Econ.autoBuy(math.min(5, autoBuyLeft))
            autoBuyLeft = if n < math.min(5, autoBuyLeft) then 0 else autoBuyLeft - n
            if n > 0 then
                refresh(true)
            end
        end
    else
        autoBuyLeft = 0
    end
    publishTimer += dt
    if publishTimer >= 0.5 then
        publishTimer = 0
        Save.publish()
    end
    if mode == "play" then
        autosaveTimer += dt
        if autosaveTimer >= BAL.autosave_seconds then
            autosaveTimer = 0
            Saves.save()
        end
    end
    if toastTimer > 0 then
        toastTimer -= dt
        if toastTimer <= 0 then
            UI.toast:hide("fade", 0.4)
        end
    end
    if floatTimer > 0 then
        floatTimer -= dt
        if floatTimer <= 0 then
            UI.strikeFloat:hide("fade", 0.35)
        end
    end
    refreshClock += dt
    if refreshClock >= 0.1 then
        refreshClock = 0
        refresh(false)
    else
        -- The big number every frame; the rest at 10 Hz.
        setText("glow", N(S.glow))
    end
end

function Game.onSave(self)
    if S == nil then
        return
    end
    S.lastSeen = if Test.fakeLastSeen then Test.fakeLastSeen else now()
    Test.fakeLastSeen = nil
    self.blob = Save.encode(S) -- for hot reload
    save.set("lamplit.state", Save.toString(S)) -- what a load reads
end

-- A full scene load (save.quickload / the future save.load(slot)) restores self.blob.
-- ENGINE GAP: SaveSystem::load restores the globals *after* onLoad, so publish again on
-- the next update rather than relying on save.set here.
function Game.onLoad(self)
    if self.blob then
        restore(self.blob)
        table.clear(published)
    end
end

-- Not an engine hook yet: main.cpp calls it right before its save-on-quit.
function Game.onQuit(self)
    if S == nil then
        return
    end
    S.lastSeen = now()
    self.blob = Save.encode(S)
end

return Game
