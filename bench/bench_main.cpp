// Engine CPU benchmarks. See bench/CMakeLists.txt for how to run them.
#include "Bench.h"

#include "core/FixedTimestep.h"
#include "core/Jobs.h"
#include "core/Tween.h"
#include "fluid/FluidSystem.h"
#include "game/FirstPersonController.h"
#include "input/Input.h"
#include "math/Geometry.h"
#include "navigation/Navigation.h"
#include "physics/PhysicsWorld.h"
#include "render/Mesh.h"
#include "render/Model.h"
#include "render/Overlay2D.h"
#include "scene/World.h"
#include "terrain/Terrain.h"
#include "terrain/TerrainData.h"
#include "ui/UiContext.h"
#include "ui/UiWidgets.h"

#include <SDL3/SDL.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>

using namespace sd;
using Clock = std::chrono::steady_clock;

namespace {

// A level-sized world: a grid of box colliders (walls, crates) plus some spheres.
void buildColliderField(World& w, int side) {
    for (int x = 0; x < side; ++x)
        for (int z = 0; z < side; ++z) {
            Transform t;
            t.position = vec3(x * 3.0f - side * 1.5f, 0.5f, z * 3.0f - side * 1.5f);
            Entity e = w.create(t);
            if ((x + z) % 5 == 0) w.add<Collider>(e, Collider::sphere(0.6f));
            else w.add<Collider>(e, Collider::box(vec3(0.5f, 1.0f, 0.5f)));
        }
}

struct Velocity {
    vec3 v{0.0f};
};

} // namespace

// ----- World / ECS -----------------------------------------------------------------------

BENCH("world/create+destroy 1k entities") {
    state.items = 1000;
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        World w;
        std::vector<Entity> es;
        es.reserve(1000);
        for (int k = 0; k < 1000; ++k) es.push_back(w.create());
        for (Entity e : es) w.destroy(e);
        w.flushDestroyed();
        bench::keep(w.size());
    }
}

// A level being torn down in one frame.
BENCH("world/destroy 5k entities at once") {
    state.items = 5000;
    std::vector<Entity> es(5000);
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        World w;
        for (Entity& e : es) e = w.create();
        for (Entity e : es) w.destroy(e);
        std::size_t pending = 0;
        for (Entity e : es) pending += w.pendingDestroy(e); // as rendering, scripts and queries ask
        bench::keep(pending);
        w.flushDestroyed();
    }
}

// Props of a parent and three parts each, a tenth of them destroyed.
BENCH("world/destroyWithChildren, 100 of 1k props") {
    state.items = 100;
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        World w;
        std::vector<Entity> props;
        for (int k = 0; k < 1000; ++k) {
            const Entity prop = w.create();
            for (int c = 0; c < 3; ++c) w.add<Parent>(w.create(), Parent{prop});
            props.push_back(prop);
        }
        for (int k = 0; k < 100; ++k) w.destroyWithChildren(props[static_cast<std::size_t>(k) * 10]);
        w.flushDestroyed();
        bench::keep(w.size());
    }
}

BENCH("world/interpolatedWorldMatrix, 10k resting") {
    World w;
    std::vector<Entity> es;
    for (int k = 0; k < 10000; ++k) {
        Transform t;
        t.position = vec3(float(k % 100), 0.0f, float(k / 100));
        t.rotation = glm::angleAxis(float(k), vec3(0, 1, 0));
        es.push_back(w.create(t));
    }
    state.items = es.size();
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        float sum = 0.0f;
        for (Entity e : es) sum += w.interpolatedWorldMatrix(e, 0.5f)[3].x;
        bench::keep(sum);
    }
}

BENCH("world/iterate Transform+Velocity 10k") {
    World w;
    for (int k = 0; k < 10000; ++k) w.add<Velocity>(w.create(), Velocity{vec3(0.01f * k, 0, 1)});
    state.items = 10000;
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        for (auto [e, t, v] : w.view<Transform, Velocity>().each()) t.position += v.v * (1.0f / 60.0f);
    }
    bench::keep(w.view<Transform>().size());
}

BENCH("world/snapshotTransforms 10k") {
    World w;
    for (int k = 0; k < 10000; ++k) w.create();
    state.items = 10000;
    for (std::uint64_t i = 0; i < state.iters; ++i) w.snapshotTransforms();
}

BENCH("world/findByName among 1k") {
    World w;
    for (int k = 0; k < 1000; ++k) w.create("entity_" + std::to_string(k));
    for (std::uint64_t i = 0; i < state.iters; ++i) bench::keep(w.findByName("entity_999"));
}

// ----- Collision queries ------------------------------------------------------------------

BENCH("collision/raycast vs 1k colliders") {
    World w;
    buildColliderField(w, 32); // 1024 colliders
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> ang(0.0f, 6.2831853f);
    std::vector<Ray> rays(256);
    for (auto& r : rays) {
        float a = ang(rng);
        r = Ray{vec3(0.1f, 0.5f, 0.1f), glm::normalize(vec3(std::cos(a), 0.05f, std::sin(a)))};
    }
    for (std::uint64_t i = 0; i < state.iters; ++i) bench::keep(w.raycast(rays[i & 255], 100.0f).distance);
}

BENCH("collision/overlapSphere vs 1k colliders") {
    World w;
    buildColliderField(w, 32);
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        auto hits = w.overlapSphere(Sphere{vec3(float(i % 32) - 16.0f, 0.5f, 0.0f), 2.0f});
        bench::keep(hits.size());
    }
}

BENCH("collision/ray-AABB test") {
    AABB box{vec3(-1.0f), vec3(1.0f)};
    std::uint64_t hits = 0;
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        float o = float(i & 63) * 0.05f - 1.6f;
        Ray r{vec3(o, 0.2f, 5.0f), vec3(0, 0, -1)};
        if (geom::raycast(r, box)) hits += 1;
    }
    bench::keep(hits);
}

BENCH("controller/fixedUpdate in 1k-collider level") {
    World w;
    buildColliderField(w, 32);
    FirstPersonController c;
    c.setPosition({1.5f, 0.0f, 1.5f});
    Input in;
    in.onKey(SDL_SCANCODE_W, true);
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        if ((i & 127) == 0) c.setYawPitch(float(i >> 7) * 0.7f, 0.0f);
        c.fixedUpdate(w, in, 1.0f / 60.0f);
    }
    bench::keep(c.feet());
}

// ----- Physics and navigation ---------------------------------------------------------------

namespace {
// A floor and side * side pillars, all static bodies.
void buildPhysicsLevel(World& w, int side) {
    const float half = float(side) * 1.5f + 2.0f;
    const Entity floor = w.create(Transform{{0.0f, -0.5f, 0.0f}});
    w.add<RigidBody>(floor).type = RigidBody::Type::Static;
    w.add<CollisionShape>(floor, CollisionShape::box(vec3(half, 0.5f, half)));
    for (int x = 0; x < side; ++x)
        for (int z = 0; z < side; ++z) {
            const Entity e = w.create(Transform{{(float(x) - float(side) * 0.5f) * 3.0f, 1.0f, (float(z) - float(side) * 0.5f) * 3.0f}});
            w.add<RigidBody>(e).type = RigidBody::Type::Static;
            w.add<CollisionShape>(e, CollisionShape::box(vec3(0.4f, 1.0f, 0.4f)));
        }
}
} // namespace

// Levels that take long to set up are made once and left as they are, so that only the
// iterations are measured.
struct StaticLevel {
    World world;
    PhysicsWorld physics{world};
    Navigation nav{world, physics};
};

BENCH("physics/step, 4k static bodies at rest") {
    static StaticLevel level;
    if (level.physics.bodyCount() == 0) {
        buildPhysicsLevel(level.world, 64);
        level.physics.step(1.0f / 60.0f);
    }
    for (std::uint64_t i = 0; i < state.iters; ++i) level.physics.step(1.0f / 60.0f);
    bench::keep(level.physics.bodyCount());
}

BENCH("navigation/step, 4k static bodies, nothing changed") {
    static StaticLevel level;
    if (!level.nav.hasNavMesh()) {
        buildPhysicsLevel(level.world, 64);
        NavMeshSettings s;
        s.cellSize = 0.4f;
        s.cellHeight = 0.2f;
        level.nav.build(s);
    }
    for (std::uint64_t i = 0; i < state.iters; ++i) level.nav.step(1.0f / 60.0f);
    bench::keep(level.nav.polygonCount());
}

BENCH("navigation/build, 1k pillars") {
    World w;
    buildPhysicsLevel(w, 32);
    PhysicsWorld physics(w);
    Navigation nav(w, physics);
    for (std::uint64_t i = 0; i < state.iters; ++i) nav.build();
    bench::keep(nav.polygonCount());
}

// A door closing or a tree falling on a 512 m terrain.
BENCH("navigation/rebuild one tile of a terrain") {
    static StaticLevel level;
    if (!level.nav.hasNavMesh()) {
        Terrain& t = level.world.add<Terrain>(level.world.create(Transform{{-256.0f, 0.0f, -256.0f}}));
        t.size = vec2(512.0f);
        t.resolution = 513;
        t.ensureData();
        NavMeshSettings s;
        s.cellSize = 0.5f;
        s.cellHeight = 0.25f;
        s.tileSize = 64;
        level.nav.build(s);
    }
    for (std::uint64_t i = 0; i < state.iters; ++i) level.nav.rebuildArea(AABB{{15.0f, 0.0f, 15.0f}, {16.0f, 1.0f, 16.0f}});
    bench::keep(level.nav.polygonCount());
}

// ----- Liquids -------------------------------------------------------------------------------

// A dam break of about 10,000 particles in a tank with a pillar, a second in: one
// iteration is one fixed step of the liquid sloshing about. The run-up is done once and
// copied, so it is not part of the measured time.
FluidCollider fluidBenchCollider(int i) {
    return i == 0 ? FluidCollider::container(AABB{{-2.0f, 0.0f, -2.0f}, {2.0f, 4.0f, 2.0f}})
                  : FluidCollider::box({1.0f, 1.0f, 0.0f}, quat(1, 0, 0, 0), {0.25f, 1.0f, 0.25f});
}

const FluidSolver& sloshingLiquid() {
    static const FluidSolver warmed = [] {
        FluidSolver solver;
        JobSystem jobs;
        solver.setJobSystem(&jobs);
        solver.addBox(AABB{{-2.0f, 0.0f, -2.0f}, {0.0f, 1.25f, 2.0f}});
        FluidCollider colliders[] = {fluidBenchCollider(0), fluidBenchCollider(1)};
        for (int i = 0; i < 60; ++i) solver.step(1.0f / 60.0f, colliders);
        solver.setJobSystem(nullptr);
        return solver;
    }();
    return warmed;
}

void benchFluidStep(bench::State& state, JobSystem* jobs) {
    FluidSolver solver = sloshingLiquid();
    solver.setJobSystem(jobs);
    FluidCollider colliders[] = {fluidBenchCollider(0), fluidBenchCollider(1)};
    state.items = solver.count();
    for (std::uint64_t i = 0; i < state.iters; ++i) solver.step(1.0f / 60.0f, colliders);
    bench::keep(solver.positions()[0]);
}

BENCH("fluid/solver step 10k particles, 1 thread") { benchFluidStep(state, nullptr); }

BENCH("fluid/solver step 10k particles, job system") {
    static JobSystem jobs; // made once: starting threads is not what is measured
    benchFluidStep(state, &jobs);
}

BENCH("fluid/water volume: 64 floating crates") {
    World world;
    PhysicsWorld physics(world);
    FluidSystem fluids(world, physics);
    Entity lake = world.create(Transform{{0.0f, 0.0f, 0.0f}});
    WaterVolume water;
    water.size = {40.0f, 40.0f};
    world.add<WaterVolume>(lake, water);
    for (int i = 0; i < 64; ++i) {
        Entity e = world.create(Transform{{(i % 8) * 2.0f - 7.0f, 0.2f, (i / 8) * 2.0f - 7.0f}});
        world.add<CollisionShape>(e, CollisionShape::box(vec3(0.3f)));
        world.add<RigidBody>(e, RigidBody::dynamic(90.0f));
    }
    state.items = 64;
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        fluids.step(1.0f / 60.0f);
        physics.step(1.0f / 60.0f);
    }
    bench::keep(fluids.floatingBodies());
}

// WRACKLINE's flats: one 900 m sea over a terrain with 300 things standing on it and 20
// crates afloat. Only what floats should cost anything.
BENCH("fluid/water volume: 900 m sea, terrain, 300 static bodies, 20 floating") {
    World world;
    PhysicsWorld physics(world);
    FluidSystem fluids(world, physics);
    WaterVolume water;
    water.size = {900.0f, 900.0f};
    water.depth = 18.0f;
    world.add<WaterVolume>(world.create(Transform{}), water);
    Terrain& ground = world.add<Terrain>(world.create(Transform{{-450.0f, -6.0f, -450.0f}}));
    ground.size = {900.0f, 900.0f};
    ground.resolution = 513;
    ground.ensureData();
    for (int i = 0; i < 300; ++i) {
        Entity e = world.create(Transform{{(i % 20) * 40.0f - 380.0f, -5.0f, (i / 20) * 50.0f - 350.0f}});
        world.add<CollisionShape>(e, CollisionShape::box(vec3(2.0f, 1.5f, 1.0f)));
        world.add<RigidBody>(e, RigidBody::fixed());
    }
    for (int i = 0; i < 20; ++i) {
        Entity e = world.create(Transform{{(i % 5) * 4.0f - 8.0f, 0.2f, (i / 5) * 4.0f - 6.0f}});
        world.add<CollisionShape>(e, CollisionShape::box(vec3(0.3f)));
        world.add<RigidBody>(e, RigidBody::dynamic(90.0f));
    }
    physics.step(1.0f / 60.0f);
    fluids.step(1.0f / 60.0f); // builds what is kept from step to step
    double ms = 0.0;
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        fluids.step(1.0f / 60.0f);
        ms += static_cast<double>(fluids.lastStepMs());
    }
    bench::keep(ms);
}

// ----- Tweens and timing --------------------------------------------------------------------

BENCH("tween/update 1k active tweens") {
    Tweens tw;
    std::vector<float> values(1000, 0.0f);
    for (auto& v : values) tw.to(v, 1.0f, 1e9f).loops(-1).yoyo(true);
    state.items = 1000;
    for (std::uint64_t i = 0; i < state.iters; ++i) tw.update(1.0f / 60.0f);
    bench::keep(values[0]);
}

BENCH("time/FixedTimestep advance+step") {
    FixedTimestep ts;
    std::uint64_t steps = 0;
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        ts.advance((i & 1) ? 0.016 : 0.018);
        while (ts.step()) ++steps;
    }
    bench::keep(steps);
}

// ----- Text, meshes, models -----------------------------------------------------------------

BENCH("text/wrapText 500-char paragraph") {
    Overlay2D ov;
    std::string text;
    while (text.size() < 500) text += "The lanterns along this road were lit by hand, one by one, every evening. ";
    for (std::uint64_t i = 0; i < state.iters; ++i) bench::keep(ov.wrapText(text, 480.0f, 2.0f).size());
}

// An inventory screen: 40 rows with a name, a wrapped description and a button. One frame.
BENCH("ui/layout and draw, 120 widgets") {
    UiContext ctx;
    UiTheme theme = UiTheme::dark();
    theme.font = Font::fromFile(SD_BENCH_DATA_DIR "/../../sandbox/assets/fonts/Inter-Regular.ttf");
    theme.bold = theme.font;
    ctx.setTheme(theme);
    UiPanel& list = ctx.root().add<UiPanel>();
    for (int i = 0; i < 40; ++i) {
        UiPanel& row = list.add<UiPanel>();
        row.layout.direction = UiDirection::Row;
        row.add<UiLabel>("Item number " + std::to_string(i));
        UiLabel& about = row.add<UiLabel>("A description that is long enough to need a second line at this width, " + std::to_string(i));
        about.wrap = true;
        about.layout.width = px(400.0f);
        row.add<UiButton>("Use " + std::to_string(i));
    }
    UiDrawList draw;
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        draw.clear();
        ctx.layout({1920.0f, 1080.0f});
        ctx.draw(draw, {1920.0f, 1080.0f});
        bench::keep(draw.vertices().size());
    }
}

BENCH("mesh/primitives::sphere 64x32") {
    for (std::uint64_t i = 0; i < state.iters; ++i) bench::keep(primitives::sphere(0.5f, 64, 32).vertices.size());
}

BENCH("model/parse cube.glb") {
    const std::string path = std::string(SD_BENCH_DATA_DIR) + "/cube.glb";
    for (std::uint64_t i = 0; i < state.iters; ++i) {
        auto m = gltf::parseFile(path);
        if (!m) std::abort();
        bench::keep(m->parts.size());
    }
}

// ----- Runner -----------------------------------------------------------------------------

namespace {

struct Result {
    std::string name;
    double nsPerIter = 0;
    double nsPerItem = 0;
    std::uint64_t iters = 0;
};

double runBatch(const bench::Fn& fn, bench::State& st) {
    auto t0 = Clock::now();
    fn(st);
    return std::chrono::duration<double>(Clock::now() - t0).count();
}

Result measure(const bench::Entry& e, double minTime) {
    bench::State st;
    st.iters = 1;
    double t = runBatch(e.fn, st);
    while (t < minTime && st.iters < (1ull << 40)) {
        st.iters *= 2;
        t = runBatch(e.fn, st);
    }
    std::vector<double> times;
    for (int r = 0; r < 5; ++r) times.push_back(runBatch(e.fn, st));
    std::sort(times.begin(), times.end());
    Result res;
    res.name = e.name;
    res.iters = st.iters;
    res.nsPerIter = times[2] * 1e9 / double(st.iters);
    res.nsPerItem = st.items ? res.nsPerIter / double(st.items) : 0.0;
    return res;
}

std::string human(double ns) {
    char buf[64];
    if (ns < 1e3) std::snprintf(buf, sizeof buf, "%.1f ns", ns);
    else if (ns < 1e6) std::snprintf(buf, sizeof buf, "%.2f us", ns / 1e3);
    else std::snprintf(buf, sizeof buf, "%.2f ms", ns / 1e6);
    return buf;
}

} // namespace

int main(int argc, char** argv) {
    std::string filter, jsonPath, markdownPath;
    double minTime = 0.2;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--filter") && i + 1 < argc) filter = argv[++i];
        else if (!std::strcmp(argv[i], "--json") && i + 1 < argc) jsonPath = argv[++i];
        else if (!std::strcmp(argv[i], "--markdown") && i + 1 < argc) markdownPath = argv[++i];
        else if (!std::strcmp(argv[i], "--min-time") && i + 1 < argc) minTime = std::atof(argv[++i]);
        else if (!std::strcmp(argv[i], "--list")) {
            for (auto& e : bench::registry()) std::printf("%s\n", e.name.c_str());
            return 0;
        } else {
            std::fprintf(stderr, "usage: engine_bench [--filter substr] [--json out.json] [--markdown out.md] [--min-time seconds] [--list]\n");
            return 2;
        }
    }

    std::vector<Result> results;
    std::printf("%-48s %14s %14s\n", "benchmark", "time/iter", "time/item");
    for (auto& e : bench::registry()) {
        if (!filter.empty() && e.name.find(filter) == std::string::npos) continue;
        Result r = measure(e, minTime);
        std::printf("%-48s %14s %14s\n", r.name.c_str(), human(r.nsPerIter).c_str(),
                    r.nsPerItem > 0 ? human(r.nsPerItem).c_str() : "");
        std::fflush(stdout);
        results.push_back(r);
    }

    if (!jsonPath.empty()) {
        std::ofstream f(jsonPath);
        f << "{\n  \"benchmarks\": [\n";
        for (size_t i = 0; i < results.size(); ++i) {
            auto& r = results[i];
            f << "    {\"name\": \"" << r.name << "\", \"ns_per_iter\": " << r.nsPerIter << ", \"ns_per_item\": " << r.nsPerItem
              << ", \"iterations\": " << r.iters << "}" << (i + 1 < results.size() ? "," : "") << "\n";
        }
        f << "  ]\n}\n";
    }
    if (!markdownPath.empty()) {
        std::ofstream f(markdownPath);
        f << "| Benchmark | Time per iteration | Time per item |\n|---|--:|--:|\n";
        for (auto& r : results)
            f << "| " << r.name << " | " << human(r.nsPerIter) << " | " << (r.nsPerItem > 0 ? human(r.nsPerItem) : "") << " |\n";
    }
    return 0;
}
