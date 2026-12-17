-- LAMPLIT session: where a game comes from when the app starts (the save slot, an old
-- save to migrate, or a new night), and putting a loaded save in place.

local Persist = require("scripts/lamplit/persist")
local Harbour = require("scripts/lamplit/harbour")
local Actions = require("scripts/lamplit/ui/actions")

local Session = {}

-- At start in play mode. Returns
--   "load"      the slot exists: save.load runs at the end of the frame, then
--               Game.onLoad calls Session.loaded
--   "migrated"  an old (version 1) save was handed over by main.cpp: it is in place now,
--               with its offline progress, and saved in the new format
--   "new"       no save: a new game
function Session.resume(): string
    local legacy = save.get(Persist.LEGACY_KEY, nil)
    save.set(Persist.LEGACY_KEY, nil) -- read once, never saved again
    if save.exists(Persist.SLOT) then
        save.load(Persist.SLOT)
        return "load"
    end
    if legacy ~= nil then
        local st, lastSeen = Persist.fromLegacy(legacy)
        if st then
            local away = if lastSeen then math.max(0, os.time() - lastSeen) else 0
            Actions.restore(st, away)
            Persist.save()
            log.info("lamplit: migrated the save of the first version to slot '" .. Persist.SLOT .. "'")
            return "migrated"
        end
        log.warn("lamplit: the old save could not be read; starting a new game")
    end
    return "new"
end

-- After the slot was loaded (Game.onLoad): the globals are the save's now. Puts its state
-- in place with the offline progress since it was written. Returns the seconds counted,
-- the Glow gained and whether the offline cap was hit, or nil if the save had no
-- readable state (the running game then goes on as it was).
function Session.loaded(): (number?, any, boolean?)
    Harbour.forget() -- the globals were replaced: publish the view again
    local st, why = Persist.decode(save.get(Persist.KEY, nil))
    if st == nil then
        log.warn("lamplit: can't use the save: " .. tostring(why))
        return nil, nil, nil
    end
    return Actions.restore(st, Persist.secondsSinceSave())
end

return Session
