#include "Props.h"
#include "GunArt.h"
#include "GunKinds.h"
#include "Yard.h"
#include <algorithm>
#include <filesystem>

namespace wl {

namespace {
constexpr const char* kFolder = "models/props";

void include(AABB& all, const AABB& mesh, const mat4& at, bool first) {
    for (int i = 0; i < 8; ++i) {
        const vec3 corner(i & 1 ? mesh.max.x : mesh.min.x, i & 2 ? mesh.max.y : mesh.min.y, i & 4 ? mesh.max.z : mesh.min.z);
        const vec3 p(at * vec4(corner, 1.0f));
        if (first && i == 0) all = {p, p};
        all.min = glm::min(all.min, p);
        all.max = glm::max(all.max, p);
    }
}
} // namespace

void Props::load(Renderer& r) {
    m_props.clear();
    // All of these carry the same small picture of the palette, so it goes to the graphics card once.
    std::vector<std::pair<Image, TextureRef>> pictures;
    const auto texture = [&](const ModelData& data, int image, bool colour = true) -> TextureRef {
        if (image < 0 || static_cast<size_t>(image) >= data.images.size()) return nullptr;
        const Image& own = data.images[static_cast<size_t>(image)];
        if (!colour) return r.createTexture(own, false);
        for (const auto& [seen, t] : pictures)
            if (seen.width == own.width && seen.height == own.height && seen.pixels == own.pixels) return t;
        pictures.emplace_back(own, r.createTexture(own));
        return pictures.back().second;
    };
    std::error_code none;
    std::vector<std::filesystem::path> files;
    for (const auto& f : std::filesystem::directory_iterator(assets::path(kFolder), none))
        if (f.path().extension() == ".glb") files.push_back(f.path());
    std::sort(files.begin(), files.end());
    for (const auto& file : files) {
        const auto data = gltf::parseFile(file.string());
        if (!data) continue; // it has said why
        Prop prop;
        std::map<int, TextureRef> surfaces;
        for (const ModelData::Part& p : data->parts) {
            if (solidOnly(p.name)) continue;
            Material m = p.material;
            m.albedo = texture(*data, p.albedoImage);
            if (p.metallicRoughnessImage >= 0) { // the few that carry one (the line gun) have the shade of their corners in it too
                m.metallicRoughness = surfaces.try_emplace(p.metallicRoughnessImage).first->second;
                if (!m.metallicRoughness) m.metallicRoughness = surfaces[p.metallicRoughnessImage] = texture(*data, p.metallicRoughnessImage, false);
                if (p.occlusionImage == p.metallicRoughnessImage) m.occlusion = m.metallicRoughness;
            }
            include(prop.bounds, p.mesh.bounds(), p.transform, prop.parts.empty());
            prop.parts.push_back({p.name, r.createMesh(p.mesh), m, p.transform});
        }
        m_props[file.stem().string()] = std::move(prop);
    }
    if (m_props.empty()) SD_WARN("no models in {}: boxes stand in for them", kFolder);
}

const Prop* Props::find(const std::string& name) const {
    const auto it = m_props.find(name);
    return it == m_props.end() ? nullptr : &it->second;
}

std::optional<Prop> propOf(const Art& art, const std::string& item, const std::vector<std::string>& mods) {
    if (art.props)
        if (const Prop* p = art.props->find("item_" + item)) return *p;
    if (!art.gunArt) return {};
    Prop out;
    const auto add = [&](const GunPieces& pieces, const mat4& at) {
        for (const GunPiece& p : pieces) {
            include(out.bounds, p.mesh->bounds(), at, out.parts.empty());
            out.parts.push_back({"", p.mesh, p.material, at});
        }
    };
    if (const auto part = art.gunArt->parts.find(item); part != art.gunArt->parts.end()) {
        add(part->second, mat4(1.0f));
    } else {
        int g = 0;
        while (g < kWeaponCount && item != weaponItem(g)) ++g;
        if (g == kWeaponCount) return {};
        if (!art.guns[static_cast<size_t>(g)]) g = gunLike(g); // no model of its own yet: what it borrows in the hand
        static const GunModCatalog catalog = [] {
            GunModCatalog c;
            parseGunMods(c, assets::readText("data/gun_mods.json").value_or(std::string()));
            return c;
        }();
        for (const size_t cut : {kGunBody, kGunAction}) add(art.gunArt->guns[static_cast<size_t>(g)][cut], mat4(1.0f));
        for (size_t s = 0; s < kSlotCount; ++s) {
            const GunSlot slot = static_cast<GunSlot>(s);
            const GunMod* on = nullptr;
            for (const std::string& id : mods)
                if (const GunMod* m = catalog.find(id); m && m->slot == slot) on = m;
            add(art.gunArt->part(g, slot, on), art.gunArt->at(g, slot, on));
        }
    }
    if (out.parts.empty()) return {};
    return out;
}

} // namespace wl
