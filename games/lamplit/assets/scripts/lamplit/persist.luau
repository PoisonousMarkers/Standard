-- LAMPLIT saving: the game state <-> structured save values.
--
-- One data-only save slot ("lamplit": globals and script data, no world snapshot, so a
-- later build with a different harbour still loads it). The state is one save global,
-- KEY, holding a table: bigs stay bigs, owned counts are keyed by generator id (tiers
-- can be reordered), bought upgrades are id lists, and `version` says which layout it is.
--
--   version 2  this layout (save.set(KEY, table))
--   version 1  the first build: one string "v=1;glow=1.5e400;...;owned=match_pot:3,...",
--              kept in the global "lamplit.state" of the old world-snapshot quicksave.
--              main.cpp hands it over once as LEGACY_KEY (Persist.fromLegacy decodes it).
--
-- Offline progress needs no field: the slot's own timestamp (save.timestamp) says when
-- it was written.

local B = require("scripts/lamplit/balance")
local Econ = require("scripts/lamplit/econ")
local store = require("scripts/lamplit/store")

local Persist = {}

Persist.SLOT = "lamplit"
Persist.SUMMARY = "LAMPLIT"
Persist.KEY = "lamplit.game"
Persist.LEGACY_KEY = "lamplit.legacy"
Persist.VERSION = 2

local BIG_FIELDS = { "glow", "runGlow", "lifetimeGlow", "bestRunGlow", "bestRate", "embers", "embersTotal" }
local NUMBER_FIELDS = { "dawns", "strikes", "playTime", "runTime", "buyMode" }
Persist.BIG_FIELDS = BIG_FIELDS
Persist.NUMBER_FIELDS = NUMBER_FIELDS

local NOTATIONS = { short = true, sci = true, eng = true }
local BUY_MODES = { [0] = true, [1] = true, [10] = true, [100] = true }

local function idList(set)
    local out = {}
    for id in set do
        table.insert(out, id)
    end
    table.sort(out)
    return out
end

-- The state as a save value (a plain table of bigs, numbers, strings, booleans).
function Persist.encode(S): any
    local out: any = { version = Persist.VERSION, owned = {}, upgrades = idList(S.upgrades), emberUps = idList(S.emberUps) }
    for _, k in BIG_FIELDS do
        out[k] = S[k]
    end
    for _, k in NUMBER_FIELDS do
        out[k] = S[k]
    end
    out.notation = S.notation
    out.autoBuy = S.autoBuy
    for i = 1, B.NT do
        out.owned[B.GEN[i].id] = S.owned[i]
    end
    return out
end

local function count(v)
    return if type(v) == "number" and v == v and v >= 0 and v < math.huge then math.floor(v) else 0
end

-- A save value (version 1 blob or version 2 table) -> a state. Unknown ids are dropped,
-- missing fields keep their new-game values. Raises an error for unreadable bigs.
local function decodeTable(t): any
    local st = Econ.newState()
    for _, k in BIG_FIELDS do
        if t[k] ~= nil then
            st[k] = big(t[k])
        end
    end
    for _, k in NUMBER_FIELDS do
        if type(t[k]) == "number" then
            st[k] = t[k]
        end
    end
    st.dawns, st.strikes = count(st.dawns), count(st.strikes)
    if not BUY_MODES[st.buyMode] then
        st.buyMode = 1
    end
    if type(t.notation) == "string" and NOTATIONS[t.notation] then
        st.notation = t.notation
    end
    if type(t.autoBuy) == "boolean" then
        st.autoBuy = t.autoBuy
    end
    if type(t.owned) == "table" then
        for id, n in t.owned do
            local i = B.GEN_INDEX[id]
            if i then
                st.owned[i] = count(n)
            end
        end
    end
    for _, id in (if type(t.upgrades) == "table" then t.upgrades else {}) do
        if B.UP_BY_ID[id] then
            st.upgrades[id] = true
        end
    end
    for _, id in (if type(t.emberUps) == "table" then t.emberUps else {}) do
        if B.EUP_BY_ID[id] then
            st.emberUps[id] = true
        end
    end
    return st
end

-- A save value -> state, or nil and why not.
function Persist.decode(t): (any, string?)
    if type(t) ~= "table" then
        return nil, "no game state in the save"
    end
    if type(t.version) ~= "number" then
        return nil, "the game state has no version"
    end
    if t.version > Persist.VERSION then
        log.warn(`lamplit: the save is from a newer version ({t.version}); reading what this one knows`)
    end
    local ok, st = pcall(decodeTable, t)
    if not ok then
        return nil, tostring(st)
    end
    return st, nil
end

-- Version 1: "v=1;glow=1.5e400;...;owned=match_pot:3,candle_shelf:1;upgrades=a,b;emberUps=c".
-- Returns the state and the wall-clock time it was saved at (lastSeen), or nil and why.
function Persist.fromLegacy(str): (any, number?)
    if type(str) ~= "string" or string.sub(str, 1, 4) ~= "v=1;" then
        return nil, nil
    end
    local blob: any = { version = 1, owned = {}, upgrades = {}, emberUps = {} }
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
        elseif table.find(BIG_FIELDS, k) then
            blob[k] = v -- "1.5e400": big() reads it
        else
            blob[k] = if tonumber(v) ~= nil then tonumber(v) else v
        end
    end
    local st = Persist.decode(blob)
    if st == nil then
        return nil, nil
    end
    return st, if type(blob.lastSeen) == "number" then blob.lastSeen else nil
end

-- Puts the state into the save globals (Game.onSave calls it right before every save).
function Persist.store(S)
    save.set(Persist.KEY, Persist.encode(S))
end

-- Saves the slot at the end of the frame (onSave writes the state first). Not while
-- store.saveBlocked (the slot holds a save of a newer version): false then.
function Persist.save(): boolean
    if store.saveBlocked then
        return false
    end
    save.save(Persist.SLOT, Persist.SUMMARY, { world = false })
    return true
end

-- Seconds since the slot was written (0 if there is none or the clock went back).
function Persist.secondsSinceSave()
    local t = save.timestamp(Persist.SLOT)
    if t == nil then
        return 0
    end
    return math.max(0, os.time() - t)
end

return Persist
