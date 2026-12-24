#include "Soundscape.h"
#include "Gantry.h"
#include "Locker.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace wl {

namespace {

constexpr float kFade = 0.25f;
constexpr float kPausedAmbience = 0.35f; // share of the ambience left under a page
constexpr float kRoofEvery = 0.2f;       // seconds between two looks up; two that agree count
constexpr float kRoofHeight = 10.0f;     // metres over your head: more is a sky
constexpr float kLowHealth = 0.30f;      // share of full health where the heart starts
constexpr float kWinchLasts = 1.92f;      // seconds, line_winch
constexpr float kHandsPerMetre = 5.0f / 3.14159265f; // on a line, as PlayerModel moves them
constexpr float kTalkApart = 2.5f;       // seconds between two machines talking, so that they take turns

// What a machine sounds like while it moves about. `full` is the speed (m/s) of its highest pitch.
struct Drive {
    const char *loop, *talk; // `talk`: what it says to itself on its round
    float full, still;       // `still`: volume when it stands
    float pitch = 1.0f;
};
const Drive* driveFor(RobotKind k) {
    static const Drive drover{"drover_drive", "drover_talk", 6.0f, 0.40f}, lark{"lark_fly", "lark_talk", 9.0f, 0.85f}, picker{"picker_run", "picker_talk", 6.0f, 0.15f},
        bulwark{"bulwark_drive", "bulwark_talk", 7.0f, 0.45f}, locker{"locker_drive", "locker_talk", 2.5f, 0.45f}, gantry{"gantry_idle", nullptr, 2.0f, 0.75f};
    // PLACEHOLDERS: the second set borrows the loops of the first, higher or lower, until it has its own.
    static const Drive skua{"lark_fly", "lark_talk", 8.0f, 0.90f, 0.80f}, rookery{"lark_fly", "lark_talk", 5.0f, 0.92f, 0.62f}, lurcher{"picker_run", "picker_talk", 7.0f, 0.10f, 0.86f}, mantlet{"bulwark_drive", "bulwark_talk", 2.0f, 0.45f, 1.15f},
        bailiff{"gantry_idle", "drover_talk", 2.4f, 0.55f, 1.25f}, heron{"lark_fly", "lark_talk", 11.0f, 0.0f, 0.95f}, gannet{"lark_fly", "lark_talk", 13.0f, 0.8f, 0.52f}, urchin{"locker_drive", "locker_talk", 9.0f, 0.12f, 1.2f}, conger{"drover_drive", "drover_talk", 6.0f, 0.2f, 0.7f};
    switch (k) {
    case RobotKind::Drover: return &drover;
    case RobotKind::Lark: return &lark;
    case RobotKind::Picker: return &picker;
    case RobotKind::Bulwark: return &bulwark;
    case RobotKind::Locker: return &locker;
    case RobotKind::Gantry: return &gantry;
    case RobotKind::Skua: return &skua;
    case RobotKind::Rookery: return &rookery;
    case RobotKind::Lurcher: return &lurcher;
    case RobotKind::Mantlet: return &mantlet;
    case RobotKind::Bailiff: return &bailiff;
    case RobotKind::Heron: return &heron;
    case RobotKind::Gannet: return &gannet;
    case RobotKind::Urchin: return &urchin;
    case RobotKind::Conger: return &conger;
    default: return nullptr; // targets
    }
}

// High Staithe's word on a machine, the first time one is hostile.
const char* warningFor(RobotKind k) {
    switch (k) {
    case RobotKind::Drover: return "radio_drover";
    case RobotKind::Lark: return "radio_lark";
    case RobotKind::Bulwark: return "radio_bulwark";
    case RobotKind::Gantry: return "radio_gantry";
    default: return nullptr;
    }
}

} // namespace

bool Soundscape::load(const std::string& folder, std::string* error, JobSystem* jobs) {
    if (!m_bank.load(folder, error)) return false;
    m_bank.useWorkers(jobs);
    // The yard's own sounds now; the rest waits in the catalogue for the mechanics that want it.
    m_bank.prepare({"drover_drive", "lark_fly", "picker_run", "bulwark_drive", "locker_drive", "locker_reload", "drover_louvre_open", "drover_louvre_shut", "bulwark_vent", "shell_fall", "drover_talk",
                    "lark_talk", "picker_talk", "bulwark_talk", "locker_talk", "heart_low", "amb_flats_slack", "amb_wind_gust", "flats_creak", "flats_bird", "radio_open", "radio_close", "radio_lost", "radio_out_1", "radio_out_2",
                    "radio_out_3", "radio_drover", "radio_lark", "radio_bulwark", "radio_gantry", "gantry_idle", "gantry_beam", "radio_hurt", "line_winch", "line_grab", "zip_ride", "music_walk_out"});
    if (jobs) m_bank.prepare(m_bank.wanted()); // else the first shot of every kind stops the game to read a file
    return true;
}

void Soundscape::setVolume(float v) {
    m_volume = v;
    m_radio.setVolume(v);
}

VoiceId Soundscape::once(Audio& audio, const std::string& name, const vec3& at, float level) {
    const SoundGroup& g = m_bank.group(name);
    if (g.empty() || m_volume <= 0.0f) return kNoVoice;
    const SoundSpec* s = m_bank.find(name);
    PlayParams p;
    p.volume = s->volume * m_volume * level;
    p.pitchVariation = 0.04f;
    p.minDistance = s->nearest;
    p.maxDistance = s->farthest;
    p.occlusion = true;
    p.dopplerFactor = 0.0f;
    return audio.play3D(g, at, p);
}

void Soundscape::machinesSound(Audio& audio, const Sim& sim, float dt) {
    for (auto& [id, m] : m_machines) m.seen = false;
    m_talkIn -= dt;
    for (const auto& r : sim.robots()) {
        const Drive* drive = driveFor(r->kind());
        if (!drive || r->dead()) continue;
        const auto [it, fresh] = m_machines.try_emplace(r->id());
        Machine& m = it->second;
        m.seen = true;
        const vec3 at = r->position();
        const bool open = r->louvre() > 0.15f;
        const bool reloading = r->locker() && r->locker()->stage() == Locker::Stage::Reload; // its pods are empty: go
        if (fresh) m.last = at, m.open = open, m.reloading = reloading, m.talkIn = random(2.0f, 12.0f);
        const float now = dt > 0.0f ? std::min(glm::length(at - m.last) / dt, 15.0f) : m.speed;
        m.last = at;
        m.speed += (now - m.speed) * math::saturate(dt / 0.15f); // the simulation steps, the picture does not
        const float share = math::saturate(m.speed / drive->full);

        auto drives = [&](VoiceId& voice, const SoundSpec& s, float part, float air) {
            const float volume = s.volume * m_volume * part * math::lerp(drive->still, 1.0f, share);
            if (!audio.playing(voice))
                if (const SoundRef sound = m_bank.first(s.name)) {
                    PlayParams p;
                    p.loop = true;
                    p.priority = 140;
                    p.minDistance = s.nearest;
                    p.maxDistance = s.farthest;
                    p.airAbsorption = air;
                    p.occlusion = true;
                    p.dopplerFactor = 0.5f;
                    p.fadeIn = kFade;
                    p.volume = volume;
                    voice = audio.play3D(sound, at, p);
                }
            audio.setVoicePosition(voice, at);
            audio.setVoiceVolume(voice, volume);
            audio.setVoicePitch(voice, drive->pitch * math::lerp(0.88f, 1.14f, share));
        };
        if (const SoundSpec* s = m_bank.find(drive->loop)) {
            const SoundSpec* far = m_bank.find(s->far);
            const Versions v = far ? s->versions(glm::length(at - audio.listenerPosition())) : Versions{};
            drives(m.loop, *s, v.near, 1.0f);
            if (far) drives(m.far, *far, v.far, 0.15f);
        }

        // The radiator behind the louvre is the weak point: hearing it open is a cue to shoot.
        if (open != m.open) {
            if (r->kind() == RobotKind::Drover) once(audio, open ? "drover_louvre_open" : "drover_louvre_shut", at);
            if (r->kind() == RobotKind::Bulwark && open) once(audio, "bulwark_vent", at);
        }
        if (reloading && !m.reloading) once(audio, "locker_reload", at);
        m.reloading = reloading;
        if (r->gantry()) beamSounds(audio, *r, m);
        m.open = open;
        m.hostile = r->mood() == Mood::Hostile;

        // One that has not noticed you talks to itself: you hear what is behind the wall, and that it is calm.
        m.talkIn -= dt;
        if (drive->talk && r->mood() == Mood::Working && m.talkIn <= 0.0f && m_talkIn <= 0.0f) {
            once(audio, drive->talk, at);
            m.talkIn = random(7.0f, 16.0f);
            m_talkIn = kTalkApart;
        }
    }
    for (auto it = m_machines.begin(); it != m_machines.end();) {
        if (it->second.seen) {
            ++it;
        } else {
            audio.stop(it->second.loop, kFade);
            audio.stop(it->second.beam, kFade);
            audio.stop(it->second.far, kFade);
            it = m_machines.erase(it);
        }
    }
}

void Soundscape::beamSounds(Audio& audio, const Robot& r, Machine& m) {
    const SoundSpec* s = m_bank.find("gantry_beam");
    if (!r.gantry()->burns() || !s) {
        if (m.beam != kNoVoice) audio.stop(m.beam, 0.15f);
        m.beam = kNoVoice;
        return;
    }
    const vec3 at = r.gantry()->beamEnd();
    if (!audio.playing(m.beam))
        if (const SoundRef sound = m_bank.first("gantry_beam")) {
            PlayParams p;
            p.loop = true;
            p.priority = 235;
            p.minDistance = s->nearest;
            p.maxDistance = s->farthest;
            p.dopplerFactor = 0.0f;
            p.fadeIn = 0.05f;
            p.volume = s->volume * m_volume;
            m.beam = audio.play3D(sound, at, p);
        }
    audio.setVoicePosition(m.beam, at);
}

void Soundscape::shellsFall(Audio& audio, const Sim& sim) {
    std::vector<vec3> now;
    for (const Shell& s : sim.shells()) {
        now.push_back(s.to);
        if (std::find(m_falling.begin(), m_falling.end(), s.to) == m_falling.end()) once(audio, "shell_fall", s.to);
    }
    m_falling = std::move(now);
}

void Soundscape::own(Audio& audio, Own& o, const char* name, float target, float rate, float dt) {
    o.level += math::clamp(target - o.level, -rate * dt, rate * dt);
    const SoundSpec* s = m_bank.find(name);
    if (!s) return;
    if (o.level <= 0.001f) {
        if (o.loop != kNoVoice) audio.stop(o.loop, 0.1f);
        o.loop = kNoVoice;
        return;
    }
    if (!audio.playing(o.loop))
        if (const SoundRef sound = m_bank.first(name)) {
            PlayParams p;
            p.volume = s->volume * m_volume * o.level;
            p.loop = true;
            p.spatial = false;
            p.priority = 200;
            o.loop = audio.play(sound, p);
        }
    audio.setVoiceVolume(o.loop, s->volume * m_volume * o.level);
}

void Soundscape::body(Audio& audio, const Sim& sim, float dt) {
    const Tuning& t = sim.tuning();
    const float health = sim.health() / std::max(t.health.health, 1.0f);
    const float heart = !sim.alive() ? 0.0f : math::saturate(1.0f - health / kLowHealth) * 0.6f + (health < kLowHealth ? 0.4f : 0.0f);
    own(audio, m_heart, "heart_low", heart, 1.5f, dt);
    line(audio, sim, dt);
}

// The winch while it pulls, which can stop at any moment, and the trolley as fast as it runs.
void Soundscape::line(Audio& audio, const Sim& sim, float dt) {
    const LineGun& gun = sim.line();
    if (gun.pulling() && !m_winches) m_winch = once(audio, "line_winch", sim.hands().grip);
    else if (!gun.pulling() && m_winches) audio.stop(m_winch, 0.08f), m_winch = kNoVoice;
    m_winches = gun.pulling();
    if (m_winches && audio.playing(m_winch)) { // it lasts as long as the pull, and its note goes up as the plate gives
        audio.setVoicePosition(m_winch, sim.hands().grip);
        audio.setVoicePitch(m_winch, kWinchLasts / std::max(sim.tuning().lineGun.winchTime, 0.5f) * (0.88f + 0.24f * gun.pulled()));
    }
    const LineGun::Ride* ride = gun.riding();
    const bool slides = ride && ride->slides;
    const float fast = slides ? math::saturate(ride->speed / std::max(sim.tuning().lineGun.slideSpeed, 0.1f)) : 0.0f;
    own(audio, m_trolley, "zip_ride", fast, slides ? 2.0f : 6.0f, dt);
    if (slides && audio.playing(m_trolley.loop)) audio.setVoicePitch(m_trolley.loop, 0.70f + 0.42f * fast);
    // One hand after the other: each time one takes hold.
    const int grabs = ride && !slides && ride->speed > 0.05f ? static_cast<int>(std::floor(ride->at * kHandsPerMetre)) : m_grabs;
    if (grabs != m_grabs) once(audio, "line_grab", gun.lines()[static_cast<size_t>(ride->line)].at(ride->at));
    m_grabs = grabs;
}

vec3 Soundscape::placeOf(const Point& p, const vec3& feet) {
    const float turn = random(0.0f, math::kTau), far = random(p.nearest, p.farthest);
    vec2 way(std::cos(turn), std::sin(turn));
    float metres = far;
    if (p.toward) {
        const vec2 there(p.toward->x - feet.x, p.toward->z - feet.z);
        const float all = glm::length(there);
        if (all > 0.1f) way = there / all, metres = std::min(far, all);
    }
    vec3 at = feet + vec3(way.x * metres, p.height, way.y * metres);
    if (p.room) at = glm::clamp(at, p.room->min, p.room->max);
    return at;
}

void Soundscape::points(Audio& audio, const vec3& feet, float dt) {
    static const std::vector<Point> yard{{"amb_wind_gust", 14.0f, 32.0f, 18.0f, 35.0f}, {"flats_creak", 27.0f, 66.0f, 18.0f, 35.0f}, {"flats_bird", 40.0f, 100.0f, 18.0f, 35.0f}};
    static const std::vector<Point> none;
    for (const Point& p : m_points ? *m_points : m_indoors ? none : yard) { // what is not named waits
        const auto [it, fresh] = m_waits.try_emplace(p.name);
        Wait& w = it->second;
        if (fresh) w = {random(0.3f, 1.0f), random(0.0f, 1.0f)};
        w.left -= dt / std::max(math::lerp(p.least, p.most, w.share), 0.1f);
        if (w.left > 0.0f) continue;
        w = {1.0f, random(0.0f, 1.0f)};
        const vec3 at = placeOf(p, feet);
        pointed.emplace_back(p.name, at);
        once(audio, p.name, at, p.level);
    }
}

void Soundscape::chatter(const Sim& sim) {
    if (std::exchange(m_started, false) && m_greets) {
        static const char* const hellos[] = {"radio_out_1", "radio_out_2", "radio_out_3"};
        m_radio.sayOnce(hellos[static_cast<size_t>(random(0.0f, 2.999f))]);
    }
    for (const auto& r : sim.robots()) {
        const char* line = warningFor(r->kind());
        const auto it = m_machines.find(r->id());
        if (line && it != m_machines.end() && it->second.hostile) m_radio.sayOnce(line);
    }
    if (sim.alive() && sim.health() < kLowHealth * sim.tuning().health.health && sim.bandages() > 0) m_radio.sayOnce("radio_hurt");
}

void Soundscape::quiet(Audio& audio) {
    for (auto& [id, m] : m_machines) audio.stop(m.loop, kFade), audio.stop(m.far, kFade), audio.stop(m.beam, kFade);
    m_machines.clear();
    if (m_winches) audio.stop(m_winch, kFade);
    m_winches = false;
    for (Own* o : {&m_heart, &m_trolley}) {
        audio.stop(o->loop, kFade);
        *o = {};
    }
    m_falling.clear();
}

void Soundscape::quietLoops(Audio& audio) {
    for (auto& [key, l] : m_loopsNow) audio.stop(l.loop, kFade);
    m_loopsNow.clear();
}

void Soundscape::arrive(Audio& audio) {
    quiet(audio);
    quietLoops(audio);
    m_radio.silence(audio);
    m_started = true;
}

void Soundscape::stop(Audio& audio) {
    quiet(audio);
    quietLoops(audio);
    m_radio.silence(audio);
    audio.stopMusic(kFade);
    m_playing.clear();
    for (auto& [name, bed] : m_beds) audio.stop(bed.loop, kFade);
    m_beds.clear();
}

float Soundscape::air(const std::string& name) const {
    const auto it = m_beds.find(name);
    return it == m_beds.end() ? 0.0f : it->second.level;
}

VoiceId Soundscape::loop(const std::string& key) const {
    const auto it = m_loopsNow.find(key);
    return it == m_loopsNow.end() ? kNoVoice : it->second.loop;
}

void Soundscape::airSound(Audio& audio, Place place, float dt) {
    const float share = place == Place::Paused || place == Place::Over ? kPausedAmbience : 1.0f;
    m_airShare += math::clamp(share - m_airShare, -2.5f * dt, 2.5f * dt);
    for (const Air& a : m_air)
        if (a.level > 0.0f && m_bank.find(a.name)) m_beds.try_emplace(a.name);
    const float step = dt / std::max(m_airTime, 0.05f);
    for (auto it = m_beds.begin(); it != m_beds.end();) {
        const std::string& name = it->first;
        Own& bed = it->second;
        const auto wanted = std::find_if(m_air.begin(), m_air.end(), [&](const Air& a) { return name == a.name; });
        const float target = wanted == m_air.end() ? 0.0f : math::saturate(wanted->level);
        bed.level += math::clamp(target - bed.level, -step, step);
        if (bed.level <= 0.0f && target <= 0.0f) {
            audio.stop(bed.loop, 0.1f);
            it = m_beds.erase(it);
            continue;
        }
        // Along a sine, so that one going and one coming are together as loud as either.
        const float volume = m_bank.find(name)->volume * m_volume * m_airShare * std::sin(bed.level * 0.5f * math::kPi);
        if (!audio.playing(bed.loop))
            if (const SoundRef sound = m_bank.first(name)) {
                PlayParams p;
                p.volume = volume;
                p.bus = Bus::Ambience;
                p.loop = true;
                p.spatial = false;
                p.priority = 250;
                p.reverbSend = 0.0f; // the room is in the recording
                bed.loop = audio.play(sound, p);
            }
        audio.setVoiceVolume(bed.loop, volume);
        ++it;
    }
}

void Soundscape::loopsSound(Audio& audio, float dt) {
    for (const Loop& l : m_loops) {
        const SoundSpec* s = m_bank.find(l.name);
        if (!s || l.level <= 0.0f) continue;
        Own& o = m_loopsNow[l.key];
        o.level += math::clamp(l.level - o.level, -2.0f * dt, 2.0f * dt);
        if (!audio.playing(o.loop))
            if (const SoundRef sound = m_bank.first(l.name)) {
                PlayParams p;
                p.volume = s->volume * m_volume * o.level;
                p.loop = true;
                p.priority = 150;
                p.minDistance = s->nearest;
                p.maxDistance = s->farthest;
                p.occlusion = true;
                p.dopplerFactor = 0.0f;
                o.loop = audio.play3D(sound, l.at, p);
            }
        audio.setVoicePosition(o.loop, l.at);
        audio.setVoiceVolume(o.loop, s->volume * m_volume * o.level);
    }
    std::erase_if(m_loopsNow, [&](const auto& now) {
        if (std::any_of(m_loops.begin(), m_loops.end(), [&](const Loop& l) { return l.key == now.first && l.level > 0.0f; })) return false;
        audio.stop(now.second.loop, kFade);
        return true;
    });
}

void Soundscape::musicSound(Audio& audio, Place place) {
    const std::string wanted = m_track ? *m_track : place == Place::Menu && m_menuMusic ? "music_walk_out" : "";
    const SoundSpec* s = m_bank.find(wanted);
    const float volume = s ? s->volume * m_volume : 0.0f;
    if (wanted != m_playing) {
        const SoundRef next = s ? m_bank.first(wanted) : nullptr;
        if (next) audio.crossfadeMusic(next, volume, m_musicOut, 3.0f);
        else audio.stopMusic(m_musicOut);
        m_playing = wanted;
    } else if (s && volume != m_theme) {
        audio.fadeMusicTo(volume, 0.3f);
    }
    m_theme = volume;
}

void Soundscape::roof(const Sim& sim, float dt) {
    m_roofIn -= dt;
    if (m_roofIn > 0.0f) return;
    m_roofIn = kRoofEvery;
    const bool now = static_cast<bool>(sim.physics().raycast(Ray{sim.motor().feet() + vec3(0.0f, 1.5f, 0.0f), math::kUp}, kRoofHeight, kLayerWorld));
    if (now == m_roofWas) m_indoors = now; // a beam or the edge of a door is not a room
    m_roofWas = now;
}

void Soundscape::update(Audio& audio, const Sim& sim, Place place, float dt) {
    airSound(audio, place, dt);
    musicSound(audio, place);
    if (place == Place::Playing) {
        roof(sim, dt);
        machinesSound(audio, sim, dt);
        shellsFall(audio, sim);
        body(audio, sim, dt);
        points(audio, sim.motor().feet(), dt);
        chatter(sim);
    } else if (m_place == Place::Playing) {
        quiet(audio); // the machines come back with the game
    }
    if (place == Place::Playing || place == Place::Over) loopsSound(audio, dt);
    else quietLoops(audio);
    if (place == Place::Menu && m_place != Place::Menu) m_radio.silence(audio);
    m_radio.update(audio, m_bank, place == Place::Playing || place == Place::Over ? dt : 0.0f);
    m_place = place;
}

} // namespace wl
