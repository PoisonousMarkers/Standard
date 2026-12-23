#include "Soundscape.h"
#include "Gantry.h"
#include <algorithm>

namespace wl {

namespace {

constexpr float kFade = 0.25f;
constexpr float kPausedAmbience = 0.35f; // share of the ambience left under the pause menu
constexpr float kLowHealth = 0.30f;      // share of full health where the heart starts
constexpr float kLowBreath = 0.20f;      // share of full stamina where breathing is heard

// What a machine sounds like while it moves about. `full` is the speed (m/s) of its highest pitch.
struct Drive {
    const char* loop;
    float full, still; // `still`: volume when it stands
};
const Drive* driveFor(RobotKind k) {
    static const Drive drover{"drover_drive", 6.0f, 0.40f}, lark{"lark_fly", 9.0f, 0.85f}, picker{"picker_run", 6.0f, 0.15f}, bulwark{"bulwark_drive", 7.0f, 0.45f}, gantry{"gantry_idle", 2.0f, 0.75f};
    switch (k) {
    case RobotKind::Drover: return &drover;
    case RobotKind::Lark: return &lark;
    case RobotKind::Picker: return &picker;
    case RobotKind::Bulwark: return &bulwark;
    case RobotKind::Gantry: return &gantry;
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

bool Soundscape::load(const std::string& folder, std::string* error) {
    if (!m_bank.load(folder, error)) return false;
    // The yard's own sounds now; the rest waits in the catalogue for the mechanics that want it.
    m_bank.prepare({"drover_drive", "lark_fly", "picker_run", "bulwark_drive", "drover_louvre_open", "drover_louvre_shut", "bulwark_vent", "shell_fall", "breath_tired",
                    "heart_low", "amb_flats_slack", "amb_wind_gust", "flats_creak", "flats_bird", "radio_open", "radio_close", "radio_lost", "radio_out_1", "radio_out_2",
                    "radio_out_3", "radio_drover", "radio_lark", "radio_bulwark", "radio_gantry", "gantry_idle", "gantry_beam", "radio_hurt", "music_walk_out"});
    return true;
}

void Soundscape::setVolume(float v) {
    m_volume = v;
    m_radio.setVolume(v);
}

VoiceId Soundscape::once(Audio& audio, const std::string& name, const vec3& at) {
    const SoundGroup& g = m_bank.group(name);
    if (g.empty() || m_volume <= 0.0f) return kNoVoice;
    const SoundSpec* s = m_bank.find(name);
    PlayParams p;
    p.volume = s->volume * m_volume;
    p.pitchVariation = 0.04f;
    p.minDistance = s->nearest;
    p.maxDistance = s->farthest;
    p.occlusion = true;
    p.dopplerFactor = 0.0f;
    return audio.play3D(g, at, p);
}

void Soundscape::machinesSound(Audio& audio, const Sim& sim, float dt) {
    for (auto& [id, m] : m_machines) m.seen = false;
    for (const auto& r : sim.robots()) {
        const Drive* drive = driveFor(r->kind());
        if (!drive || r->dead()) continue;
        const auto [it, fresh] = m_machines.try_emplace(r->id());
        Machine& m = it->second;
        m.seen = true;
        const vec3 at = r->position();
        const bool open = r->louvre() > 0.15f;
        if (fresh) m.last = at, m.open = open;
        const float now = dt > 0.0f ? std::min(glm::length(at - m.last) / dt, 15.0f) : m.speed;
        m.last = at;
        m.speed += (now - m.speed) * math::saturate(dt / 0.15f); // the simulation steps, the picture does not
        const float share = math::saturate(m.speed / drive->full);

        const SoundSpec* s = m_bank.find(drive->loop);
        if (s && !audio.playing(m.loop))
            if (const SoundRef sound = m_bank.first(drive->loop)) {
                PlayParams p;
                p.loop = true;
                p.priority = 140;
                p.minDistance = s->nearest;
                p.maxDistance = s->farthest;
                p.occlusion = true;
                p.dopplerFactor = 0.5f;
                p.fadeIn = kFade;
                p.volume = s->volume * m_volume * drive->still;
                m.loop = audio.play3D(sound, at, p);
            }
        if (s) {
            audio.setVoicePosition(m.loop, at);
            audio.setVoiceVolume(m.loop, s->volume * m_volume * math::lerp(drive->still, 1.0f, share));
            audio.setVoicePitch(m.loop, math::lerp(0.88f, 1.14f, share));
        }

        // The radiator behind the louvre is the weak point: hearing it open is a cue to shoot.
        if (open != m.open) {
            if (r->kind() == RobotKind::Drover) once(audio, open ? "drover_louvre_open" : "drover_louvre_shut", at);
            if (r->kind() == RobotKind::Bulwark && open) once(audio, "bulwark_vent", at);
        }
        if (r->gantry()) beamSounds(audio, *r, m);
        m.open = open;
        m.hostile = r->mood() == Mood::Hostile;
    }
    for (auto it = m_machines.begin(); it != m_machines.end();) {
        if (it->second.seen) {
            ++it;
        } else {
            audio.stop(it->second.loop, kFade);
            audio.stop(it->second.beam, kFade);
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
    const float stamina = sim.motor().stamina() / std::max(t.move.staminaMax, 0.01f);
    const float health = sim.health() / std::max(t.health.health, 1.0f);
    const float breath = !sim.alive() ? 0.0f : sim.motor().exhausted() ? 1.0f : math::saturate(1.0f - stamina / kLowBreath) * 0.6f;
    const float heart = !sim.alive() ? 0.0f : math::saturate(1.0f - health / kLowHealth) * 0.6f + (health < kLowHealth ? 0.4f : 0.0f);
    own(audio, m_breath, "breath_tired", breath, breath > m_breath.level ? 2.0f : 0.5f, dt); // comes quickly, goes slowly
    own(audio, m_heart, "heart_low", heart, 1.5f, dt);
}

void Soundscape::flats(Audio& audio, const Sim& sim, float dt) {
    m_nextGust -= dt;
    m_nextDetail -= dt;
    if (m_nextGust > 0.0f && m_nextDetail > 0.0f) return;
    // Somewhere around you, far enough off that you don't look for it.
    const float a = random(0.0f, math::kTau), d = random(18.0f, 35.0f);
    const vec3 at = sim.motor().feet() + vec3(std::cos(a) * d, 4.0f, std::sin(a) * d);
    if (m_nextGust <= 0.0f) {
        once(audio, "amb_wind_gust", at);
        m_nextGust = random(14.0f, 32.0f);
    }
    if (m_nextDetail <= 0.0f) {
        once(audio, random(0.0f, 1.0f) < 0.6f ? "flats_creak" : "flats_bird", at);
        m_nextDetail = random(16.0f, 40.0f);
    }
}

void Soundscape::chatter(const Sim& sim) {
    if (m_started) {
        static const char* const hellos[] = {"radio_out_1", "radio_out_2", "radio_out_3"};
        m_radio.sayOnce(hellos[static_cast<size_t>(random(0.0f, 2.999f))]);
        m_started = false;
    }
    for (const auto& r : sim.robots()) {
        const char* line = warningFor(r->kind());
        const auto it = m_machines.find(r->id());
        if (line && it != m_machines.end() && it->second.hostile) m_radio.sayOnce(line);
    }
    if (sim.alive() && sim.health() < kLowHealth * sim.tuning().health.health && sim.bandages() > 0) m_radio.sayOnce("radio_hurt");
}

void Soundscape::quiet(Audio& audio) {
    for (auto& [id, m] : m_machines) audio.stop(m.loop, kFade), audio.stop(m.beam, kFade);
    m_machines.clear();
    for (Own* o : {&m_breath, &m_heart}) {
        audio.stop(o->loop, kFade);
        *o = {};
    }
    m_falling.clear();
}

void Soundscape::arrive(Audio& audio) {
    quiet(audio);
    m_radio.silence(audio);
    m_started = true;
}

void Soundscape::stop(Audio& audio) {
    quiet(audio);
    m_radio.silence(audio);
    audio.stopMusic(kFade);
    audio.stopAmbience(kFade);
}

void Soundscape::update(Audio& audio, const Sim& sim, Place place, float dt) {
    // The bed under everything, and the theme: on the menu only, because a raid has no music.
    const SoundSpec* air = m_bank.find("amb_flats_slack");
    const float bed = air ? air->volume * m_volume * (place == Place::Paused ? kPausedAmbience : 1.0f) : 0.0f;
    if (air && !audio.ambiencePlaying()) {
        if (const SoundRef s = m_bank.first("amb_flats_slack")) audio.playAmbience(s, bed, 2.0f);
    } else if (air && bed != m_bed) {
        audio.fadeAmbienceTo(bed, 0.3f);
    }
    m_bed = bed;
    const SoundSpec* theme = m_bank.find("music_walk_out");
    if (theme && place == Place::Menu && m_menuMusic) {
        const float wanted = theme->volume * m_volume;
        if (!audio.musicPlaying()) {
            if (const SoundRef s = m_bank.first("music_walk_out")) audio.playMusic(s, wanted, 3.0f);
        } else if (wanted != m_theme) {
            audio.fadeMusicTo(wanted, 0.3f);
        }
        m_theme = wanted;
    } else if (m_place == Place::Menu && place != Place::Menu) {
        audio.stopMusic(1.5f);
    }

    if (place == Place::Playing) {
        machinesSound(audio, sim, dt);
        shellsFall(audio, sim);
        body(audio, sim, dt);
        flats(audio, sim, dt);
        chatter(sim);
    } else if (m_place == Place::Playing) {
        quiet(audio); // the machines come back with the game
        if (place == Place::Menu) m_radio.silence(audio);
    }
    m_radio.update(audio, m_bank, place == Place::Playing ? dt : 0.0f);
    m_place = place;
}

} // namespace wl
