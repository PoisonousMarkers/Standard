#include "FlatsTest.h"
#include "RaidScene.h"
#include <SDL3/SDL_events.h>
#include <algorithm>
#include <filesystem>

namespace wl {

namespace {
constexpr int kPause = 6;          // frames between a step and the next, so that every key is up again
constexpr float kFast = 8.0f;      // times as fast as it is played: the most steps a frame can have
constexpr float kNear = 6.0f;      // m: slower from here on, not to walk past
constexpr float kNoWay = 5.0f;     // seconds without getting on

float across(const vec3& a, const vec3& b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
std::string whereText(const vec3& p) { return std::to_string(static_cast<int>(std::lround(p.x))) + " " + std::to_string(static_cast<int>(std::lround(p.y))) + " " + std::to_string(static_cast<int>(std::lround(p.z))); }
} // namespace

void FlatsTest::onAttach(Application& app) {
    m_app = &app;
    script();
}

void FlatsTest::check(bool ok, const std::string& what) {
    if (ok) SD_INFO("selftest: ok      {}", what);
    else SD_ERROR("selftest: FAILED  {}", what), ++m_failures;
}

void FlatsTest::press(int key, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = static_cast<SDL_Scancode>(key);
    e.key.down = down;
    SDL_PushEvent(&e);
}
void FlatsTest::tap(int key) {
    press(key, true);
    m_releases.push_back({key, m_frame + 3});
}

void FlatsTest::picture(const std::string& name) {
    if (m_pictures.empty()) return;
    std::string file = name;
    for (char& c : file)
        if (!std::isalnum(static_cast<unsigned char>(c))) c = '-';
    std::error_code ec;
    std::filesystem::create_directories(m_pictures, ec);
    m_app->renderer().resetHistory(); // a hidden window draws only these frames: the eye would still be used to the last one
    m_app->renderer().requestCapture((std::filesystem::path(m_pictures) / (file + ".png")).string());
}

RaidScene* FlatsTest::raid() const { return dynamic_cast<RaidScene*>(m_app->scene()); }
RaidScene* FlatsTest::playing() const { return raid() && raid()->playing() ? raid() : nullptr; }

size_t FlatsTest::exit(const std::string& name) const {
    const auto& all = raid()->game().map().exits;
    return static_cast<size_t>(std::find_if(all.begin(), all.end(), [&](const ExitPlace& e) { return e.name == name; }) - all.begin());
}

void FlatsTest::face(const vec3& at) {
    Sim& sim = raid()->game().sim();
    const vec3 d = at - sim.camera(1.0f).eye;
    sim.setLook(std::atan2(-d.x, -d.z), std::atan2(d.y, std::max(glm::length(vec2(d.x, d.z)), 0.1f)));
}

void FlatsTest::letGo() {
    if (m_walking) press(SDL_SCANCODE_W, false);
    m_walking = false;
    m_speed = 1.0f;
}

bool FlatsTest::swim(const vec3& to, float near) {
    const vec3 feet = raid()->game().sim().motor().feet();
    if (across(feet, to) < near) {
        letGo();
        return true;
    }
    raid()->game().sim().setLook(std::atan2(feet.x - to.x, feet.z - to.z), -0.1f);
    if (!m_walking) press(SDL_SCANCODE_W, true);
    m_walking = true;
    m_speed = across(feet, to) > kNear ? kFast : 1.0f;
    return false;
}

// The way is looked for again in every frame, so that nothing pushes you off it. What stands on the way and is not in
// the ways of the machines is jumped at, and then it is said where that was.
bool FlatsTest::walk(const vec3& to, float near, bool straight) {
    RaidGame& g = raid()->game();
    const vec3 feet = g.sim().motor().feet();
    const double now = g.raid()->seconds();
    if (across(m_goal, to) > 0.1f || !m_walking) m_goal = to, m_last = feet, m_clock = now, m_still = 0.0f;
    if (across(feet, to) < near && std::abs(feet.y - to.y) < 2.0f) {
        letGo();
        return true;
    }
    if (across(feet, m_last) > 1.0f) {
        m_walked += across(feet, m_last);
        m_last = feet, m_clock = now;
    }
    m_still = static_cast<float>(now - m_clock);
    if (m_still > kNoWay) {
        SD_WARN("selftest: no way on at {} ({}), to {}", whereText(feet), g.ground().siteAt(feet), whereText(to));
        picture("stuck-" + std::to_string(++m_stuck));
        m_clock = now;
        if (m_stuck > 5) check(false, "it gets there");
    }
    if (m_still > 1.5f && m_frame % 15 == 0) tap(SDL_SCANCODE_SPACE);
    const auto way = [&](Navigation* nav) {
        const auto from = nav->nearestPoint(feet, vec3(3.0f, 2.0f, 3.0f)), end = nav->nearestPoint(to, vec3(3.0f, 2.0f, 3.0f));
        return from && end ? nav->findPath(*from, *end) : std::vector<vec3>{};
    };
    std::vector<vec3> path;
    if (!straight) path = way(&raid()->navigation());
    if (path.empty() && !straight) path = way(g.sim().context().smallNav);
    const auto next = std::find_if(path.begin(), path.end(), [&](const vec3& p) { return across(p, feet) > 0.7f; });
    const vec3 aim = next == path.end() || across(feet, to) < 2.0f ? to : *next; // the last steps straight there, also down from a case
    m_speed = across(aim, feet) > kNear ? kFast : across(aim, feet) > 2.0f ? 4.0f : 2.0f;
    g.sim().setLook(std::atan2(feet.x - aim.x, feet.z - aim.z), -0.1f);
    if (!m_walking) press(SDL_SCANCODE_W, true);
    m_walking = true;
    return false;
}

void FlatsTest::onFrame(float) {
    ++m_frame;
    std::erase_if(m_releases, [&](const auto& r) {
        if (m_frame < r.second) return false;
        press(r.first, false);
        return true;
    });
    if (RaidScene* r = playing()) {
        Sim& sim = r->game().sim();
        // This is about the way, not about the fight: it is counted what would have hurt, and you live through it.
        if (m_lives && sim.alive() && sim.health() < 100.0f) m_hurt += 100.0f - sim.health(), sim.setHealth(100.0f);
        const auto& all = sim.robots();
        m_seen |= std::any_of(all.begin(), all.end(), [](const auto& m) { return !m->dead() && m->mood() == Mood::Hostile; });
        m_app->setTimeScale(m_speed);
    }
    if (m_through || m_frame < m_next) return;
    const double now = m_app->timing().timeSeconds;
    if (m_steps.empty() || m_failures > 0) {
        letGo();
        m_through = true;
        m_app->quit();
        return;
    }
    Step& s = m_steps.front();
    if (!m_acted) {
        m_acted = true;
        m_since = now;
        if (s.act) s.act();
        return;
    }
    if (!s.done()) {
        if (now - m_since > m_patience) check(false, s.what);
        return;
    }
    const Step now_ = std::move(s);
    m_steps.pop_front();
    check(true, now_.what);
    if (now_.look) now_.look();
    m_acted = false;
    m_next = m_frame + kPause;
}

// --- What it plays ----------------------------------------------------------------------------

void FlatsTest::script() {
    const auto then = [this](std::string what, std::function<void()> act, std::function<bool()> done, std::function<void()> look = {}) { m_steps.push_back({std::move(what), std::move(act), std::move(done), std::move(look)}); };
    const auto key = [this](SDL_Scancode k) { return [this, k] { tap(k); }; };
    m_app->saves().remove(RaidStore::kSlot);

    then("the start page opens on the Flats", {}, [this] { return raid() && raid()->starting(); }, [this] { check(raid()->game().ground().key() == std::string(kFlatsLand), "which are the real ones"); });
    then("Enter sets out", key(SDL_SCANCODE_RETURN), [this] { return playing() != nullptr; }, [this] {
        const RaidGame& g = raid()->game();
        check(across(g.sim().motor().feet(), g.ground().start().position) < 1.0f && g.ground().siteAt(g.sim().motor().feet()) == "Causeway", "at the end of the causeway");
        picture("1 the start");
    });
    // Its ground is under water when a raid begins; then the nearest case there that there is a way to.
    then("Cable Halls falls dry, with a case that there is a way to", {}, [this] {
        RaidGame& g = raid()->game();
        const vec3 from = g.sim().motor().feet();
        const auto begin = raid()->navigation().nearestPoint(from);
        float best = 1.0e9f;
        for (size_t i = 0; i < g.loot().cases().size(); ++i) {
            const Loot::Case& c = g.loot().cases()[i];
            const vec3 front = c.spot.position + yawForward(c.spot.yaw) * 1.3f;
            if (g.ground().siteAt(c.spot.position) != "Cable Halls" || across(front, from) >= best) continue;
            const auto end = raid()->navigation().nearestPoint(front, vec3(1.5f, 1.0f, 1.5f)); // the ways are those of wide machines
            if (end && begin && raid()->navigation().isReachable(*begin, *end)) best = across(front, from), m_case = static_cast<int>(i);
        }
        if (m_case < 0 && m_frame % 5 == 0) g.skipAhead(5.0f);
        return m_case >= 0;
    }, [this] { SD_INFO("selftest: {:.0f} s into the raid, with the water at {:.1f} m", raid()->game().raid()->seconds(), raid()->game().raid()->water()); });
    const auto spot = [this]() -> const Spot& { return raid()->game().loot().cases()[static_cast<size_t>(m_case)].spot; };
    then("on foot to Cable Halls, to the front of a case", {}, [this, spot] { return walk(spot().position + yawForward(spot().yaw) * 1.3f, 0.6f); }, [this] {
        const RaidGame& g = raid()->game();
        SD_INFO("selftest: {:.0f} m in {:.0f} s of the raid", m_walked, g.raid()->seconds());
        check(g.ground().siteAt(g.sim().motor().feet()) == "Cable Halls", "which is where you are");
    });
    then("E opens it, and it is searched thing by thing", [this] { press(SDL_SCANCODE_E, true); }, [this, spot] {
        if (raid()->searching()) {
            press(SDL_SCANCODE_E, false);
            const Loot& loot = raid()->game().loot();
            return !loot.searching(loot.cases()[static_cast<size_t>(m_case)]);
        }
        face(raid()->game().loot().middle(m_case));
        return false;
    }, [this] {
        picture("2 a case");
        Loot& loot = raid()->game().loot();
        const Store& holds = loot.cases()[static_cast<size_t>(m_case)].holds;
        const size_t slots = holds.slots.size();
        for (size_t i = 0; i < slots; ++i)
            if (const Stack s = holds.slots[i]; !s.empty()) m_found += loot.moveAny({Loot::Where::Case, static_cast<int>(i)}, Loot::Where::Pack, s.count, m_case);
        check(m_found > 0, "and " + std::to_string(m_found) + " things out of it go into the pack");
    });
    then("Tab closes it", key(SDL_SCANCODE_TAB), [this] { return !raid()->searching(); });
    then("a machine notices you", {}, [this] {
        if (m_seen) {
            letGo();
            return true;
        }
        const RaidGame& g = raid()->game();
        const vec3 feet = g.sim().motor().feet();
        const Robot* to = nullptr;
        for (const auto& r : g.sim().robots())
            if (!r->dead() && r->kind() != RobotKind::Lark && (!to || across(r->position(), feet) < across(to->position(), feet))) to = r.get();
        if (to) walk(to->position(), 4.0f);
        return false;
    }, [this] { picture("3 noticed"); });
    then("Esc pauses", key(SDL_SCANCODE_ESCAPE), [this] { return raid()->paused(); }, [this] { m_was = raid()->game().checkpoint(); });
    then("Down goes to \"Save and go to the start page\"", key(SDL_SCANCODE_DOWN), [] { return true; });
    then("Enter goes there", key(SDL_SCANCODE_RETURN), [this] { return raid() && raid()->starting(); }, [this] {
        RaidProfile p;
        check(RaidStore(m_app->saves()).read(p) && p.raid == m_was && p.ground == kFlatsLand, "the raid is in the file as it was");
    });
    then("Enter goes on with it", key(SDL_SCANCODE_RETURN), [this] { return playing() != nullptr; }, [this] {
        const Raid& r = *raid()->game().raid();
        check(r.number() == 1 && std::abs(r.seconds() - m_was["raid"]["seconds"].get<double>()) < 5.0, "where it was left");
        // The skip with the shortest way.
        const vec3 feet = raid()->game().sim().motor().feet();
        float best = 1.0e9f;
        for (const ExitPlace& e : raid()->game().map().exits)
            if (e.kind == ExitKind::Skip && across(e.at, feet) < best) best = across(e.at, feet), m_way = e.name;
        check(!m_way.empty(), "the nearest skip: " + m_way);
        m_walked = 0.0f;
    });
    wayOut({}, true);
    const auto land = FlatsLand::load();
    for (const ExitPlace& e : land->map().exits) wayOut(e.name, false);
}

// The first goes there on foot, whatever is on its way; for the others you are put down some steps away.
void FlatsTest::wayOut(const std::string& name, bool first) {
    const auto then = [this](std::string what, std::function<void()> act, std::function<bool()> done, std::function<void()> look = {}) { m_steps.push_back({std::move(what), std::move(act), std::move(done), std::move(look)}); };
    const auto key = [this](SDL_Scancode k) { return [this, k] { tap(k); }; };
    const auto place = [this]() -> const ExitPlace& { return raid()->game().map().exits[exit(m_way)]; };
    const std::string about = first ? "the skip" : name;
    if (!first)
        then(about + ": Enter sets out", key(SDL_SCANCODE_RETURN), [this] { return playing() != nullptr; }, [this, name] { m_way = name; });
    const auto kind = [this, place](ExitKind k) { return place().kind == k; };
    if (!first)
        then(about + ": the key, if it needs one", [this, kind, place] {
            RaidGame& g = raid()->game();
            if (!kind(ExitKind::Hatch)) return;
            // The nearest that lies about.
            const auto things = g.ground().things();
            const RaidThing* at = nullptr;
            for (const RaidThing& t : things)
                if (t.item == kHatchKey && (!at || across(t.at, place().at) < across(at->at, place().at))) at = &t;
            check(at != nullptr, "there is a key on the Flats");
            if (!at) return;
            check(across(at->at, place().at) < 150.0f, "in the same site as the hatch, " + std::to_string(static_cast<int>(across(at->at, place().at))) + " m away");
            // Not under water, and where you can go: the ways open as the water leaves them.
            std::optional<vec3> by;
            for (int k = 0; k < 120 && !by; ++k) {
                if (g.raid()->water() < at->at.y - 0.5f) by = raid()->navigation().nearestPoint(at->at, vec3(3.0f, 1.5f, 3.0f));
                if (!by && g.sim().context().smallNav && g.raid()->water() < at->at.y - 0.5f) by = g.sim().context().smallNav->nearestPoint(at->at, vec3(2.0f, 1.5f, 2.0f));
                if (!by) g.skipAhead(5.0f);
            }
            check(by.has_value(), "where you can go");
            if (by) g.sim().motor().teleport(*by + vec3(0.0f, 0.1f, 0.0f));
        }, [this, kind] {
            RaidGame& g = raid()->game();
            if (!kind(ExitKind::Hatch) || g.loot().pack.count(kHatchKey) > 0) return true;
            for (const Loot::Item& i : g.loot().ground())
                if (i.stack.item == kHatchKey && across(g.loot().position(i), g.sim().motor().feet()) < 4.0f) face(g.loot().position(i));
            if (m_frame % 12 == 0) tap(SDL_SCANCODE_E);
            return false;
        });
    then(about + ": to where it is called from", [this, first, place] {
        RaidGame& g = raid()->game();
        const size_t i = exit(m_way);
        const Raid::Window w = g.raid()->window(i);
        if (first) return;
        if (w.from > g.raid()->seconds()) g.skipAhead(static_cast<float>(w.from - g.raid()->seconds()) + 20.0f);
        const vec3 at = g.raid()->afloat(place().at), board = g.raid()->afloat(place().board);
        if (place().kind == ExitKind::Boat) { // from the side of the boat, afloat
            g.sim().motor().teleport(at + (board - at) * 2.0f + vec3(0.0f, -1.0f, 4.0f));
            return;
        }
        if (place().kind == ExitKind::Gate) { // from the land's side, as you came
            const auto by = raid()->navigation().nearestPoint(at + yawForward(place().yaw) * -8.0f, vec3(3.0f));
            g.sim().motor().teleport(by.value_or(at + yawForward(place().yaw) * -8.0f) + vec3(0.0f, 0.1f, 0.0f));
            return;
        }
        // Any free place some steps away that there is a way from.
        for (int k = 0; k < 16; ++k) {
            const float a = static_cast<float>(k) * math::kTau / 16.0f;
            const auto by = raid()->navigation().nearestPoint(at + vec3(std::sin(a), 0.0f, std::cos(a)) * 9.0f, vec3(1.0f, 1.5f, 1.0f));
            const auto end = raid()->navigation().nearestPoint(at, vec3(2.0f, 1.5f, 2.0f));
            if (!by || !end || !raid()->navigation().isReachable(*by, *end)) continue;
            g.sim().motor().teleport(*by + vec3(0.0f, 0.1f, 0.0f));
            return;
        }
        check(false, "there is a way to it");
    }, [this, first, place, kind, rounding = false]() mutable {
        if (!playing()) return kind(ExitKind::Gate) && raid() && raid()->reporting(); // through
        const Raid& r = *raid()->game().raid();
        if (first && m_way == "Skip C") {
            // At Cable Halls the straight approach clips the west end of the concrete
            // barrier (x -142 to -138, z 111.6 to 112.4). Use the open apron south of it.
            const vec3 feet = raid()->game().sim().motor().feet();
            if (feet.x > -146.0f && feet.x < -142.0f && feet.z > 108.0f && feet.z < 113.0f) rounding = true;
            if (rounding) {
                if (!walk({-144.0f, -4.0f, 115.0f}, 0.7f, true)) return false;
                rounding = false;
            }
        }
        if (kind(ExitKind::Gate)) {
            walk(place().at, 0.1f);
            return false;
        }
        const vec3 at = r.afloat(place().at);
        return kind(ExitKind::Boat) ? swim(at, 2.0f) : walk(at, 2.0f);
    }, [this, first, kind] {
        if (kind(ExitKind::Gate)) return;
        RaidGame& g = raid()->game();
        const size_t i = exit(m_way);
        if (first) {
            SD_INFO("selftest: {:.0f} m from Cable Halls, {:.0f} s into the raid, hurt by {:.0f}", m_walked, g.raid()->seconds(), m_hurt);
            const double from = g.raid()->window(i).from;
            if (g.raid()->seconds() < from) {
                check(g.prompt() == m_way + ": " + g.raid()->status(i), "it says when: " + g.prompt());
                g.skipAhead(static_cast<float>(from - g.raid()->seconds()) + 1.0f);
            }
        }
        const std::string says = g.prompt();
        check(says.starts_with(kind(ExitKind::Skip) ? "Call the skip" : kind(ExitKind::Boat) ? "Ring for the boat" : "Open the hatch and leave"), "it says what E does: " + says);
    });
    then(about + ": E", [this, kind] {
        if (!kind(ExitKind::Gate)) tap(SDL_SCANCODE_E);
    }, [this, kind] {
        if (kind(ExitKind::Gate) || kind(ExitKind::Hatch)) return raid()->reporting();
        return raid()->game().raid()->exit(exit(m_way)).state == Raid::ExitState::Coming;
    });
    then(about + ": what you called comes", {}, [this, kind] {
        if (kind(ExitKind::Gate) || kind(ExitKind::Hatch)) return true;
        const size_t i = exit(m_way);
        m_speed = 4.0f;
        face(raid()->game().raid()->afloat(raid()->game().map().exits[i].board) + vec3(0.0f, 1.0f, 0.0f));
        const RaidGame& g = raid()->game();
        const bool there = g.raid()->exit(i).state == Raid::ExitState::Here && raid()->rideThere(i);
        if (!there && m_frame % 600 == 0) // says why, should it never come
            SD_INFO("selftest: waiting for {}: {}, {}, {:.0f} s into the raid, health {:.0f}", m_way, g.raid()->status(i),
                    raid()->rideThere(i) ? "to be seen" : "not to be seen", g.raid()->seconds(), g.sim().health());
        return there;
    }, [this, kind] {
        m_speed = 1.0f;
        if (!kind(ExitKind::Gate) && !kind(ExitKind::Hatch)) picture(m_way);
    });
    then(about + ": in, out and the result page", {}, [this, place, kind] {
        if (raid()->reporting()) return true;
        if (!playing()) return false;
        const vec3 board = raid()->game().raid()->afloat(place().board);
        kind(ExitKind::Boat) ? swim(board, 0.3f) : walk(board, 0.3f);
        return false;
    }, [this, first] {
        letGo();
        const std::optional<RaidResult>& r = raid()->result();
        check(r && r->how == RaidEnd::Left && r->exit == m_way, "it says you left there");
        RaidProfile p;
        check(RaidStore(m_app->saves()).read(p) && !p.inRaid(), "the file has no raid to go on with");
        if (first) check(r && static_cast<int>(r->home.size()) > 0, "and what you found is at home");
        if (first) picture("4 the result");
    });
    then(about + ": Enter leads to the start page", key(SDL_SCANCODE_RETURN), [this] { return raid() && raid()->starting(); });
}

int FlatsTest::finish() {
    if (!m_through) check(false, "it closed before its end");
    SD_INFO("selftest: {} ({:.0f} hurt on the way, stuck {} times)", m_failures ? "FAILED" : "all passed", m_hurt, m_stuck);
    return m_failures ? 1 : 0;
}

} // namespace wl
