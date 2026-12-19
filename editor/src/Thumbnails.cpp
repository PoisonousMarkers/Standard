// Asset thumbnails: see Thumbnails.h.
#include "Thumbnails.h"
#include "AudioTools.h"
#include "Editor.h"
#include "MaterialEditor.h"
#include "UiEditor.h"
#include <nlohmann/json.hpp>
#include <stb_image_write.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace sd::editor {

namespace fs = std::filesystem;

namespace {

constexpr const char* kCacheVersion = "v3"; // bump when the look of the previews changes
constexpr const char* kMeshPrefix = "mesh:"; // "mesh:cube": a mesh of the renderer's library
constexpr size_t kMaxEntries = 800;

double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

bool fileState(const std::string& path, i64& stamp, u64& bytes) {
    std::error_code ec;
    const auto time = fs::last_write_time(path, ec);
    if (ec) return false;
    const auto size = fs::file_size(path, ec);
    if (ec) return false;
    stamp = static_cast<i64>(time.time_since_epoch().count());
    bytes = static_cast<u64>(size);
    return true;
}

bool isMeshKey(const std::string& path) { return path.rfind(kMeshPrefix, 0) == 0; }

// Scales an image down so it fits size x size, averaging the source pixels of each
// output pixel (alpha-weighted, so transparent edges don't darken).
Image fitImage(const Image& src, u32 size) {
    if (src.width == 0 || src.height == 0) return {};
    if (src.width <= size && src.height <= size) return src;
    const float scale = static_cast<float>(size) / static_cast<float>(std::max(src.width, src.height));
    Image out;
    out.width = std::max(1u, static_cast<u32>(std::lround(static_cast<float>(src.width) * scale)));
    out.height = std::max(1u, static_cast<u32>(std::lround(static_cast<float>(src.height) * scale)));
    out.pixels.resize(static_cast<size_t>(out.width) * out.height * 4);
    for (u32 y = 0; y < out.height; ++y) {
        const u32 y0 = y * src.height / out.height, y1 = std::max(y0 + 1, (y + 1) * src.height / out.height);
        for (u32 x = 0; x < out.width; ++x) {
            const u32 x0 = x * src.width / out.width, x1 = std::max(x0 + 1, (x + 1) * src.width / out.width);
            double sum[4] = {0, 0, 0, 0};
            for (u32 sy = y0; sy < y1; ++sy)
                for (u32 sx = x0; sx < x1; ++sx) {
                    const u8* p = &src.pixels[(static_cast<size_t>(sy) * src.width + sx) * 4];
                    const double a = p[3];
                    sum[0] += p[0] * a;
                    sum[1] += p[1] * a;
                    sum[2] += p[2] * a;
                    sum[3] += a;
                }
            const double n = static_cast<double>((y1 - y0) * (x1 - x0));
            u8* o = &out.pixels[(static_cast<size_t>(y) * out.width + x) * 4];
            for (int c = 0; c < 3; ++c) o[c] = static_cast<u8>(sum[3] > 0.0 ? std::lround(sum[c] / sum[3]) : 0);
            o[3] = static_cast<u8>(std::lround(sum[3] / n));
        }
    }
    return out;
}

} // namespace

bool Thumbnails::supports(const std::string& fileName) {
    if (isMeshKey(fileName)) return true;
    const AssetKind kind = assetKind(fileName);
    if (kind == AssetKind::Sound) { // waveforms of WAV and Ogg Vorbis files (the formats Audio reads)
        const size_t dot = fileName.find_last_of('.');
        std::string ext = dot == std::string::npos ? std::string() : fileName.substr(dot);
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return ext == ".wav" || ext == ".ogg";
    }
    return kind == AssetKind::Model || kind == AssetKind::Prefab || kind == AssetKind::Texture || kind == AssetKind::Material ||
           kind == AssetKind::UiDocument;
}

std::string Thumbnails::cacheDir() const { return m_editor.projectDir() + ".thumbs/"; }

std::string Thumbnails::cacheFile(const std::string& absolutePath) const {
    i64 stamp = 0;
    u64 bytes = 0;
    if (!fileState(absolutePath, stamp, bytes)) return {};
    std::string rel = m_editor.assetRelative(absolutePath);
    if (rel.empty()) rel = absolutePath;
    const std::string key = rel + "|" + std::to_string(stamp) + "|" + std::to_string(bytes) + "|" + kCacheVersion;
    u64 hash = 1469598103934665603ull; // FNV-1a
    for (unsigned char c : key) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    char name[32];
    std::snprintf(name, sizeof(name), "%016llx.png", static_cast<unsigned long long>(hash));
    return name;
}

// --- Rendering ---------------------------------------------------------------------------

Image Thumbnails::renderDraws(std::vector<PreviewDraw> draws, u32 size, float zoom, bool materialLook) {
    // Bounds of everything, from the corners of each mesh's box.
    bool any = false;
    AABB bounds;
    for (const PreviewDraw& d : draws) {
        if (!d.mesh) continue;
        const AABB b = d.mesh->bounds();
        for (int i = 0; i < 8; ++i) {
            const vec3 corner{i & 1 ? b.max.x : b.min.x, i & 2 ? b.max.y : b.min.y, i & 4 ? b.max.z : b.min.z};
            const vec3 p = vec3(d.model * vec4(corner, 1.0f));
            if (!any) bounds = {p, p};
            bounds.min = glm::min(bounds.min, p);
            bounds.max = glm::max(bounds.max, p);
            any = true;
        }
    }
    if (!any) return {};
    const float radius = glm::length(bounds.halfExtents());
    if (!(radius > 1e-6f) || !std::isfinite(radius)) return {};

    // Scale the subject to a sphere of radius 1 at the origin, so one camera and one
    // set of lights suit a coin as well as a house.
    const mat4 fit = glm::scale(mat4(1.0f), vec3(1.0f / radius)) * glm::translate(mat4(1.0f), -bounds.center());
    PreviewScene scene;
    for (PreviewDraw& d : draws) {
        if (!d.mesh) continue;
        d.model = fit * d.model;
        scene.draws.push_back(std::move(d));
    }

    // Three-quarter view from the front right, slightly above; a narrow lens keeps
    // the shapes honest.
    const vec3 toCamera = glm::normalize(vec3(0.72f, 0.52f, 1.0f));
    scene.camera.fovY = math::radians(26.0f);
    const float distance = 1.04f / std::sin(scene.camera.fovY * 0.5f) / std::max(zoom, 0.1f);
    scene.camera.position = toCamera * distance;
    scene.camera.lookAt(vec3(0.0f));
    scene.camera.nearPlane = std::max(distance - 1.5f, 0.05f);
    scene.camera.farPlane = distance + 1.5f;

    // Studio lighting: a soft grey ambient, a warm key from the upper right (the sun,
    // without shadows), a cool fill from the left and a rim light from behind.
    Environment& env = scene.environment;
    env.ambient = vec3(0.6f, 0.62f, 0.66f);
    env.ambientIntensity = 1.0f;
    env.sun = true;
    env.sunDirection = glm::normalize(vec3(-0.55f, -0.8f, -0.45f));
    env.sunColor = vec3(1.0f, 0.97f, 0.92f);
    env.sunIntensity = 1.0f;
    env.sunAngle = 3.0f;
    PointLight fill;
    fill.position = vec3(-3.6f, 0.8f, 2.4f);
    fill.color = vec3(0.78f, 0.86f, 1.0f);
    fill.radius = 40.0f;
    fill.intensity = 4.5f;
    fill.sourceRadius = 0.5f;
    PointLight rim;
    rim.position = vec3(-1.6f, 3.2f, -3.6f);
    rim.color = vec3(1.0f);
    rim.radius = 40.0f;
    rim.intensity = 14.0f;
    rim.sourceRadius = 0.5f;
    scene.lights = {fill, rim};
    scene.exposure = 1.7f; // game art is often dark; a thumbnail has to read at a glance
    if (materialLook) {
        // Material swatches: true to the values (less fill, no exposure boost), so a red
        // stays red and a metal shows its highlight against a darker body.
        env.ambient = vec3(0.32f, 0.34f, 0.38f);
        env.sunIntensity = 1.6f;
        scene.exposure = 1.0f;
    }
    return m_editor.app().renderer().renderPreview(scene, size);
}

Image Thumbnails::renderMaterial(const Material& material, u32 size) {
    MeshRef sphere = m_editor.meshes().get("sphere");
    if (!sphere) return {};
    // The bounds' sphere is the box's corners: a sphere fills only 1/sqrt(3) of it, so come closer.
    return renderDraws({{sphere.get(), mat4(1.0f), material}}, size, 1.62f, true);
}

Image Thumbnails::renderModel(const std::string& relativePath) {
    Ref<Model> model = m_editor.app().renderer().loadModel(relativePath);
    if (!model) return {};
    std::vector<PreviewDraw> draws;
    for (const ModelPart& part : model->parts) draws.push_back({part.mesh.get(), part.transform, part.material});
    return renderDraws(std::move(draws)); // `model` keeps the meshes alive until here
}

Image Thumbnails::renderPrefab(const std::string& absolutePath) {
    std::ifstream file(absolutePath, std::ios::binary);
    if (!file) return {};
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    World world; // a scratch world: the prefab's entities, never shown
    if (!sceneFromString(text, world, nullptr, m_editor.serializeContext())) return {};
    std::vector<PreviewDraw> draws;
    for (auto [e, t, mr] : world.view<Transform, MeshRenderer>().each()) {
        (void)t;
        if (mr.visible && mr.mesh) draws.push_back({mr.mesh.get(), world.worldMatrix(e), mr.material});
    }
    for (auto [e, t, mr] : world.view<Transform, ModelRenderer>().each()) {
        (void)t;
        if (!mr.visible || !mr.model) continue;
        const mat4 m = world.worldMatrix(e);
        for (const ModelPart& part : mr.model->parts) {
            Material material = part.material;
            material.color *= mr.tint;
            draws.push_back({part.mesh.get(), m * part.transform, material});
        }
    }
    return renderDraws(std::move(draws)); // `world` keeps meshes and models alive until here
}

Image Thumbnails::renderImage(const std::string& absolutePath) {
    auto bytes = assets::readFileBytes(absolutePath);
    if (!bytes || bytes->empty()) return {};
    auto image = Image::decode(bytes->data(), bytes->size());
    if (!image) return {};
    return fitImage(*image, kSize);
}

Image Thumbnails::render(const std::string& absolutePath) {
    if (isMeshKey(absolutePath)) {
        MeshRef mesh = m_editor.meshes().get(absolutePath.substr(std::strlen(kMeshPrefix)));
        if (!mesh) return {};
        Material material = solidMaterial(vec4(0.74f, 0.76f, 0.8f, 1.0f));
        material.roughness = 0.55f;
        return renderDraws({{mesh.get(), mat4(1.0f), material}});
    }
    switch (assetKind(fs::path(absolutePath).filename().string())) {
    case AssetKind::Model: {
        const std::string rel = m_editor.assetRelative(absolutePath);
        return rel.empty() ? Image{} : renderModel(rel); // models load through the assets folder
    }
    case AssetKind::Prefab: return renderPrefab(absolutePath);
    case AssetKind::Texture: return renderImage(absolutePath);
    case AssetKind::Sound: {
        // A waveform in the sound colour of the asset browser (AudioTools.cpp).
        SoundRef sound = m_editor.app().audio().loadFile(absolutePath);
        return sound ? soundWaveformImage(*sound, kSize, kSize, vec4(0.93f, 0.45f, 0.52f, 1.0f)) : Image{};
    }
    case AssetKind::Material: {
        Material material;
        return loadMaterialAsset(m_editor, absolutePath, material) ? renderMaterial(material) : Image{};
    }
    case AssetKind::UiDocument: return renderUiThumbnail(m_editor, absolutePath, kSize); // UiEditor.cpp
    default: return {};
    }
}

// --- Cache -------------------------------------------------------------------------------

bool Thumbnails::make(const std::string& path, Entry& entry) {
    Renderer& renderer = m_editor.app().renderer();
    const bool meshKey = isMeshKey(path);
    Image image;
    bool rendered = false;
    std::string cached;
    if (!meshKey) {
        if (!fileState(path, entry.stamp, entry.bytes)) {
            entry.state = State::None;
            return false;
        }
        cached = cacheFile(path);
        std::error_code ec;
        if (!cached.empty() && fs::exists(cacheDir() + cached, ec)) {
            if (auto bytes = assets::readFileBytes(cacheDir() + cached); bytes && !bytes->empty())
                if (auto decoded = Image::decode(bytes->data(), bytes->size())) image = std::move(*decoded);
        }
    }
    if (image.width == 0) {
        image = render(path);
        rendered = true;
        if (image.width > 0 && !cached.empty()) {
            std::error_code ec;
            fs::create_directories(cacheDir(), ec);
            const std::string file = cacheDir() + cached;
            if (!stbi_write_png(file.c_str(), static_cast<int>(image.width), static_cast<int>(image.height), 4,
                                image.pixels.data(), static_cast<int>(image.width * 4)))
                SD_WARN("Thumbnails: could not write {}", file);
        }
    }
    if (entry.texture) m_retired.push_back({std::move(entry.texture), m_frame});
    entry.texture.reset();
    if (image.width > 0) {
        // Not sRGB: the UI pass writes texels straight to the (non-sRGB) swapchain.
        entry.texture = renderer.createTexture(image, false, true);
    }
    entry.state = entry.texture ? State::Ready : State::None;
    return rendered;
}

Texture* Thumbnails::get(const std::string& absolutePath) {
    auto it = m_entries.find(absolutePath);
    if (it == m_entries.end()) {
        Entry entry;
        if (!supports(isMeshKey(absolutePath) ? absolutePath : fs::path(absolutePath).filename().string())) {
            entry.state = State::None;
        } else if (!isMeshKey(absolutePath) && !fileState(absolutePath, entry.stamp, entry.bytes)) {
            entry.state = State::None;
        } else {
            m_queue.push_back(absolutePath);
        }
        it = m_entries.emplace(absolutePath, std::move(entry)).first;
    }
    it->second.lastUse = m_frame;
    return it->second.texture.get();
}

bool Thumbnails::pending(const std::string& absolutePath) const {
    auto it = m_entries.find(absolutePath);
    return it != m_entries.end() && it->second.state == State::Queued && !it->second.texture;
}

size_t Thumbnails::ready() const {
    size_t n = 0;
    for (const auto& [path, entry] : m_entries)
        if (entry.texture) ++n;
    return n;
}

void Thumbnails::clear() {
    for (auto& [path, entry] : m_entries)
        if (entry.texture) m_retired.push_back({std::move(entry.texture), m_frame});
    m_entries.clear();
    m_queue.clear();
}

void Thumbnails::update() {
    ++m_frame;
    m_retired.erase(std::remove_if(m_retired.begin(), m_retired.end(), [&](const Retired& r) { return r.frame + 3 <= m_frame; }),
                    m_retired.end());

    // Changed files: look at what was shown recently, about once a second.
    const double now = nowSeconds();
    if (now - m_lastPoll > 1.0) {
        m_lastPoll = now;
        for (auto& [path, entry] : m_entries) {
            if (isMeshKey(path) || entry.lastUse + 4 < m_frame || entry.state == State::Queued) continue;
            i64 stamp = 0;
            u64 bytes = 0;
            if (!fileState(path, stamp, bytes)) continue;
            if (stamp != entry.stamp || bytes != entry.bytes) {
                entry.stamp = stamp;
                entry.bytes = bytes;
                entry.state = State::Queued; // the old image stays until the new one is made
                m_queue.push_back(path);
            }
        }
        // Keep memory bounded: drop what hasn't been looked at for a long while.
        if (m_entries.size() > kMaxEntries) {
            for (auto it = m_entries.begin(); it != m_entries.end();) {
                if (it->second.state != State::Queued && it->second.lastUse + 600 < m_frame) {
                    if (it->second.texture) m_retired.push_back({std::move(it->second.texture), m_frame});
                    it = m_entries.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }

    // Make thumbnails: what is on screen first. Disk cache hits are cheap, renders
    // are not: stop after a few milliseconds so the frame rate holds.
    const double start = nowSeconds();
    int loaded = 0, rendered = 0;
    while (!m_queue.empty() && loaded < 24 && rendered < 4 && nowSeconds() - start < 0.006) {
        auto pick = m_queue.begin();
        for (auto it = m_queue.begin(); it != m_queue.end(); ++it) {
            auto e = m_entries.find(*it);
            if (e != m_entries.end() && e->second.lastUse + 1 >= m_frame) {
                pick = it;
                break;
            }
        }
        const std::string path = *pick;
        m_queue.erase(pick);
        auto e = m_entries.find(path);
        if (e == m_entries.end()) continue;
        if (make(path, e->second)) ++rendered;
        else ++loaded;
    }
}

} // namespace sd::editor
