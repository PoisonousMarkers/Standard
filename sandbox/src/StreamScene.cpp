#include "StreamScene.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace sd::sandbox {

namespace {

constexpr float kLevelSize = StreamScene::kGrid * StreamScene::kCellSize; // 192 m
const vec3 kCentre{kLevelSize * 0.5f, 0.0f, kLevelSize * 0.5f};

// Small deterministic generator, so the level is the same every run.
struct Rng {
    u32 state;
    explicit Rng(u32 seed) : state(seed * 747796405u + 2891336453u) {}
    float next() { // [0, 1)
        state = state * 1664525u + 1013904223u;
        return static_cast<float>(state >> 8) / 16777216.0f;
    }
    float range(float lo, float hi) { return lo + (hi - lo) * next(); }
};

// The camera tour: a slow figure over the whole level.
vec3 tourPosition(float t) {
    return kCentre + vec3(78.0f * std::sin(t * 0.11f), 14.0f + 4.0f * std::sin(t * 0.3f), 78.0f * std::sin(t * 0.07f));
}

} // namespace

std::string StreamScene::generateLevel() {
    SD_PROFILE_SCOPE("Generate streaming level");
    Renderer& r = app().renderer();
    MeshLibrary& meshes = r.meshes();
    MeshRef cube = meshes.get("cube");
    MeshRef sphere = meshes.get("sphere");
    // Only the path is written to the files; the crates load asynchronously when streamed.
    auto crateModel = std::make_shared<Model>();
    crateModel->name = "models/crate.glb";

    World level;
    Rng rng(1234);
    const vec4 grassA = color::hex(0x5d7a45, 1.0f), grassB = color::hex(0x6b8a4c, 1.0f);
    const vec4 dirt = color::hex(0x8a7556, 1.0f), rock = color::hex(0x8c8a84, 1.0f), pole = color::hex(0x2c2f36, 1.0f);
    for (int cz = 0; cz < kGrid; ++cz) {
        for (int cx = 0; cx < kGrid; ++cx) {
            const vec3 corner{cx * kCellSize, 0.0f, cz * kCellSize};
            const vec3 mid = corner + vec3(kCellSize * 0.5f, 0.0f, kCellSize * 0.5f);

            // Terrain tile (static body: walkable, and the crates rest on it).
            Entity tile = level.create(Transform{mid - vec3(0, 0.5f, 0), quat(1, 0, 0, 0), {kCellSize, 1.0f, kCellSize}}, "Terrain");
            level.add<MeshRenderer>(tile, cube, Material{((cx + cz) & 1) ? grassA : grassB});
            level.get<MeshRenderer>(tile).material.roughness = 0.95f;
            level.add<RigidBody>(tile, RigidBody::fixed());
            level.add<CollisionShape>(tile, CollisionShape::box(vec3(0.5f)));
            // A dirt path along the cell's middle.
            Entity path = level.create(Transform{mid + vec3(0, 0.01f, 0), quat(1, 0, 0, 0), {kCellSize, 0.02f, 3.0f}}, "Path");
            level.add<MeshRenderer>(path, cube, Material{dirt});
            level.setParent(path, tile);

            // Rocks.
            const int rocks = 3 + static_cast<int>(rng.next() * 4.0f);
            for (int i = 0; i < rocks; ++i) {
                const float s = rng.range(1.0f, 4.5f);
                const vec3 p = corner + vec3(rng.range(2.0f, kCellSize - 2.0f), s * 0.25f, rng.range(2.0f, kCellSize - 2.0f));
                Entity e = level.create(Transform{p, glm::angleAxis(rng.range(0.0f, 6.28f), math::kUp), {s, s * 0.7f, s * 0.9f}}, "Rock");
                level.add<MeshRenderer>(e, sphere, Material{rock * vec4(vec3(rng.range(0.8f, 1.1f)), 1.0f)});
                level.add<RigidBody>(e, RigidBody::fixed());
                level.add<CollisionShape>(e, CollisionShape::sphere(0.5f));
            }
            // Pebbles and grass tufts: many small entities, the bulk of a cell.
            for (int i = 0; i < 40; ++i) {
                const bool tuft = rng.next() < 0.6f;
                const float s = tuft ? rng.range(0.15f, 0.35f) : rng.range(0.1f, 0.3f);
                const vec3 p = corner + vec3(rng.range(0.5f, kCellSize - 0.5f), s * 0.5f, rng.range(0.5f, kCellSize - 0.5f));
                Entity e = level.create(Transform{p, glm::angleAxis(rng.range(0.0f, 6.28f), math::kUp),
                                                  tuft ? vec3(s * 0.6f, s * 2.0f, s * 0.6f) : vec3(s)},
                                        tuft ? "Tuft" : "Pebble");
                level.add<MeshRenderer>(e, cube,
                                        Material{tuft ? color::hex(0x7f9e4e, 1.0f) : rock * vec4(vec3(0.9f), 1.0f)});
                level.get<MeshRenderer>(e).material.castShadows = false;
            }
            // Crates (dynamic, glTF model).
            const int crates = 2 + static_cast<int>(rng.next() * 4.0f);
            for (int i = 0; i < crates; ++i) {
                const vec3 p = corner + vec3(rng.range(3.0f, kCellSize - 3.0f), 0.5f, rng.range(3.0f, kCellSize - 3.0f));
                Entity e = level.create(Transform{p, glm::angleAxis(rng.range(0.0f, 6.28f), math::kUp), vec3(1.0f)}, "Crate");
                level.add<ModelRenderer>(e, ModelRenderer{crateModel});
                level.add<RigidBody>(e, RigidBody::dynamic(8.0f));
                level.add<CollisionShape>(e, CollisionShape::box(vec3(0.5f)));
            }
            // A lamp post with a light on top.
            const vec3 lp = corner + vec3(rng.range(6.0f, kCellSize - 6.0f), 1.5f, rng.range(6.0f, kCellSize - 6.0f));
            Entity post = level.create(Transform{lp, quat(1, 0, 0, 0), {0.2f, 3.0f, 0.2f}}, "Lamp Post");
            level.add<MeshRenderer>(post, cube, Material{pole});
            level.add<RigidBody>(post, RigidBody::fixed());
            level.add<CollisionShape>(post, CollisionShape::box(vec3(0.5f)));
            Entity light = level.create(Transform{lp + vec3(0, 1.7f, 0), quat(1, 0, 0, 0), vec3(0.45f)}, "Lamp");
            Material glow{color::hex(0xffd9a0, 1.0f)};
            glow.emissive = color::hex(0xffc070);
            glow.emissiveIntensity = 6.0f;
            level.add<MeshRenderer>(light, sphere, glow);
            PointLightComponent pl;
            pl.color = color::hex(0xffc98a);
            pl.intensity = 6.0f;
            pl.radius = 14.0f;
            pl.castShadows = false;
            level.add<PointLightComponent>(light, pl);
            level.setParent(light, post);
        }
    }

    SceneSplitOptions opts;
    opts.cellSize = kCellSize;
    opts.outputDir = (std::filesystem::temp_directory_path() / "standard_sandbox_stream").string();
    opts.name = "meadow";
    opts.loadRadius = 52.0f;
    opts.unloadRadius = 72.0f;
    opts.verticalMargin = 6.0f;
    SceneSplitResult result = splitWorld(level, opts, SerializeContext{.meshes = &meshes});
    if (!result) {
        SD_ERROR("Streaming sandbox: {}", result.error);
        return {};
    }
    SD_INFO("Streaming sandbox: {} entities in {} cells -> {}", result.entities, result.manifest.cells.size(), opts.outputDir);
    return result.manifestPath;
}

void StreamScene::onEnter() {
    environment.clearColor = color::hex(0xb9cde0);
    environment.ambient = color::hex(0x737d8a);
    environment.sun = true;
    environment.sky = true;
    environment.sunDirection = glm::normalize(vec3(-0.5f, -0.7f, -0.35f));
    environment.sunIntensity = 2.2f;
    // Fog hides cells popping in at the edge of the load radius.
    environment.fog = true;
    environment.fogColor = color::hex(0xc8d6e6);
    environment.fogDensity = 0.012f;
    camera.farPlane = 200.0f;

    const std::string manifest = generateLevel();
    Renderer& r = app().renderer();
    m_streamer = std::make_unique<WorldStreamer>(
        world(), &app().jobs(),
        SerializeContext{.meshes = &r.meshes(),
                         .loadModel = [&r](const std::string& p) { return r.loadModelAsync(p); },
                         .loadTexture = [&r](const std::string& p, bool srgb) { return r.loadTextureAsync(p, srgb); }});
    if (!manifest.empty()) {
        std::string error;
        if (!m_streamer->loadManifest(manifest, &error)) SD_ERROR("Streaming sandbox: {}", error);
    }
    m_streamer->instantiateBudgetMs = 2.0f;

    // SD_STREAM_TOUR_SPEED=8 flies the tour faster (automated streaming stress runs).
    if (const char* speed = SDL_getenv("SD_STREAM_TOUR_SPEED")) m_tourSpeed = std::max(0.1f, static_cast<float>(std::atof(speed)));
    camera.position = tourPosition(0.0f);
    camera.rotation = math::fromYawPitch(0.0f, -0.35f);
    m_source = m_streamer->addSource(camera.position);
    m_streamer->flush(); // the start area, before the first frame ("behind the loading screen")
}

void StreamScene::onExit() {
    float sum = 0.0f, worst = 0.0f;
    const size_t n = std::min(m_frameIndex, m_frameMs.size());
    for (size_t i = 0; i < n; ++i) {
        sum += m_frameMs[i];
        worst = std::max(worst, m_frameMs[i]);
    }
    const StreamingStats s = m_streamer->stats();
    SD_INFO("Streaming sandbox: last {} frames avg {:.2f} ms, worst {:.2f} ms; {} loads, {} unloads, {} changed cells; "
            "worst WorldStreamer::update {:.2f} ms (instantiate {:.2f}, unload {:.2f}), worst async upload {:.2f} ms",
            n, n ? sum / static_cast<float>(n) : 0.0f, worst, s.cellsLoaded, s.cellsUnloaded, s.changed, m_worstStreamMs,
            m_worstInstantiateMs, m_worstUnloadMs, m_worstUploadMs);
    app().window().setRelativeMouse(false);
}

void StreamScene::kickCrates() {
    int kicked = 0;
    for (auto [e, mr, t] : world().view<ModelRenderer, Transform>().each()) {
        (void)mr;
        const vec3 d = t.position - camera.position;
        if (glm::dot(d, d) > 30.0f * 30.0f || !physics().hasBody(e)) continue;
        vec3 dir = glm::normalize(vec3(d.x, 0.0f, d.z) + vec3(0.001f));
        physics().addImpulse(e, (dir * 6.0f + vec3(0.0f, 7.0f, 0.0f)) * 8.0f);
        ++kicked;
    }
    m_status = std::to_string(kicked) + " crates kicked";
    m_statusTime = 2.0f;
}

void StreamScene::update(float dt) {
    Input& in = app().input();
    if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
    if (in.pressed(SDL_SCANCODE_1) && makeShowcase) {
        app().setScene(makeShowcase());
        return;
    }
    if (in.pressed(SDL_SCANCODE_F2)) m_showBounds = !m_showBounds;
    if (in.pressed(SDL_SCANCODE_K)) kickCrates();
    if (in.pressed(SDL_SCANCODE_F5)) app().saves().requestSave(SaveSystem::kQuickSlot);
    if (in.pressed(SDL_SCANCODE_F9)) app().saves().requestLoad(SaveSystem::kQuickSlot);
    if (in.pressed(SDL_SCANCODE_T)) {
        m_tour = !m_tour;
        if (!m_tour) m_fly.syncFrom(camera);
    }
    // Any fly key takes over from the tour.
    if (m_tour && (in.held(SDL_SCANCODE_W) || in.held(SDL_SCANCODE_A) || in.held(SDL_SCANCODE_S) || in.held(SDL_SCANCODE_D))) {
        m_tour = false;
        m_fly.syncFrom(camera);
    }

    if (m_tour) {
        m_tourTime += dt * m_tourSpeed;
        const vec3 p = tourPosition(m_tourTime);
        const vec3 ahead = tourPosition(m_tourTime + 0.5f);
        vec3 dir = glm::normalize(ahead - p + vec3(0.0f, -0.3f, 0.0f));
        camera.position = p;
        camera.rotation = glm::quatLookAt(dir, math::kUp);
    } else {
        m_fly.moveSpeed = 12.0f;
        m_fly.update(camera, in, app().window(), dt);
    }

    m_streamer->setSource(m_source, camera.position);
    const auto start = std::chrono::steady_clock::now();
    m_streamer->update();
    const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
    m_worstStreamMs = std::max(m_worstStreamMs, ms);
    m_worstInstantiateMs = std::max(m_worstInstantiateMs, static_cast<float>(m_streamer->stats().instantiateMsLastFrame));
    m_worstUnloadMs = std::max(m_worstUnloadMs, static_cast<float>(m_streamer->stats().unloadMsLastFrame));
    m_worstUploadMs = std::max(m_worstUploadMs, static_cast<float>(app().renderer().asyncLoader().stats().uploadMsLastFrame));

    m_frameMs[m_frameIndex++ % m_frameMs.size()] = static_cast<float>(app().timing().frameSeconds * 1000.0);
    m_statusTime -= dt;
}

void StreamScene::render(Renderer& renderer, float alpha) {
    Scene::render(renderer, alpha);
    if (m_showBounds) {
        std::vector<DebugLine> lines;
        m_streamer->debugLines(lines);
        renderer.drawLines(lines);
    }
}

void StreamScene::onSave(SaveData& data) { data.game["streaming"] = m_streamer->saveState(); }

void StreamScene::onLoad(const SaveData& data) {
    m_streamer->restoreState(data.game.value("streaming", Json()));
    m_tour = false;
    m_fly.syncFrom(camera);
}

void StreamScene::renderOverlay(Renderer& r) {
    Overlay2D& ov = r.overlay();
    const vec2 size = vec2(r.frameSize());
    const StreamingStats s = m_streamer->stats();
    const AssetLoadStats a = r.asyncLoader().stats();
    const JobSystem& jobs = app().jobs();

    float sum = 0.0f, worst = 0.0f;
    const size_t n = std::min(m_frameIndex, m_frameMs.size());
    for (size_t i = 0; i < n; ++i) {
        sum += m_frameMs[i];
        worst = std::max(worst, m_frameMs[i]);
    }
    char buf[512];
    std::snprintf(buf, sizeof(buf),
                  "Cells %zu/%zu loaded, %zu loading, %zu changed   Entities %zu\n"
                  "Jobs %zu pending (%zu workers)   Uploads %zu waiting, %.1f/%.0f KiB  %.2f/%.1f ms\n"
                  "Instantiate %.2f ms  Unload %.2f ms   Frame avg %.2f ms, worst %.2f ms (4 s)",
                  s.loaded, s.cells, s.loading, s.changed, s.entities, jobs.pendingJobs(), jobs.workerCount(),
                  a.waitingForUpload, static_cast<double>(a.uploadedBytesLastFrame) / 1024.0,
                  static_cast<double>(a.budgetBytes) / 1024.0, a.uploadMsLastFrame, a.budgetMs, s.instantiateMsLastFrame,
                  s.unloadMsLastFrame, n ? static_cast<double>(sum) / static_cast<double>(n) : 0.0, static_cast<double>(worst));
    const std::string text = buf;
    const vec2 bs = ov.measureText(text, 2.0f);
    // Below the Application's F3 overlay.
    const vec2 at{size.x - bs.x - 20.0f, 110.0f};
    ov.rect(at, {bs.x + 16.0f, bs.y + 12.0f}, {0, 0, 0, 0.45f});
    ov.text(at + vec2(8.0f, 6.0f), text, color::hex(0x9fd3ff, 1.0f), 2.0f);

    if (m_statusTime > 0.0f) {
        const vec2 ts = ov.measureText(m_status, 2.5f);
        ov.text({(size.x - ts.x) * 0.5f, 200.0f}, m_status, {1.0f, 0.86f, 0.6f, 1.0f}, 2.5f);
    }
    const char* help = m_tour ? "T tour off  WASD+mouse fly  K kick crates  F2 cell bounds  F5/F9 quicksave/load  1 showcase"
                              : "T tour  WASD+mouse fly (Shift fast)  K kick crates  F2 cell bounds  F5/F9 quicksave/load  1 showcase";
    const vec2 hs = ov.measureText(help, 2.0f);
    ov.rect({0, size.y - hs.y - 16.0f}, {size.x, hs.y + 16.0f}, {0, 0, 0, 0.5f});
    ov.text({12, size.y - hs.y - 8.0f}, help, {1, 1, 1, 0.9f}, 2.0f);
}

} // namespace sd::sandbox
