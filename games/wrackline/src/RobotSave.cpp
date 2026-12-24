// Robots in a saved raid: everything about one in the middle of whatever it is doing, and back. What
// a class has to keep is listed once, in its visit(). A new member that lasts longer than a step has
// to be added there; tests/test_robot_save.cpp finds most that are forgotten.
#include "Gantry.h"
#include "Locker.h"
#include "Machine.h"
#include "Rockets.h"
#include "SaveFields.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace wl {

namespace {
constexpr size_t kLongestPath = 4096;
constexpr double kMostHealth = 1.0e10; // the plate on the rack has a core of 1e9

const Json* part(const Json& j, const char* key) {
    if (!j.is_object()) return nullptr;
    const auto it = j.find(key);
    return it == j.end() ? nullptr : &*it;
}
const Json* list(const Json& j, const char* key, size_t least, size_t most) {
    const Json* l = part(j, key);
    return l && l->is_array() && l->size() >= least && l->size() <= most ? l : nullptr;
}
template <size_t N> std::string numbered(const char* key, const std::array<const char*, N>& ends, size_t i) { return std::string(key) + ends[i]; }
constexpr std::array<const char*, 2> kSides{"Left", "Right"};
} // namespace

// --- Chassis --------------------------------------------------------------------------------

template <class Self, class Visitor> void Chassis::visit(Self& s, Visitor& v) {
    v("settle", s.settle);
    v("corner", s.m_corner, kLongestPath);
    v("target", s.m_target);
    v("topSpeed", s.m_topSpeed);
    v("sincePath", s.m_sincePath);
    v("stuck", s.m_stuck);
    v.later("held", s.m_held);
    v.later("yields", s.m_yields, 100.0);
    v.later("aside", s.m_aside);
    v.later("wants", s.m_wants);
    v.later("shoves", s.m_shoves, 100.0);
    v.later("blocked", s.m_blocked);
    v.later("stuckAt", s.m_stuckAt);
    v("reverse", s.m_reverse);
    v("backwards", s.m_backwards);
    v("speed", s.m_speed);
    v("turning", s.m_turning);
    v("scrape", s.m_scrape);
    v("atWater", s.m_atWater);
    v("leanFront", s.m_lean.x);
    v("leanRight", s.m_lean.y);
    v("stands", s.m_stands);
    v("height", s.m_height.at);
    v("heightSpeed", s.m_height.speed);
    v("pitch", s.m_pitch.at);
    v("pitchSpeed", s.m_pitch.speed);
    v("roll", s.m_roll.at);
    v("rollSpeed", s.m_roll.speed);
}

Json Chassis::save() const {
    Json j = Json::object();
    FieldWriter w{j};
    visit(*this, w);
    Json path = Json::array(), legs = Json::array();
    for (const vec3& p : m_path) path.push_back(writePlace(p));
    for (const Leg& l : m_legs) legs.push_back({{"lost", l.lost}, {"buckle", l.buckle}, {"spin", l.spin}});
    j["path"] = std::move(path);
    j["legs"] = std::move(legs);
    return j;
}

bool Chassis::load(const Json& j) {
    Chassis n = *this;
    FieldReader r{j, true};
    visit(n, r);
    const Json *path = list(j, "path", 0, kLongestPath), *legs = list(j, "legs", m_legs.size(), m_legs.size());
    if (!r.ok || !path || !legs) return false;
    n.m_path.clear();
    for (const Json& p : *path)
        if (vec3 at; readPlace(p, at)) n.m_path.push_back(at);
        else return false;
    if (n.going() && n.m_corner >= n.m_path.size()) return false;
    for (size_t i = 0; i < legs->size(); ++i) {
        FieldReader leg{(*legs)[i], true};
        leg("lost", n.m_legs[i].lost);
        leg("buckle", n.m_legs[i].buckle, 2.0);
        leg("spin", n.m_legs[i].spin);
        if (!leg.ok) return false;
    }
    // Hanging further than upside down is no robot's.
    if (std::max({std::abs(n.m_lean.x), std::abs(n.m_lean.y), std::abs(n.m_pitch.at), std::abs(n.m_roll.at)}) > 3.2f || std::max(std::abs(n.m_lean.x), std::abs(n.m_lean.y)) > 1.5f) return false;
    *this = std::move(n);
    return true;
}

// --- Locker ---------------------------------------------------------------------------------

template <class Self, class Visitor> void Locker::visit(Self& s, Visitor& v) {
    v.pick("stage", s.m_stage, static_cast<int>(Stage::Reload) + 1);
    v("time", s.m_time);
    v("sinceFirst", s.m_sinceFirst);
    v("moving", s.m_moving);
    v("first", s.m_first);
    v("pod", s.m_pod, 0, 1);
    v("fired", s.m_fired, 0, kTubes);
    v("salvo", s.m_salvo, 0);
    v("kept", s.m_kept);
    for (size_t i = 0; i < 2; ++i) {
        v(numbered("lift", kSides, i).c_str(), s.m_lift[i]);
        v(numbered("droop", kSides, i).c_str(), s.m_droop[i]);
        v(numbered("loaded", kSides, i).c_str(), s.m_loaded[i]);
    }
    v.later("raised", s.m_raised, 1.0);
}

Json Locker::save() const {
    Json j = Json::object();
    FieldWriter w{j};
    visit(*this, w);
    j["marks"] = Json::array();
    for (const vec3& m : m_marks) j["marks"].push_back(writePlace(m));
    return j;
}

bool Locker::load(Robot& r, RobotContext& c, const Json& j) {
    Locker n = *this;
    FieldReader read{j, true};
    visit(n, read);
    const Json* marks = list(j, "marks", kTubes, kTubes);
    if (!read.ok || !marks) return false;
    for (size_t i = 0; i < kTubes; ++i)
        if (!readPlace((*marks)[i], n.m_marks[i])) return false;
    *this = std::move(n);
    if (!c.rockets) return true;
    c.rockets->taken(m_salvo);
    if (r.m_dead || (m_stage != Stage::Warn && m_stage != Stage::Sweep)) return true;
    // Its marks lie there again, for the rockets that have not left. The others are gone.
    c.rockets->drop(m_salvo);
    this->marks(r, c, m_fired, m_stage == Stage::Warn ? r.m_warn : -m_time);
    return true;
}

// --- Gantry ---------------------------------------------------------------------------------

template <class Self, class Visitor> void Gantry::visit(Self& s, Visitor& v) {
    v.pick("stage", s.m_stage, static_cast<int>(Stage::Kneels) + 1);
    v.pick("day", s.m_day, static_cast<int>(Day::Gone) + 1);
    v("time", s.m_time);
    v("rest", s.m_rest);
    v("farRest", s.m_farRest);
    v("ring", s.m_ring);
    v("beamEnd", s.m_beamEnd);
    v("tick", s.m_tick);
    v("salvo", s.m_salvo, 0);
    v("count", s.m_count, 0, kMissiles);
    v("left", s.m_left, 0, kMissiles);
    v("since", s.m_since);
    v("speed", s.m_speed);
    v("turning", s.m_turning, 100.0);
    v("pair", s.m_pair, 0, 1);
    v("swing", s.m_swing);
    v("height", s.m_height);
    v("drop", s.m_drop);
    v("sink", s.m_sink);
    v("leanFront", s.m_lean.x, 1.5);
    v("leanRight", s.m_lean.y, 1.5);
    v("lost", s.m_lost, 0, kLegs);
    v("fell", s.m_fell);
    v("coreOff", s.m_coreOff);
    v.later("look", s.m_look, 1.0);
    for (size_t i = 0; i < kMissiles; ++i) v(("mark" + std::to_string(i)).c_str(), s.m_marks[i]);
    for (size_t i = 0; i < kLegs; ++i) {
        const std::string foot = "foot" + std::to_string(i);
        auto& f = s.m_feet[i];
        v((foot + "At").c_str(), f.at);
        v((foot + "Yaw").c_str(), f.yaw, 1.0e3);
        v((foot + "Pitch").c_str(), f.pitch, 3.2);
        v((foot + "From").c_str(), f.from);
        v((foot + "To").c_str(), f.to);
        v((foot + "FromYaw").c_str(), f.fromYaw, 1.0e3);
        v((foot + "ToYaw").c_str(), f.toYaw, 1.0e3);
        v((foot + "FromPitch").c_str(), f.fromPitch, 3.2);
        v((foot + "ToPitch").c_str(), f.toPitch, 3.2);
        v((foot + "Shorter").c_str(), f.shorter);
        v((foot + "Swings").c_str(), f.swings);
        v((foot + "Gives").c_str(), s.m_gives[i]);
        v((foot + "WheelsOff").c_str(), s.m_wheelsOff[i]);
        v((foot + "ShinOff").c_str(), s.m_shinOff[i]);
    }
}

Json Gantry::save() const {
    Json j = Json::object();
    FieldWriter w{j};
    visit(*this, w);
    return j;
}

bool Gantry::load(const Json& j) {
    Gantry n = *this;
    FieldReader read{j, true};
    visit(n, read);
    if (!read.ok || n.m_left > n.m_count) return false;
    *this = std::move(n);
    return true;
}

// --- Robot ----------------------------------------------------------------------------------

template <class Self, class Visitor> void Robot::visit(Self& s, Visitor& v) {
    v("position", s.m_position);
    v("velocity", s.m_velocity);
    v("yaw", s.m_yaw, 1.0e3);
    v("gunPitch", s.m_gunPitch, 1.0e3);
    v("turretYaw", s.m_turretYaw, 1.0e3);
    v.pick("mood", s.m_mood, static_cast<int>(Mood::Searching) + 1);
    v("moodTime", s.m_moodTime);
    v("notice", s.m_notice);
    v("unseen", s.m_unseen);
    v("clock", s.m_clock);
    v("flinch", s.m_flinch);
    v("lastSeen", s.m_lastSeen);
    v("leg", s.m_leg);
    v("wait", s.m_wait);
    // What it remembers and looks for (RobotWits.cpp)
    v.later("began", s.m_wits.began);
    v.later("youWent", s.m_wits.way);
    v.later("looksAt", s.m_wits.goal);
    v.later("stops", s.m_wits.stop);
    v.later("searched", s.m_wits.searched);
    v.later("wary", s.m_wits.wary);
    v.later("ducks", s.m_wits.ducks);
    v.later("sinceHit", s.m_wits.sinceHit);
    v.later("after", s.m_wits.after);
    v.later("hunts", s.m_wits.hunts);
    v.later("about", s.m_wits.about);
    v.later("shut", s.m_wits.shut);
    v("firstHitAt", s.firstHitAt);
    // Drover, and what the others share with it
    v("nextBurst", s.m_nextBurst);
    v("warn", s.m_warn);
    v("shotTimer", s.m_shotTimer);
    v("moveTime", s.m_moveTime);
    v("louvre", s.m_louvre);
    v("louvreTime", s.m_louvreTime);
    v("recoil", s.m_recoil);
    v("ramWarn", s.m_ramWarn);
    v("ramTime", s.m_ramTime);
    v("ramRest", s.m_ramRest);
    v("shotsLeft", s.m_shotsLeft, 0, 1000);
    v("sinceMove", s.m_sinceMove, 0);
    v("bursts", s.m_bursts, 0);
    v("searchStop", s.m_searchStop, 0);
    v("moving", s.m_moving);
    v("dashing", s.m_dashing);
    v("ramming", s.m_ramming);
    v("ramHit", s.m_ramHit);
    v("ramWall", s.m_ramWall);
    v("crippled", s.m_crippled);
    v("disarmed", s.m_disarmed);
    v("held", s.m_held);
    v("heldOpen", s.m_heldOpen);
    v("heldTurret", s.m_heldTurret);
    v("heldPitch", s.m_heldPitch);
    // The Bulwark's sight and the Lark's camera turn after you, and have not always caught up.
    v("lookW", s.m_looks.w, 2.0);
    v("lookX", s.m_looks.x, 2.0);
    v("lookY", s.m_looks.y, 2.0);
    v("lookZ", s.m_looks.z, 2.0);
    // Bulwark
    v("sinceLob", s.m_sinceLob);
    v("railFrom", s.m_railFrom);
    v("railWay", s.m_railWay);
    v("railLocked", s.m_railLocked);
    // Lark
    for (size_t i = 0; i < 2; ++i) v(numbered("hangs", kSides, i).c_str(), s.m_fans[i].hangs);
    v.pick("pass", s.m_pass, static_cast<int>(Pass::Climb) + 1);
    v("passTime", s.m_passTime);
    v("sinceDive", s.m_sinceDive);
    v("line", s.m_line);
    v("lineWay", s.m_lineWay);
    v("pairs", s.m_pairs, 0);
    v("angle", s.m_angle);
    v("fanSpeed", s.m_fanSpeed);
    v("fanTurn", s.m_fanTurn);
    v("pitch", s.m_pitch);
    v("roll", s.m_roll);
    // Picker
    v.pick("rush", s.m_rush, static_cast<int>(Rush::Away) + 1);
    v("rushTime", s.m_rushTime);
    v("turnTime", s.m_turnTime);
    v("side", s.m_side);
    v("blocked", s.m_blocked);
    v.later("headUp", s.m_headUp, 1.0);
    v.later("headYaw", s.m_headYaw, 1.0e3);
    // The end
    v("dead", s.m_dead);
    v("finished", s.m_finished);
    v("deadTime", s.m_deadTime);
    v("finishedTime", s.m_finishedTime);
    v("lastHit", s.m_lastHit);
    v("lastPush", s.m_lastPush);
    v("burst", s.m_burst);
    v("landed", s.m_landed);
    v("turretOff", s.m_turretOff);
}

Json Robot::save() const {
    Json j = Json::object();
    j["kind"] = robotName(m_kind);
    FieldWriter w{j};
    visit(*this, w);
    j["core"] = m_body.core;
    if (m_stun.rest > 0.0f) j["stun"] = {{"left", m_stun.left}, {"rest", m_stun.rest}, {"pace", m_stun.pace}, {"spark", m_stun.spark}};
    // `off`: nothing of it is on the robot any more. A broken fan's duct still is.
    Json parts = Json::array();
    for (int i = 0; i < static_cast<int>(m_body.parts.size()); ++i) {
        const BodyPart& p = m_body.parts[static_cast<size_t>(i)];
        const bool off = std::none_of(m_pieces.begin(), m_pieces.end(), [&](const Piece& piece) { return piece.part == i; });
        parts.push_back({{"name", p.name}, {"health", p.health}, {"broken", p.broken}, {"off", off}});
    }
    j["parts"] = std::move(parts);
    j["givesWay"] = m_givesWay;
    if (m_kind == RobotKind::Bulwark) {
        j["tiles"] = Json::array();
        for (const Tile& t : m_tiles) j["tiles"].push_back(t.mesh);
    }
    if (m_wits.search.begun()) j["search"] = m_wits.search.save();
    if (m_chassis) {
        // A wheel that still hangs on its leg is not there afterwards.
        Chassis after = *m_chassis;
        for (const size_t i : m_wheelsGoing) after.lose(i);
        if (!canRam(after)) j["ramWarn"] = 0.0f, j["ramming"] = false;
        j["chassis"] = after.save();
    }
    if (m_locker) j["locker"] = m_locker->save();
    if (m_gantry) j["gantry"] = m_gantry->save();
    if (m_machine) j["machine"] = m_machine->save();
    if (retreats()) j["tide"] = m_tide.save();
    return j;
}

bool Robot::load(RobotContext& c, const Json& j) {
    // --- Look at all of it before anything is touched ---
    const Json* kind = part(j, "kind");
    if (!kind || !kind->is_string() || kind->get<std::string>() != robotName(m_kind)) return false;
    FieldReader look{j};
    visit(*this, look);
    if (!look.ok) return false;
    float core = 0.0f;
    if (const Json* n = part(j, "core"); !n || !readNumber(*n, core, kMostHealth)) return false;

    const Json* parts = list(j, "parts", m_body.parts.size(), m_body.parts.size());
    if (!parts) return false;
    std::vector<BodyPart> body = m_body.parts;
    std::vector<int> off;
    for (size_t i = 0; i < body.size(); ++i) {
        const Json &p = (*parts)[i], *name = part(p, "name");
        FieldReader read{p, true};
        bool gone = false;
        read("health", body[i].health, kMostHealth);
        read("broken", body[i].broken);
        read("off", gone);
        if (!read.ok || !name || !name->is_string() || name->get<std::string>() != body[i].name) return false;
        if (gone) off.push_back(static_cast<int>(i));
    }

    const size_t legs = m_chassis ? m_chassis->legs().size() : 0;
    const Json* gives = list(j, "givesWay", 0, legs);
    if (!gives || (!gives->empty() && gives->size() != legs)) return false;
    std::vector<float> givesWay(gives->size());
    for (size_t i = 0; i < givesWay.size(); ++i)
        if (!readNumber((*gives)[i], givesWay[i], 100.0)) return false;

    std::vector<std::string> tiles;
    if (m_kind == RobotKind::Bulwark) {
        const Json* names = list(j, "tiles", 0, m_tiles.size());
        if (!names) return false;
        for (const Json& n : *names) {
            if (!n.is_string()) return false;
            tiles.push_back(n.get<std::string>());
            const bool mine = std::any_of(m_tiles.begin(), m_tiles.end(), [&](const Tile& t) { return tiles.back() == t.mesh; });
            if (!mine || std::count(tiles.begin(), tiles.end(), tiles.back()) > 1) return false;
        }
    }
    Search search;
    if (const Json* places = part(j, "search"); places && !search.load(*places)) return false;
    // What can't be, though each number is one.
    const bool dead = j["dead"].get<bool>(), finished = j["finished"].get<bool>();
    if (j["leg"].get<size_t>() >= std::max<size_t>(m_route.size(), 1) || (finished && !dead)) return false;
    if (m_kind != RobotKind::RackPlate && dead != (core <= 0.0f)) return false;
    if (dead && m_chassis && givesWay.empty()) return false;
    if (std::abs(glm::length(quat(j["lookW"].get<float>(), j["lookX"].get<float>(), j["lookY"].get<float>(), j["lookZ"].get<float>())) - 1.0f) > 0.01f) return false;

    Chassis chassis;
    if (m_chassis) {
        chassis = *m_chassis;
        const Json* n = part(j, "chassis");
        if (!n || !chassis.load(*n)) return false;
    }
    TideRetreat tide = m_tide;
    if (retreats()) {
        const Json* n = part(j, "tide");
        if (!n || !tide.load(*n)) return false;
        for (const char* key : {"goal", "post", "since"}) // it only asks for finite ones
            if (vec3 at; !readPlace((*n)[key], at)) return false;
        FieldReader read{*n};
        int moves = 0;
        read("moves", moves, 0);
        if (!read.ok) return false;
    }
    Locker locker;
    if (m_locker) { // looked at first without any rockets
        locker = *m_locker;
        const Json* n = part(j, "locker");
        Rockets* const rockets = std::exchange(c.rockets, nullptr);
        const bool ok = n && locker.load(*this, c, *n);
        c.rockets = rockets;
        if (!ok) return false;
    }

    Gantry gantry;
    if (m_gantry) {
        gantry = *m_gantry;
        const Json* n = part(j, "gantry");
        if (!n || !gantry.load(*n)) return false;
    }

    std::shared_ptr<Automaton> machine; // a copy: this one stays as it is until all of it is known to fit
    if (m_machine) {
        machine = m_machine->copy();
        const Json* n = part(j, "machine");
        if (!n || !machine->load(*n)) return false;
    }

    // --- And now all at once ---
    FieldReader take{j, true};
    visit(*this, take);
    m_wits.search = std::move(search);
    m_body.core = core;
    m_body.parts = std::move(body);
    m_givesWay = std::move(givesWay);
    if (m_chassis) *m_chassis = chassis;
    if (m_locker) *m_locker = locker;
    if (m_gantry) *m_gantry = gantry;
    if (m_machine) m_machine = machine;
    m_tide = tide;
    m_stun = {};
    if (const Json* n = part(j, "stun")) { // came later: one that can't be read is over
        FieldReader read{*n, true};
        Stun s;
        read("left", s.left, 600.0);
        read("rest", s.rest, 600.0);
        read("pace", s.pace, 1.0);
        read("spark", s.spark, 600.0);
        if (read.ok && std::min({s.left, s.rest, s.pace}) >= 0.0f) m_stun = s;
    }

    World& w = *c.world;
    if (m_kind == RobotKind::Lark && m_finished) { // it broke up; nothing of it stood
        m_pieces.clear();
        w.destroyWithChildren(m_root);
        m_root = kNullEntity;
        c.physics->sync();
        return true;
    }
    auto* model = w.tryGet<RobotModel>(m_root);
    const auto hide = [&](const std::vector<std::string>& meshes) {
        for (const std::string& mesh : meshes)
            if (model) model->hide(mesh);
    };
    for (const int i : off) {
        hide(meshesOf(i));
        if (i == m_mastPart)
            if (auto* mr = w.tryGet<MeshRenderer>(m_eye)) mr->visible = false;
        takeOff(c, [&](const Piece& p) { return p.part == i; });
    }
    std::erase_if(m_tiles, [&](const Tile& t) {
        if (std::find(tiles.begin(), tiles.end(), t.mesh) != tiles.end()) return false;
        hide({t.mesh});
        takeOff(c, [&](const Piece& p) { return t.is(p.entity); });
        return true;
    });
    if (m_turretOff) {
        hide(turretMeshes());
        takeOff(c, [&](const Piece& p) { return onTurret(w, p); });
    }
    for (const LarkFan& f : m_fans)
        if (lost(f.part)) { // the blades; the duct stays on until it falls
            hide({m_body.parts[static_cast<size_t>(f.part)].name});
            takeOff(c, [&](const Piece& p) { return w.parent(p.entity) == f.rotor; });
        }
    if (m_kind == RobotKind::Board && m_dead) boardPose(w);
    if (m_landed > 0.0f && m_chassis) wreckCollides(w);
    if (m_machine) m_machine->loaded(*this, c);
    poseNow(c);
    if (m_dead) goesDark(c);
    if (m_locker) m_locker->load(*this, c, j["locker"]); // again, now that it stands there: with its marks
    if (m_gantry) m_gantry->loaded(*this, c);
    c.physics->sync();
    return true;
}

// As if its last step had just been, without any time passing.
void Robot::poseNow(RobotContext& c) {
    if (m_chassis) {
        Transform& root = c.world->get<Transform>(m_root);
        root.position = m_position;
        root.rotation = glm::angleAxis(m_yaw, math::kUp);
        const float settles = m_chassis->settle;
        if (m_kind == RobotKind::Picker) pickerPose(c, 0.0f);
        else tankPose(c, 0.0f);
        m_chassis->settle = settles;
    } else if (m_gantry) {
        m_gantry->poseNow(*this, c);
    } else if (m_machine) {
        m_machine->poseNow(*this, c);
    } else if (m_kind == RobotKind::Lark) {
        larkPose(c, 0.0f);
    } else {
        c.world->get<Transform>(m_root).position = m_position;
    }
}

// Lamps out and radiators cold. One that is still dying lights them again in its next step.
void Robot::goesDark(RobotContext& c) {
    status(c, vec3(1.0f), 0.0f);
    auto* model = c.world->tryGet<RobotModel>(m_root);
    for (const BodyPart& p : m_body.parts)
        if (model && p.kind == PartKind::Weak) model->glow(p.name, vec3(1.0f), 0.0f);
    for (const Piece& p : m_pieces)
        if (p.lamp && p.part >= 0)
            if (auto* mr = c.world->tryGet<MeshRenderer>(p.entity)) mr->material.emissiveIntensity = 0.0f;
}

} // namespace wl
