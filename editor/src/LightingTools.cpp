// Lighting window, light / probe gizmos and the lighting bake. See LightingTools.h.
#include "LightingTools.h"
#include "Theme.h"
#include "render/Color.h"
#include <ImGuizmo.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace sd::editor {

namespace fs = std::filesystem;

namespace {

float uiScale() { return ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }
ImU32 rgba(float r, float g, float b, float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, a)); }

// --- State ------------------------------------------------------------------------------------

struct BakeJob {
    bool volume = false; // false: a reflection probe
    u32 key = 0;         // the probe's entity id
    vec3 position{0.0f};
    int index = 0;       // volume probe index
};

struct HandleDrag {
    bool active = false;
    Entity entity = kNullEntity;
    LightHandle handle = LightHandle::None;
    vec3 origin{0.0f}; // line / plane origin
    vec3 axis{0.0f};   // line direction (Radius / Intensity / Box), cone axis (SpotAngle)
    vec3 perp{0.0f};   // SpotAngle: the plane's second axis
    vec3 scale{1.0f};  // Box: the entity's |scale|
    bool changed = false;
};

struct LightingState {
    // Scene tracking
    u64 sceneSerial = ~0ull;
    std::string scenePath;
    std::string savedFile;
    bool unsaved = false;    // baked in memory, not written yet (unsaved scene)
    std::string lastError;
    // Bake
    LightingBakeSettings settings;
    bool baking = false;
    bool waiting = false;    // a capture was requested and not taken yet
    std::vector<BakeJob> jobs;
    size_t next = 0;
    std::shared_ptr<BakedLighting> building;
    std::chrono::steady_clock::time_point started{};
    double lastBakeMs = 0.0;
    int captures = 0;
    u64 bakeSceneSerial = 0;
    // Handles
    HandleDrag drag;
    LightHandle hovered = LightHandle::None;
    // Window
    std::string openSection;
};

LightingState& state() {
    static LightingState s;
    return s;
}

Scene* editScene(Editor& ed) { return ed.playing() ? nullptr : ed.app().scene(); }

vec3 lightPosition(World& w, Entity e, const PointLightComponent& light) {
    const Transform wt = Transform::fromMatrix(w.worldMatrix(e));
    return wt.position + wt.rotation * light.offset;
}

vec3 lightDirection(World& w, Entity e) {
    const Transform wt = Transform::fromMatrix(w.worldMatrix(e));
    return glm::normalize(wt.rotation * math::kForward);
}

// Box of a probe / volume entity: centre, half extents (world), and the entity's |scale|.
bool entityBox(World& w, Entity e, vec3& center, vec3& half, vec3& scale) {
    const Transform wt = Transform::fromMatrix(w.worldMatrix(e));
    vec3 size;
    if (const ReflectionProbe* p = w.tryGet<ReflectionProbe>(e)) size = p->size;
    else if (const LightProbeVolume* v = w.tryGet<LightProbeVolume>(e)) size = v->size;
    else return false;
    center = wt.position;
    scale = glm::max(glm::abs(wt.scale), vec3(1e-4f));
    half = glm::abs(size * scale) * 0.5f;
    return true;
}

// Intensity stem: the handle hangs below the light, longer for brighter lights.
float stemLength(float intensity) { return 0.35f + 0.35f * std::log2(1.0f + std::max(intensity, 0.0f)); }
float intensityFromStem(float length) { return std::clamp(std::exp2((length - 0.35f) / 0.35f) - 1.0f, 0.0f, 1000.0f); }

// Closest point parameter on the line (o, d) to the ray; false if they are parallel.
bool closestOnLine(const vec3& o, const vec3& d, const Ray& ray, float& t) {
    const vec3 w0 = o - ray.origin;
    const float b = glm::dot(d, ray.direction);
    const float denom = 1.0f - b * b;
    if (denom < 1e-6f) return false;
    const float dd = glm::dot(d, w0), e = glm::dot(ray.direction, w0);
    t = (b * e - dd) / denom;
    return true;
}

bool rayPlane(const Ray& ray, const vec3& p, const vec3& n, vec3& hit) {
    const float denom = glm::dot(n, ray.direction);
    if (std::abs(denom) < 1e-6f) return false;
    const float t = glm::dot(p - ray.origin, n) / denom;
    if (t < 0.0f) return false;
    hit = ray.origin + ray.direction * t;
    return true;
}

vec3 boxAxis(LightHandle h) {
    switch (h) {
    case LightHandle::BoxPX: return {1, 0, 0};
    case LightHandle::BoxNX: return {-1, 0, 0};
    case LightHandle::BoxPY: return {0, 1, 0};
    case LightHandle::BoxNY: return {0, -1, 0};
    case LightHandle::BoxPZ: return {0, 0, 1};
    case LightHandle::BoxNZ: return {0, 0, -1};
    default: return vec3(0.0f);
    }
}
bool isBoxHandle(LightHandle h) { return h >= LightHandle::BoxPX && h <= LightHandle::BoxNZ; }

// A spot light's cone: the second axis of the plane the angle handle moves in. The plane holds
// the cone axis and turns as far towards the camera as it can (so the handle drags across the
// screen, not along the view); straight down the axis, it faces the camera's up.
vec3 conePerp(const vec3& dir, const Camera& cam) {
    const vec3 view = cam.forward();
    const vec3 n = view - dir * glm::dot(view, dir); // the plane's normal: the view, minus the axis
    if (glm::length(n) > 0.2f) return glm::normalize(glm::cross(n, dir));
    vec3 p = cam.up() - dir * glm::dot(cam.up(), dir);
    if (glm::length(p) < 1e-3f) p = cam.right() - dir * glm::dot(cam.right(), dir);
    return glm::normalize(p);
}

// Edits every listed environment value with undo (merged while the same widget is dragged).
template <typename T, typename Widget> bool envEdit(Editor& ed, T& target, const char* label, Widget&& widget) {
    return undoable(ed, target, label, std::forward<Widget>(widget));
}

} // namespace

bool& lightingWindowOpen() { return panels().lighting; }
void requestLightingSection(const std::string& section) { state().openSection = section; }
LightingBakeSettings& lightingBakeSettings() { return state().settings; }
bool lightingBaking() { return state().baking; }
int lightingBakeCaptures() { return state().captures; }
float lightingBakeProgress() {
    const LightingState& st = state();
    if (!st.baking || st.jobs.empty()) return st.baking ? 0.0f : 1.0f;
    return static_cast<float>(st.next) / static_cast<float>(st.jobs.size());
}

// --- Sun angles -------------------------------------------------------------------------------

vec3 sunDirectionFromAngles(float azimuthDeg, float elevationDeg) {
    const float az = math::radians(azimuthDeg), el = math::radians(elevationDeg);
    const vec3 toSun(std::sin(az) * std::cos(el), std::sin(el), -std::cos(az) * std::cos(el));
    return -toSun;
}

void sunAnglesFromDirection(const vec3& sunDirection, float& azimuthDeg, float& elevationDeg) {
    const float len = glm::length(sunDirection);
    const vec3 toSun = len > 1e-6f ? -sunDirection / len : vec3(0, 1, 0);
    elevationDeg = math::degrees(std::asin(std::clamp(toSun.y, -1.0f, 1.0f)));
    azimuthDeg = math::degrees(std::atan2(toSun.x, -toSun.z));
    if (azimuthDeg < 0.0f) azimuthDeg += 360.0f;
}

// --- Presets ----------------------------------------------------------------------------------

const char* lightingPresetName(LightingPreset preset) {
    switch (preset) {
    case LightingPreset::Day: return "Day";
    case LightingPreset::Overcast: return "Overcast";
    case LightingPreset::Dusk: return "Dusk";
    case LightingPreset::Night: return "Night";
    case LightingPreset::Interior: return "Interior";
    default: return "";
    }
}

bool lightingPresetFromName(const std::string& name, LightingPreset& out) {
    for (int i = 0; i < static_cast<int>(LightingPreset::Count); ++i) {
        const std::string n = lightingPresetName(static_cast<LightingPreset>(i));
        if (n.size() != name.size()) continue;
        bool same = true;
        for (size_t k = 0; k < n.size(); ++k) same = same && std::tolower(static_cast<unsigned char>(n[k])) == std::tolower(static_cast<unsigned char>(name[k]));
        if (same) {
            out = static_cast<LightingPreset>(i);
            return true;
        }
    }
    return false;
}

namespace {
const char* presetIcon(LightingPreset p) {
    switch (p) {
    case LightingPreset::Day: return ICON_FA_SUN;
    case LightingPreset::Overcast: return ICON_FA_CLOUD;
    case LightingPreset::Dusk: return ICON_FA_CLOUD_SUN;
    case LightingPreset::Night: return ICON_FA_MOON;
    default: return ICON_FA_HOUSE;
    }
}
} // namespace

void applyLightingPreset(Editor& ed, LightingPreset preset) {
    if (preset == LightingPreset::Count) return;
    ed.recordUndo(std::string("Lighting Preset: ") + lightingPresetName(preset));
    Environment& env = ed.environment();
    PostProcess& post = env.post;
    env.sunShadows = true;
    env.sunAngle = 0.53f;
    post.autoExposure = true;
    post.tonemapper = Tonemapper::AgX;
    env.fogHeightFalloff = 0.0f;
    switch (preset) {
    case LightingPreset::Day:
        env.sun = env.sky = true;
        env.sunDirection = sunDirectionFromAngles(140.0f, 48.0f);
        env.sunColor = color::fromKelvin(5800.0f);
        env.sunIntensity = 3.2f;
        env.skyIntensity = 1.0f;
        env.skyHaze = 1.0f;
        env.ambient = {0.42f, 0.50f, 0.62f};
        env.ambientIntensity = 0.35f;
        env.groundColor = {0.26f, 0.24f, 0.21f};
        env.fog = false;
        post.exposure = 0.0f;
        post.temperature = 0.0f;
        break;
    case LightingPreset::Overcast:
        env.sun = env.sky = true;
        env.sunDirection = sunDirectionFromAngles(160.0f, 62.0f);
        env.sunColor = color::fromKelvin(7200.0f);
        env.sunIntensity = 0.55f;
        env.sunAngle = 6.0f; // soft, barely-there shadows
        env.skyIntensity = 0.7f;
        env.skyHaze = 4.0f;
        env.ambient = {0.62f, 0.65f, 0.70f};
        env.ambientIntensity = 1.1f;
        env.groundColor = {0.22f, 0.22f, 0.21f};
        env.fog = true;
        env.fogColor = {0.60f, 0.63f, 0.67f};
        env.fogStart = 8.0f;
        env.fogEnd = 140.0f;
        env.fogDensity = 0.0f;
        post.exposure = 0.2f;
        post.temperature = -0.05f;
        break;
    case LightingPreset::Dusk:
        env.sun = env.sky = true;
        env.sunDirection = sunDirectionFromAngles(255.0f, 7.0f);
        env.sunColor = color::fromKelvin(2400.0f);
        env.sunIntensity = 2.2f;
        env.skyIntensity = 1.2f;
        env.skyHaze = 2.2f;
        env.ambient = {0.36f, 0.30f, 0.42f};
        env.ambientIntensity = 0.45f;
        env.groundColor = {0.20f, 0.16f, 0.14f};
        env.fog = true;
        env.fogColor = {0.52f, 0.40f, 0.38f};
        env.fogStart = 12.0f;
        env.fogEnd = 180.0f;
        env.fogDensity = 0.0f;
        post.exposure = 0.4f;
        post.temperature = 0.1f;
        break;
    case LightingPreset::Night:
        env.sun = true; // the moon
        env.sky = false;
        env.sunDirection = sunDirectionFromAngles(200.0f, 38.0f);
        env.sunColor = color::fromKelvin(9500.0f);
        env.sunIntensity = 0.18f;
        env.clearColor = {0.012f, 0.016f, 0.035f};
        env.ambient = {0.10f, 0.13f, 0.24f};
        env.ambientIntensity = 0.5f;
        env.fog = true;
        env.fogColor = {0.02f, 0.03f, 0.06f};
        env.fogStart = 6.0f;
        env.fogEnd = 70.0f;
        env.fogDensity = 0.0f;
        post.exposure = 0.8f;
        post.temperature = -0.15f;
        break;
    case LightingPreset::Interior:
        env.sun = env.sky = false;
        env.clearColor = {0.04f, 0.04f, 0.05f};
        env.ambient = {0.30f, 0.27f, 0.24f};
        env.ambientIntensity = 0.45f;
        env.fog = false;
        post.exposure = 0.3f;
        post.temperature = 0.05f;
        break;
    default: break;
    }
    ed.markDirty();
}

// --- Lights -----------------------------------------------------------------------------------

void soloLight(Editor& ed, Entity light) {
    World& w = ed.world();
    if (!w.valid(light) || !w.has<PointLightComponent>(light)) return;
    ed.recordUndo("Solo Light");
    for (auto [e, l] : w.view<PointLightComponent>().each()) l.enabled = e == light;
    ed.markDirty();
}

void setAllLights(Editor& ed, bool on) {
    ed.recordUndo(on ? "All Lights On" : "All Lights Off");
    for (auto [e, l] : ed.world().view<PointLightComponent>().each()) {
        (void)e;
        l.enabled = on;
    }
    ed.markDirty();
}

// --- Bake -------------------------------------------------------------------------------------

std::shared_ptr<const BakedLighting> editorBakedLighting(Editor& ed) {
    if (ed.playing()) return ed.app().scene()->bakedLighting;
    Scene* s = editScene(ed);
    return s ? s->bakedLighting : nullptr;
}

std::string bakedLightingFile(Editor& ed) {
    return ed.scenePath().empty() ? std::string() : BakedLighting::pathForScene(ed.scenePath());
}

bool startLightingBake(Editor& ed) {
    LightingState& st = state();
    if (ed.playing() || st.baking) return false;
    World& w = ed.world();
    std::vector<BakeJob> jobs;
    const int probeSize = std::clamp(st.settings.probeResolution, 16, 512);
    (void)probeSize;
    for (auto [e, t, p] : w.view<Transform, ReflectionProbe>().each()) {
        (void)t;
        if (w.pendingDestroy(e) || ed.isHidden(e)) continue;
        const Transform wt = Transform::fromMatrix(w.worldMatrix(e));
        jobs.push_back({false, static_cast<u32>(entt::to_integral(e)), wt.position + p.captureOffset, 0});
    }
    auto building = std::make_shared<BakedLighting>();
    for (auto [e, t, v] : w.view<Transform, LightProbeVolume>().each()) {
        (void)t;
        if (w.pendingDestroy(e) || ed.isHidden(e)) continue;
        vec3 c, half, scale;
        entityBox(w, e, c, half, scale);
        BakedLightVolume& vol = building->volume;
        vol.key = static_cast<u32>(entt::to_integral(e));
        vol.min = c - half;
        vol.max = c + half;
        vol.counts = glm::clamp(ivec3(v.countX, v.countY, v.countZ), ivec3(1), ivec3(16));
        vol.probes.assign(static_cast<size_t>(vol.counts.x) * vol.counts.y * vol.counts.z, SH9{});
        for (int z = 0; z < vol.counts.z; ++z)
            for (int y = 0; y < vol.counts.y; ++y)
                for (int x = 0; x < vol.counts.x; ++x)
                    jobs.push_back({true, vol.key, vol.probePosition(x, y, z), static_cast<int>(vol.index(x, y, z))});
        break; // one volume per scene
    }
    if (jobs.empty()) {
        st.lastError = "Nothing to bake: add a Reflection Probe or a Light Probe Volume";
        ed.notify(st.lastError, NotifyKind::Warning);
        return false;
    }
    st.jobs = std::move(jobs);
    st.next = 0;
    st.waiting = false;
    st.building = std::move(building);
    st.baking = true;
    st.captures = 0;
    st.lastError.clear();
    st.started = std::chrono::steady_clock::now();
    st.bakeSceneSerial = ed.sceneSerial();
    ed.app().renderer().cancelProbeCapture();
    (void)ed.app().renderer().takeProbeCapture(); // drop a stale result
    SD_INFO("Lighting: baking {} captures", st.jobs.size());
    return true;
}

void cancelLightingBake(Editor& ed) {
    LightingState& st = state();
    if (!st.baking) return;
    st.baking = false;
    st.waiting = false;
    st.jobs.clear();
    st.building.reset();
    ed.app().renderer().cancelProbeCapture();
    (void)ed.app().renderer().takeProbeCapture();
    SD_INFO("Lighting: bake cancelled");
}

namespace {

void saveIfPossible(Editor& ed) {
    LightingState& st = state();
    if (!st.unsaved || ed.scenePath().empty() || ed.playing()) return;
    std::shared_ptr<const BakedLighting> baked = editorBakedLighting(ed);
    if (!baked) return;
    const std::string file = bakedLightingFile(ed);
    std::string error;
    if (baked->save(file, &error)) {
        st.savedFile = file;
        st.unsaved = false;
        SD_INFO("Lighting: saved {}", file);
    } else {
        st.lastError = error;
        SD_ERROR("Lighting: {}", error);
        st.unsaved = false; // don't retry every frame
    }
}

void finishBake(Editor& ed) {
    LightingState& st = state();
    st.baking = false;
    std::shared_ptr<BakedLighting> baked = std::move(st.building);
    st.jobs.clear();
    st.lastBakeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - st.started).count();
    Scene* scene = editScene(ed);
    if (!scene || !baked) return;
    scene->bakedLighting = baked;
    st.unsaved = true;
    saveIfPossible(ed);
    char text[160];
    std::snprintf(text, sizeof(text), "Lighting baked: %zu reflection probes%s in %.1f s", baked->probes.size(),
                  baked->volume.valid() ? ", 1 light probe volume" : "", st.lastBakeMs / 1000.0);
    ed.notify(text, NotifyKind::Success);
}

void processCapture(ProbeCaptureResult&& r) {
    LightingState& st = state();
    if (st.next >= st.jobs.size() || !st.building) return;
    const BakeJob& job = st.jobs[st.next];
    // SH of mip 0 (prefiltered for roughness 0: the plain capture).
    const size_t faceTexels = static_cast<size_t>(r.size) * r.size * 4;
    std::vector<float> mip0(faceTexels * 6);
    for (size_t i = 0; i < mip0.size() && i < r.texels.size(); ++i) mip0[i] = halfToFloat(r.texels[i]);
    const SH9 sh = sh::projectCube(mip0.data(), r.size);
    if (job.volume) {
        if (job.index >= 0 && static_cast<size_t>(job.index) < st.building->volume.probes.size())
            st.building->volume.probes[static_cast<size_t>(job.index)] = sh;
    } else {
        BakedReflectionProbe p;
        p.key = job.key;
        p.position = r.position;
        p.size = r.size;
        p.mips = r.mips;
        p.irradiance = sh;
        p.texels = std::move(r.texels);
        st.building->probes.push_back(std::move(p));
    }
    st.captures++;
    st.next++;
}

} // namespace

void clearBakedLighting(Editor& ed) {
    LightingState& st = state();
    cancelLightingBake(ed);
    if (Scene* s = editScene(ed)) s->bakedLighting.reset();
    std::error_code ec;
    const std::string file = bakedLightingFile(ed);
    if (!file.empty() && fs::exists(file, ec)) fs::remove(file, ec);
    st.savedFile.clear();
    st.unsaved = false;
    ed.notify("Baked lighting cleared");
}

void updateLightingTools(Editor& ed) {
    LightingState& st = state();
    // A scene was opened (or a tab switched): its own baked lighting.
    if (st.sceneSerial != ed.sceneSerial()) {
        st.sceneSerial = ed.sceneSerial();
        st.scenePath = ed.scenePath();
        st.unsaved = false;
        st.savedFile.clear();
        if (st.baking && st.bakeSceneSerial != ed.sceneSerial()) cancelLightingBake(ed);
        if (Scene* s = editScene(ed)) {
            const std::string file = bakedLightingFile(ed);
            std::error_code ec;
            if (!s->bakedLighting && !file.empty() && fs::exists(file, ec)) {
                s->bakedLighting = BakedLighting::loadShared(file);
                if (s->bakedLighting) SD_INFO("Lighting: loaded {} ({} probes{})", file, s->bakedLighting->probes.size(),
                                              s->bakedLighting->volume.valid() ? ", light volume" : "");
            }
            if (s->bakedLighting && !file.empty()) st.savedFile = file;
        }
    }
    // Saved under a new name: write the baked lighting next to it.
    if (st.scenePath != ed.scenePath()) {
        st.scenePath = ed.scenePath();
        if (editorBakedLighting(ed)) st.unsaved = true;
    }
    saveIfPossible(ed);

    if (!st.baking) return;
    if (ed.playing() || ed.sceneSerial() != st.bakeSceneSerial) {
        cancelLightingBake(ed);
        return;
    }
    Renderer& r = ed.app().renderer();
    if (st.waiting) {
        std::optional<ProbeCaptureResult> result = r.takeProbeCapture();
        if (!result) {
            if (!r.probeCapturePending()) st.waiting = false; // lost (no frame rendered): ask again
            return;
        }
        st.waiting = false;
        processCapture(std::move(*result));
    }
    if (st.next >= st.jobs.size()) {
        finishBake(ed);
        return;
    }
    const BakeJob& job = st.jobs[st.next];
    ProbeCaptureRequest req;
    req.position = job.position;
    req.size = static_cast<u32>(std::clamp(job.volume ? st.settings.volumeProbeResolution : st.settings.probeResolution, 16, 512));
    st.waiting = r.requestProbeCapture(req);
}

void carryBakedLightingIntoPlay(Editor& ed, Scene& playScene) {
    if (Scene* s = ed.app().scene()) playScene.bakedLighting = s->bakedLighting;
}

void drawProbePreviews(Editor& ed, Renderer& renderer) {
    const Editor::ViewportState& v = ed.viewport();
    if (!v.showProbes || state().baking || ed.playing()) return;
    MeshRef sphere = ed.meshes().get("sphere");
    if (!sphere) return;
    World& w = ed.world();
    Material chrome;
    chrome.color = vec4(0.97f, 0.97f, 0.97f, 1.0f);
    chrome.metallic = 1.0f;
    chrome.roughness = 0.03f;
    chrome.castShadows = false;
    Material clay;
    clay.color = vec4(0.85f, 0.85f, 0.85f, 1.0f);
    clay.roughness = 1.0f;
    clay.castShadows = false;
    for (auto [e, t, p] : w.view<Transform, ReflectionProbe>().each()) {
        (void)t;
        if (w.pendingDestroy(e) || ed.isHidden(e)) continue;
        const vec3 at = vec3(w.worldMatrix(e)[3]) + p.captureOffset;
        renderer.drawMesh(*sphere, glm::scale(glm::translate(mat4(1.0f), at), vec3(0.5f)), chrome);
    }
    std::shared_ptr<const BakedLighting> baked = editorBakedLighting(ed);
    for (auto [e, t, vol] : w.view<Transform, LightProbeVolume>().each()) {
        (void)t;
        if (w.pendingDestroy(e) || ed.isHidden(e)) continue;
        BakedLightVolume grid;
        vec3 c, half, scale;
        entityBox(w, e, c, half, scale);
        grid.min = c - half;
        grid.max = c + half;
        grid.counts = glm::clamp(ivec3(vol.countX, vol.countY, vol.countZ), ivec3(1), ivec3(16));
        // The baked grid where there is one (its probes are what lights the spheres).
        if (baked && baked->volume.valid() && baked->volume.key == static_cast<u32>(entt::to_integral(e))) {
            grid.min = baked->volume.min;
            grid.max = baked->volume.max;
            grid.counts = baked->volume.counts;
        }
        for (int z = 0; z < grid.counts.z; ++z)
            for (int y = 0; y < grid.counts.y; ++y)
                for (int x = 0; x < grid.counts.x; ++x)
                    renderer.drawMesh(*sphere, glm::scale(glm::translate(mat4(1.0f), grid.probePosition(x, y, z)), vec3(0.22f)), clay);
        break;
    }
}

// --- Handles ----------------------------------------------------------------------------------

bool lightHandlePosition(Editor& ed, Entity e, LightHandle handle, const Camera& cam, vec3& out) {
    World& w = ed.world();
    if (!w.valid(e)) return false;
    if (isBoxHandle(handle)) {
        vec3 c, half, scale;
        if (!entityBox(w, e, c, half, scale)) return false;
        out = c + boxAxis(handle) * half;
        return true;
    }
    const PointLightComponent* light = w.tryGet<PointLightComponent>(e);
    if (!light) return false;
    const vec3 p = lightPosition(w, e, *light);
    const bool spot = light->spotAngle > 0.0f;
    switch (handle) {
    case LightHandle::Radius:
        out = spot ? p + lightDirection(w, e) * light->radius : p + cam.right() * light->radius;
        return true;
    case LightHandle::SpotAngle: {
        if (!spot) return false;
        const vec3 dir = lightDirection(w, e);
        const float half = math::radians(std::clamp(light->spotAngle, 1.0f, 179.0f) * 0.5f);
        const float len = light->radius * std::cos(std::min(half, math::radians(80.0f)));
        out = p + dir * len + conePerp(dir, cam) * (len * std::tan(half));
        if (half > math::radians(80.0f)) out = p + dir * (light->radius * std::cos(half)) + conePerp(dir, cam) * (light->radius * std::sin(half));
        return true;
    }
    case LightHandle::Intensity:
        out = p - math::kUp * stemLength(light->intensity);
        return true;
    default: return false;
    }
}

bool beginLightHandleDrag(Editor& ed, Entity e, LightHandle handle, const Camera& cam) {
    World& w = ed.world();
    HandleDrag& d = state().drag;
    d = HandleDrag{};
    if (ed.playing() || !w.valid(e) || handle == LightHandle::None) return false;
    if (isBoxHandle(handle)) {
        vec3 c, half;
        if (!entityBox(w, e, c, half, d.scale)) return false;
        d.origin = c;
        d.axis = boxAxis(handle);
    } else {
        const PointLightComponent* light = w.tryGet<PointLightComponent>(e);
        if (!light) return false;
        d.origin = lightPosition(w, e, *light);
        const bool spot = light->spotAngle > 0.0f;
        if (handle == LightHandle::Radius) d.axis = spot ? lightDirection(w, e) : cam.right();
        else if (handle == LightHandle::Intensity) d.axis = -math::kUp;
        else if (handle == LightHandle::SpotAngle) {
            if (!spot) return false;
            d.axis = lightDirection(w, e);
            d.perp = conePerp(d.axis, cam);
        }
    }
    d.active = true;
    d.entity = e;
    d.handle = handle;
    return true;
}

bool updateLightHandleDrag(Editor& ed, const Ray& ray) {
    HandleDrag& d = state().drag;
    World& w = ed.world();
    if (!d.active || !w.valid(d.entity)) return false;
    const char* label = "Edit Light";
    auto apply = [&](auto& field, auto value, const char* what) {
        if (field == value) return false;
        label = what;
        ed.recordUndo(label, "lighting-handle");
        field = value;
        ed.markDirty();
        d.changed = true;
        return true;
    };
    if (isBoxHandle(d.handle)) {
        float t;
        if (!closestOnLine(d.origin, d.axis, ray, t)) return false;
        const int axis = d.axis.x != 0.0f ? 0 : d.axis.y != 0.0f ? 1 : 2;
        const float size = std::max(0.1f, 2.0f * std::max(t, 0.05f) / d.scale[axis]);
        if (ReflectionProbe* p = w.tryGet<ReflectionProbe>(d.entity)) {
            vec3 s = p->size;
            s[axis] = size;
            return apply(p->size, s, "Resize Reflection Probe");
        }
        if (LightProbeVolume* v = w.tryGet<LightProbeVolume>(d.entity)) {
            vec3 s = v->size;
            s[axis] = size;
            return apply(v->size, s, "Resize Light Probe Volume");
        }
        return false;
    }
    PointLightComponent* light = w.tryGet<PointLightComponent>(d.entity);
    if (!light) return false;
    switch (d.handle) {
    case LightHandle::Radius: {
        float t;
        if (!closestOnLine(d.origin, d.axis, ray, t)) return false;
        const float r = std::clamp(std::round(std::max(t, 0.05f) * 100.0f) / 100.0f, 0.05f, 1000.0f);
        return apply(light->radius, r, "Edit Light Radius");
    }
    case LightHandle::Intensity: {
        float t;
        if (!closestOnLine(d.origin, d.axis, ray, t)) return false;
        const float i = std::round(intensityFromStem(t) * 100.0f) / 100.0f;
        return apply(light->intensity, i, "Edit Light Intensity");
    }
    case LightHandle::SpotAngle: {
        vec3 hit;
        if (!rayPlane(ray, d.origin, glm::normalize(glm::cross(d.axis, d.perp)), hit)) return false;
        const vec3 q = hit - d.origin;
        const float along = glm::dot(q, d.axis), across = std::abs(glm::dot(q, d.perp));
        if (along <= 1e-4f && across <= 1e-4f) return false;
        const float angle = std::clamp(std::round(math::degrees(2.0f * std::atan2(across, along)) * 2.0f) / 2.0f, 1.0f, 179.0f);
        return apply(light->spotAngle, angle, "Edit Spot Angle");
    }
    default: return false;
    }
}

void endLightHandleDrag(Editor& ed) {
    HandleDrag& d = state().drag;
    if (!d.active) return;
    d.active = false;
    ed.endUndoMerge();
}

bool lightHandleDragging() { return state().drag.active; }

namespace {

void circle(const GizmoProjector& pj, const vec3& c, float r, const vec3& u, const vec3& v, ImU32 color, float thickness, int segments = 48) {
    vec3 prev = c + u * r;
    for (int i = 1; i <= segments; ++i) {
        const float a = math::kTau * static_cast<float>(i) / static_cast<float>(segments);
        const vec3 p = c + (u * std::cos(a) + v * std::sin(a)) * r;
        pj.line(prev, p, color, thickness);
        prev = p;
    }
}

void boxLines(const GizmoProjector& pj, const vec3& lo, const vec3& hi, ImU32 color, float thickness) {
    const vec3 c[8] = {{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z},
                       {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
    const int edges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (const auto& e : edges) pj.line(c[e[0]], c[e[1]], color, thickness);
}

void dashedBox(const GizmoProjector& pj, const vec3& lo, const vec3& hi, ImU32 color, float thickness) {
    const vec3 c[8] = {{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z},
                       {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
    const int edges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (const auto& e : edges)
        for (int k = 0; k < 10; k += 2) pj.line(glm::mix(c[e[0]], c[e[1]], k / 10.0f), glm::mix(c[e[0]], c[e[1]], (k + 1) / 10.0f), color, thickness);
}

} // namespace

bool drawLightingGizmos(Editor& ed, ImDrawList* dl, const GizmoProjector& pj, const std::function<Ray(ImVec2)>& rayAt,
                        const Camera& cam, bool mouseFree, float ui) {
    LightingState& st = state();
    World& w = ed.world();
    const Editor::ViewportState& v = ed.viewport();
    const bool editing = !ed.playing();
    const ImVec2 mouse = ImGui::GetMousePos();

    // Every probe and volume box, faint; the selected ones bright with their blend box.
    if (editing && v.showProbes) {
        std::shared_ptr<const BakedLighting> baked = editorBakedLighting(ed);
        auto drawBox = [&](Entity e, float blend, bool volume) {
            vec3 c, half, scale;
            if (!entityBox(w, e, c, half, scale)) return;
            const bool sel = ed.isSelected(e);
            const ImVec4 col = volume ? ImVec4(0.35f, 0.9f, 0.95f, 1.0f) : ImVec4(1.0f, 0.78f, 0.35f, 1.0f);
            const ImU32 outer = rgba(col.x, col.y, col.z, sel ? 0.9f : 0.35f);
            boxLines(pj, c - half, c + half, outer, sel ? 1.75f * ui : 1.0f * ui);
            if (sel && blend > 0.0f) {
                const vec3 inner = glm::max(half - vec3(blend), vec3(0.0f));
                dashedBox(pj, c - inner, c + inner, rgba(col.x, col.y, col.z, 0.55f), 1.0f * ui);
            }
            // Label: unbaked boxes say so.
            const u32 key = static_cast<u32>(entt::to_integral(e));
            const bool isBaked = baked && (volume ? (baked->volume.valid() && baked->volume.key == key) : baked->findProbe(key) != nullptr);
            ImVec2 s;
            if ((sel || !isBaked) && pj.project(c + vec3(0.0f, half.y, 0.0f), s)) {
                const char* text = isBaked ? (volume ? "Light Probe Volume" : "Reflection Probe") : "not baked";
                const ImVec2 ts = ImGui::CalcTextSize(text);
                dl->AddRectFilled(ImVec2(s.x - ts.x * 0.5f - 5.0f * ui, s.y - ts.y - 8.0f * ui), ImVec2(s.x + ts.x * 0.5f + 5.0f * ui, s.y - 4.0f * ui),
                                  rgba(0.05f, 0.06f, 0.07f, 0.7f), 3.0f * ui);
                dl->AddText(ImVec2(s.x - ts.x * 0.5f, s.y - ts.y - 6.0f * ui), isBaked ? outer : rgba(1.0f, 0.6f, 0.35f, 0.95f), text);
            }
        };
        for (auto [e, t, p] : w.view<Transform, ReflectionProbe>().each()) {
            (void)t;
            if (!w.pendingDestroy(e) && !ed.isHidden(e)) drawBox(e, p.blendDistance, false);
        }
        for (auto [e, t, vol] : w.view<Transform, LightProbeVolume>().each()) {
            (void)t;
            if (!w.pendingDestroy(e) && !ed.isHidden(e)) drawBox(e, vol.blendDistance, true);
        }
    }

    // Lights of the selection: range sphere or cone.
    Entity sel = ed.isSelectedValid() ? ed.selected() : kNullEntity;
    std::vector<LightHandle> handles;
    if (sel != kNullEntity && editing) {
        if (const PointLightComponent* light = w.tryGet<PointLightComponent>(sel)) {
            const vec3 p = lightPosition(w, sel, *light);
            const ImU32 c = rgba(light->color.r, light->color.g, light->color.b, light->enabled ? 0.7f : 0.3f);
            const ImU32 faint = rgba(light->color.r, light->color.g, light->color.b, light->enabled ? 0.3f : 0.15f);
            if (light->spotAngle > 0.0f) {
                const vec3 dir = lightDirection(w, sel);
                const float half = math::radians(std::clamp(light->spotAngle, 1.0f, 179.0f) * 0.5f);
                const vec3 perp = conePerp(dir, cam), side = glm::normalize(glm::cross(dir, perp));
                const float len = light->radius * std::cos(half), rr = light->radius * std::sin(half);
                circle(pj, p + dir * len, rr, perp, side, c, 1.5f * ui);
                const float inner = half * (1.0f - std::clamp(light->spotSoftness, 0.0f, 1.0f));
                circle(pj, p + dir * (light->radius * std::cos(inner)), light->radius * std::sin(inner), perp, side, faint, 1.0f * ui);
                for (int k = 0; k < 4; ++k) {
                    const float a = math::kTau * static_cast<float>(k) / 4.0f;
                    pj.line(p, p + dir * len + (perp * std::cos(a) + side * std::sin(a)) * rr, c, 1.25f * ui);
                }
                // The cap of the range sphere inside the cone.
                for (const vec3& u : {perp, side}) {
                    vec3 prev = p + dir * len + u * rr;
                    for (int i = 1; i <= 16; ++i) {
                        const float a = half - 2.0f * half * static_cast<float>(i) / 16.0f;
                        const vec3 q = p + (dir * std::cos(a) + u * std::sin(a)) * light->radius;
                        pj.line(prev, q, faint, 1.0f * ui);
                        prev = q;
                    }
                }
                handles = {LightHandle::Radius, LightHandle::SpotAngle, LightHandle::Intensity};
            } else {
                circle(pj, p, light->radius, math::kRight, vec3(0, 0, 1), faint, 1.0f * ui);
                circle(pj, p, light->radius, math::kRight, math::kUp, faint, 1.0f * ui);
                circle(pj, p, light->radius, vec3(0, 0, 1), math::kUp, faint, 1.0f * ui);
                circle(pj, p, light->radius, cam.right(), cam.up(), c, 1.75f * ui, 64); // the silhouette
                handles = {LightHandle::Radius, LightHandle::Intensity};
            }
            // Intensity stem.
            vec3 tip;
            lightHandlePosition(ed, sel, LightHandle::Intensity, cam, tip);
            pj.line(p, tip, rgba(1.0f, 0.92f, 0.55f, 0.75f), 1.5f * ui);
        } else if (w.has<ReflectionProbe>(sel) || w.has<LightProbeVolume>(sel)) {
            handles = {LightHandle::BoxPX, LightHandle::BoxNX, LightHandle::BoxPY, LightHandle::BoxNY, LightHandle::BoxPZ, LightHandle::BoxNZ};
        }
    }

    // Handles: hover, press, drag.
    HandleDrag& d = st.drag;
    if (d.active && (!w.valid(d.entity) || d.entity != sel)) endLightHandleDrag(ed);
    st.hovered = LightHandle::None;
    float best = 9.0f * ui;
    for (LightHandle h : handles) {
        vec3 at;
        ImVec2 s;
        if (!lightHandlePosition(ed, sel, h, cam, at) || !pj.project(at, s)) continue;
        const float dist = std::hypot(mouse.x - s.x, mouse.y - s.y);
        if (mouseFree && !d.active && dist < best && !ImGuizmo::IsUsing()) {
            best = dist;
            st.hovered = h;
        }
    }
    if (st.hovered != LightHandle::None && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().KeyAlt)
        beginLightHandleDrag(ed, sel, st.hovered, cam);
    if (d.active) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) updateLightHandleDrag(ed, rayAt(mouse));
        else endLightHandleDrag(ed);
    }
    for (LightHandle h : handles) {
        vec3 at;
        ImVec2 s;
        if (!lightHandlePosition(ed, sel, h, cam, at) || !pj.project(at, s)) continue;
        const bool hot = (d.active && d.handle == h) || st.hovered == h;
        const float r = (hot ? 6.0f : 4.5f) * ui;
        ImU32 fill = h == LightHandle::Intensity ? rgba(1.0f, 0.9f, 0.45f, 1.0f)
                   : h == LightHandle::SpotAngle ? rgba(0.55f, 0.85f, 1.0f, 1.0f)
                   : isBoxHandle(h)              ? (w.has<LightProbeVolume>(sel) ? rgba(0.35f, 0.9f, 0.95f, 1.0f) : rgba(1.0f, 0.78f, 0.35f, 1.0f))
                                                 : rgba(1.0f, 1.0f, 1.0f, 1.0f);
        if (h == LightHandle::Intensity) {
            dl->AddQuadFilled(ImVec2(s.x, s.y - r), ImVec2(s.x + r, s.y), ImVec2(s.x, s.y + r), ImVec2(s.x - r, s.y), rgba(0.05f, 0.06f, 0.07f, 0.9f));
            const float k = r - 1.5f * ui;
            dl->AddQuadFilled(ImVec2(s.x, s.y - k), ImVec2(s.x + k, s.y), ImVec2(s.x, s.y + k), ImVec2(s.x - k, s.y), fill);
        } else {
            dl->AddCircleFilled(s, r, rgba(0.05f, 0.06f, 0.07f, 0.9f), 16);
            dl->AddCircleFilled(s, r - 1.5f * ui, fill, 16);
        }
        if (hot) dl->AddCircle(s, r + 2.5f * ui, rgba(1.0f, 0.62f, 0.2f, 0.9f), 20, 1.5f * ui);
    }
    // Readout next to the handle being dragged (or hovered).
    const LightHandle shown = d.active ? d.handle : st.hovered;
    if (shown != LightHandle::None && sel != kNullEntity) {
        char text[96] = "";
        if (const PointLightComponent* light = w.tryGet<PointLightComponent>(sel)) {
            if (shown == LightHandle::Radius) std::snprintf(text, sizeof(text), "Radius %.2f m", static_cast<double>(light->radius));
            else if (shown == LightHandle::SpotAngle) std::snprintf(text, sizeof(text), "Spot angle %.1f\xc2\xb0", static_cast<double>(light->spotAngle));
            else if (shown == LightHandle::Intensity) std::snprintf(text, sizeof(text), "Intensity %.2f", static_cast<double>(light->intensity));
        } else if (isBoxHandle(shown)) {
            vec3 c, half, scale;
            if (entityBox(w, sel, c, half, scale))
                std::snprintf(text, sizeof(text), "Box %.2f x %.2f x %.2f m", static_cast<double>(half.x * 2.0f), static_cast<double>(half.y * 2.0f),
                              static_cast<double>(half.z * 2.0f));
        }
        if (text[0]) {
            const ImVec2 ts = ImGui::CalcTextSize(text);
            const ImVec2 a(mouse.x + 16.0f * ui, mouse.y + 10.0f * ui);
            dl->AddRectFilled(ImVec2(a.x - 5.0f * ui, a.y - 3.0f * ui), ImVec2(a.x + ts.x + 5.0f * ui, a.y + ts.y + 3.0f * ui), rgba(0.05f, 0.06f, 0.07f, 0.8f), 3.0f * ui);
            dl->AddText(a, rgba(1.0f, 0.88f, 0.6f, 1.0f), text);
        }
    }
    return d.active || st.hovered != LightHandle::None;
}

// --- Kelvin -----------------------------------------------------------------------------------

bool kelvinButton(const char* id, vec3& color) {
    static float kelvin = 5500.0f;
    bool changed = false;
    ImGui::PushID(id);
    if (ImGui::Button(ICON_FA_TEMPERATURE_HALF)) ImGui::OpenPopup("kelvin");
    ImGui::SetItemTooltip("Colour temperature (Kelvin)");
    if (ImGui::BeginPopup("kelvin")) {
        const float s = uiScale();
        ImGui::TextDisabled("Colour temperature");
        // A gradient strip from 1000 K to 12000 K: click to pick.
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const float wdt = 260.0f * s, h = 18.0f * s;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const int steps = 48;
        for (int i = 0; i < steps; ++i) {
            const float k0 = 1000.0f + 11000.0f * static_cast<float>(i) / steps, k1 = 1000.0f + 11000.0f * static_cast<float>(i + 1) / steps;
            const vec3 c0 = color::fromKelvin(k0), c1 = color::fromKelvin(k1);
            const float x0 = a.x + wdt * static_cast<float>(i) / steps, x1 = a.x + wdt * static_cast<float>(i + 1) / steps;
            dl->AddRectFilledMultiColor(ImVec2(x0, a.y), ImVec2(x1, a.y + h), rgba(c0.r, c0.g, c0.b, 1), rgba(c1.r, c1.g, c1.b, 1),
                                        rgba(c1.r, c1.g, c1.b, 1), rgba(c0.r, c0.g, c0.b, 1));
        }
        const float mx = a.x + wdt * (kelvin - 1000.0f) / 11000.0f;
        dl->AddLine(ImVec2(mx, a.y - 2.0f * s), ImVec2(mx, a.y + h + 2.0f * s), IM_COL32(20, 20, 20, 255), 3.0f * s);
        dl->AddLine(ImVec2(mx, a.y - 2.0f * s), ImVec2(mx, a.y + h + 2.0f * s), IM_COL32(255, 255, 255, 255), 1.5f * s);
        ImGui::InvisibleButton("##strip", ImVec2(wdt, h));
        if (ImGui::IsItemActive()) {
            kelvin = std::clamp(1000.0f + (ImGui::GetMousePos().x - a.x) / wdt * 11000.0f, 1000.0f, 12000.0f);
            color = color::fromKelvin(kelvin);
            changed = true;
        }
        ImGui::SetNextItemWidth(wdt);
        if (ImGui::SliderFloat("##k", &kelvin, 1000.0f, 12000.0f, "%.0f K")) {
            color = color::fromKelvin(kelvin);
            changed = true;
        }
        struct Preset {
            const char* name;
            float k;
        };
        const Preset presets[] = {{"Candle", 1900}, {"Tungsten", 2700}, {"Halogen", 3200}, {"Moonlight", 4100},
                                  {"Daylight", 5500}, {"Overcast", 6500}, {"Shade", 9000}};
        for (size_t i = 0; i < std::size(presets); ++i) {
            if (i % 4 != 0) ImGui::SameLine();
            if (ImGui::SmallButton(presets[i].name)) {
                kelvin = presets[i].k;
                color = color::fromKelvin(kelvin);
                changed = true;
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return changed;
}

void registerLightingInspectors() {
    // PointLight colour: picker plus the Kelvin popup.
    registerFieldGroupWidget("PointLight", {.label = "Color",
                                            .tooltip = "Light colour (sRGB); the thermometer picks a colour temperature",
                                            .fields = {"Color"},
                                            .draw = [](Editor& ed, const std::vector<Entity>& targets, void* component) {
                                                vec3 c = static_cast<PointLightComponent*>(component)->color;
                                                const float bw = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x;
                                                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw);
                                                bool changed = ImGui::ColorEdit3("##color", &c.x, ImGuiColorEditFlags_Float);
                                                const bool released = ImGui::IsItemDeactivated();
                                                ImGui::SameLine(0, ImGui::GetStyle().ItemSpacing.x);
                                                changed = kelvinButton("kelvin", c) || changed;
                                                if (changed) {
                                                    ed.recordUndo("Edit PointLight.Color", undoKey("PointLight.Color"));
                                                    for (Entity e : targets)
                                                        if (PointLightComponent* l = ed.world().tryGet<PointLightComponent>(e)) l->color = c;
                                                    ed.markDirty();
                                                }
                                                if (released) ed.endUndoMerge();
                                            }});
    registerComponentInspector("PointLight", [](Editor& ed, Entity e, void*) {
        ImGui::BeginDisabled(ed.playing());
        if (ImGui::SmallButton(ICON_FA_CIRCLE_DOT " Solo")) soloLight(ed, e);
        ImGui::SetItemTooltip("Switch every other light off (undo brings them back)");
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_LIGHTBULB " All Lights On")) setAllLights(ed, true);
        ImGui::EndDisabled();
    });
    auto bakeStatus = [](bool volume) {
        return [volume](Editor& ed, Entity e, void*) {
            std::shared_ptr<const BakedLighting> baked = editorBakedLighting(ed);
            const u32 key = static_cast<u32>(entt::to_integral(e));
            const bool isBaked = baked && (volume ? baked->volume.valid() && baked->volume.key == key : baked->findProbe(key) != nullptr);
            const theme::Palette& p = theme::palette();
            if (lightingBaking()) ImGui::TextColored(p.warn, ICON_FA_HOURGLASS_HALF "  Baking %.0f%%", static_cast<double>(lightingBakeProgress() * 100.0f));
            else if (isBaked) ImGui::TextColored(p.success, ICON_FA_CIRCLE_CHECK "  Baked");
            else ImGui::TextColored(p.warn, ICON_FA_TRIANGLE_EXCLAMATION "  Not baked: it does nothing until baked");
            ImGui::SameLine();
            ImGui::BeginDisabled(ed.playing() || lightingBaking());
            if (ImGui::SmallButton(ICON_FA_HAMMER " Bake Lighting")) startLightingBake(ed);
            ImGui::EndDisabled();
        };
    };
    registerComponentInspector("ReflectionProbe", bakeStatus(false));
    registerComponentInspector("LightProbeVolume", bakeStatus(true));
}

// --- Window -----------------------------------------------------------------------------------

namespace {

// The sun compass: north (-Z) up, the zenith in the middle, the horizon on the rim.
// Drag to move the sun. Returns true while it changed the direction.
bool sunCompass(Editor& ed, Environment& env, float size) {
    const float s = uiScale();
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const float R = size * 0.5f - 14.0f * s;
    const ImVec2 c(a.x + size * 0.5f, a.y + size * 0.5f);
    ImGui::InvisibleButton("##compass", ImVec2(size, size));
    const bool active = ImGui::IsItemActive(), hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const theme::Palette& p = theme::palette();
    // Sky disc: deep at the zenith, light towards the horizon.
    for (int i = 6; i >= 1; --i) {
        const float t = static_cast<float>(i) / 6.0f;
        dl->AddCircleFilled(c, R * t, rgba(0.16f + 0.18f * t, 0.24f + 0.2f * t, 0.42f + 0.14f * t, 1.0f), 48);
    }
    // Below-horizon ring.
    dl->AddCircle(c, R + 6.0f * s, rgba(0.25f, 0.2f, 0.17f, 0.9f), 48, 8.0f * s);
    for (float el : {30.0f, 60.0f}) dl->AddCircle(c, R * (90.0f - el) / 90.0f, rgba(1, 1, 1, 0.18f), 48, 1.0f);
    dl->AddLine(ImVec2(c.x - R, c.y), ImVec2(c.x + R, c.y), rgba(1, 1, 1, 0.12f));
    dl->AddLine(ImVec2(c.x, c.y - R), ImVec2(c.x, c.y + R), rgba(1, 1, 1, 0.12f));
    const char* marks[4] = {"N", "E", "S", "W"};
    for (int i = 0; i < 4; ++i) {
        const float ang = math::radians(90.0f * static_cast<float>(i));
        const ImVec2 ts = ImGui::CalcTextSize(marks[i]);
        const ImVec2 m(c.x + std::sin(ang) * (R + 12.0f * s) - ts.x * 0.5f, c.y - std::cos(ang) * (R + 12.0f * s) - ts.y * 0.5f);
        dl->AddText(m, i == 0 ? theme::u32(p.accent) : rgba(0.85f, 0.87f, 0.9f, 0.85f), marks[i]);
    }
    float az, el;
    sunAnglesFromDirection(env.sunDirection, az, el);
    bool changed = false;
    if (active) {
        const ImVec2 m = ImGui::GetMousePos();
        const float dx = m.x - c.x, dy = m.y - c.y;
        const float r = std::sqrt(dx * dx + dy * dy);
        float newAz = math::degrees(std::atan2(dx, -dy));
        if (newAz < 0.0f) newAz += 360.0f;
        const float newEl = std::clamp(90.0f - r / R * 90.0f, -10.0f, 90.0f);
        const vec3 dir = sunDirectionFromAngles(newAz, newEl);
        if (glm::length(dir - env.sunDirection) > 1e-5f) {
            ed.recordUndo("Edit Sun Direction", "lighting-compass");
            env.sunDirection = dir;
            env.sun = true;
            ed.markDirty();
            changed = true;
        }
        az = newAz;
        el = newEl;
    }
    if (ImGui::IsItemDeactivated()) ed.endUndoMerge();
    const float rr = R * std::clamp((90.0f - el) / 90.0f, 0.0f, 1.12f);
    const ImVec2 sp(c.x + std::sin(math::radians(az)) * rr, c.y - std::cos(math::radians(az)) * rr);
    dl->AddLine(c, sp, rgba(1.0f, 0.85f, 0.4f, 0.5f), 1.5f * s);
    const vec3 sc = env.sunColor;
    const float glow = env.sun ? 1.0f : 0.35f;
    dl->AddCircleFilled(sp, 11.0f * s, rgba(sc.r, sc.g, sc.b, 0.25f * glow), 24);
    dl->AddCircleFilled(sp, 7.0f * s, rgba(sc.r, sc.g, sc.b, glow), 24);
    dl->AddCircle(sp, 7.5f * s, (active || hovered) ? theme::u32(p.accent) : rgba(0.1f, 0.1f, 0.1f, 0.9f), 24, 1.5f * s);
    if (hovered && !active) ImGui::SetTooltip("Drag the sun: around for its direction, in or out for its height");
    return changed;
}

bool colorRow(Editor& ed, const char* label, vec3& value, const char* undoLabel, bool kelvin) {
    fieldLabel(label);
    const float bw = kelvin ? ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x : 0.0f;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw);
    bool changed = undoable(ed, value, undoLabel, [&](vec3& v) { return ImGui::ColorEdit3("##c", &v.x, ImGuiColorEditFlags_Float); });
    if (kelvin) {
        ImGui::SameLine(0, ImGui::GetStyle().ItemSpacing.x);
        vec3 c = value;
        if (kelvinButton("k", c)) {
            ed.recordUndo(undoLabel, undoKey(undoLabel));
            value = c;
            ed.markDirty();
            changed = true;
        }
    }
    return changed;
}

bool dragRow(Editor& ed, const char* label, float& value, const char* undoLabel, float speed, float lo, float hi, const char* fmt,
             const char* tip = nullptr) {
    fieldLabel(label, tip);
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::PushID(label);
    const bool r = undoable(ed, value, undoLabel, [&](float& v) { return ImGui::DragFloat("##v", &v, speed, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp); });
    ImGui::PopID();
    return r;
}

bool checkRow(Editor& ed, const char* label, bool& value, const char* undoLabel, const char* tip = nullptr) {
    fieldLabel(label, tip);
    ImGui::PushID(label);
    const bool r = undoable(ed, value, undoLabel, [&](bool& v) { return ImGui::Checkbox("##v", &v); }, false);
    ImGui::PopID();
    return r;
}

bool section(const char* icon, const char* name, bool defaultOpen) {
    LightingState& st = state();
    const bool force = !st.openSection.empty() && st.openSection == name;
    if (force) ImGui::SetNextItemOpen(true);
    theme::pushHeaderColors();
    const bool open = ImGui::CollapsingHeader(theme::label(icon, name).append("###").append(name).c_str(),
                                              defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0);
    theme::popHeaderColors();
    if (force) {
        ImGui::SetScrollHereY(0.0f);
        st.openSection.clear();
    }
    return open;
}

} // namespace

void drawLightingWindow(Editor& ed) {
    bool& open = panels().lighting;
    if (!open) return;
    const float s = uiScale();
    if (ImGuiWindow* insp = ImGui::FindWindowByName(kInspectorWindow);
        insp && insp->DockId && !ImGui::FindWindowSettingsByID(ImHashStr(kLightingWindow)))
        ImGui::SetNextWindowDockID(insp->DockId, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(kLightingWindow, &open)) {
        ImGui::End();
        return;
    }
    LightingState& st = state();
    const theme::Palette& p = theme::palette();
    Environment& env = ed.environment();
    PostProcess& post = env.post;
    World& w = ed.world();
    const bool playing = ed.playing();
    if (playing) {
        ImGui::PushStyleColor(ImGuiCol_Text, p.warn);
        ImGui::TextWrapped(ICON_FA_TRIANGLE_EXCLAMATION "  Playing: changes here only affect the running game. Baking waits for Edit mode.");
        ImGui::PopStyleColor();
    }

    // --- Presets ---
    {
        ImGui::PushFont(theme::fonts().bold, 0.0f);
        ImGui::TextUnformatted("Presets");
        ImGui::PopFont();
        const int n = static_cast<int>(LightingPreset::Count);
        const float gap = 4.0f * s;
        const float bw = (ImGui::GetContentRegionAvail().x - gap * static_cast<float>(n - 1)) / static_cast<float>(n);
        for (int i = 0; i < n; ++i) {
            const LightingPreset preset = static_cast<LightingPreset>(i);
            if (i) ImGui::SameLine(0, gap);
            ImGui::PushID(i);
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const float bh = 46.0f * s;
            if (ImGui::Button("##preset", ImVec2(bw, bh))) applyLightingPreset(ed, preset);
            ImGui::SetItemTooltip("%s: sky, sun, ambient, fog and exposure (one undo step)", lightingPresetName(preset));
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const char* icon = presetIcon(preset);
            ImGui::PushFont(theme::fonts().regular, ImGui::GetFontSize() * 1.25f);
            const ImVec2 is = ImGui::CalcTextSize(icon);
            const ImU32 ic = preset == LightingPreset::Night ? rgba(0.7f, 0.8f, 1.0f, 1.0f)
                           : preset == LightingPreset::Dusk  ? rgba(1.0f, 0.6f, 0.35f, 1.0f)
                           : preset == LightingPreset::Day   ? rgba(1.0f, 0.85f, 0.35f, 1.0f)
                           : preset == LightingPreset::Overcast ? rgba(0.8f, 0.83f, 0.88f, 1.0f)
                                                                 : rgba(1.0f, 0.78f, 0.55f, 1.0f);
            dl->AddText(ImVec2(a.x + (bw - is.x) * 0.5f, a.y + 5.0f * s), ic, icon);
            ImGui::PopFont();
            const ImVec2 ts = ImGui::CalcTextSize(lightingPresetName(preset));
            dl->AddText(ImVec2(a.x + (bw - ts.x) * 0.5f, a.y + bh - ts.y - 5.0f * s), ImGui::GetColorU32(ImGuiCol_Text), lightingPresetName(preset));
            ImGui::PopID();
        }
        ImGui::Spacing();
    }

    // --- Environment ---
    if (section(ICON_FA_CLOUD_SUN, "Environment", true) && beginFieldTable("##env", 7.5f)) {
        checkRow(ed, "Sky", env.sky, "Edit Lighting.Sky", "An atmosphere lit by the sun instead of the background colour");
        if (env.sky) {
            dragRow(ed, "Sky intensity", env.skyIntensity, "Edit Lighting.Sky Intensity", 0.01f, 0.0f, 20.0f, "%.2f");
            dragRow(ed, "Haze", env.skyHaze, "Edit Lighting.Sky Haze", 0.01f, 0.0f, 10.0f, "%.2f", "0 crisp blue .. 4 hazy, bright horizon");
            colorRow(ed, "Ground", env.groundColor, "Edit Lighting.Ground Color", false);
        } else {
            colorRow(ed, "Background", env.clearColor, "Edit Lighting.Background", false);
        }
        colorRow(ed, "Ambient", env.ambient, "Edit Lighting.Ambient", true);
        dragRow(ed, "Ambient intensity", env.ambientIntensity, "Edit Lighting.Ambient Intensity", 0.01f, 0.0f, 20.0f, "%.2f",
                "Light from everywhere; a Light Probe Volume replaces it inside its box");
        ImGui::EndTable();
    }

    // --- Sun ---
    if (section(ICON_FA_SUN, "Sun", true)) {
        if (beginFieldTable("##sun1", 7.5f)) {
            checkRow(ed, "Sun", env.sun, "Edit Lighting.Sun", "One directional light (sun or moon) with cascaded shadows");
            ImGui::EndTable();
        }
        const float size = std::min(ImGui::GetContentRegionAvail().x, 190.0f * s);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (ImGui::GetContentRegionAvail().x - size) * 0.5f);
        ImGui::BeginDisabled(playing && false);
        sunCompass(ed, env, size);
        ImGui::EndDisabled();
        if (beginFieldTable("##sun2", 7.5f)) {
            float az, el;
            sunAnglesFromDirection(env.sunDirection, az, el);
            fieldLabel("Azimuth", "Degrees clockwise from north (-Z) to the sun");
            ImGui::SetNextItemWidth(-FLT_MIN);
            float a2 = az;
            if (ImGui::DragFloat("##az", &a2, 0.5f, 0.0f, 360.0f, "%.1f\xc2\xb0", ImGuiSliderFlags_WrapAround)) {
                ed.recordUndo("Edit Sun Direction", undoKey("sun.az"));
                env.sunDirection = sunDirectionFromAngles(a2, el);
                ed.markDirty();
            }
            if (ImGui::IsItemDeactivated()) ed.endUndoMerge();
            fieldLabel("Elevation", "Degrees above the horizon");
            ImGui::SetNextItemWidth(-FLT_MIN);
            float e2 = el;
            if (ImGui::DragFloat("##el", &e2, 0.25f, -10.0f, 90.0f, "%.1f\xc2\xb0", ImGuiSliderFlags_AlwaysClamp)) {
                ed.recordUndo("Edit Sun Direction", undoKey("sun.el"));
                env.sunDirection = sunDirectionFromAngles(az, e2);
                ed.markDirty();
            }
            if (ImGui::IsItemDeactivated()) ed.endUndoMerge();
            colorRow(ed, "Color", env.sunColor, "Edit Lighting.Sun Color", true);
            dragRow(ed, "Intensity", env.sunIntensity, "Edit Lighting.Sun Intensity", 0.01f, 0.0f, 100.0f, "%.2f");
            dragRow(ed, "Angular size", env.sunAngle, "Edit Lighting.Sun Angle", 0.01f, 0.0f, 10.0f, "%.2f\xc2\xb0", "Softer shadows, wider highlights");
            checkRow(ed, "Shadows", env.sunShadows, "Edit Lighting.Sun Shadows");
            dragRow(ed, "Light shafts", env.sunVolumetric, "Edit Lighting.Sun Volumetric", 0.01f, 0.0f, 10.0f, "%.2f", "In volumetric fog");
            ImGui::EndTable();
        }
    }

    // --- Fog ---
    if (section(ICON_FA_SMOG, "Fog", false) && beginFieldTable("##fog", 7.5f)) {
        checkRow(ed, "Fog", env.fog, "Edit Lighting.Fog");
        ImGui::BeginDisabled(!env.fog);
        colorRow(ed, "Color", env.fogColor, "Edit Lighting.Fog Color", false);
        dragRow(ed, "Start", env.fogStart, "Edit Lighting.Fog Start", 0.1f, 0.0f, 10000.0f, "%.1f m");
        dragRow(ed, "End", env.fogEnd, "Edit Lighting.Fog End", 0.1f, 0.0f, 10000.0f, "%.1f m", "2% visibility left here");
        dragRow(ed, "Density", env.fogDensity, "Edit Lighting.Fog Density", 0.001f, 0.0f, 10.0f, "%.3f", "Per metre; 0 = from start / end");
        dragRow(ed, "Height falloff", env.fogHeightFalloff, "Edit Lighting.Fog Height Falloff", 0.005f, 0.0f, 10.0f, "%.3f");
        dragRow(ed, "Height", env.fogHeight, "Edit Lighting.Fog Height", 0.05f, -1000.0f, 1000.0f, "%.2f m");
        dragRow(ed, "Wisps", env.fogNoise, "Edit Lighting.Fog Noise", 0.005f, 0.0f, 1.0f, "%.2f");
        ImGui::EndDisabled();
        ImGui::EndTable();
    }

    // --- Camera: exposure and tonemapping ---
    if (section(ICON_FA_CAMERA, "Exposure", false) && beginFieldTable("##exposure", 7.5f)) {
        dragRow(ed, "Exposure", post.exposure, "Edit Lighting.Exposure", 0.01f, -10.0f, 10.0f, "%+.2f EV");
        checkRow(ed, "Auto exposure", post.autoExposure, "Edit Lighting.Auto Exposure");
        ImGui::BeginDisabled(!post.autoExposure);
        dragRow(ed, "Min", post.minExposure, "Edit Lighting.Min Exposure", 0.01f, -16.0f, 16.0f, "%.2f EV");
        dragRow(ed, "Max", post.maxExposure, "Edit Lighting.Max Exposure", 0.01f, -16.0f, 16.0f, "%.2f EV");
        ImGui::EndDisabled();
        fieldLabel("Tonemapper");
        ImGui::SetNextItemWidth(-FLT_MIN);
        undoable(ed, post.tonemapper, "Edit Lighting.Tonemapper", [](Tonemapper& t) {
            int i = static_cast<int>(t);
            const char* names[] = {"AgX", "ACES", "Reinhard", "None"};
            if (!ImGui::Combo("##tm", &i, names, 4)) return false;
            t = static_cast<Tonemapper>(i);
            return true;
        }, false);
        dragRow(ed, "Bloom", post.bloomIntensity, "Edit Lighting.Bloom", 0.001f, 0.0f, 2.0f, "%.3f");
        dragRow(ed, "White balance", post.temperature, "Edit Lighting.Temperature", 0.005f, -1.0f, 1.0f, "%+.2f", "-1 cool .. +1 warm");
        ImGui::EndTable();
    }

    // --- Shadows ---
    if (section(ICON_FA_CIRCLE_HALF_STROKE, "Shadows", false)) {
        const RenderSettings& rs = ed.app().renderer().settings();
        if (beginFieldTable("##shadows", 7.5f)) {
            dragRow(ed, "Sun distance", env.shadowDistance, "Edit Lighting.Shadow Distance", 0.1f, 0.0f, 1000.0f,
                    env.shadowDistance > 0.0f ? "%.1f m" : "machine", "Metres of sun shadows from the camera; 0 = the machine's setting");
            dragRow(ed, "Softness", env.shadowSoftness, "Edit Lighting.Shadow Softness", 0.01f, 0.0f, 4.0f, "x%.2f", "Multiplies the machine's softness");
            ImGui::EndTable();
        }
        const char* q[] = {"Low", "Medium", "High", "Ultra"};
        ImGui::TextDisabled("Machine: %s, %u cascades x %u px, %.0f m, %u shadowed lights", q[static_cast<int>(rs.quality) & 3], rs.cascadeCount,
                            rs.cascadeResolution, static_cast<double>(rs.shadowDistance), rs.maxShadowedLights);
        if (ImGui::SmallButton("Render settings...")) {
            panels().render = true;
            ImGui::SetWindowFocus(kRenderWindow);
        }
    }

    // --- Reflections, probes and the bake ---
    if (section(ICON_FA_CUBES, "Probes", true)) {
        if (beginFieldTable("##refl", 7.5f)) {
            checkRow(ed, "Reflections", env.reflections, "Edit Lighting.Reflections", "Reflection probes (camera probe and baked ones)");
            checkRow(ed, "Realtime probe", env.realtimeProbe, "Edit Lighting.Realtime Probe",
                     "Capture the scene around the camera every frame. Off: with baked probes in use, the capture stops");
            dragRow(ed, "Reflection", env.reflectionIntensity, "Edit Lighting.Reflection Intensity", 0.01f, 0.0f, 4.0f, "%.2f");
            dragRow(ed, "Bounce light", env.bounceLight, "Edit Lighting.Bounce Light", 0.01f, 0.0f, 4.0f, "%.2f");
            ImGui::EndTable();
        }
        std::shared_ptr<const BakedLighting> baked = editorBakedLighting(ed);
        // Probe list.
        int probes = 0, volumes = 0;
        if (ImGui::BeginTable("##probes", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("n", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, 70.0f * s);
            ImGui::TableSetupColumn("b", ImGuiTableColumnFlags_WidthFixed, 84.0f * s);
            auto row = [&](Entity e, bool volume) {
                const u32 key = static_cast<u32>(entt::to_integral(e));
                const bool isBaked = baked && (volume ? baked->volume.valid() && baked->volume.key == key : baked->findProbe(key) != nullptr);
                // Moved or resized since the bake: the baked data is still used, but out of date.
                bool stale = false;
                if (isBaked && volume) {
                    vec3 c, half, scale;
                    if (entityBox(w, e, c, half, scale))
                        stale = glm::length(baked->volume.min - (c - half)) + glm::length(baked->volume.max - (c + half)) > 0.02f;
                } else if (isBaked) {
                    const ReflectionProbe& rp = w.get<ReflectionProbe>(e);
                    stale = glm::length(baked->findProbe(key)->position - (vec3(w.worldMatrix(e)[3]) + rp.captureOffset)) > 0.01f;
                }
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::PushID(static_cast<int>(key));
                const std::string name = std::string(volume ? ICON_FA_TABLE_CELLS "  " : ICON_FA_CIRCLE "  ") + ed.entityLabel(e);
                if (ImGui::Selectable(name.c_str(), ed.isSelected(e), ImGuiSelectableFlags_SpanAllColumns)) ed.select(e);
                ImGui::TableSetColumnIndex(1);
                ImGui::TextDisabled("%s", volume ? "volume" : "reflection");
                ImGui::TableSetColumnIndex(2);
                if (stale) {
                    ImGui::TextColored(p.warn, ICON_FA_ROTATE " stale");
                    ImGui::SetItemTooltip("Moved or resized since the last bake: Bake Lighting again");
                } else if (isBaked) {
                    ImGui::TextColored(p.success, ICON_FA_CIRCLE_CHECK " baked");
                } else {
                    ImGui::TextColored(p.warn, ICON_FA_CIRCLE_EXCLAMATION " unbaked");
                }
                ImGui::PopID();
            };
            for (auto [e, t, rp] : w.view<Transform, ReflectionProbe>().each()) {
                (void)t, (void)rp;
                if (w.pendingDestroy(e)) continue;
                row(e, false);
                ++probes;
            }
            for (auto [e, t, lv] : w.view<Transform, LightProbeVolume>().each()) {
                (void)t, (void)lv;
                if (w.pendingDestroy(e)) continue;
                row(e, true);
                ++volumes;
            }
            ImGui::EndTable();
        }
        if (probes + volumes == 0) ImGui::TextDisabled("No probes yet: add one, place it, then Bake.");
        if (volumes > 1) ImGui::TextColored(p.warn, "Only the first Light Probe Volume is baked and used");
        ImGui::BeginDisabled(playing || st.baking);
        if (ImGui::Button(ICON_FA_PLUS " Reflection Probe")) ed.runCommand("entity.create.reflectionProbe");
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_PLUS " Light Probe Volume")) ed.runCommand("entity.create.lightProbeVolume");
        ImGui::EndDisabled();
        ImGui::Checkbox("Show probes in the viewport", &ed.viewport().showProbes);

        ImGui::Spacing();
        if (beginFieldTable("##bakeset", 7.5f)) {
            ImGui::BeginDisabled(st.baking);
            fieldLabel("Probe size", "Texels per cube face of each reflection probe");
            ImGui::SetNextItemWidth(-FLT_MIN);
            const int sizes[] = {64, 128, 256};
            int si = st.settings.probeResolution <= 64 ? 0 : st.settings.probeResolution <= 128 ? 1 : 2;
            const char* sizeNames[] = {"64 px", "128 px", "256 px"};
            if (ImGui::Combo("##ps", &si, sizeNames, 3)) st.settings.probeResolution = sizes[si];
            fieldLabel("Volume probe", "Texels per cube face of each light probe's capture (only its SH is kept)");
            ImGui::SetNextItemWidth(-FLT_MIN);
            int vi = st.settings.volumeProbeResolution <= 16 ? 0 : st.settings.volumeProbeResolution <= 32 ? 1 : 2;
            const char* volNames[] = {"16 px", "32 px", "64 px"};
            const int volSizes[] = {16, 32, 64};
            if (ImGui::Combo("##vs", &vi, volNames, 3)) st.settings.volumeProbeResolution = volSizes[vi];
            ImGui::EndDisabled();
            ImGui::EndTable();
        }
        // Bake / Cancel / Clear.
        ImGui::BeginDisabled(playing);
        if (st.baking) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "Baking %zu / %zu", st.next, st.jobs.size());
            ImGui::ProgressBar(lightingBakeProgress(), ImVec2(-90.0f * s, 0.0f), buf);
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(-FLT_MIN, 0))) cancelLightingBake(ed);
        } else {
            const float bw = (ImGui::GetContentRegionAvail().x - 6.0f * s) * 0.65f;
            ImGui::PushStyleColor(ImGuiCol_Button, theme::mix(p.accent, ImGui::GetStyleColorVec4(ImGuiCol_Button), 0.35f));
            ImGui::BeginDisabled(probes + volumes == 0);
            if (ImGui::Button(ICON_FA_HAMMER "  Bake Lighting", ImVec2(bw, 0))) startLightingBake(ed);
            ImGui::EndDisabled();
            ImGui::PopStyleColor();
            ImGui::SetItemTooltip("Capture every probe (one per frame; the editor stays usable). Saved next to the scene");
            ImGui::SameLine(0, 6.0f * s);
            ImGui::BeginDisabled(!baked);
            if (ImGui::Button(ICON_FA_TRASH_CAN "  Clear", ImVec2(-FLT_MIN, 0))) clearBakedLighting(ed);
            ImGui::EndDisabled();
        }
        ImGui::EndDisabled();
        if (baked) {
            ImGui::TextColored(p.success, ICON_FA_CIRCLE_CHECK "  %zu probes%s%s", baked->probes.size(),
                               baked->volume.valid() ? " + light volume" : "",
                               st.lastBakeMs > 0.0 ? "" : "");
            if (st.lastBakeMs > 0.0) {
                ImGui::SameLine();
                ImGui::TextDisabled("(%.1f s)", st.lastBakeMs / 1000.0);
            }
            if (!st.savedFile.empty()) {
                std::string rel = ed.assetRelative(st.savedFile);
                ImGui::TextDisabled("%s", (rel.empty() ? fs::path(st.savedFile).filename().string() : rel).c_str());
            } else if (st.unsaved || ed.scenePath().empty()) {
                ImGui::TextDisabled("Saved next to the scene once it has a file");
            }
            const RenderStats& stats = ed.app().renderer().stats();
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("In view: %u baked probe%s on %u meshes%s", stats.localProbes, stats.localProbes == 1 ? "" : "s",
                               stats.probeInstances, stats.lightVolume ? ", light probe volume in use" : "");
            ImGui::PopStyleColor();
        } else if (!st.lastError.empty()) {
            ImGui::TextColored(p.warn, "%s", st.lastError.c_str());
        }
    }

    // --- Lights ---
    if (section(ICON_FA_LIGHTBULB, "Lights", true)) {
        int count = 0, on = 0;
        for (auto [e, l] : w.view<PointLightComponent>().each()) {
            (void)e;
            ++count;
            on += l.enabled ? 1 : 0;
        }
        ImGui::TextDisabled("%d lights, %d on", count, on);
        ImGui::SameLine();
        ImGui::BeginDisabled(playing);
        if (ImGui::SmallButton("All on")) setAllLights(ed, true);
        ImGui::SameLine();
        if (ImGui::SmallButton("All off")) setAllLights(ed, false);
        ImGui::EndDisabled();
        if (ImGui::BeginTable("##lights", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("on", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
            ImGui::TableSetupColumn("c", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
            ImGui::TableSetupColumn("n", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("s", ImGuiTableColumnFlags_WidthFixed, 44.0f * s);
            for (auto [e, l] : w.view<PointLightComponent>().each()) {
                ImGui::TableNextRow();
                ImGui::PushID(static_cast<int>(entt::to_integral(e)));
                ImGui::TableSetColumnIndex(0);
                bool en = l.enabled;
                ImGui::BeginDisabled(playing);
                if (ImGui::Checkbox("##on", &en)) {
                    ed.recordUndo(en ? "Enable Light" : "Disable Light");
                    l.enabled = en;
                    ed.markDirty();
                }
                ImGui::EndDisabled();
                ImGui::TableSetColumnIndex(1);
                ImGui::ColorButton("##col", ImVec4(l.color.r, l.color.g, l.color.b, 1.0f), ImGuiColorEditFlags_NoTooltip, ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()));
                ImGui::TableSetColumnIndex(2);
                const std::string name = std::string(l.spotAngle > 0.0f ? ICON_FA_LIGHTBULB "  " : ICON_FA_CIRCLE "  ") + ed.entityLabel(e);
                ImGui::AlignTextToFramePadding();
                if (!l.enabled) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                if (ImGui::Selectable(name.c_str(), ed.isSelected(e))) ed.select(e);
                if (!l.enabled) ImGui::PopStyleColor();
                ImGui::SetItemTooltip("%s light, intensity %.2f, radius %.1f m", l.spotAngle > 0.0f ? "Spot" : "Point", static_cast<double>(l.intensity),
                                      static_cast<double>(l.radius));
                ImGui::TableSetColumnIndex(3);
                ImGui::BeginDisabled(playing);
                if (ImGui::SmallButton("Solo")) soloLight(ed, e);
                ImGui::EndDisabled();
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }
    ImGui::End();
}

} // namespace sd::editor
