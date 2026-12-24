// The kinds of containers: what their file may say, how their parts move, where hands and eyes find them, and what is
// seen in one that is open. And each of them by the real rules: one press, a second, and searched to the end.
#include "Fight.h"
#include "Loot.h"
#include "LootFiles.h"
#include "render/Model.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>

namespace wl {

namespace {

const std::vector<Container>& kinds() {
    static const std::vector<Container> all = shippedLoot().containers;
    return all;
}
const Container& kind(const std::string& id) {
    const Container* c = findContainer(kinds(), id);
    REQUIRE(c);
    return *c;
}
const Opening::Part& mainPart(const Container& c) {
    for (const Opening::Part& p : c.opening.parts)
        if (!p.fastening()) return p;
    FAIL(c.id, " has only latches");
    return c.opening.parts[0];
}
int mainIndex(const Container& c) { return static_cast<int>(&mainPart(c) - c.opening.parts.data()); }

std::string swapped(std::string text, const std::string& from, const std::string& to) {
    const size_t at = text.find(from);
    REQUIRE_MESSAGE(at != std::string::npos, from);
    return text.replace(at, from.size(), to);
}

const vec3 kField(-20, 0, -35); // the empty lane

// One container in the yard, and someone who stands wherever a test says.
struct One : YardWorld {
    LootData data = shippedLoot();
    Loot loot;
    LootInput in;
    std::vector<LootEvent> events;

    explicit One(const std::string& id, bool navmesh = false, bool supply = false, u64 seed = 3) : YardWorld(navmesh), loot(world, physics, art, data, navmesh ? &nav : nullptr) {
        loot.start(seed, {{"yard", vec3(0.0f), {{{kField, 0.0f}, id, "tools, medicine", 3, supply}}}});
        REQUIRE(loot.cases().size() == 1);
    }
    const Loot::Case& box() const { return loot.cases()[0]; }
    void look(const vec3& feet, const vec3& at) { // both from the container's foot
        in.feet = kField + feet;
        in.eye = in.feet + vec3(0, 1.65f, 0);
        in.forward = glm::normalize(kField + at - in.eye);
    }
    void step(int n = 1) {
        for (int i = 0; i < n; ++i) {
            loot.step(in, kDt);
            in.use = false;
            physics.step(kDt);
            world.flushDestroyed();
            events.insert(events.end(), loot.events.begin(), loot.events.end());
            loot.events.clear();
            loot.noises.clear();
        }
    }
    bool ahead() {
        step();
        return loot.target().type == Loot::Target::Type::Case;
    }
    void search() {
        in.use = true;
        step(65);
        REQUIRE_FALSE(box().sealed);
        in.looking = 0;
        for (int i = 0; i < 1000 && loot.searching(box()); ++i) step();
        step();
    }
};

} // namespace

// --- The file -----------------------------------------------------------------------------------

TEST_CASE("containers: twelve kinds, each with a name, a size and a way to open") {
    CHECK(kinds().size() == 12);
    std::set<std::string> names;
    int walls = 0, lamps = 0;
    for (const Container& c : kinds()) {
        CAPTURE(c.id);
        CHECK(names.insert(c.name).second);
        walls += c.mount > 0.0f;
        lamps += c.lamp;
        CHECK(c.mount + c.size.y <= 2.0f); // you can reach into it
        const vec3 h = c.half();
        const Opening& o = c.opening;
        const bool tray = mainPart(c).angle == 0.0f;
        for (const float s : {-1.0f, 1.0f}) { // the box that is searched lies in it; a drawer's in front of it
            const vec3 p = o.inside + s * o.insideHalf - (tray ? mainPart(c).slide : vec3(0.0f));
            CHECK(std::abs(p.x) < h.x);
            CHECK(p.y > c.mount);
            CHECK(p.y < c.mount + c.size.y);
            CHECK(std::abs(p.z) < h.z);
        }
        for (const Opening::Grip& g : o.grips) {
            CHECK(std::abs(g.at.x) < h.x + 0.05f);
            CHECK(g.at.y > c.mount);
            CHECK(g.at.y < c.mount + c.size.y + 0.05f);
        }
    }
    CHECK(walls == 2);
    CHECK(lamps == 1);
    CHECK(kind(kSealedCase).lamp);
    CHECK(kind("steel_drum").round);
    CHECK(findContainer(kinds(), "loot_case") == nullptr);
}

TEST_CASE("containers: each model has a mesh for every part that moves, a tag, and leaves the space for the things free") {
    for (const Container& c : kinds()) {
        CAPTURE(c.id);
        const auto model = gltf::parseFile(std::string(WL_DATA_DIR) + "/../models/props/" + c.id + ".glb");
        REQUIRE(model);
        const auto count = [&](const std::string& name) { return std::count_if(model->parts.begin(), model->parts.end(), [&](const ModelData::Part& p) { return p.name == name; }); };
        const auto& parts = c.opening.parts;
        for (const Opening::Part& p : parts) CHECK(count(p.node) == 1);
        CHECK(count("body") == 1);
        CHECK(count("lamp") == (c.lamp ? 1 : 0));
        int tags = 0;
        for (const ModelData::Part& p : model->parts) {
            CAPTURE(p.name);
            tags += p.name.starts_with("seal");
            const auto at = std::find_if(parts.begin(), parts.end(), [&](const Opening::Part& o) { return o.node == p.name; });
            // Within the box that is solid, but for handles and hinges.
            const vec3 lo(p.transform * vec4(p.mesh.bounds().min, 1.0f)), hi(p.transform * vec4(p.mesh.bounds().max, 1.0f));
            CHECK(hi.x - lo.x < c.size.x + 0.21f);
            CHECK(lo.y > c.mount - 0.10f);
            CHECK(hi.y < c.mount + c.size.y + 0.11f);
            CHECK(lo.z > -c.half().z - 0.09f);
            CHECK(hi.z < c.half().z + 0.02f);
            // No corner of a mesh in the middle of where the things lie, as far as each part stands open.
            const mat4 open = at == parts.end() ? mat4(1.0f) : c.opening.pose(static_cast<int>(at - parts.begin()), 1.0f);
            int inside = 0;
            for (const Vertex& v : p.mesh.vertices) inside += glm::all(glm::lessThan(glm::abs(vec3(open * p.transform * vec4(v.position, 1.0f)) - c.opening.inside), 0.9f * c.opening.insideHalf));
            CHECK(inside == 0);
        }
        CHECK(tags == 1);
    }
}

TEST_CASE("containers: a mistake in the file is refused, explained, and changes nothing") {
    const std::string good = dataText("containers.json");
    const std::pair<std::string, const char*> bad[] = {
        {"", "parse"},
        {"{}", "no containers"},
        {"[]", "no containers"},
        {swapped(good, R"("size": [1.20, 0.62, 0.72])", R"("size": [1.20, 0, 0.72])"), "sealed_case: \"size\""},
        {swapped(good, R"("size": [1.20, 0.62, 0.72])", R"("size": [1.20, -0.62, 0.72])"), "more than 0"},
        {swapped(good, R"("size": [1.20, 0.62, 0.72])", R"("size": [1.20, 0.72])"), "three numbers"},
        {swapped(good, R"("size": [1.20, 0.62, 0.72], )", ""), "size"},
        {swapped(good, R"("name": "Sealed case")", R"("name": "")"), "no name"},
        {swapped(good, R"("stacks": [2, 4])", R"("stacks": [4, 2])"), "\"stacks\""},
        {swapped(good, R"("stacks": [2, 4])", R"("stacks": [0, 2])"), "\"stacks\""},
        {swapped(good, R"("sound": "wood")", R"("sounds": "wood")"), "\"sounds\", which means nothing here"},
        {swapped(good, R"("mount": 0.95)", R"("mount": -1)"), "\"mount\""},
        {swapped(good, R"({"node": "lever", "on": 0,)", R"({"node": "lever", "on": 1,)"), "cargo_box, \"lever\" is on part 1"},
        {swapped(good, R"({"node": "lever", "on": 0,)", R"({"node": "lever", "on": "dor",)"), "is on \"dor\""},
        {swapped(good, R"("off": [0, 0, -1], "on": 0, "hand": 0})", R"("off": [0, 0, -1], "on": 7, "hand": 0})"), "grip 0 is on part 7"},
        {swapped(good, R"("on": 0, "hand": 0})", R"("on": 0, "hand": 2})"), "\"hand\""},
        {swapped(good, R"({"node": "lid", )", "{"), "without a \"node\""},
        {swapped(good, R"("node": "latch_R")", R"("node": "latch_L")"), "twice"},
        {swapped(good, R"("node": "latch_R")", R"("node": "body")"), "no name for a part"},
        {swapped(good, R"("axis": [1, 0, 0], "degrees": 76)", R"("axis": [0, 0, 0], "degrees": 76)"), "points nowhere"},
        {swapped(good, R"("axis": [1, 0, 0], "degrees": 76)", R"("degrees": 76)"), "needs a \"hinge\" and an \"axis\""},
        {swapped(good, R"("degrees": 76, )", ""), "doesn't move"},
        {swapped(good, R"("when": [0.30, 1])", R"("when": [0.30, 1.5])"), "\"when\""},
        {swapped(good, R"("when": [0.30, 1])", R"("when": [0.5, 0.3])"), "\"when\""},
        {swapped(good, R"("inside half": [0.50, 0.16, 0.28])", R"("inside half": [0.50, 0, 0.28])"), "\"inside half\""},
        {swapped(good, R"("also": {"slide": [0, -0.34, 0.05])", R"("also": {"way": [0, -0.34, 0.05])"), "\"also\""},
        {swapped(good, R"("more": [{"inside": )", R"("more": [{"in": )"), "\"more\""},
        {swapped(good, R"("stand": 1.1)", R"("stand": 0)"), "\"stand\""},
        {swapped(good, R"("low": 1)", R"("low": 3)"), "\"low\""},
    };
    std::vector<Container> all = kinds();
    for (const auto& [text, says] : bad) {
        std::string error;
        CAPTURE(says);
        CHECK_FALSE(parseContainers(text, all, &error));
        CHECK_MESSAGE(error.find("data/containers.json: ") == 0, error);
        CHECK_MESSAGE(error.find(says) != std::string::npos, error);
        CHECK(all.size() == kinds().size());
    }
    CHECK_FALSE(parseContainers("{", all)); // without anyone asking why
    CHECK(parseContainers(swapped(good, R"({"node": "lever", "on": 0,)", R"({"node": "lever", "on": "door",)"), all));
    CHECK(findContainer(all, "cargo_box")->opening.parts[1].on == 0);
}

// --- How they open --------------------------------------------------------------------------------

TEST_CASE("containers: a part goes from shut to open, latches first, and a stop throws it back by less than 3 degrees") {
    for (const Container& c : kinds()) {
        CAPTURE(c.id);
        const Opening& o = c.opening;
        const Opening::Part& big = mainPart(c);
        for (size_t i = 0; i < o.parts.size(); ++i) {
            const Opening::Part& p = o.parts[i];
            const int part = static_cast<int>(i);
            CAPTURE(p.node);
            CHECK(o.amount(part, 0.0f) == 0.0f);
            CHECK(o.amount(part, 1.0f) == 1.0f);
            CHECK(o.pose(part, 0.0f) == mat4(1.0f));
            CHECK(p.alsoTo <= 1.0f);
            if (p.fastening()) CHECK(p.to <= big.from + 0.001f); // out of the way in time
            float most = 0.0f, was = 0.0f;
            for (int n = 0; n <= 1000; ++n) {
                const float t = static_cast<float>(n) / 1000.0f, a = o.amount(part, t);
                CHECK(a >= 0.0f);
                CHECK(a <= 1.0f);
                CHECK(std::abs(a - was) < 0.025f); // no jumps
                most = std::max(most, a);
                if (p.angle != 0.0f) CHECK(math::degrees((most - a) * std::abs(p.angle)) < 3.0f);
                else CHECK((most - a) * glm::length(p.slide) < 0.02f);
                was = a;
            }
        }
    }
}

TEST_CASE("containers: lids go up, doors and drawers come out, and never through whoever stands there") {
    constexpr float kBody = 0.25f;
    for (const Container& c : kinds()) {
        CAPTURE(c.id);
        const Opening& o = c.opening;
        const Opening::Part& p = mainPart(c);
        const int main = mainIndex(c);
        const float front = -c.half().z, foot = c.mount, top = c.mount + c.size.y;
        const vec3 person(0.0f, 0.0f, front - o.stand);
        const auto lip = [&](float t) { // the edge that comes first: of a lid the middle of its front, of a door its free side
            const vec3 at = std::abs(p.axis.y) > 0.7f && p.angle != 0.0f ? vec3(o.rim.x, 0.5f * (foot + top), front) : p.axis.z != 0.0f && p.angle != 0.0f ? vec3(-c.half().x, top, 0.0f) : vec3(0.0f, top, front);
            return vec3(o.pose(main, t) * vec4(at, 1.0f));
        };
        if (p.angle == 0.0f) CHECK(lip(1.0f).z < lip(0.0f).z - 0.3f);
        else if (std::abs(p.axis.y) > 0.7f) CHECK(lip(1.0f).z < front - 0.3f);
        else if (p.falls < 1.0f) { // let go: down beside the box, on the floor and leaning on it
            const vec3 low = vec3(o.pose(main, 1.0f) * vec4(c.half().x, top, 0.0f, 1.0f)), high = vec3(o.pose(main, 1.0f) * vec4(-c.half().x, top - 0.03f, 0.0f, 1.0f));
            CHECK(low.y == doctest::Approx(foot).epsilon(0.04));
            CHECK(high.x == doctest::Approx(c.half().x).epsilon(0.1));
            CHECK(high.y > foot + 0.3f);
            CHECK(high.y < top - 0.1f);
            for (int n = 0; n <= 60; ++n) { // over the rim, not through it
                const float t = math::lerp(p.from, p.to, static_cast<float>(n) / 60.0f);
                for (float x = -c.half().x; x <= c.half().x; x += 0.02f) {
                    const vec3 q = vec3(o.pose(main, t) * vec4(x, p.hinge.y, 0.0f, 1.0f));
                    INFO("at ", n, " of 60: ", q.x, ", ", q.y);
                    CHECK((std::abs(q.x) > c.half().x - 0.02f || q.y > p.hinge.y - 0.03f));
                    CHECK(q.y > foot - 0.02f);
                }
            }
        } else CHECK(lip(p.from + 0.75f * (p.to - p.from)).y > lip(0.0f).y + 0.15f); // it may go down behind the box after
        CHECK(c.fromFront() == (p.angle == 0.0f || std::abs(p.axis.y) > 0.7f));
        // Everything that sweeps through the room before it: the moving front, and what hands hold on to.
        std::vector<std::pair<int, vec3>> points;
        for (const float x : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f})
            for (const float y : {foot, top}) {
                const float across = std::abs(p.axis.y) > 0.7f && p.angle != 0.0f ? math::lerp(o.rim.x, p.hinge.x, 0.5f * (x + 1.0f)) : x * c.half().x;
                points.push_back({main, {across, y, front}});
            }
        for (const Opening::Grip& g : o.grips) points.push_back({g.on, g.at});
        for (int n = 0; n <= 60; ++n)
            for (const auto& [part, at] : points) {
                const vec3 q = vec3(o.pose(part, static_cast<float>(n) / 60.0f) * vec4(at, 1.0f));
                if (q.y > 1.85f) continue;
                INFO("at ", n, " of 60: ", q.x, ", ", q.y, ", ", q.z);
                CHECK(glm::length(vec2(q.x - person.x, q.z - person.z)) > kBody);
                if (p.angle != 0.0f && std::abs(p.axis.y) > 0.7f) CHECK(q.z < front + 0.03f); // nor back through its own box
            }
        // A held grip goes the way of its part.
        for (size_t g = 0; g < o.grips.size(); ++g) {
            const vec3 from = o.grip(static_cast<int>(g), o.grips[g].from), to = o.grip(static_cast<int>(g), o.grips[g].to);
            CHECK(glm::distance(from, to) > 0.05f);
        }
    }
}

// --- Where eyes find them -------------------------------------------------------------------------

TEST_CASE("containers: you aim at the place on its front that you look at") {
    const Container& c = kind("cargo_box"); // 2 m wide
    const vec3 eye(0.9f, 1.65f, -1.6f);
    const vec3 straight = c.aim(eye, {0, 0, 1});
    CHECK(straight.x == doctest::Approx(0.9f));
    CHECK(straight.y == doctest::Approx(1.12f)); // just inside its upper edge
    CHECK(straight.z == doctest::Approx(-0.6f));
    CHECK(c.aim(eye, glm::normalize(vec3(-1.5f, -1.0f, 1.0f))).x == doctest::Approx(-0.6f));
    CHECK(c.aim(eye, {0, 0, -1}).x == doctest::Approx(0.9f)); // away from it: what is nearest
    CHECK(c.aim(eye, {1, 0, 0}).x == doctest::Approx(0.9f));
    CHECK(kind("wall_box").nearest({0, 0, -1}).y == doctest::Approx(1.03f)); // it hangs
}

TEST_CASE("containers: the tag throws light back from a few metres, not in your hand and not from far off") {
    const vec3 way(0, 0, 1);
    const auto at = [&](float far, float side = 0.0f) { return tagGlint({side, 0, far}, vec3(0.0f), way); };
    CHECK(at(0.5f) == 0.0f);
    CHECK(at(kTagFrom) == 0.0f);
    CHECK(at(kTagTo) == 0.0f);
    CHECK(at(40.0f) == 0.0f);
    CHECK(at(6.0f) == doctest::Approx(kTagGlint));
    CHECK(at(6.0f, 3.0f) < 0.5f * at(6.0f)); // out of the corner of the eye
    CHECK(at(6.0f, 3.0f) > 0.0f);
    float was = 0.0f;
    for (float d = 0.0f; d < 20.0f; d += 0.01f) { // walking up to it: smooth all the way
        CHECK(std::abs(at(d) - was) < 0.005f);
        CHECK(at(d) <= kTagGlint);
        was = at(d);
    }
}

// --- What lies in one -----------------------------------------------------------------------------

TEST_CASE("containers: things lie beside each other, inside, and only shrink if they must") {
    const vec3 sizes[] = {{0.38f, 0.14f, 0.30f}, {0.03f, 0.16f, 0.36f}, {0.17f, 0.13f, 0.13f}, {0.24f, 0.36f, 0.24f}, {0.29f, 0.05f, 0.21f}, {0.26f, 0.23f, 0.26f}};
    for (const Container& c : kinds()) {
        CAPTURE(c.id);
        const Opening& o = c.opening;
        std::vector<Lying> all, again;
        for (size_t i = 0; i < std::size(sizes); ++i) {
            all.push_back(layInside(o.inside, o.insideHalf, 0.5f * sizes[i], all, 77 + i));
            again.push_back(layInside(o.inside, o.insideHalf, 0.5f * sizes[i], again, 77 + i));
            CHECK(all.back().at == again.back().at);
            CHECK(all.back().turn == again.back().turn);
        }
        for (size_t i = 0; i < all.size(); ++i) {
            const Lying& l = all[i];
            CAPTURE(i);
            CHECK(l.scale > 0.2f);
            for (int k : {0, 2}) CHECK(std::abs(l.at[k] - o.inside[k]) + l.half[k] <= o.insideHalf[k] + 0.001f);
            CHECK(l.at.y - l.half.y >= o.inside.y - o.insideHalf.y - 0.001f);
            for (size_t k = 0; k < i; ++k) {
                const vec3 apart = glm::abs(l.at - all[k].at) - l.half - all[k].half;
                CHECK(std::max({apart.x, apart.y, apart.z}) > -0.0051f);
            }
        }
        for (const Lying& l : all) // no towers, but for the last resort
            if (l.scale > 0.3f) CHECK(l.at.y - l.half.y == doctest::Approx(o.inside.y - o.insideHalf.y).epsilon(0.001));
        CHECK(all.front().scale > (c.id == "medicine_box" || c.id == "chart_drawers" ? 0.55f : 0.8f)); // a plate of 38 cm
    }
    // Plenty of room: nothing shrinks, and a gun lies down.
    const vec3 half(0.5f, 0.25f, 0.3f);
    std::vector<Lying> lies;
    for (size_t i = 0; i < std::size(sizes); ++i) lies.push_back(layInside(vec3(0.0f), half, 0.5f * sizes[i], lies, i));
    for (const Lying& l : lies) CHECK(l.scale > 0.65f);
    CHECK(lies[1].half.y < 0.03f);
    // Two shelves: what has no room on the first as large as it is goes to the second, and they don't push each other.
    Opening two;
    two.inside = {0, 1.0f, 0}, two.insideHalf = {0.15f, 0.2f, 0.15f};
    two.more.push_back({{0, 0.3f, 0}, {0.15f, 0.2f, 0.15f}});
    std::vector<Lying> on;
    for (u64 i = 0; i < 3; ++i) on.push_back(layIn(two, vec3(0.11f), on, i));
    CHECK(on[0].at.y == doctest::Approx(0.91f));
    CHECK(on[1].at.y == doctest::Approx(0.21f));
    CHECK(on[1].scale == 1.0f);
    CHECK(on[2].scale < 1.0f);
    // What lay on something comes down when that is taken.
    std::vector<Lying> pile{{{0, 0.1f, 0}, quat(1, 0, 0, 0), 1.0f, vec3(0.1f)}, {{0.05f, 0.25f, 0}, quat(1, 0, 0, 0), 1.0f, vec3(0.05f)}};
    settle(pile);
    CHECK(pile[1].at.y == doctest::Approx(0.25f));
    pile.erase(pile.begin());
    settle(pile);
    CHECK(pile[0].at.y == doctest::Approx(0.05f));
}

// --- By the real rules ----------------------------------------------------------------------------

TEST_CASE("containers: each kind opens with one press in a second, shows what turns up, and what you take is gone from it") {
    for (const Container& c : kinds())
        for (const bool supply : {false, true}) {
            One r(c.id, false, supply);
            r.data.rules.casesMin = r.data.rules.casesMax = 1;
            CAPTURE(c.id);
            const Loot::Case& box = r.box();
            CHECK(box.name == c.name);
            CHECK(box.supply == supply);
            CHECK(box.view.tagged());
            const vec3 front(0.0f, 0.0f, -c.half().z);
            r.look(front - vec3(0, 0, c.opening.stand), c.middle() + front);
            // Room for a person there.
            CHECK(r.physics.overlapBox(r.in.feet + vec3(0, 0.95f, 0), {0.25f, 0.85f, 0.25f}, quat(1, 0, 0, 0), kLayerWorld).empty());
            REQUIRE(r.ahead());
            r.in.use = true;
            int steps = 0;
            const int main = mainIndex(c);
            while (box.sealed && steps < 200) {
                r.step();
                ++steps;
                const Transform& t = r.world.get<Transform>(box.view.part(static_cast<size_t>(main)));
                const vec3 grip = c.opening.grips[0].at; // drawn where the hands are told it is
                CHECK(glm::distance(t.position + t.rotation * grip, vec3(c.opening.pose(main, box.lift) * vec4(grip, 1.0f))) < 0.001f);
                CHECK(box.view.tagged() == (box.lift <= ContainerView::kTagGone));
                CHECK(box.view.things().empty());
            }
            CHECK(static_cast<float>(steps) * kDt == doctest::Approx(1.0f).epsilon(0.03));
            CHECK(box.lift > 0.97f); // the last of it follows on
            r.in.looking = 0;
            for (int i = 0; i < 1000 && r.loot.searching(box); ++i) {
                r.step();
                int seen = 0;
                for (int s = 0; s < box.searched; ++s) seen += !box.holds.slots[static_cast<size_t>(s)].empty();
                CHECK(std::abs(static_cast<int>(box.view.things().size()) - std::min(seen, ContainerView::kMost)) <= 1);
            }
            r.step();
            int filled = 0;
            for (const Stack& s : box.holds.slots) filled += !s.empty();
            REQUIRE(filled > 0);
            REQUIRE(static_cast<int>(box.view.things().size()) == std::min(filled, ContainerView::kMost));
            const Opening& o = c.opening;
            for (size_t i = 0; i < box.view.things().size(); ++i) {
                const Transform& t = r.world.get<Transform>(box.view.things()[i].entity);
                CHECK(t.position == box.view.lying()[i].at);
                CHECK(std::abs(t.position.x - o.inside.x) < o.insideHalf.x);
                CHECK(std::abs(t.position.z - o.inside.z) < o.insideHalf.z);
            }
            const Entity first = box.view.things()[0].entity;
            const int slot = box.view.things()[0].slot;
            REQUIRE(r.loot.moveAny({Loot::Where::Case, slot}, Loot::Where::Pack, 99, 0) > 0);
            r.step();
            CHECK(static_cast<int>(box.view.things().size()) == std::min(filled - 1, ContainerView::kMost));
            CHECK_FALSE(r.world.valid(first));
            // Found open: a save has it so, with the rest in it and no tag.
            One other(kSealedCase);
            REQUIRE(other.loot.load(r.loot.save()));
            CHECK(other.box().lift == 1.0f);
            CHECK_FALSE(other.box().view.tagged());
            other.look(front - vec3(0, 0, 5), c.middle());
            other.step();
            CHECK(other.box().view.things().size() == box.view.things().size());
        }
}

TEST_CASE("containers: letting go shuts it, and the tag is on again") {
    One r("crew_locker");
    r.look({0, 0, -1}, {0, 1.2f, -0.25f});
    REQUIRE(r.ahead());
    r.in.use = true;
    r.step(40);
    CHECK(r.box().lift > 0.45f); // the hands have to get there first
    CHECK_FALSE(r.box().view.tagged());
    r.in.able = false;
    r.step(40);
    CHECK(r.box().lift == 0.0f);
    CHECK(r.box().view.tagged());
}

TEST_CASE("containers: one on a wall is solid where it hangs, and no machine drives round it") {
    for (const char* id : {"wall_box", "medicine_box", "safe", "steel_drum"}) {
        CAPTURE(id);
        One r(id, true);
        const Container& c = kind(id);
        r.nav.updateTiles();
        const auto hit = [&](float y, float x = 0.0f) { return static_cast<bool>(r.physics.raycast(Ray{kField + vec3(x, y, -1.5f), {0, 0, 1}}, 3.0f, kLayerWorld)); };
        CHECK(hit(c.middle().y));
        CHECK(hit(0.3f) == (c.mount == 0.0f));
        CHECK_FALSE(hit(c.mount + c.size.y + 0.05f));
        const auto on = r.nav.nearestPoint(kField, {0.3f, 0.3f, 0.3f});
        CHECK((on && flat(*on, kField) < 0.05f) == (c.mount > 0.0f));
        // A drum has no corners.
        const vec3 corner(c.half().x - 0.03f, 3.0f, c.half().z - 0.03f);
        CHECK(r.physics.raycast(Ray{kField + corner, {0, -1, 0}}, 2.9f, kLayerWorld).operator bool() == !c.round);
    }
}

TEST_CASE("containers: reached by whatever of its front is nearest, however wide it is and however high it hangs") {
    {
        One r("wall_box");
        r.look({0.2f, 0, -1.0f}, {0, 1.35f, 0}); // looking up at it
        CHECK(r.ahead());
        r.look({0.2f, 0, -1.9f}, {0, 1.35f, 0});
        CHECK(r.ahead());
        r.look({0, 0, -2.5f}, {0, 1.35f, 0});
        CHECK_FALSE(r.ahead());
        r.look({0, 0, -1.0f}, {0, 1.65f, -3}); // the other way
        CHECK_FALSE(r.ahead());
    }
    {
        One r("cargo_box"); // 2 m wide: before one end of it, looking straight on
        r.look({1.3f, 0, -1.2f}, {1.3f, 1.0f, 0});
        CHECK(r.ahead());
        r.look({-1.3f, 0, -1.2f}, {-1.3f, 0.6f, 0});
        CHECK(r.ahead());
        r.look({1.6f, 0, -1.0f}, {0.8f, 0.8f, -0.6f}); // past its corner
        CHECK(r.ahead());
        r.look({1.6f, 0, 0.2f}, {0.8f, 0.8f, -0.6f}); // beside it: its door is round the corner
        CHECK_FALSE(r.ahead());
    }
    {
        One r("crew_locker"); // a door is not opened from behind
        r.look({0, 0, 1.0f}, {0, 1.2f, 0});
        CHECK_FALSE(r.ahead());
        One crate("wood_crate"); // a lid is
        crate.look({0, 0, 1.0f}, {0, 0.6f, 0});
        CHECK(crate.ahead());
    }
}

TEST_CASE("containers: what a supply place gives does not depend on what stands there") {
    std::map<std::string, std::string> had;
    for (const Container& c : kinds())
        for (u64 seed = 1; seed <= 12; ++seed) {
            CAPTURE(c.id);
            const One supply(c.id, false, true, seed);
            const std::string holds = supply.box().holds.save().dump();
            CHECK(had.emplace(std::to_string(seed), holds).first->second == holds);
            const One rest(c.id, false, false, seed); // any other: as many finds as its kind says, and one more for its tier
            int stacks = 0;
            for (const Stack& s : rest.box().holds.slots) {
                stacks += !s.empty();
                if (!s.empty()) CHECK(rest.data.find(s.item)->kind != ItemKind::Mod);
            }
            CHECK(stacks >= 1);
            CHECK(stacks <= c.stacksMax + 1);
        }
}

TEST_CASE("containers: another file while you play, and a kind that is gone from it, do no harm") {
    One r("safe");
    std::erase_if(r.data.containers, [](const Container& c) { return c.id == "safe"; });
    r.look({0, 0, -1.0f}, {0, 0.4f, 0});
    REQUIRE(r.ahead());
    r.search();
    CHECK_FALSE(r.box().view.things().empty());
}

TEST_CASE("items: each has a model for when it lies about, so none of them is a plain box") {
    // As propOf in Props.cpp looks for them.
    const auto there = [](const std::string& file) { return std::filesystem::exists(std::string(WL_DATA_DIR) + "/../models/" + file + ".glb"); };
    for (const ItemDef& d : shippedLoot().items) {
        if (d.id == "line_gun") continue; // it has none yet
        CAPTURE(d.id);
        CHECK((there("props/item_" + d.id) || there("props/gadget_" + d.id) || there("props/" + d.id + "_roll") || there("gun-parts/" + d.id) || there("stage-03/" + d.id)));
    }
}

} // namespace wl
