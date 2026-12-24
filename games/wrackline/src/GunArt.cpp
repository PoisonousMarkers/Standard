#include "GunArt.h"
#include "GunKinds.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <numeric>

namespace wl {

// --- Taking a gun apart -----------------------------------------------------------------------

bool parseGunPlaces(GunPlaces& out, const std::string& text, std::string* error) {
    GunPlaces places;
    std::string where = "gun_pieces.json";
    try {
        const auto j = nlohmann::json::parse(text, nullptr, true, true);
        const auto metres = [](const nlohmann::json& v) { return vec3(v.at(0).get<float>(), v.at(1).get<float>(), v.at(2).get<float>()); };
        for (const auto& [name, gun] : j.items()) {
            if (name == "note") continue;
            int g = 0;
            while (g < kWeaponCount && name != weaponName(g)) ++g;
            if (g == kWeaponCount) throw std::runtime_error("there is no gun \"" + name + "\"");
            for (const auto& [slot, place] : gun.items()) {
                where = "gun_pieces.json: " + name + " " + slot;
                size_t s = 0;
                while (s < kSlotCount && slot != slotName(static_cast<GunSlot>(s))) ++s;
                if (s == kSlotCount) throw std::runtime_error("there is no such slot");
                GunPlace& p = places[static_cast<size_t>(g)][s];
                p.at = metres(place.at("at"));
                for (const auto& box : place.at("standard")) p.standard.push_back({metres(box.at(0)), metres(box.at(1))});
            }
        }
    } catch (const std::exception& e) {
        if (error) *error = where + ": " + e.what();
        return false;
    }
    out = std::move(places);
    return true;
}

std::vector<size_t> cutGun(const MeshData& gun, const std::array<GunPlace, kSlotCount>& places, int action, int magazine) {
    // Corners in one spot are one corner, so the file's seams don't cut a piece in two.
    std::vector<u32> parent(gun.vertices.size());
    std::iota(parent.begin(), parent.end(), 0u);
    const auto root = [&](u32 v) {
        while (parent[v] != v) v = parent[v] = parent[parent[v]];
        return v;
    };
    std::map<std::array<int, 3>, u32> spots;
    for (u32 v = 0; v < gun.vertices.size(); ++v) {
        const vec3 p = glm::round(gun.vertices[v].position * 1.0e5f);
        const auto [at, fresh] = spots.try_emplace({static_cast<int>(p.x), static_cast<int>(p.y), static_cast<int>(p.z)}, v);
        if (!fresh) parent[root(v)] = root(at->second);
    }
    for (size_t i = 0; i + 2 < gun.indices.size(); i += 3)
        for (const size_t k : {i + 1, i + 2}) parent[root(gun.indices[k])] = root(gun.indices[i]);

    struct Piece { vec3 min{1.0e9f}, max{-1.0e9f}; bool action = false, magazine = false; };
    std::map<u32, Piece> pieces;
    for (const u32 v : gun.indices) {
        Piece& p = pieces[root(v)];
        p.min = glm::min(p.min, gun.vertices[v].position);
        p.max = glm::max(p.max, gun.vertices[v].position);
        if (gun.skinned())
            for (int k = 0; k < 4; ++k) {
                if (gun.skin[v].weights[k] <= 0.5f) continue;
                p.action |= gun.skin[v].joints[k] == action;
                p.magazine |= gun.skin[v].joints[k] == magazine;
            }
    }
    const auto cutOf = [&](const Piece& p) {
        const vec3 middle = 0.5f * (p.min + p.max);
        for (size_t s = 0; s < kSlotCount; ++s)
            for (const AABB& box : places[s].standard)
                if (box.contains(middle)) return s;
        return p.magazine ? static_cast<size_t>(GunSlot::Magazine) : p.action ? kGunAction : kGunBody;
    };
    std::vector<size_t> cuts;
    cuts.reserve(gun.indices.size() / 3);
    for (size_t i = 0; i + 2 < gun.indices.size(); i += 3) cuts.push_back(cutOf(pieces.at(root(gun.indices[i]))));
    return cuts;
}

MeshData atRest(const ModelData& model, size_t part) {
    const ModelData::Part& p = model.parts[part];
    MeshData m;
    if (!p.mesh.skinned() || model.skeleton.empty()) {
        m.append(p.mesh, p.transform);
        return m;
    }
    std::vector<mat4> joints, skin;
    computeJointMatrices(model.skeleton, model.skeleton.restPose(), joints);
    computeSkinMatrices(model.skeleton, joints, skin);
    m.vertices = p.mesh.vertices;
    m.indices = p.mesh.indices;
    for (size_t v = 0; v < m.vertices.size(); ++v) {
        mat4 to(0.0f);
        for (int k = 0; k < 4; ++k) to += skin[p.mesh.skin[v].joints[k]] * p.mesh.skin[v].weights[k];
        m.vertices[v].position = vec3(to * vec4(m.vertices[v].position, 1.0f));
        m.vertices[v].normal = glm::normalize(mat3(to) * m.vertices[v].normal);
    }
    return m;
}

std::vector<size_t> cutMesh(const ModelData& gun, size_t part, const std::array<GunPlace, kSlotCount>& places, MeshData& whole, int magazine) {
    whole = atRest(gun, part);
    const std::string& name = gun.parts[part].name;
    const auto all = [&](size_t cut) { return std::vector<size_t>(whole.indices.size() / 3, cut); };
    for (size_t s = 0; s < kSlotCount; ++s)
        if (name == slotName(static_cast<GunSlot>(s))) return all(s);
    if (name == "bolt" || name == "slide") return all(kGunAction);
    if (name == "body" || name == "foretip") return all(kGunBody);
    whole.skin = gun.parts[part].mesh.skin;
    return cutGun(whole, places, std::max(gun.skeleton.find("bolt"), gun.skeleton.find("slide")), magazine);
}

// --- The way of a part ------------------------------------------------------------------------

PartSwap partSwap(float t) {
    const auto over = [t](float from, float to) { return glm::smoothstep(from, to, t); };
    PartSwap s;
    s.fresh = t >= 0.5f;
    s.hand = over(0.0f, 0.10f) * (1.0f - over(0.92f, 1.0f));
    s.out = over(0.11f, 0.22f) * (1.0f - over(0.76f, 0.88f));
    s.away = over(0.20f, 0.44f) * (1.0f - over(0.54f, 0.78f));
    return s;
}

vec3 partSlides(GunSlot slot) {
    switch (slot) {
    case GunSlot::Barrel: return {0.0f, 0.0f, -0.16f};
    case GunSlot::Magazine: return {0.0f, -0.16f, 0.0f};
    case GunSlot::Sight: return {0.0f, 0.10f, 0.0f};
    default: return {0.0f, 0.0f, 0.14f};
    }
}

// --- Meshes -----------------------------------------------------------------------------------

const GunPieces& GunArt::part(int gun, GunSlot slot, const GunMod* mod) const {
    if (mod)
        if (const auto own = parts.find(mod->id); own != parts.end()) return own->second;
    return guns[static_cast<size_t>(gun)][static_cast<size_t>(slot)];
}

mat4 GunArt::at(int gun, GunSlot slot, const GunMod* mod) const {
    if (!mod || !parts.contains(mod->id)) return mat4(1.0f); // cut from the gun, so it is in place
    return glm::translate(mat4(1.0f), places[static_cast<size_t>(gun)][static_cast<size_t>(slot)].at);
}

std::shared_ptr<GunArt> loadGunArt(Renderer& r, const std::array<ModelRef, kWeaponCount>& guns) {
    auto art = std::make_shared<GunArt>();
    std::string error;
    if (!parseGunPlaces(art->places, assets::readText("data/gun_pieces.json").value_or(std::string()), &error)) {
        SD_WARN("{}", error);
        return nullptr;
    }
    const auto material = [](const Model& m, size_t part) { return part < m.parts.size() ? m.parts[part].material : Material{}; };
    for (int g = 0; g < kWeaponCount; ++g) {
        const size_t gun = static_cast<size_t>(g), like = static_cast<size_t>(gunLike(g));
        if (!guns[gun] && like != gun) { // `like` is one of the first three, so it is done
            art->guns[gun] = art->guns[like];
            art->places[gun] = art->places[like];
            continue;
        }
        const auto data = guns[gun] ? gltf::parseFile(assets::path(guns[gun]->name), gltf::Images::None) : std::nullopt;
        if (!data) return nullptr;
        // A new gun may come without a word in gun_pieces.json: then its bones say what the magazine is.
        const bool placed = std::any_of(art->places[gun].begin(), art->places[gun].end(), [](const GunPlace& p) { return !p.standard.empty(); });
        const int magazine = placed ? -1 : data->skeleton.find("magazine");
        for (size_t p = 0; p < data->parts.size(); ++p) {
            MeshData whole;
            const std::vector<size_t> cuts = cutMesh(*data, p, art->places[gun], whole, magazine);
            for (size_t c = 0; c < kGunCuts; ++c) {
                MeshData mesh;
                std::vector<u32> moved(whole.vertices.size(), ~0u);
                for (size_t i = 0; i < whole.indices.size(); ++i) {
                    if (cuts[i / 3] != c) continue;
                    u32& v = moved[whole.indices[i]];
                    if (v == ~0u) {
                        v = static_cast<u32>(mesh.vertices.size());
                        mesh.vertices.push_back(whole.vertices[whole.indices[i]]);
                    }
                    mesh.indices.push_back(v);
                }
                if (!mesh.indices.empty()) art->guns[gun][c].push_back({r.createMesh(mesh), material(*guns[gun], p), data->parts[p].name == "foretip"});
            }
        }
    }
    GunModCatalog catalog;
    if (!parseGunMods(catalog, assets::readText("data/gun_mods.json").value_or(std::string()))) return art; // the game says what is wrong
    for (const GunMod& mod : catalog.mods) {
        const std::string file = "models/gun-parts/" + mod.id + ".glb";
        const auto data = gltf::parseFile(assets::path(file), gltf::Images::None);
        const ModelRef model = data ? r.loadModel(file) : nullptr;
        if (!model) {
            SD_WARN("The gun part '{}' has no model, so the standard part is drawn: {}", mod.id, file);
            continue;
        }
        GunPieces& pieces = art->parts[mod.id];
        for (size_t p = 0; p < data->parts.size(); ++p) pieces.push_back({r.createMesh(atRest(*data, p)), material(*model, p)});
    }
    return art;
}

// --- Pictures ---------------------------------------------------------------------------------

namespace {
constexpr float kNarrow = 0.16f; // radians: hardly any perspective, so pictures of one part line up
const vec3 kFrom = glm::normalize(vec3(-1.0f, 0.30f, -0.42f));

Camera looking(const vec3& at, float across) {
    Camera c;
    c.fovY = kNarrow;
    const float far = 0.5f * across / std::tan(0.5f * kNarrow);
    c.position = at + kFrom * far;
    c.nearPlane = 0.2f * far;
    c.farPlane = 3.0f * far;
    c.lookAt(at);
    return c;
}
} // namespace

Camera GunPictures::camera(int gun) const {
    // Room for the longest barrel and for a part on its way out, the same whatever is fitted.
    static const std::array<std::pair<vec3, float>, 3> kViews{{{{0, 0.02f, -0.11f}, 1.38f}, {{0, 0.02f, -0.02f}, 1.38f}, {{0, -0.03f, -0.10f}, 0.66f}}};
    const auto& [at, across] = kViews[static_cast<size_t>(gunLike(gun))];
    return looking(at, across);
}

TextureRef GunPictures::take(const std::vector<Shot>& shots, const Camera& camera, u32 size) {
    PreviewScene s;
    s.camera = camera;
    for (const Shot& shot : shots)
        for (const GunPiece& p : *shot.pieces) s.draws.push_back({p.mesh.get(), shot.at, p.material});
    s.environment.ambient = vec3(0.62f, 0.66f, 0.70f);
    s.environment.sun = true;
    s.environment.sunDirection = glm::normalize(vec3(0.55f, -0.85f, 0.25f));
    s.environment.sunColor = vec3(1.0f, 0.97f, 0.92f);
    s.environment.sunIntensity = 3.4f;
    const Image image = m_r->renderPreview(s, size);
    return image.width > 0 ? m_r->createTexture(image, true, size < 512) : nullptr;
}

TextureRef GunPictures::gun(const GunLoadout& loadout, int gun, std::optional<GunSlot> without) {
    if (!ready()) return nullptr;
    const auto& cuts = m_art->guns[static_cast<size_t>(gun)];
    GunPieces body = cuts[kGunBody];
    if (without != GunSlot::Barrel && !GunArt::keepsTip(loadout.fitted(gun, GunSlot::Barrel))) std::erase_if(body, [](const GunPiece& p) { return p.tip; });
    std::vector<Shot> shots{{&body, mat4(1.0f)}, {&cuts[kGunAction], mat4(1.0f)}};
    for (size_t s = 0; s < kSlotCount; ++s) {
        const GunSlot slot = static_cast<GunSlot>(s);
        if (without == slot) continue;
        const GunMod* mod = loadout.fitted(gun, slot);
        shots.push_back({&m_art->part(gun, slot, mod), m_art->at(gun, slot, mod)});
    }
    return take(shots, camera(gun), 1024);
}

TextureRef GunPictures::onGun(int gun, GunSlot slot, const GunMod* mod) {
    return ready() ? take({{&m_art->part(gun, slot, mod), m_art->at(gun, slot, mod)}}, camera(gun), 1024) : nullptr;
}

vec2 GunPictures::moved(int gun, GunSlot slot, float out) const {
    const Camera c = camera(gun);
    const mat4 to = c.projection(1.0f) * c.view();
    const auto screen = [&](const vec3& p) {
        const vec4 v = to * vec4(p, 1.0f);
        return vec2(v.x, -v.y) / v.w * 0.5f;
    };
    const vec3 at = m_art ? m_art->places[static_cast<size_t>(gun)][static_cast<size_t>(slot)].at : vec3(0.0f);
    return screen(at + partSlides(slot) * out) - screen(at);
}

TextureRef GunPictures::part(int gun, GunSlot slot, const GunMod* mod) {
    if (!ready()) return nullptr;
    const std::string key = mod ? mod->id : std::string(weaponName(gun)) + "/" + slotName(slot);
    if (const auto kept = m_kept.find(key); kept != m_kept.end()) return kept->second;
    const GunPieces& pieces = m_art->part(gun, slot, mod);
    if (pieces.empty()) return m_kept[key] = nullptr;
    AABB box = pieces.front().mesh->bounds();
    for (const GunPiece& p : pieces) box.min = glm::min(box.min, p.mesh->bounds().min), box.max = glm::max(box.max, p.mesh->bounds().max);
    // As wide as its outline is from there.
    Camera c = looking(0.5f * (box.min + box.max), 1.0f);
    vec2 most(0.0f);
    for (int i = 0; i < 8; ++i) {
        const vec3 corner = vec3(i & 1 ? box.max.x : box.min.x, i & 2 ? box.max.y : box.min.y, i & 4 ? box.max.z : box.min.z) - 0.5f * (box.min + box.max);
        most = glm::max(most, glm::abs(vec2(glm::dot(corner, c.right()), glm::dot(corner, c.up()))));
    }
    c = looking(0.5f * (box.min + box.max), 2.1f * std::max(most.x, 1.6f * most.y)); // the cards are wider than they are high
    return m_kept[key] = take({{&pieces, mat4(1.0f)}}, c, 256);
}

} // namespace wl
