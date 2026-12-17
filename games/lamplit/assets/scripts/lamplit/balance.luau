-- LAMPLIT balance: assets/data/balance.json (owned by the design agent; formulas in
-- DESIGN.md), loaded once and indexed for the other modules.
--
--   local B = require("scripts/lamplit/balance")
--   B.ok, B.raw, B.GEN[i], B.NT, B.GEN_INDEX[id], B.UPGRADES, B.EMBER_UPS, B.UP_BY_ID[id], B.EUP_BY_ID[id]

local B: any = {
    ok = false,
    raw = nil, -- the whole file
    GEN = {}, -- generators in tier order
    NT = 0, -- number of tiers
    GEN_INDEX = {}, -- generator id -> tier index
    UPGRADES = {},
    EMBER_UPS = {},
    UP_BY_ID = {},
    EUP_BY_ID = {},
}

local ok, raw = pcall(data.load, "data/balance.json")
if not ok or type(raw) ~= "table" then
    log.error("lamplit: can't load data/balance.json: " .. tostring(raw))
    return B
end

B.raw = raw
B.GEN = raw.generators
B.NT = #raw.generators
for i, g in raw.generators do
    B.GEN_INDEX[g.id] = i
end
B.UPGRADES = raw.upgrades
B.EMBER_UPS = raw.ember_upgrades
for _, u in raw.upgrades do
    B.UP_BY_ID[u.id] = u
end
for _, u in raw.ember_upgrades do
    B.EUP_BY_ID[u.id] = u
end
B.ok = true
return B
