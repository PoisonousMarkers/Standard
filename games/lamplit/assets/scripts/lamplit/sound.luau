-- LAMPLIT sound: the game's sound effects and the player's sound settings.
--
-- Every sound was generated with ElevenLabs and put in assets/sounds by tools/import_audio.py
-- (the prompts and the takes kept are listed there). Who plays what:
--   main.cpp      the music and the harbour ambience (the engine's looping music and
--                 ambience channels, ducked while the Dawn breaks), the UI theme's hover
--                 and click sounds, and a spatial "whoomp" where a lamp lights in the harbour
--   this module   game events: strikes, purchases, upgrades, milestones, the Dawn,
--                 "While you were away", tab switches, "can't afford"
--
-- Effects play as 2D voices (audio.play3D with spatial = false, so they can choose a bus
-- and use the mixer's cooldown / maxInstances / pitchVariation; audio.play has none of that).
-- Game sounds go to the sfx bus; UI sounds (tabs) to the voice bus, which the engine's UI
-- also uses for hover / click.
--
-- Settings are the player's, not the night's: they live in their own save global
-- (Sound.KEY), so a Reset keeps them, and they are written into the save slot with
-- everything else. Volumes are slider positions 0..1; a bus gets position^2 (a gentler
-- taper: half way is -12 dB). The effects slider drives both the sfx and the voice bus.

local Sound = {}

Sound.KEY = "lamplit.settings"
Sound.VERSION = 1
Sound.DEFAULTS = { master = 0.9, music = 0.8, sfx = 0.9, ambience = 0.75, muted = false }
Sound.SLIDERS = { "master", "music", "sfx", "ambience" }

local ORIGIN = vec3(0, 0, 0)

-- Effects: path(s), bus, volume and the mixer's anti-spam settings. `gap` is this
-- module's own minimum time between two plays of the event (for events with variants,
-- whose files the mixer counts separately).
local EVENTS = {
    strike = { paths = { "sounds/strike_1.wav", "sounds/strike_2.wav", "sounds/strike_3.wav" }, volume = 1.0, pitchVariation = 0.05, volumeVariation = 0.1, maxInstances = 3, gap = 0.06 },
    buy = { path = "sounds/buy.wav", volume = 0.9, pitchVariation = 0.015, cooldown = 0.045, maxInstances = 4 },
    buyBig = { path = "sounds/buy_big.wav", volume = 0.9, cooldown = 0.12, maxInstances = 2 },
    autoBuy = { path = "sounds/buy.wav", volume = 0.4, pitchVariation = 0.03, cooldown = 0.9, maxInstances = 4 },
    upgrade = { path = "sounds/upgrade.wav", volume = 0.9, cooldown = 0.08, maxInstances = 2 },
    milestone = { path = "sounds/milestone.wav", volume = 1.0, cooldown = 0.5, maxInstances = 2, priority = 160 },
    autoMilestone = { path = "sounds/milestone.wav", volume = 0.6, maxInstances = 2, gap = 8 },
    cantAfford = { path = "sounds/cant_afford.wav", volume = 0.8, cooldown = 0.15, maxInstances = 1 },
    dawn = { path = "sounds/dawn.wav", volume = 1.0, maxInstances = 1, priority = 200 },
    welcome = { path = "sounds/welcome.wav", volume = 0.9, maxInstances = 1, priority = 180 },
    tab = { path = "sounds/tab.wav", volume = 0.7, bus = "voice", cooldown = 0.05, maxInstances = 2 },
    preview = { path = "sounds/ui_hover.wav", volume = 0.8, cooldown = 0.12, maxInstances = 1 },
}
Sound.EVENTS = EVENTS

-- Pitch per lamp tier for the buy chime: up a major pentatonic, one step per tier.
local TIER_SEMITONES = { 0, 2, 4, 7, 9, 12, 14, 16 }

local lastPlay: { [string]: number } = {}
local lastVariant: { [string]: number } = {}
Sound.played = {} :: { [string]: number } -- plays per event (the selftest reads it)

local function copy(t)
    local out = {}
    for k, v in t do
        out[k] = v
    end
    return out
end

Sound.settings = copy(Sound.DEFAULTS)

-- Plays an event. `pitch` (default 1) multiplies the event's pitch. Returns the voice
-- id, or nil when nothing started (a cooldown, or no audio device).
function Sound.play(name: string, pitch: number?): number?
    local ev = EVENTS[name]
    if ev == nil then
        log.warn("lamplit: unknown sound event '" .. name .. "'")
        return nil
    end
    local now = time.now()
    if ev.gap and lastPlay[name] and now - lastPlay[name] < ev.gap then
        return nil
    end
    lastPlay[name] = now
    local path = ev.path
    if ev.paths then
        -- A random take, never the same one twice in a row.
        local n = #ev.paths
        local i = math.random(1, n)
        if n > 1 and i == lastVariant[name] then
            i = i % n + 1
        end
        lastVariant[name] = i
        path = ev.paths[i]
    end
    Sound.played[name] = (Sound.played[name] or 0) + 1
    return audio.play3D(path, ORIGIN, {
        spatial = false,
        bus = ev.bus or "sfx",
        volume = ev.volume or 1,
        pitch = pitch or 1,
        pitchVariation = ev.pitchVariation or 0,
        volumeVariation = ev.volumeVariation or 0,
        cooldown = ev.cooldown or 0,
        maxInstances = ev.maxInstances or 0,
        priority = ev.priority or 128,
        reverbSend = 0,
    })
end

-- The buy chime for lamp tier i (pitched up the scale with the tier): `big` for a big
-- purchase (Max, x100), `auto` for the auto-buyer (soft, at most about once a second).
function Sound.bought(i: number, big: boolean?, auto: boolean?)
    local pitch = 2 ^ ((TIER_SEMITONES[i] or 0) / 12)
    if auto then
        Sound.play("autoBuy", pitch)
    elseif big then
        Sound.play("buyBig", pitch)
    else
        Sound.play("buy", pitch)
    end
end

--------------------------------------------------------------------------- settings

local function level(v, default)
    if type(v) ~= "number" or v ~= v then
        return default
    end
    return math.clamp(v, 0, 1)
end

-- A settings table -> save value.
function Sound.encode(s): any
    return { version = Sound.VERSION, master = s.master, music = s.music, sfx = s.sfx, ambience = s.ambience, muted = s.muted }
end

-- A save value (or nil) -> settings: unknown or broken fields fall back to the defaults.
function Sound.decode(t): any
    local s = copy(Sound.DEFAULTS)
    if type(t) ~= "table" then
        return s
    end
    for _, k in Sound.SLIDERS do
        s[k] = level(t[k], Sound.DEFAULTS[k])
    end
    if type(t.muted) == "boolean" then
        s.muted = t.muted
    end
    return s
end

-- Slider position -> bus gain.
function Sound.gain(v: number): number
    return v * v
end

-- Puts the settings on the mixer's buses.
function Sound.apply()
    local s = Sound.settings
    audio.setBusVolume("master", Sound.gain(s.master))
    audio.setBusVolume("music", Sound.gain(s.music))
    audio.setBusVolume("ambience", Sound.gain(s.ambience))
    audio.setBusVolume("sfx", Sound.gain(s.sfx))
    audio.setBusVolume("voice", Sound.gain(s.sfx)) -- the UI's bus
    audio.setBusMuted("master", s.muted)
end

-- Changes one setting: applied at once and kept in the save globals (written with the
-- next save: autosave, Save now, quit).
function Sound.set(key: string, value: any)
    if key == "muted" then
        Sound.settings.muted = value == true
    elseif Sound.DEFAULTS[key] ~= nil then
        Sound.settings[key] = level(value, Sound.DEFAULTS[key])
    else
        error("unknown sound setting '" .. tostring(key) .. "'")
    end
    save.set(Sound.KEY, Sound.encode(Sound.settings))
    Sound.apply()
end

-- Reads the settings from the save globals (at start, and after a save was loaded,
-- which replaced the globals) and applies them; a save without them gets the defaults.
function Sound.load()
    Sound.settings = Sound.decode(save.get(Sound.KEY, nil))
    save.set(Sound.KEY, Sound.encode(Sound.settings))
    Sound.apply()
end

return Sound
