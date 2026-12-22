-- LAMPLIT session: where a game comes from when the app starts (the save slot, an old
-- save to migrate, or a new night), and putting a loaded save in place.

local Persist = require("scripts/lamplit/persist")
local Harbour = require("scripts/lamplit/harbour")
local Actions = require("scripts/lamplit/ui/actions")
local Kit = require("scripts/lamplit/ui/kit")
local store = require("scripts/lamplit/store")

local Session = {}

-- What the last start-up had to say about the save ({title, body}), also shown to the
-- player in a notice; nil when all went well.
Session.notice = nil :: any
local triedBackup = false

local function tell(title, body)
    Session.notice = { title = title, body = body }
    log.warn("lamplit: " .. title .. ": " .. body)
    if Kit.UI.confirm then
        Kit.notice(title, body)
    end
end

-- The slot can't be used (`why`). Its previous save (the engine keeps one as a backup)
-- is put back and loaded instead; the damaged file is never written over (the engine
-- moves it aside to <slot>.save.corrupt). Without a usable backup a new night begins.
-- Returns "backup" (a load is on its way) or "new".
local function recover(why): string
    log.warn("lamplit: the save can't be used: " .. tostring(why))
    -- From a newer version of the game: not damaged, just not ours to read. Leave it (and
    -- its backup) alone, and don't save over it this session.
    local info = save.info(Persist.SLOT)
    if info and type(info.gameVersion) == "number" and info.gameVersion > Persist.VERSION then
        store.saveBlocked = true
        tell(
            "Your save is from a newer LAMPLIT",
            "This version can't read it, and won't save over it: play the newer version to carry on. "
                .. "Until then this night is not saved."
        )
        return "newer"
    end
    if not triedBackup then
        triedBackup = true
        local restored = save.restoreBackup(Persist.SLOT)
        if restored and save.load(Persist.SLOT) then
            tell(
                "Your save was damaged",
                "LAMPLIT couldn't read its last save, so it went back to the one before it: "
                    .. "a few moments of the night may be missing.\n<color=#8d96aa>("
                    .. tostring(why)
                    .. ")</color>"
            )
            return "backup"
        end
    end
    tell(
        "Your save couldn't be read",
        "LAMPLIT couldn't read its save and has no backup it can use, so a new night begins. "
            .. "The old file is kept beside the new save as lamplit.save.corrupt.\n<color=#8d96aa>("
            .. tostring(why)
            .. ")</color>"
    )
    return "new"
end

-- At start in play mode. Returns
--   "load"      the slot exists: save.load runs at the end of the frame, then
--               Game.onLoad calls Session.loaded
--   "migrated"  an old (version 1) save was handed over by main.cpp: it is in place now,
--               with its offline progress, and saved in the new format
--   "backup"    the slot is damaged: its backup is loading instead (the player is told)
--   "newer"     the slot is from a newer version: left alone, nothing is saved (told)
--   "new"       no save (or none that can be read: the player is told): a new game
function Session.resume(): string
    Session.notice = nil
    triedBackup = false
    local legacy = save.get(Persist.LEGACY_KEY, nil)
    save.set(Persist.LEGACY_KEY, nil) -- read once, never saved again
    if save.exists(Persist.SLOT) then
        local ok, why = save.load(Persist.SLOT)
        if ok then
            return "load"
        end
        return recover(why)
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
        -- The file was fine but the game state in it isn't: try the backup once.
        if store.mode == "play" or store.mode == "selftest" then
            recover(why)
        end
        return nil, nil, nil
    end
    return Actions.restore(st, Persist.secondsSinceSave())
end

return Session
