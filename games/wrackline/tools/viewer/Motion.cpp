#include "Motion.h"
#include "Containers.h"
#include "ExitMotion.h"
#include "PlayerGravity.h"
#include "PlayerModel.h"
#include "WorkMotion.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace wl::viewer {
namespace {
enum class Action {
    Idle, Market, Walk, Jog, Sprint, Back, Left, Right, Stop, Turn, Crouch, Sneak,
    Aim, AimWalk, ChangeSide, Fire, Burst, Kick, Reload, Dry, Resume, Swap, Part,
    Bandage, Stim, Stow, Tool, Winch, Jump, Slide, Roll, Climb, Swim, Hang, Ride,
    Search, Control, Exit, Down
};
struct Clip {
    const char* group;
    std::string name;
    float seconds;
    Action action;
    int variant = 0;
};
const Tuning& tuning() {
    static const Tuning values = [] { Tuning t; loadTuning(t); return t; }();
    return values;
}
const std::vector<Container>& containers() {
    static const auto cases = [] { std::vector<Container> v; loadContainers(v); return v; }();
    return cases;
}
const std::vector<Clip>& library() {
    static const auto all = [] {
        using A = Action;
        const auto& t = tuning();
        float longest = 0.0f;
        for (const auto& w : t.weapons)
            longest = std::max(longest, (w.shellByShell ? 3.0f * w.reload : std::max(w.reload, w.reloadEmpty)) * t.reload.practice);
        std::vector<Clip> clips{
            {"Idle", "Standing", 10, A::Idle}, {"Idle", "Market / empty hands", 10, A::Market},
            {"Movement", "Walk", 4, A::Walk}, {"Movement", "Jog", 4, A::Jog},
            {"Movement", "Sprint", 4, A::Sprint}, {"Movement", "Backpedal", 4, A::Back},
            {"Movement", "Strafe left", 4, A::Left}, {"Movement", "Strafe right", 4, A::Right},
            {"Movement", "Idle / walk / stop", 6, A::Stop}, {"Movement", "Turn in place", 4, A::Turn},
            {"Movement", "Crouch / rise", 3, A::Crouch}, {"Movement", "Crouch walk", 4, A::Sneak},
            {"Combat", "Raise and lower aim", 3, A::Aim}, {"Combat", "Aimed walk", 4, A::AimWalk},
            {"Combat", "Shoulder switch", 4, A::ChangeSide}, {"Combat", "Hip fire", 2, A::Fire},
            {"Combat", "Aimed fire", 3, A::Burst}, {"Combat", "Front kick", 2, A::Kick},
            {"Handling", "Tactical reload", longest + 1.4f, A::Reload},
            {"Handling", "Empty reload", longest + 1.4f, A::Dry},
            {"Handling", "Resume reload", longest + 1.4f, A::Resume},
            {"Handling", "Weapon swap", 3, A::Swap},
            {"Handling", "Change sight", 3, A::Part, static_cast<int>(GunSlot::Sight)},
            {"Handling", "Change magazine", 3, A::Part, static_cast<int>(GunSlot::Magazine)},
            {"Handling", "Change barrel", 3, A::Part, static_cast<int>(GunSlot::Barrel)},
            {"Handling", "Change stock", 3, A::Part, static_cast<int>(GunSlot::Stock)},
            {"Equipment", "Bandage", t.health.bandageTime + 1.5f, A::Bandage},
            {"Equipment", "Stim", t.health.stimTime + 1.5f, A::Stim},
            {"Equipment", "Stow for gadget", 3, A::Stow}, {"Equipment", "Line gun / hook", 4, A::Tool},
            {"Equipment", "Line gun / winch", 4, A::Winch},
            {"Traversal", "Running jump", 3, A::Jump}, {"Traversal", "Slide", 3, A::Slide},
            {"Traversal", "Roll forward", 2.5f, A::Roll}, {"Traversal", "Roll back", 2.5f, A::Roll, 1},
            {"Traversal", "Roll left", 2.5f, A::Roll, 2}, {"Traversal", "Roll right", 2.5f, A::Roll, 3},
            {"Traversal", "Low mantle", 2.5f, A::Climb}, {"Traversal", "High mantle", 3, A::Climb, 1},
            {"Traversal", "Swim", 5, A::Swim}, {"Traversal", "Traverse line", 5, A::Hang},
            {"Traversal", "Ride trolley", 5, A::Ride},
            {"Loot", "Search wreck", 5, A::Search, -1}, {"Loot", "Search bag", 5, A::Search, -2}
        };
        int i = 0;
        for (const auto& c : containers()) clips.push_back({"Loot", c.name, 5, A::Search, i++});
        constexpr const char* controls[] = {"Archive", "Relay", "Single switch", "Double switch", "Optics", "Intake valve", "Return valve", "Press"};
        static_assert(sizeof(controls) / sizeof(*controls) == static_cast<size_t>(Device::Count));
        for (int d = 0; d < static_cast<int>(Device::Count); ++d) {
            WorkMotion work;
            work.device = static_cast<Device>(d);
            clips.push_back({"Controls", controls[d], work.duration() + 1.2f, A::Control, d});
        }
        clips.push_back({"Exits", "Gate", 3.4f, A::Exit, static_cast<int>(ExitKind::Gate)});
        clips.push_back({"Exits", "Hatch", 3.4f, A::Exit, static_cast<int>(ExitKind::Hatch)});
        clips.push_back({"Exits", "Skip", 8, A::Exit, static_cast<int>(ExitKind::Skip)});
        clips.push_back({"Exits", "Boat", 8, A::Exit, static_cast<int>(ExitKind::Boat)});
        clips.push_back({"Damage", "Death", 3, A::Down});
        return clips;
    }();
    return all;
}
const Clip& clip(int index) {
    return library()[static_cast<size_t>(std::clamp(index, 0, static_cast<int>(library().size()) - 1))];
}

void reload(PlayerPose& p, float time, Action action) {
    const size_t g = static_cast<size_t>(p.weapon);
    const auto& w = tuning().weapons[g];
    auto& r = p.load;
    const bool dry = action != Action::Reload;
    const bool resume = action == Action::Resume && !w.shellByShell;
    const float length = std::max(0.05f, (dry && !w.shellByShell ? w.reloadEmpty : w.reload) * tuning().reload.practice);
    const float beat = time / length + (resume ? kMagazineOut : 0.0f);
    if (beat >= (w.shellByShell ? 3.0f : 1.0f)) return;
    r.active = time >= 0;
    r.dry = dry;
    r.resumed = resume;
    r.shells = w.shellByShell;
    r.length = length;
    r.loaded = w.shellByShell ? static_cast<int>(std::max(0.0f, beat)) : 0;
    if (r.active) p.reload = r.at = beat - static_cast<float>(r.loaded);
    const auto& beats = reloadBeats(p.weapon, dry);
    r.out[g] = !w.shellByShell && ((resume && !r.active) || (r.active && beat >= kMagazineOut && beat < beats.in));
    r.open[g] = dry && staysOpen(p.weapon) && (!r.active || beat < (beats.home > 0 ? beats.home : beats.in));
}

void search(PlayerPose& p, int variant, float time) {
    if (time < 0 || time >= 3.6f) return;
    auto& v = p.search;
    v.id = variant + 2;
    v.yaw = math::kPi;
    v.at = {0, 0, -1};
    if (variant >= 0) {
        const auto& c = containers()[static_cast<size_t>(variant)];
        v.half = c.half();
        v.how = &c.opening;
        v.mount = c.mount;
        v.at.z = -v.half.z - c.opening.stand;
    } else {
        v.kind = variant == -1 ? SearchView::Kind::Wreck : SearchView::Kind::Bag;
        v.half = variant == -1 ? vec3(0.55f, 0.31f, 0.48f) : vec3(0.25f, 0.18f, 0.18f);
        v.at.z = -v.half.z - 0.52f;
    }
    v.openTime = 1.6f;
    v.progress = math::saturate(time / v.openTime);
    v.opening = v.progress < 1;
    v.open = math::saturate((v.progress - 0.35f) / 0.65f);
    v.searching = !v.opening;
    const float found = std::max(0.0f, time - v.openTime);
    v.found = static_cast<int>(found);
    v.find = found - static_cast<float>(v.found);
    v.item = "bolts";
}
}
int clipCount() { return static_cast<int>(library().size()); }
const char* clipName(int index) { return clip(index).name.c_str(); }
const char* clipGroup(int index) { return clip(index).group; }
float clipDuration(int index) { return clip(index).seconds; }

void sample(PlayerPose& p, int index, float time) {
    const auto& c = clip(index);
    const float t = std::clamp(time, 0.0f, c.seconds);
    const auto& data = tuning();
    const auto& move = data.move;
    const auto& w = data.weapons[static_cast<size_t>(p.weapon)];
    const auto ramp = [t](float a, float b) { return glm::smoothstep(a, b, t); };
    const auto during = [t](float a, float b) { return t >= a && t < b; };
    const auto progress = [t](float a, float duration) { return t < a ? 1.0f : math::saturate((t - a) / duration); };
    const vec3 forward(0, 0, -1), right(1, 0, 0);
    const auto travel = [&](vec3 dir, float speed, float distance) {
        p.feet = dir * distance;
        p.velocity = dir * speed;
        p.stride = math::kPi * distance / stepLength(speed, -dir.z);
    };
    const auto walk = [&](vec3 dir, float speed) { travel(dir, speed, speed * t); };
    const float ready = 0.5f;
    using A = Action;
    p.load.fresh = true;
    switch (c.action) {
    case A::Idle: break;
    case A::Market:
        p.has.fill(false);
        p.bare = true;
        p.hasTool = false;
        break;
    case A::Walk: walk(forward, 2.6f); break;
    case A::Jog: walk(forward, move.jogSpeed); break;
    case A::Sprint: walk(forward, move.sprintSpeed); p.sprinting = true; break;
    case A::Back: walk(-forward, move.backSpeed); break;
    case A::Left: walk(-right, move.jogSpeed); break;
    case A::Right: walk(right, move.jogSpeed); break;
    case A::Stop: {
        // Integrate the smooth start and stop so the planted foot stays on the ground.
        const auto run = [t](float start) {
            const float u = math::saturate((t - start) / 0.5f);
            return 0.5f * u * u * u * (1 - 0.5f * u) + std::max(0.0f, t - start - 0.5f);
        };
        travel(forward, 2.6f * (ramp(1, 1.5f) - ramp(4, 4.5f)), 2.6f * (run(1) - run(4)));
        p.stride = math::kPi * -p.feet.z / stepLength(2.6f, 1);
        break;
    }
    case A::Turn: p.yaw += math::kPi * (ramp(0.4f, 1.6f) - ramp(2.4f, 3.6f)); break;
    case A::Crouch: p.crouch = ramp(ready, ready + move.crouchTime) - ramp(2, 2 + move.crouchTime); break;
    case A::Sneak: p.crouch = 1; walk(forward, move.crouchSpeed); break;
    case A::Aim: p.aim = ramp(ready, ready + w.aimTime) - ramp(2, 2 + w.aimTime); break;
    case A::AimWalk: p.aim = 1; walk(forward, move.aimSpeed); break;
    case A::ChangeSide:
        p.aim = 1;
        p.side *= 1 - 2 * (ramp(0.7f, 1.1f) - ramp(2.5f, 2.9f));
        break;
    case A::Fire:
    case A::Burst: {
        const bool aimed = c.action == A::Burst;
        if (aimed) p.aim = ramp(0.2f, 0.2f + w.aimTime) - ramp(2.3f, 2.3f + w.aimTime);
        const float elapsed = t - 0.8f;
        if (elapsed >= 0 && !p.bare) {
            const float interval = static_cast<float>(std::max(1, w.stepsBetweenShots)) / 60.0f;
            const float shots = aimed ? std::floor(std::min(elapsed, 1.1f) / interval) : 0;
            p.sinceShot = elapsed - shots * interval;
            const float lift = 1 - math::saturate(p.sinceShot / std::max(0.01f, data.shooting.kickTime));
            p.kick = lift * lift;
        }
        break;
    }
    case A::Kick: p.melee = progress(ready, 0.60f); break;
    case A::Reload:
    case A::Dry:
    case A::Resume: if (!p.bare) reload(p, t - ready, c.action); break;
    case A::Swap: {
        if (p.bare) break;
        int target = p.nextWeapon;
        if (target == p.weapon || !p.has[static_cast<size_t>(target)]) {
            target = p.weapon;
            for (int g = 0; g < kWeaponCount; ++g)
                if (p.has[static_cast<size_t>(g)] && g != p.weapon) { target = g; break; }
        }
        if (target == p.weapon || t < ready) break;
        p.nextWeapon = target;
        p.swapTime = std::max(0.01f, data.weapons[static_cast<size_t>(target)].swapTime);
        p.swap = progress(ready, p.swapTime);
        if (p.swap >= 0.5f) p.weapon = target;
        break;
    }
    case A::Part:
        if (!p.bare) {
            p.changing = static_cast<GunSlot>(c.variant);
            p.change = progress(ready, 1.8f);
        }
        break;
    case A::Bandage: p.bandage = progress(ready, data.health.bandageTime); break;
    case A::Stim: p.stim = progress(ready, data.health.stimTime); break;
    case A::Stow: p.gunLowered = during(ready, 2); break;
    case A::Tool:
    case A::Winch:
        p.hasTool = true;
        p.tool = during(0.3f, 3.2f);
        p.toolOut = during(1.1f, 2.9f);
        p.toolPulls = c.action == A::Winch && during(1.4f, 2.8f) ? 1.0f : 0.0f;
        break;
    case A::Jump: {
        walk(forward, move.jogSpeed);
        const float air = 2 * move.jumpSpeed / kPlayerGravity;
        const float u = t - 0.85f;
        if (u >= 0 && u < air) {
            p.state = MoveState::Air;
            p.feet.y = u * (move.jumpSpeed - 0.5f * kPlayerGravity * u);
            p.velocity.y = p.rising = move.jumpSpeed - kPlayerGravity * u;
        }
        break;
    }
    case A::Slide: {
        const float timeIn = std::clamp(t - ready, 0.0f, move.slideTime);
        const float speed = math::lerp(move.slideSpeed, move.slideEndSpeed, timeIn / move.slideTime);
        const float distance = move.sprintSpeed * std::min(t, ready) + 0.5f * (move.slideSpeed + speed) * timeIn +
                               move.slideEndSpeed * std::max(0.0f, t - ready - move.slideTime);
        p.sprinting = t < ready;
        travel(forward, p.sprinting ? move.sprintSpeed : speed, distance);
        if (during(ready, ready + move.slideTime)) p.state = MoveState::Slide;
        p.crouch = ramp(ready, ready + 0.14f) - ramp(ready + move.slideTime, ready + move.slideTime + 0.2f);
        break;
    }
    case A::Roll: {
        const vec3 directions[]{forward, -forward, -right, right};
        p.rollDirection = directions[c.variant];
        const float u = math::saturate((t - ready) / move.rollTime);
        p.feet = p.rollDirection * (move.rollDistance * glm::smoothstep(0.0f, 1.0f, u));
        if (during(ready, ready + move.rollTime)) {
            p.state = MoveState::Roll;
            p.roll = u;
            p.crouch = 1;
            p.velocity = p.rollDirection * (6 * u * (1 - u) * move.rollDistance / move.rollTime);
        }
        break;
    }
    case A::Climb: {
        const bool high = c.variant != 0;
        const float length = high ? move.mantleHighTime : move.mantleLowTime;
        const float u = math::saturate((t - ready) / length);
        p.ledge = {0, high ? 1.65f : 0.85f, -0.45f};
        p.feet = {0, p.ledge.y * glm::smoothstep(0.0f, 0.72f, u), -0.95f * glm::smoothstep(0.25f, 1.0f, u)};
        if (during(ready, ready + length)) {
            p.state = MoveState::Climb;
            p.climbsLedge = true;
            p.climb = u;
            p.gunLowered = high;
        }
        break;
    }
    case A::Swim: p.state = MoveState::Swim; p.gunLowered = true; walk(forward, 2); break;
    case A::Hang:
    case A::Ride:
        p.state = MoveState::Hang;
        p.gunLowered = true;
        p.line.slides = c.action == A::Ride;
        walk(forward, p.line.slides ? 5.0f : 0.9f);
        p.line.along = -p.feet.z;
        break;
    case A::Search: search(p, c.variant, t - ready); break;
    case A::Control: {
        WorkMotion work;
        work.device = static_cast<Device>(c.variant);
        work.t = t - ready;
        work.anchor = {0, work.device == Device::Archive ? 0.65f : work.device == Device::Relay ? 1.34f : 1.22f, -0.75f};
        work.pose(p);
        break;
    }
    case A::Exit: {
        ExitPlace place;
        place.kind = static_cast<ExitKind>(c.variant);
        place.board = {0, 0, 3};
        place.half = {1.8f, 0.4f};
        exitFilm(place, c.variant, 0, t).pose(place, 0, p);
        break;
    }
    case A::Down: p.alive = t < 0.8f; break;
    }
    p.gunLowered = p.gunLowered || p.bare || p.tool || p.bandage < 1 || p.stim < 1 || !p.alive;
    p.gun = gunLine(p.feet, p.crouch, p.yaw, p.pitch, p.side, p.weapon);
}
} // namespace wl::viewer
