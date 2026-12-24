#include "RaidSounds.h"
#include <algorithm>

namespace wl {

namespace {

enum { Causeway, Lightship, Pumphouse, Ponds, Halls, Keelyard, Outfall };
const RaidSite& site(size_t i) { return RaidGround::sites()[i]; }

constexpr size_t kGoodReturnStacks = 4;   // stacks you did not set out with: this many and the band plays

// PLACEHOLDERS, the rest of this block: the design has the horns and the radio's reach, and no numbers for them.
constexpr float kHeavyPack = 0.7f;        // share of what the pack is made for, when the boatman says something
constexpr float kThemeLongest = 90.0f;    // seconds the walk-out theme goes on when you stay on the Causeway
constexpr float kMachineSeen = 60.0f;     // metres a machine in sight ends it from
constexpr float kChatLeast = 80.0f, kChatMost = 170.0f; // seconds between two lines of small talk
constexpr float kSpeakerNear = 13.0f, kSpeakerHigh = 2.8f, kBetweenLogs = 45.0f; // m, m over the ground, s
constexpr float kCaseNear = 10.0f;        // metres to a sealed case, for the radio's word on them
constexpr float kBoatFrom = 90.0f;        // metres out to sea where a boat is first heard
constexpr float kSkipGoes = 6.0f, kBoatGoes = 14.0f; // seconds they are heard leaving

constexpr float kOverTheEdge = 12.0f;     // metres past a site where its air is gone
constexpr float kWaterNear = 0.45f, kWaterClear = 1.5f, kWaterWait = 20.0f; // m under your feet, m, s
constexpr float kMusicOut = 4.0f;         // seconds

// Past Pumphouse Nine the radio does not reach you. A line about it that is still being said gets some way further.
constexpr float kBackIn = 4.0f, kLineReaches = 28.0f; // metres
float edge() { return site(Pumphouse).to; }

// Each place's own air, and how much of it there is out of doors.
struct Bed {
    size_t site;
    const char* name;
    float open;
};
constexpr Bed kBeds[] = {{Lightship, "amb_lightship", 0.8f}, {Pumphouse, "amb_pumphouse", 0.4f}, {Halls, "amb_cable_halls", 0.4f}, {Keelyard, "amb_keelyard", 0.8f}, {Outfall, "amb_outfall", 0.6f}};

constexpr const char* kOut[] = {"radio_out_1", "radio_out_2", "radio_out_3"};
constexpr const char* kEdge[] = {"radio_edge_1", "radio_edge_2"};
constexpr const char* kBack[] = {"radio_back_1", "radio_back_2"};
constexpr const char* kChat[] = {"radio_chat_1", "radio_chat_2", "radio_chat_3", "radio_chat_4"};
struct Barrage { const char *horn, *line; };
constexpr Barrage kHorns[] = {{"horn_1300", "radio_horn_1300"}, {"horn_2000", "radio_horn_2000"}, {"horn_2400", "radio_horn_2400"}}; // the clock of a raid on Fair Tide

bool rising(Phase p) { return p == Phase::Flood || p == Phase::LastWater; }

bool calm(const RaidGame& game) {
    return std::none_of(game.sim().robots().begin(), game.sim().robots().end(), [](const auto& r) { return !r->dead() && r->mood() == Mood::Hostile; });
}

// Where the boat is on its way in, 0, to the place it stops at, 1.
vec3 boatAt(const Raid& raid, size_t exit, float share) {
    const vec3 there = raid.afloat(raid.place(exit).board);
    const vec3 sea{there.x - 12.0f, there.y, std::max(there.z - kBoatFrom, RaidGround::kBarrage)};
    return math::lerp(sea, there, math::saturate(share));
}

} // namespace

// --- Rules --------------------------------------------------------------------------------------

std::vector<Soundscape::Air> RaidSounds::airAt(const vec3& feet, const vec3& eye, float water, Phase phase, bool indoors) {
    std::vector<Soundscape::Air> out;
    float own = 0.0f;
    for (const Bed& b : kBeds) {
        const RaidSite& s = site(b.site);
        const float outside = std::max({feet.z - s.from, s.to - feet.z, 0.0f});
        const float level = math::saturate(1.0f - outside / kOverTheEdge) * (indoors ? 1.0f : b.open);
        if (level <= 0.0f) continue;
        out.push_back({b.name, level});
        own = std::max(own, level);
    }
    // The flats are under all of it, fainter through a roof.
    const float flats = (1.0f - 0.6f * own) * (indoors ? 0.45f : 1.0f);
    if (phase == Phase::Ebb) out.push_back({"amb_flats_ebb", flats});
    else if (phase == Phase::Slack) out.push_back({"amb_flats_slack", flats});
    else {
        const float toBarrage = math::saturate(-feet.z / -RaidGround::kBarrage);
        out.push_back({"amb_flats_slack", 0.3f * flats});
        out.push_back({"amb_flood_roar", (0.5f + 0.5f * toBarrage) * flats});
        const float above = math::saturate((feet.y - water - 0.5f) / 4.0f); // the sea's edge comes up the slope to you
        out.push_back({"amb_flood_near", (1.0f - above) * (indoors ? 0.5f : 1.0f)});
    }
    if (eye.y < water - 0.05f) {
        for (Soundscape::Air& a : out) a.level *= 0.1f;
        out.push_back({"amb_underwater", 1.0f});
    }
    return out;
}

bool RaidSounds::goodReturn(const Things& home) {
    return static_cast<size_t>(std::count_if(home.begin(), home.end(), [](const Thing& t) { return t.stack.found() > 0; })) >= kGoodReturnStacks;
}

vec3 RaidSounds::Speaker::position() const { return {at.x, RaidGround::sites()[site].height + kSpeakerHigh, at.y}; }

// PLACEHOLDER: the design says nothing about where they hang. Each one is where its text fits.
const std::vector<RaidSounds::Speaker>& RaidSounds::speakers() {
    using When = Speaker::When;
    static const std::vector<Speaker> all{
        {"log_notice", Causeway, {4.0f, -45.0f}},                    // "Please plan your exit": the last of the road
        {"log_inventory_3", Lightship, {-12.0f, -84.5f}},            // one boat, a child's: in the hold
        {"log_tide", Lightship, {10.0f, -76.0f}, When::Flood},       // "Water at hull"
        {"log_inventory_1", Pumphouse, {0.0f, -146.0f}},             // one pump valve: the pump hall
        {"log_inventory_2", Ponds, {18.0f, -218.0f}},                // one bicycle: the hut
        {"log_patrol", Ponds, {-10.0f, -207.0f}, When::Slack},       // "Tide, low. Patrol resumed": where the Pickers walk
        {"log_intruder", Halls, {0.0f, -250.0f}},                    // "Person detected": in the first hall
        {"log_author", Halls, {1.0f, -282.0f}},                      // the list again: in the second
        {"log_repair", Keelyard, {-12.0f, -332.0f}},                 // "Unit returned to dock"
        {"log_company", Outfall, {-10.0f, -404.0f}}};                // to head office: the last place there is
    return all;
}

std::vector<std::string> RaidSounds::names() {
    std::vector<std::string> all{"amb_flats_slack", "amb_flats_ebb", "amb_squall", "amb_flood_near", "amb_flood_roar", "amb_underwater", "water_rise", "sea_down", "skip_call", "skip_winch", "skip_arrive",
                                 "buoy_bell", "boat_engine", "boat_arrive", "boat_come", "boat_wait", "boat_heavy", "boat_last", "boat_away", "hatch_open", "hatch_close", "gate_walk", "pack_open",
                                 "ui_deny", "tail_indoor", "radio_ebb_ponds", "radio_ebb_outfall", "radio_slack", "radio_case", "radio_home_good", "radio_home_plain", "radio_home_empty",
                                 "radio_home_lost", "music_walk_out", "music_band"};
    for (const Bed& b : kBeds) all.push_back(b.name);
    for (const Barrage& h : kHorns) all.insert(all.end(), {h.horn, h.line});
    for (const Speaker& s : speakers()) all.push_back(s.line);
    for (const char* n : kOut) all.push_back(n);
    for (const char* n : kEdge) all.push_back(n);
    for (const char* n : kBack) all.push_back(n);
    for (const char* n : kChat) all.push_back(n);
    return all;
}

// --- One-shots ----------------------------------------------------------------------------------

float RaidSounds::lasts(Soundscape& scape, const std::string& name) {
    const SoundRef s = scape.bank().first(name);
    return s ? s->durationSeconds() : 0.0f;
}

VoiceId RaidSounds::play(Audio& audio, Soundscape& scape, const std::string& name, const vec3& at, How how) {
    played.push_back(name);
    const SoundGroup& g = scape.bank().group(name);
    if (g.empty() || scape.volume() <= 0.0f) return kNoVoice;
    const SoundSpec* s = scape.bank().find(name);
    PlayParams p;
    p.volume = s->volume * scape.volume();
    p.minDistance = s->nearest;
    p.maxDistance = s->farthest;
    p.dopplerFactor = 0.0f;
    p.priority = 190;
    p.occlusion = how == How::Thing || how == How::Speaker;
    switch (how) {
    case How::Horn: // from all of the Barrage, and heard in every corner
        p.spread = 0.6f;
        p.airAbsorption = 0.2f;
        p.priority = 248;
        break;
    case How::Speaker:
    case How::Boatman: p.bus = Bus::Voice, p.priority = 235; break;
    case How::Page:
        p.spatial = false;
        p.volume *= 0.6f;
        return audio.play(g, p);
    case How::Thing: break;
    }
    return audio.play3D(g, at, p);
}

// --- A raid begins, goes on and ends ------------------------------------------------------------

void RaidSounds::arrive(Audio& audio, Soundscape& scape, const RaidGame& game) {
    const Raid& raid = *game.raid();
    Radio& radio = scape.radio();
    const float z = game.sim().motor().feet().z;
    const bool fresh = raid.seconds() < 1.0;
    m_told.clear();
    m_later.clear();
    m_boatLines.clear();
    for (const VoiceId v : {m_log, m_boatman}) audio.stop(v, 0.2f);
    m_log = m_boatman = kNoVoice;
    m_rides.assign(raid.exits(), {});
    m_hornLine.clear();
    m_home.clear();
    m_band = false;
    m_bandLeft = 0.0f;
    m_waterArmed = false; // it has to be away from you before it can come
    m_waterWait = 0.0f;
    m_walkingOut = fresh;
    m_walked = m_lookIn = 0.0f;
    m_logIn = 4.0f;

    scape.setGreets(false);
    radio.silence(audio);
    if (fresh || raid.number() != m_number) {
        m_rng.seed(static_cast<u32>(raid.number()) * 7919u + 1u);
        radio.reset();
        m_logSaid.assign(speakers().size(), false);
        m_chat.assign(std::begin(kChat), std::end(kChat));
        std::shuffle(m_chat.begin(), m_chat.end(), m_rng);
    }
    m_number = raid.number();
    m_chatIn = random(kChatLeast, kChatMost);
    m_edgeDone = z < edge();
    radio.setInReach(this->radio && z >= edge());
    if (fresh) {
        radio.sayOnce(kOut[static_cast<size_t>(random(0.0f, 2.999f))]);
        return;
    }
    // What was news before you stopped is none now.
    if (raid.phase() != Phase::Ebb || raid.water() < site(Ponds).height) radio.leaveOut("radio_ebb_ponds");
    if (raid.phase() != Phase::Ebb || raid.water() < site(Outfall).height) radio.leaveOut("radio_ebb_outfall");
    radio.leaveOut("radio_case");
}

void RaidSounds::ended(Audio& audio, Soundscape& scape, const RaidGame& game) {
    const Raid& raid = *game.raid();
    const RaidResult& r = raid.result();
    const vec3 feet = game.sim().motor().feet();
    m_later.clear();
    m_boatLines.clear();
    m_hornLine.clear();
    m_walkingOut = false;
    audio.stop(m_log, 0.3f);
    scape.radio().silence(audio);
    scape.radio().setInReach(radio); // at home it does
    const Things home = game.carried().read(r.home).value_or(Things{});
    m_band = r.how == RaidEnd::Left && goodReturn(home);
    if (r.how != RaidEnd::Left) {
        if (r.how == RaidEnd::Sea) {
            play(audio, scape, "sea_down", feet, How::Page);
        } // Down has its own sound already: Fx::PlayerDown
        // "It'll turn up on the wrack line" is only true when there is a pack to find.
        m_home = r.pack ? "radio_home_lost" : "radio_home_empty";
        m_homeIn = 1.0f;
        return;
    }
    m_home = m_band ? "radio_home_good" : std::any_of(home.begin(), home.end(), [](const Thing& t) { return t.stack.found() > 0; }) ? "radio_home_plain" : "radio_home_empty";
    m_homeIn = 1.2f;
    for (size_t i = 0; i < raid.exits(); ++i) {
        const ExitPlace& p = raid.place(i);
        if (p.name != r.exit) continue;
        switch (p.kind) {
        case ExitKind::Gate:
            play(audio, scape, "gate_walk", p.at + vec3(0.0f, 1.5f, 0.0f), How::Thing);
            m_homeIn = lasts(scape, "gate_walk");
            break;
        case ExitKind::Skip:
            m_rides[i].leaving = kSkipGoes;
            m_homeIn = 2.0f;
            break;
        case ExitKind::Boat:
            m_rides[i].leaving = kBoatGoes;
            audio.stop(m_boatman, 0.1f);
            m_boatman = play(audio, scape, "boat_away", raid.afloat(p.board) + vec3(0.0f, 1.5f, 0.0f), How::Boatman);
            m_homeIn = lasts(scape, "boat_away") + 0.6f;
            break;
        case ExitKind::Hatch: {
            const float open = lasts(scape, "hatch_open");
            later("hatch_close", p.at, open);
            m_homeIn = open + lasts(scape, "hatch_close") + 0.4f;
            break;
        }
        }
    }
}

void RaidSounds::events(Audio& audio, Soundscape& scape, const RaidGame& game) {
    const Raid& raid = *game.raid();
    bool horn = false;
    // Several boats and skips can be about: the one an event is of is the nearest.
    const auto exitAt = [&](const vec3& at) {
        size_t best = 0;
        for (size_t i = 1; i < raid.exits(); ++i)
            if (glm::distance(raid.place(i).board, at) < glm::distance(raid.place(best).board, at)) best = i;
        return best;
    };
    for (const RaidEvent& e : m_told) {
        const vec3 mouth = e.at + vec3(0.0f, 1.5f, 0.0f);
        switch (e.type) {
        case RaidFx::PhaseBegins:
            if (e.text == phaseName(Phase::Slack)) scape.radio().sayOnce("radio_slack");
            break;
        case RaidFx::News: // PLACEHOLDER: only the radio's click; nobody has spoken the lines yet
            if (e.noise > 0.0f) {
                play(audio, scape, "crate_tip", e.at, How::Thing);
                play(audio, scape, "debris_fall", e.at, How::Thing);
            } else play(audio, scape, "radio_open", e.at, How::Page);
            break;
        case RaidFx::Horn: horn = true; break;
        case RaidFx::SkipCalled: play(audio, scape, "skip_call", e.at + vec3(0.0f, 1.3f, 0.0f), How::Thing); break;
        case RaidFx::Winch: break; // for the machines; you hear it run all the time
        case RaidFx::CarHere: play(audio, scape, "skip_arrive", mouth, How::Thing); break;
        case RaidFx::CarGone: m_rides[exitAt(e.at)].leaving = kSkipGoes; break;
        case RaidFx::BellRung: play(audio, scape, "buoy_bell", e.at + vec3(0.0f, 1.9f, 0.0f), How::Thing); break;
        case RaidFx::BoatHere: {
            const size_t i = exitAt(e.at);
            m_rides[i].waited = m_rides[i].heavy = false;
            play(audio, scape, "boat_arrive", e.at, How::Thing);
            const bool last = raid.window(i).from >= kNever; // no ring brings another one
            later(last ? "boat_last" : "boat_come", mouth, 1.4f, How::Boatman);
            break;
        }
        case RaidFx::BoatGone: m_rides[exitAt(e.at)].leaving = kBoatGoes; break;
        case RaidFx::HatchOpened: play(audio, scape, "hatch_open", e.at, How::Thing); break;
        case RaidFx::PackTaken: play(audio, scape, "pack_open", e.at, How::Thing); break;
        case RaidFx::Refused: play(audio, scape, "ui_deny", e.at, How::Page); break;
        case RaidFx::Left:
        case RaidFx::Down:
        case RaidFx::SeaTook: ended(audio, scape, game); break;
        }
    }
    m_told.clear();
    if (!horn || raid.ended()) return;
    // The event doesn't say which horn it is, the clock does. After a jump only the last one sounds.
    const RaidTimes& t = raid.times();
    size_t i = 0;
    for (const float at : {t.lastWaterFrom, t.lastHorn})
        if (raid.seconds() >= static_cast<double>(at)) ++i;
    play(audio, scape, kHorns[i].horn, {0.0f, 25.0f, RaidGround::kBarrage}, How::Horn);
    m_hornLine = kHorns[i].line;
    m_hornIn = std::max(lasts(scape, kHorns[i].horn) - 1.0f, 0.0f); // over its echo
}

// --- What there is all the time -----------------------------------------------------------------

void RaidSounds::air(Soundscape& scape, const RaidGame& game, Place place, const vec3& eye) {
    const Raid* raid = game.raid();
    if (place == Place::Menu || !raid) {
        scape.setAir({{"amb_flats_ebb", 1.0f}}); // the sea is going out while you choose
    } else if (place == Place::Over) {
        scape.setAir({{"amb_flats_slack", 1.0f}});
    } else if (raid->ended()) { // the moment before the last page: it closes over you, or fades
        if (raid->result().how == RaidEnd::Sea) scape.setAir({{"amb_underwater", 1.0f}}, 0.3f);
        else scape.setAir({{"amb_underwater", 0.5f}, {"amb_flats_slack", 0.2f}}, 1.0f);
    } else {
        const float water = raid->water();
        const bool under = eye.y < water - 0.05f, was = scape.air("amb_underwater") > 0.0f;
        std::vector<Soundscape::Air> all = airAt(game.sim().motor().feet(), eye, water, raid->phase(), scape.indoors());
        if (const float rain = game.happenings().squall(raid->seconds()); rain > 0.0f) { // PLACEHOLDER: made of noise, nobody has recorded it
            if (!under)
                for (Soundscape::Air& a : all) a.level *= 1.0f - 0.35f * rain;
            all.push_back({"amb_squall", rain * (under ? 0.06f : scape.indoors() ? 0.4f : 1.0f)});
        }
        scape.setAir(std::move(all), under || was ? 0.35f : 2.5f);
    }
}

bool RaidSounds::machineSeen(const RaidGame& game) const {
    const CameraPose c = game.sim().camera(1.0f);
    for (const auto& r : game.sim().robots()) {
        if (r->dead()) continue;
        if (r->mood() == Mood::Hostile) return true;
        const vec3 to = r->position() + vec3(0.0f, 1.0f, 0.0f) - c.eye;
        const float d = glm::length(to);
        if (d < 0.1f || d > kMachineSeen || glm::dot(to / d, c.forward()) < 0.8f) continue;
        if (!game.sim().physics().raycast(Ray{c.eye, to / d}, d - 0.1f, kLayerWorld)) return true;
    }
    return false;
}

void RaidSounds::music(Soundscape& scape, const RaidGame& game, Place place, float dt) {
    if (place == Place::Playing && m_walkingOut) {
        m_walked += dt;
        m_lookIn -= dt;
        if (m_walked > kThemeLongest || game.sim().motor().feet().z < site(Causeway).to) m_walkingOut = false;
        else if (m_lookIn <= 0.0f) {
            m_lookIn = 0.25f;
            if (machineSeen(game)) m_walkingOut = false;
        }
    }
    if (place == Place::Menu) {
        m_band = false;
        m_bandLeft = 0.0f;
    } else if (place == Place::Over) {
        // First High Staithe sends for the band, then it plays once through.
        if (m_band && m_home.empty() && !scape.radio().talking() && scape.radio().waiting() == 0) {
            m_band = false;
            m_bandLeft = lasts(scape, "music_band");
        } else {
            m_bandLeft = std::max(m_bandLeft - dt, 0.0f);
        }
    }
    const bool theme = place == Place::Menu || (m_walkingOut && place != Place::Over);
    scape.setMusic(theme ? "music_walk_out" : m_bandLeft > 0.2f ? "music_band" : "", scape.music() == "music_band" ? 0.5f : place == Place::Menu ? 1.5f : kMusicOut);
}

void RaidSounds::rides(Soundscape& scape, const RaidGame& game, float dt) {
    const Raid& raid = *game.raid();
    std::vector<Soundscape::Loop> loops;
    for (size_t i = 0; i < raid.exits() && i < m_rides.size(); ++i) {
        const ExitPlace& p = raid.place(i);
        const bool skip = p.kind == ExitKind::Skip;
        if (!skip && p.kind != ExitKind::Boat) continue;
        const Raid::Exit& e = raid.exit(i);
        Ride& ride = m_rides[i];
        const bool runs = !raid.ended();
        const bool coming = runs && e.state == Raid::ExitState::Coming, here = runs && e.state == Raid::ExitState::Here;
        ride.leaving = coming || here ? 0.0f : std::max(ride.leaving - dt, 0.0f);
        const float left = ride.leaving / (skip ? kSkipGoes : kBoatGoes);
        if (skip) {
            // The winch stands at the foot of the mast.
            if (coming || left > 0.0f) loops.push_back({p.name, "skip_winch", raid.afloat(p.board) + vec3(3.4f, 3.0f, 0.0f), coming ? 1.0f : std::min(2.0f * left, 1.0f)});
        } else if (coming) {
            const float wait = std::max(raid.times().boatWait, 0.1f);
            loops.push_back({p.name, "boat_engine", boatAt(raid, i, 1.0f - static_cast<float>(e.comes - raid.seconds()) / wait)});
        } else if (here) {
            loops.push_back({p.name, "boat_engine", boatAt(raid, i, 1.0f), 0.5f}); // idling
        } else if (left > 0.0f) {
            loops.push_back({p.name, "boat_engine", boatAt(raid, i, left), std::min(3.0f * left, 1.0f)});
        }
        if (here && !skip) {
            const vec3 mouth = raid.afloat(p.board) + vec3(0.0f, 1.5f, 0.0f);
            const Pack& pack = game.loot().pack;
            const bool near = glm::distance(game.sim().motor().feet(), mouth) < 9.0f;
            if (!ride.heavy && near && pack.carries > 0.0f && game.loot().carried() > kHeavyPack * pack.carries) {
                ride.heavy = true;
                later("boat_heavy", mouth, 0.0f, How::Boatman);
            } else if (!ride.waited && !near && e.goes - raid.seconds() < 9.0) {
                ride.waited = true;
                later("boat_wait", mouth, 0.0f, How::Boatman);
            }
        }
    }
    scape.setLoops(std::move(loops));
}

void RaidSounds::waterRises(Audio& audio, Soundscape& scape, const RaidGame& game, float dt) {
    const Raid& raid = *game.raid();
    const PlayerMotor& body = game.sim().motor();
    const float over = body.feet().y - raid.water();
    m_waterWait = std::max(m_waterWait - dt, 0.0f);
    if (over > kWaterClear) m_waterArmed = true;
    if (!m_waterArmed || !rising(raid.phase()) || over > kWaterNear) return;
    m_waterArmed = false; // also when you fall or run into it: that has its own splash
    if (over < -0.3f || !body.grounded() || m_waterWait > 0.0f) return;
    m_waterWait = kWaterWait;
    play(audio, scape, "water_rise", body.feet() + vec3(0.0f, -over, -2.5f), How::Thing);
}

// --- High Staithe -------------------------------------------------------------------------------

void RaidSounds::reach(Radio& radio, float z) {
    const auto next = [&](const auto& lines) -> std::string {
        for (const char* l : lines)
            if (!radio.said(l)) return l;
        return {};
    };
    if (z > site(Pumphouse).from + kBackIn) m_edgeDone = false; // on the way out again
    if (radio.inReach()) {
        if (!m_edgeDone && z < site(Pumphouse).from - 6.0f) {
            const std::string line = next(kEdge);
            if (line.empty() || radio.sayOnce(line)) m_edgeDone = true;
        }
        const bool still = std::any_of(std::begin(kEdge), std::end(kEdge), [&](const char* l) { return radio.has(l); });
        if (z < edge() && (!still || z < edge() - kLineReaches)) radio.setInReach(false), m_edgeDone = true;
    } else if (z > edge() + kBackIn) {
        radio.setInReach(true);
        if (const std::string line = next(kBack); !line.empty()) radio.sayOnce(line);
    }
}

void RaidSounds::radioLines(Audio& audio, Soundscape& scape, const RaidGame& game, float dt) {
    const Raid& raid = *game.raid();
    Radio& radio = scape.radio();
    const vec3 feet = game.sim().motor().feet();
    reach(radio, feet.z);
    if (!m_hornLine.empty()) {
        m_hornIn -= dt;
        if (m_hornIn > 0.0f) return; // nobody talks over the horn
        radio.sayOnce(m_hornLine, true);
        m_hornLine.clear();
    }
    if (raid.phase() == Phase::Ebb) {
        // Said once the ground there is out of the water.
        if (raid.water() < site(Ponds).height - 0.2f) radio.sayOnce("radio_ebb_ponds");
        if (raid.water() < site(Outfall).height - 0.2f) radio.sayOnce("radio_ebb_outfall");
    }
    const bool quiet = !radio.talking() && radio.waiting() == 0 && !audio.playing(m_log) && calm(game);
    if (quiet && !radio.said("radio_case"))
        for (const Loot::Case& c : game.loot().cases())
            if (c.sealed && c.piece == kSealedCase && glm::distance(c.spot.position, feet) < kCaseNear) {
                radio.sayOnce("radio_case");
                return;
            }
    m_chatIn -= dt;
    if (m_chatIn > 0.0f || m_chat.empty() || !quiet || raid.phase() == Phase::LastWater || game.sim().health() < 0.5f * game.sim().tuning().health.health) return;
    if (radio.sayOnce(m_chat.back())) {
        m_chat.pop_back();
        m_chatIn = random(kChatLeast, kChatMost);
    }
}

// --- The company's announcements ----------------------------------------------------------------

void RaidSounds::speakersSay(Audio& audio, Soundscape& scape, const RaidGame& game, float dt) {
    const Raid& raid = *game.raid();
    const bool peace = calm(game);
    if (audio.playing(m_log)) { // out of the way of the machines' own warnings
        if (const SoundSpec* s = scape.bank().find(m_logName)) audio.setVoiceVolume(m_log, s->volume * scape.volume() * (peace ? 1.0f : 0.35f));
        return;
    }
    m_logIn = std::max(m_logIn - dt, 0.0f);
    if (m_logIn > 0.0f || !peace || scape.radio().talking() || scape.radio().waiting() > 0 || !m_hornLine.empty()) return;
    const vec3 feet = game.sim().motor().feet();
    for (size_t i = 0; i < speakers().size(); ++i) {
        const Speaker& s = speakers()[i];
        const vec3 at = s.position();
        if (m_logSaid[i] || glm::distance(at, feet) > kSpeakerNear || raid.water() > at.y) continue;
        if (s.when == Speaker::When::Slack && raid.phase() != Phase::Slack) continue;
        if (s.when == Speaker::When::Flood && !rising(raid.phase())) continue;
        m_logSaid[i] = true;
        m_logIn = kBetweenLogs;
        m_logName = s.line;
        m_log = play(audio, scape, s.line, at, How::Speaker);
        return;
    }
}

// --- Every frame --------------------------------------------------------------------------------

void RaidSounds::update(Audio& audio, Soundscape& scape, const RaidGame& game, Place place, const vec3& eye, float dt) {
    if (place == Place::Menu || !game.raid() || m_rides.size() != game.raid()->exits()) {
        m_told.clear();
        m_later.clear();
        m_boatLines.clear();
        m_home.clear();
        audio.stop(m_boatman, 0.2f);
        audio.stop(m_log, 0.2f);
        scape.setLoops({});
        music(scape, game, Place::Menu, dt);
        air(scape, game, Place::Menu, eye);
        return;
    }
    events(audio, scape, game);
    air(scape, game, place, eye);
    if (place != Place::Paused) {
        rides(scape, game, dt);
        for (Later& l : m_later) l.in -= dt;
        for (const Later& l : m_later)
            if (l.in <= 0.0f) {
                if (l.how == How::Boatman) m_boatLines.push_back(l);
                else play(audio, scape, l.name, l.at, l.how);
            }
        std::erase_if(m_later, [](const Later& l) { return l.in <= 0.0f; });
        if (!m_boatLines.empty() && !audio.playing(m_boatman)) { // one thing at a time
            m_boatman = play(audio, scape, m_boatLines.front().name, m_boatLines.front().at, How::Boatman);
            m_boatLines.pop_front();
        }
    }
    if (place == Place::Playing && !game.raid()->ended()) {
        waterRises(audio, scape, game, dt);
        if (radio) radioLines(audio, scape, game, dt);
        speakersSay(audio, scape, game, dt);
    }
    if (place == Place::Over && !m_home.empty() && (m_homeIn -= dt) <= 0.0f) {
        scape.radio().say(m_home, true);
        m_home.clear();
    }
    music(scape, game, place, dt);
}

} // namespace wl
