#include "LookMirror.h"
#include "GunKinds.h"
#include "LookArt.h"
#include "PlayerModel.h"
#include <algorithm>
#include <cmath>
#include <future>
#include <map>
#include <utility>

namespace wl {

namespace {
constexpr float kLens = 0.30f;             // radians: from a little away
constexpr u32 kMoving = 512, kStill = 1024; // pixels
constexpr float kEase = 9.0f;               // a second: how quickly it comes nearer

struct Frame3 {
    float height, across; // metres: the middle of the picture, and what it shows
};
Frame3 frameOf(LookMirror::Near n) {
    switch (n) {
    case LookMirror::Near::Head: return {1.62f, 0.62f};
    case LookMirror::Near::Arms: return {1.28f, 1.05f};
    case LookMirror::Near::Legs: return {0.52f, 1.22f};
    default: return {0.92f, 2.02f};
    }
}
bool there(const ModelRef& m) { return m && !m->loading; }
} // namespace

struct LookMirror::Impl {
    using Shapes = std::shared_ptr<const ModelData>;
    struct Piece {
        std::string name;
        ModelRef model;
        std::shared_future<Shapes> shapes;
    };
    struct Set {
        Dress dress;
        Wears wears;
        std::vector<Piece> pieces; // the suit first
        const Piece* find(const std::string& name) const {
            for (const Piece& p : pieces)
                if (p.name == name) return &p;
            return nullptr;
        }
    };
    struct Drawn {
        MeshRef mesh;
        Material material;
    };
    Renderer* r = nullptr;
    std::vector<PlateRule> plates;
    std::map<std::string, std::shared_future<Shapes>> read; // as in the files, without pictures
    std::optional<Set> next;
    Set now;
    std::vector<Drawn> drawn;
    bool fresh = false;               // another figure than on the picture
    float yaw = 0.0f, height = 0.0f, across = 0.0f; // on the picture
    bool sharp = false;

    static std::string fileOf(const Dress& d, const std::string& name) {
        return (std::find(d.parts.begin(), d.parts.end(), name) != d.parts.end() ? "models/looks/" : "models/stage-03/") + name + ".glb";
    }
    void want(const Dress& dress, const Wears& wears) {
        Set s{dress, wears, {}};
        const auto add = [&](const std::string& name) {
            if (name.empty()) return;
            const std::string file = fileOf(dress, name);
            std::shared_future<Shapes>& shapes = read[name];
            if (!shapes.valid())
                shapes = std::async(std::launch::async, [path = assets::path(file)]() -> Shapes {
                             auto data = gltf::parseFile(path, gltf::Images::None);
                             return data ? std::make_shared<const ModelData>(std::move(*data)) : nullptr;
                         }).share();
            s.pieces.push_back({name, r->loadModelAsync(file, name == wears.gun ? ModelEdit{} : lookEdit(dress, name)), shapes});
        };
        add("wracker");
        for (const std::string& p : dress.parts) add(p);
        add(wears.pack);
        add(wears.vest);
        if (wears.quietBoots) add("quiet_boots");
        add(wears.gun);
        next = std::move(s);
    }
    bool arrived() const {
        return std::all_of(next->pieces.begin(), next->pieces.end(), [](const Piece& p) { return !p.model || (there(p.model) && p.shapes.wait_for(std::chrono::seconds(0)) == std::future_status::ready); });
    }
    // Stands it up in a world of its own and takes it down as it stands.
    void stand() {
        now = std::move(*next);
        next.reset();
        drawn.clear();
        const auto model = [&](const std::string& name) -> ModelRef {
            const Piece* p = name.empty() ? nullptr : now.find(name);
            return p && p->model && !p->model->parts.empty() ? p->model : nullptr;
        };
        Art art;
        art.player = model("wracker");
        if (!art.player) return;
        art.playerPlates = plates;
        for (size_t i = 0; i < kLookParts; ++i) art.looks[i] = model(now.dress.parts[i]);
        art.smallPack = model("small_pack"), art.pack = model("pack"), art.bigPack = model("big_pack");
        art.vest50 = model("vest_50"), art.vest75 = model("vest_75"), art.quietBoots = model("quiet_boots");
        const int gun = std::max(weaponOf(now.wears.gun), 0);
        art.guns[static_cast<size_t>(gun)] = model(now.wears.gun);

        World world;
        PlayerModel figure;
        figure.build(world, art);
        PlayerPose p;
        p.has.fill(false);
        p.has[static_cast<size_t>(gun)] = art.guns[static_cast<size_t>(gun)] != nullptr;
        p.weapon = p.nextWeapon = gun;
        p.gunLowered = true;
        p.gun = gunLine(p.feet, 0.0f, 0.0f, 0.0f, 1.0f, gun);
        p.pack = art.smallPack ? PlayerPose::Pack::Small : art.pack ? PlayerPose::Pack::Standard : art.bigPack ? PlayerPose::Pack::Big : PlayerPose::Pack::None;
        p.vestMost = p.vest = art.vest75 ? 75.0f : art.vest50 ? 50.0f : 0.0f;
        p.quietBoots = art.quietBoots != nullptr;
        for (int i = 0; i < 90; ++i) figure.pose(p, 1.0f / 60.0f); // until it stands still

        WorldMatrices at;
        at.begin(world, -1.0f);
        for (const Entity e : world.view<RobotModel>()) {
            const RobotModel& m = world.get<RobotModel>(e);
            if (!m.model || m.opacity <= 0.0f) continue;
            const auto piece = std::find_if(now.pieces.begin(), now.pieces.end(), [&](const Piece& q) { return q.model == m.model; });
            if (piece == now.pieces.end() || !piece->shapes.get()) continue;
            ModelData data = *piece->shapes.get();
            if (piece->name == "wracker") takePlates(data, now.dress);
            fitArmour(data, now.dress, piece->name);
            if (data.parts.size() != m.model->parts.size()) continue;
            const mat4 root = at(e);
            std::vector<mat4> skin = m.pose(world, e, -1.0f);
            for (mat4& s : skin) s = root * s;
            for (size_t i = 0; i < data.parts.size(); ++i) {
                if (m.looks[i].hidden) continue;
                MeshData mesh = std::move(data.parts[i].mesh);
                if (mesh.skinned())
                    for (size_t v = 0; v < mesh.vertices.size(); ++v) {
                        mat4 by(0.0f);
                        for (size_t k = 0; k < 4; ++k)
                            if (mesh.skin[v].weights[k] > 0.0f) by += skin[mesh.skin[v].joints[k]] * mesh.skin[v].weights[k];
                        mesh.vertices[v].position = vec3(by * vec4(mesh.vertices[v].position, 1.0f));
                        mesh.vertices[v].normal = glm::normalize(mat3(by) * mesh.vertices[v].normal);
                    }
                mesh.skin.clear();
                // renderPreview draws with the shader of the reflection probe, whose pictures are mirrored: it takes the
                // back of a face for its front, and would light everything from the wrong side.
                for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) std::swap(mesh.indices[t + 1], mesh.indices[t + 2]);
                drawn.push_back({r->createMesh(mesh), m.model->parts[i].material});
            }
        }
        fresh = true;
    }
    float seen = 1.0f;
    TextureRef take(u32 size) const {
        PreviewScene s;
        for (const Drawn& d : drawn) s.draws.push_back({d.mesh.get(), mat4(1.0f), d.material});
        s.camera.fovY = kLens;
        const float far = 0.5f * across / std::tan(0.5f * kLens);
        const vec3 middle(0.0f, height, 0.0f), from = glm::angleAxis(yaw, math::kUp) * math::kForward; // it looks along forward
        s.camera.position = middle + glm::normalize(from + vec3(0.0f, 0.10f, 0.0f)) * far;
        s.camera.nearPlane = 0.3f * far, s.camera.farPlane = 3.0f * far;
        s.camera.lookAt(middle);
        // The light stays with the eye, as before a mirror with a lamp beside it.
        const quat turned = glm::angleAxis(yaw, math::kUp);
        s.environment.ambient = vec3(0.56f, 0.58f, 0.60f);
        s.environment.sun = true;
        s.environment.sunDirection = turned * glm::normalize(vec3(-0.55f, -0.75f, 0.75f));
        s.environment.sunColor = vec3(1.0f, 0.95f, 0.88f);
        s.environment.sunIntensity = 1.9f;
        Image image = r->renderPreview(s, size);
        // From close by the figure goes on beyond the picture: it fades out there instead of ending at an edge.
        const float close = math::saturate((frameOf(Near::All).across - across) / 0.6f);
        for (u32 y = 0; y < image.height && close > 0.0f; ++y)
            for (u32 x = 0; x < image.width; ++x) {
                const auto of = [&](u32 pixels, float share) { return math::saturate(static_cast<float>(pixels) / (share * static_cast<float>(size))); };
                const float in = of(image.height - 1 - y, 0.16f) * math::saturate((static_cast<float>(std::min(x, image.width - 1 - x)) / static_cast<float>(size) - 0.5f * (1.0f - seen)) / 0.05f);
                u8& alpha = image.pixels[(static_cast<size_t>(y) * image.width + x) * 4 + 3];
                alpha = static_cast<u8>(static_cast<float>(alpha) * math::lerp(1.0f, in * in * (3.0f - 2.0f * in), close));
            }
        return image.width > 0 ? r->createTexture(image, true, false) : nullptr;
    }
};

void LookMirror::build(Renderer& r) {
    m = std::make_shared<Impl>();
    m->r = &r;
    m->plates = readPlates(assets::readText("models/stage-03/wracker.json").value_or(std::string()));
}

void LookMirror::show(const Dress& dress, const Wears& wears) {
    if (!m) return;
    const Impl::Set& last = m->next ? *m->next : m->now;
    if (!last.pieces.empty() && last.dress == dress && last.wears == wears) return;
    m->want(dress, wears);
}

void LookMirror::update(float dt, float seen) {
    if (!m) return;
    if (m->next && m->arrived()) m->stand();
    if (m->drawn.empty()) return;
    Frame3 to = frameOf(m_near);
    // Of a narrow strip the shoulders and the helmet still have to fit in.
    const float least = m_near == Near::Head ? 0.46f : m_near == Near::Arms ? 0.80f : 0.70f; // m
    seen = math::clamp(seen, 0.3f, 1.0f);
    to.across = std::max(to.across, least / seen);
    Impl& i = *m;
    i.fresh |= std::exchange(i.seen, seen) != seen;
    const bool first = !m_picture;
    const float k = first ? 1.0f : 1.0f - std::exp(-kEase * dt);
    const auto ease = [&](float& v, float goal, float close) {
        if (v == goal) return false;
        v = std::abs(goal - v) < close ? goal : math::lerp(v, goal, k);
        return true;
    };
    bool moves = ease(i.height, to.height, 0.001f);
    moves |= ease(i.across, to.across, 0.001f);
    moves |= ease(i.yaw, m_yaw, 0.002f);
    if (moves || i.fresh) m_picture = i.take(moves && !first ? kMoving : kStill), i.sharp = !moves || first;
    else if (!i.sharp) m_picture = i.take(kStill), i.sharp = true;
    i.fresh = false;
}

void LookMirror::leave() {
    if (!m) return;
    m->next.reset();
    m->now = {};
    m->drawn.clear();
    m->read.clear();
    m_picture = nullptr;
}

} // namespace wl
