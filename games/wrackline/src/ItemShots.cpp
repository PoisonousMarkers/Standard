#include "ItemShots.h"
#include "GunKinds.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <utility>

namespace wl {

namespace {
constexpr float kLens = 0.30f;            // radians: from a little away, so nothing is bent
constexpr u32 kTile = 384, kWideTile = 640; // pixels a picture is taken with, before it is cut
constexpr u32 kMoving = 384, kStill = 768;  // of the one in the hand
constexpr float kSwing = 1.1f, kEase = 7.0f; // radians it comes from, and how quickly it is there (a second)

bool isGun(const std::string& item) { return weaponOf(item) >= 0; }
// Where it is looked at from. Guns and their parts lie on their side, the muzzle to the left; a pack shows its outer side.
vec3 from(const std::string& item, bool part) {
    if (isGun(item)) return glm::normalize(vec3(-1.0f, 0.34f, -0.20f));
    if (part) return glm::normalize(vec3(-1.0f, 0.42f, -0.46f));
    if (item.ends_with("pack")) return glm::normalize(vec3(0.55f, 0.32f, 1.0f));
    if (item.starts_with("vest") || item == "quiet_boots") return glm::normalize(vec3(-0.50f, 0.30f, -1.0f));
    return glm::normalize(vec3(0.62f, 0.66f, 0.92f));
}
// What can be seen of it: x, y, wide, high.
glm::ivec4 outline(const Image& image) {
    int x0 = static_cast<int>(image.width), y0 = static_cast<int>(image.height), x1 = -1, y1 = -1;
    for (u32 y = 0; y < image.height; ++y)
        for (u32 x = 0; x < image.width; ++x)
            if (image.pixels[(static_cast<size_t>(y) * image.width + x) * 4 + 3] > 8) {
                x0 = std::min(x0, static_cast<int>(x)), x1 = std::max(x1, static_cast<int>(x));
                y0 = std::min(y0, static_cast<int>(y)), y1 = std::max(y1, static_cast<int>(y));
            }
    return x1 < 0 ? glm::ivec4(0) : glm::ivec4(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}
std::string keyOf(const std::string& item, const std::vector<std::string>& mods) {
    std::vector<std::string> sorted = mods;
    std::sort(sorted.begin(), sorted.end());
    std::string key = item;
    for (const std::string& m : sorted) key += "+" + m;
    return key;
}
} // namespace

ItemShots::ItemShots(Renderer& r) : m_r(&r), m_guns(emptyGunArt(r)) {
    parseGunMods(m_catalog, assets::readText("data/gun_mods.json").value_or(std::string()));
}

ModelRef ItemShots::model(const std::string& file) {
    ModelRef& m = m_models[file];
    if (!m) m = m_r->loadModelAsync(file);
    return m;
}

ItemShots::Read ItemShots::read(const std::string& item, const std::vector<std::string>& mods, std::vector<ShotPart>& out) {
    out.clear();
    const auto pieces = [&](const GunPieces& of, const mat4& at) {
        for (const GunPiece& p : of) out.push_back({p.mesh, p.material, at});
    };
    if (const int gun = weaponOf(item); gun >= 0) {
        if (!m_guns) return Read::None;
        std::array<const GunMod*, kSlotCount> on{};
        for (const std::string& id : mods)
            if (const GunMod* m = m_catalog.find(id)) on[static_cast<size_t>(m->slot)] = m;
        bool there = m_guns->soon(gun);
        for (const GunMod* m : on)
            if (m) there &= m_guns->soon(gun, *m);
        if (!there) return Read::Coming;
        const auto& cuts = m_guns->guns[static_cast<size_t>(gun)];
        GunPieces body = cuts[kGunBody];
        if (!GunArt::keepsTip(gun, on[static_cast<size_t>(GunSlot::Barrel)])) std::erase_if(body, [](const GunPiece& p) { return p.tip; });
        pieces(body, mat4(1.0f));
        pieces(cuts[kGunAction], mat4(1.0f));
        for (size_t s = 0; s < kSlotCount; ++s) {
            const GunSlot slot = static_cast<GunSlot>(s);
            pieces(m_guns->part(gun, slot, on[s]), m_guns->at(gun, slot, on[s]));
        }
        return out.empty() ? Read::None : Read::There;
    }
    if (const GunMod* mod = m_catalog.find(item)) {
        if (!m_guns) return Read::None;
        if (!m_guns->soon(-1, *mod)) return Read::Coming;
        if (const GunPieces* own = m_guns->loose(*mod)) pieces(*own, mat4(1.0f));
        return out.empty() ? Read::None : Read::There;
    }
    std::error_code none;
    for (const std::string& file : {"models/props/item_" + item + ".glb", "models/props/gadget_" + item + ".glb", "models/props/pickup_" + item + ".glb", "models/stage-03/" + item + ".glb"}) {
        if (!std::filesystem::exists(assets::path(file), none)) continue;
        const ModelRef m = model(file);
        if (m && m->loading) return Read::Coming;
        if (!m) return Read::None;
        for (const ModelPart& p : m->parts)
            if (!p.name.starts_with("col_")) out.push_back({p.mesh, p.material, p.transform});
        return out.empty() ? Read::None : Read::There;
    }
    return Read::None;
}

Image ItemShots::take(const std::string& item, const std::vector<ShotPart>& parts, float yaw, u32 size, bool cut) const {
    vec3 least(1.0e9f), most(-1.0e9f);
    std::vector<vec3> corners;
    for (const ShotPart& p : parts) {
        const AABB& b = p.mesh->bounds();
        for (int i = 0; i < 8; ++i) {
            corners.push_back(vec3(p.at * vec4(i & 1 ? b.max.x : b.min.x, i & 2 ? b.max.y : b.min.y, i & 4 ? b.max.z : b.min.z, 1.0f)));
            least = glm::min(least, corners.back()), most = glm::max(most, corners.back());
        }
    }
    if (corners.empty()) return {};
    const vec3 middle = 0.5f * (least + most);
    const vec3 eye = glm::angleAxis(yaw, math::kUp) * from(item, m_catalog.find(item) != nullptr);
    const vec3 right = glm::normalize(glm::cross(math::kUp, eye)), up = glm::cross(eye, right);
    float half = 0.01f;
    for (const vec3& c : corners) {
        const vec3 d = c - middle;
        // In the hand it must not change its size as it turns: as wide as it is from any side.
        half = std::max({half, cut ? std::abs(glm::dot(d, right)) : glm::length(vec2(d.x, d.z)), std::abs(glm::dot(d, up))});
    }
    // renderPreview draws with the shader of the reflection probe, whose pictures are mirrored: it takes the back of a
    // face for its front. So everything is mirrored before, and the picture after.
    const mat4 mirror = glm::scale(mat4(1.0f), vec3(-1.0f, 1.0f, 1.0f));
    const auto across = [](vec3 v) { return vec3(-v.x, v.y, v.z); };
    PreviewScene s;
    for (const ShotPart& p : parts) s.draws.push_back({p.mesh.get(), mirror * p.at, p.material});
    const float far = 1.08f * half / std::tan(0.5f * kLens);
    s.camera.fovY = kLens;
    s.camera.position = across(middle + eye * far);
    s.camera.nearPlane = std::max(far - 4.0f * half, 0.02f * far);
    s.camera.farPlane = far + 4.0f * half;
    s.camera.lookAt(across(middle));
    // A lamp over the bench: from above and the left of whoever looks.
    s.environment.ambient = vec3(0.60f, 0.63f, 0.66f);
    s.environment.sun = true;
    s.environment.sunDirection = across(glm::normalize(-0.75f * eye + 0.55f * right - 0.95f * math::kUp));
    s.environment.sunColor = vec3(1.0f, 0.97f, 0.92f);
    s.environment.sunIntensity = 3.0f;
    Image image = m_r->renderPreview(s, size);
    for (u32 y = 0; y < image.height; ++y) {
        u8* row = image.pixels.data() + static_cast<size_t>(y) * image.width * 4;
        for (u32 x = 0; x < image.width / 2; ++x) std::swap_ranges(row + x * 4, row + x * 4 + 4, row + (image.width - 1 - x) * 4);
    }
    if (!cut || image.width == 0) return image;
    const glm::ivec4 box = outline(image);
    if (box.z <= 0) return {};
    Image out;
    out.width = static_cast<u32>(box.z);
    out.height = static_cast<u32>(box.w);
    out.pixels.resize(static_cast<size_t>(out.width) * out.height * 4);
    for (u32 y = 0; y < out.height; ++y) {
        const u8* row = image.pixels.data() + ((static_cast<size_t>(box.y) + y) * image.width + static_cast<size_t>(box.x)) * 4;
        std::copy_n(row, static_cast<size_t>(out.width) * 4, out.pixels.data() + static_cast<size_t>(y) * out.width * 4);
    }
    return out;
}

TextureRef ItemShots::of(const std::string& item, const std::vector<std::string>& mods) {
    if (item.empty()) return nullptr;
    Kept& kept = m_kept[keyOf(item, mods)];
    if (kept.done || m_left <= 0) return kept.image;
    std::vector<ShotPart> parts;
    const Read r = read(item, mods, parts);
    if (r == Read::Coming) return nullptr;
    kept.done = true;
    if (r == Read::None) return nullptr;
    --m_left;
    const Image image = take(item, parts, 0.0f, isGun(item) ? kWideTile : kTile, true);
    if (image.width > 0) kept.image = m_r->createTexture(image, true, true);
    return kept.image;
}

void ItemTurner::show(ItemShots* shots, const std::string& item, const std::vector<std::string>& mods) {
    if (shots == m_shots && item == m_item && mods == m_mods) return;
    const bool other = item != m_item; // a part more or less on the same gun doesn't swing it round
    m_shots = shots;
    m_item = item;
    m_mods = mods;
    m_there = m_sharp = false;
    m_wait = 0.0f;
    if (!other) return;
    m_picture = nullptr;
    m_goal = 0.0f;
    m_yaw = -kSwing;
}

void ItemTurner::update(float dt) {
    if (!m_shots || m_item.empty()) return;
    if (!m_there) {
        // Whoever runs through a list with the keys doesn't stop at each one.
        if ((m_wait += dt) < 0.08f || m_shots->read(m_item, m_mods, m_parts) != ItemShots::Read::There) return;
        m_there = true;
    }
    const bool moves = std::abs(m_goal - m_yaw) > 0.004f;
    if (moves && dt <= 0.0f) return;
    if (moves) m_yaw = math::lerp(m_yaw, m_goal, 1.0f - std::exp(-kEase * std::min(dt, 0.05f)));
    else if (m_sharp) return;
    else m_yaw = m_goal;
    // A new picture only for a step that can be seen.
    if (moves && m_picture && std::abs(m_yaw - m_taken) < 0.025f) return;
    m_taken = m_yaw;
    m_picture = m_shots->hold(m_item, m_parts, m_yaw, moves ? kMoving : kStill, m_high);
    m_sharp = !moves;
}

TextureRef ItemShots::hold(const std::string& item, const std::vector<ShotPart>& parts, float yaw, u32 size, float& high) const {
    const Image image = take(item, parts, yaw, size, false);
    if (image.width == 0) return nullptr;
    const glm::ivec4 box = outline(image);
    // About the middle, as that is how it is shown.
    const float middle = 0.5f * static_cast<float>(image.height);
    const float reach = std::max(middle - static_cast<float>(box.y), static_cast<float>(box.y + box.w) - middle);
    high = math::clamp(2.0f * reach / static_cast<float>(image.height), 0.1f, 1.0f);
    return m_r->createTexture(image, true, false);
}

} // namespace wl
