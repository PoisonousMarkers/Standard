#include "Props.h"
#include "GunArt.h"
#include "GunKinds.h"
#include "Yard.h"
#include "core/Jobs.h"
#include "render/CookedImage.h"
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
    // Many of these carry the same picture, the small one of the palette above all, so each goes to the graphics card
    // once. Colours and numbers (which way a surface faces, how rough it is) are not the same there.
    struct Picture {
        Image image;
        bool colour;
        TextureRef texture;
    };
    std::vector<Picture> pictures;
    const auto texture = [&](const ModelData& data, int image, bool colour) -> TextureRef {
        if (image < 0 || static_cast<size_t>(image) >= data.images.size()) return nullptr;
        const Image& own = data.images[static_cast<size_t>(image)];
        if (!own.cooked && own.pixels.empty()) return nullptr;
        for (const Picture& p : pictures) {
            const Image& seen = p.image;
            if (p.colour != colour || seen.width != own.width || seen.height != own.height || !seen.cooked != !own.cooked) continue;
            if (own.cooked ? seen.cooked->blocks == own.cooked->blocks : seen.pixels == own.pixels) return p.texture;
        }
        pictures.push_back({own, colour, r.createTexture(own, colour)});
        return pictures.back().texture;
    };
    std::error_code none;
    std::vector<std::filesystem::path> files;
    for (const auto& f : std::filesystem::directory_iterator(assets::path(kFolder), none))
        if (f.path().extension() == ".glb") files.push_back(f.path());
    std::sort(files.begin(), files.end());
    std::vector<std::optional<ModelData>> read(files.size());
    std::vector<JobHandle> jobs;
    JobSystem* workers = r.asyncLoader().jobSystem();
    for (size_t i = 0; i < files.size(); ++i) {
        const auto one = [&read, &files, i] { read[i] = gltf::parseFile(files[i].string(), gltf::Images::Shared); };
        if (workers) jobs.push_back(workers->submit(one));
        else one();
    }
    for (const JobHandle& job : jobs) workers->wait(job);
    for (size_t i = 0; i < files.size(); ++i) {
        const auto& file = files[i];
        const auto& data = read[i];
        if (!data) continue; // it has said why
        Prop prop;
        std::map<int, TextureRef> surfaces;
        for (const ModelData::Part& p : data->parts) {
            if (solidOnly(p.name)) continue;
            Material m = p.material;
            m.albedo = texture(*data, p.albedoImage, true);
            m.normalMap = texture(*data, p.normalImage, false);
            m.metallicRoughness = texture(*data, p.metallicRoughnessImage, false);
            m.occlusion = texture(*data, p.occlusionImage, false);
            include(prop.bounds, p.mesh.bounds(), p.transform, prop.parts.empty());
            prop.parts.push_back({p.name, r.createMesh(p.mesh), m, p.transform});
        }
        if (file.stem() == "gear_holster") { // the one on the left hip: its outer side is the other one
            Prop left = prop;
            for (size_t i = 0, n = 0; i < data->parts.size(); ++i) {
                if (solidOnly(data->parts[i].name)) continue;
                MeshData mesh = data->parts[i].mesh;
                for (Vertex& v : mesh.vertices) v.position.x = -v.position.x, v.normal.x = -v.normal.x;
                for (size_t k = 0; k + 2 < mesh.indices.size(); k += 3) std::swap(mesh.indices[k + 1], mesh.indices[k + 2]);
                left.parts[n++].mesh = r.createMesh(mesh);
            }
            m_props["gear_holster_left"] = std::move(left);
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
    Prop out;
    if (art.props) {
        for (const std::string& name : {"item_" + item, "gadget_" + item})
            if (const Prop* p = art.props->find(name)) return *p;
        if (const Prop* p = art.props->find(item + "_roll")) { // a bandage: the roll, without what is round the arm already
            const mat4 larger = glm::scale(mat4(1.0f), vec3(1.6f)); // or nobody sees it on the ground
            for (const PropPart& part : p->parts) {
                if (part.name != "roll") continue;
                include(out.bounds, part.mesh->bounds(), larger * part.rest, out.parts.empty());
                out.parts.push_back({part.name, part.mesh, part.material, larger * part.rest});
            }
            if (!out.parts.empty()) return out;
        }
    }
    // What you wear, as it hangs on nobody: laid down with its outer side up, so that it doesn't stand by itself.
    for (const auto& [id, model] : {std::pair{"small_pack", art.smallPack}, {"pack", art.pack}, {"big_pack", art.bigPack}, {"vest_50", art.vest50}, {"vest_75", art.vest75}, {"quiet_boots", art.quietBoots}}) {
        if (item != id || !model || model->parts.empty()) continue;
        const mat4 lay = glm::mat4_cast(glm::angleAxis(item == "quiet_boots" ? 0.0f : (item.starts_with("vest") ? 0.5f : -0.5f) * math::kPi, vec3(1, 0, 0)));
        for (const ModelPart& p : model->parts) {
            include(out.bounds, p.mesh->bounds(), lay * p.transform, out.parts.empty());
            out.parts.push_back({p.name, p.mesh, p.material, lay * p.transform});
        }
        return out;
    }
    if (!art.gunArt) return {};
    const auto add = [&](const GunPieces& pieces, const mat4& at) {
        for (const GunPiece& p : pieces) {
            include(out.bounds, p.mesh->bounds(), at, out.parts.empty());
            out.parts.push_back({"", p.mesh, p.material, at});
        }
    };
    static const GunModCatalog catalog = [] {
        GunModCatalog c;
        parseGunMods(c, assets::readText("data/gun_mods.json").value_or(std::string()));
        return c;
    }();
    if (const GunMod* mod = catalog.find(item)) {
        const GunPieces* own = art.gunArt->loose(*mod);
        if (!own) return {};
        add(*own, mat4(1.0f));
    } else {
        int g = 0;
        while (g < kWeaponCount && item != weaponItem(g)) ++g;
        if (g == kWeaponCount) return {};
        if (!art.guns[static_cast<size_t>(g)]) g = gunLike(g); // no model of its own yet: what it borrows in the hand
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
