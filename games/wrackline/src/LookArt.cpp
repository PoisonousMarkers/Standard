#include "LookArt.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace wl {

namespace {
// The middle of what the sheets are painted with, linear (tools/looks/look_masks.py measures it).
constexpr vec3 kPlate(0.392f, 0.389f, 0.344f), kCloth(0.029f, 0.027f, 0.025f);
constexpr float kMarkLight = 0.27f; // how bright a painted mark is

const std::array<float, 256>& toLinear() {
    static const auto table = [] {
        std::array<float, 256> t{};
        for (size_t i = 0; i < t.size(); ++i) {
            const float c = static_cast<float>(i) / 255.0f;
            t[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
        }
        return t;
    }();
    return table;
}
u8 toSrgb(float c) {
    static const auto table = [] {
        std::array<u8, 4097> t{};
        for (size_t i = 0; i < t.size(); ++i) {
            const float x = static_cast<float>(i) / 4096.0f;
            t[i] = static_cast<u8>(255.0f * (x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow(x, 1.0f / 2.4f) - 0.055f) + 0.5f);
        }
        return t;
    }();
    return table[static_cast<size_t>(math::saturate(c) * 4096.0f + 0.5f)];
}

// The plates move with one joint alone; the straps, the elbow guards and the gaiters bend with several.
bool replaced(const std::string& piece, const std::string& joint, const Dress& dress) {
    const auto starts = [&](std::initializer_list<const char*> with) { return std::any_of(with.begin(), with.end(), [&](const char* w) { return joint.starts_with(w); }); };
    if (piece == "body_helmet") return !dress.parts[0].empty();
    if (piece == "body_arms") return !dress.parts[1].empty() && starts({"plate_shoulder", "arm_", "fore_"});
    if (piece == "body_legs") return !dress.parts[2].empty() && starts({"plate_hip", "thigh_", "knee_", "shin_"});
    return false;
}
} // namespace

vec3 lookSrgb(vec3 linear) {
    return vec3(toSrgb(linear.r), toSrgb(linear.g), toSrgb(linear.b)) / 255.0f;
}

void takePlates(ModelData& suit, const Dress& dress) {
    std::vector<uint8_t> off(suit.skeleton.joints.size());
    for (ModelData::Part& part : suit.parts) {
        MeshData& m = part.mesh;
        if (!m.skinned()) continue;
        bool any = false;
        for (size_t i = 0; i < off.size(); ++i) off[i] = replaced(part.name, suit.skeleton.joints[i].name, dress), any |= off[i] != 0;
        if (!any) continue;
        const auto gone = [&](u32 v) {
            const SkinVertex& s = m.skin[v];
            for (size_t k = 0; k < 4; ++k)
                if (s.weights[k] > 0.999f) return off[s.joints[k]] != 0;
            return false;
        };
        // What is left keeps its corners in order; those nobody uses any more go too.
        std::vector<u32> to(m.vertices.size(), ~0u), indices;
        MeshData left;
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            if (gone(m.indices[t]) && gone(m.indices[t + 1]) && gone(m.indices[t + 2])) continue;
            for (size_t k = 0; k < 3; ++k) {
                const u32 v = m.indices[t + k];
                if (to[v] == ~0u) to[v] = static_cast<u32>(left.vertices.size()), left.vertices.push_back(m.vertices[v]), left.skin.push_back(m.skin[v]);
                left.indices.push_back(to[v]);
            }
        }
        m = std::move(left);
    }
    std::erase_if(suit.parts, [](const ModelData::Part& p) { return p.mesh.indices.empty(); });
}

void dye(Image& sheet, const Image& mask, const Dress& dress) {
    if (sheet.pixels.empty() || mask.pixels.empty() || !dress.dyed()) return;
    const std::array<float, 256>& lin = toLinear();
    const auto more = [](const std::optional<vec3>& to, const vec3& from) { return to ? *to / from - 1.0f : vec3(0.0f); };
    const vec3 plate = more(dress.colours[0], kPlate), mark = dress.colours[2].value_or(vec3(0.0f)) / kMarkLight;
    // Mud and leather are lighter than the cloth and brown already. Mostly their light counts, not their colour, and
    // less of it the lighter they are: else the boots would shine.
    const auto woven = [to = dress.colours[1].value_or(vec3(0.0f))](const vec3& c, float light) {
        const float over = light / glm::dot(kCloth, vec3(0.2126f, 0.7152f, 0.0722f));
        return to * math::lerp(vec3(over), c / kCloth, 0.3f) / (1.0f + 0.35f * std::max(over - 1.0f, 0.0f));
    };
    const auto mw = static_cast<int>(mask.width), mh = static_cast<int>(mask.height);
    const auto axis = [](u32 n, int m) { // where each pixel lies on the smaller mask: two neighbours and the share of the second
        std::vector<std::pair<int, float>> at(n);
        for (u32 i = 0; i < n; ++i) {
            const float x = math::clamp((static_cast<float>(i) + 0.5f) * static_cast<float>(m) / static_cast<float>(n) - 0.5f, 0.0f, static_cast<float>(m - 1));
            at[i] = {static_cast<int>(x), x - std::floor(x)};
        }
        return at;
    };
    const auto xs = axis(sheet.width, mw), ys = axis(sheet.height, mh);
    for (u32 y = 0; y < sheet.height; ++y) {
        const auto [y0, fy] = ys[y];
        const u8 *a = &mask.pixels[static_cast<size_t>(y0) * mask.width * 4], *b = &mask.pixels[static_cast<size_t>(std::min(y0 + 1, mh - 1)) * mask.width * 4];
        for (u32 x = 0; x < sheet.width; ++x) {
            const auto [x0, fx] = xs[x];
            const int l = x0 * 4, r = std::min(x0 + 1, mw - 1) * 4;
            const auto weight = [&](int c) { return math::lerp(math::lerp(static_cast<float>(a[l + c]), static_cast<float>(a[r + c]), fx), math::lerp(static_cast<float>(b[l + c]), static_cast<float>(b[r + c]), fx), fy) / 255.0f; };
            const float onPlate = weight(0), onCloth = weight(1), onMark = dress.colours[2] ? weight(2) : 0.0f;
            u8* p = &sheet.pixels[(static_cast<size_t>(y) * sheet.width + x) * 4];
            vec3 c(lin[p[0]], lin[p[1]], lin[p[2]]);
            const float light = glm::dot(c, vec3(0.2126f, 0.7152f, 0.0722f));
            c = c * (vec3(1.0f) + plate * onPlate);
            if (onCloth > 0.0f && dress.colours[1]) c = math::lerp(c, woven(c, light), onCloth);
            c = c * (1.0f - onMark) + mark * std::min(light, 1.2f * kMarkLight) * onMark;
            for (int k = 0; k < 3; ++k) p[k] = toSrgb(c[k]);
        }
    }
}

ModelEdit lookEdit(const Dress& dress, const std::string& model) {
    const auto at = std::find(dress.parts.begin(), dress.parts.end(), model);
    const bool suit = model == "wracker", part = at != dress.parts.end();
    const bool less = suit && std::any_of(dress.parts.begin(), dress.parts.end(), [](const std::string& p) { return !p.empty(); });
    const Trim trim = part ? dress.trim[static_cast<size_t>(at - dress.parts.begin())] : Trim::None;
    if (!less && !dress.dyed() && trim == Trim::None) return {};
    std::string name = "look";
    if (trim != Trim::None) name += " trim" + std::to_string(static_cast<int>(trim));
    if (less)
        for (const std::string& p : dress.parts) name += p.empty() ? " ." : " x";
    for (const auto& c : dress.colours) {
        char text[40] = " .";
        if (c) std::snprintf(text, sizeof(text), " %.4f,%.4f,%.4f", static_cast<double>(c->r), static_cast<double>(c->g), static_cast<double>(c->b));
        name += text;
    }
    const std::string file = assets::path((part ? "models/looks/" : "models/stage-03/") + model + ".glb");
    return {name, [dress, less, suit, file, model, own = "models/looks/" + model + "_mask.png"](ModelData& data) {
                if (less) takePlates(data, dress);
                fitArmour(data, dress, model);
                if (!dress.dyed()) return;
                if (dress.colours[2]) {
                    const vec3 mark = lookSrgb(*dress.colours[2]);
                    for (ModelData::Part& p : data.parts)
                        if (glm::length(p.material.emissive) > 1.0e-3f) p.material.emissive = mark, p.material.color = vec4(mark, p.material.color.a);
                }
                std::vector<uint8_t> done(data.images.size());
                std::optional<ModelData> whole; // when what came was made ready for the card, which nobody can paint on
                for (const ModelData::Part& p : data.parts) {
                    const int i = p.albedoImage;
                    if (i < 0 || std::exchange(done[static_cast<size_t>(i)], uint8_t(1))) continue;
                    Image& sheet = data.images[static_cast<size_t>(i)];
                    if (sheet.pixels.empty()) {
                        if (!whole) whole = gltf::parseFile(file, gltf::Images::Decode);
                        if (!whole || whole->images.size() != data.images.size()) continue;
                        sheet = std::move(whole->images[static_cast<size_t>(i)]);
                    }
                    // The suit's own helmet has sheets of its own, so also its own mask.
                    const std::string mask = suit && p.name == "body_helmet" ? "models/looks/helmet_regular_mask.png" : own;
                    const auto bytes = assets::readBytes(mask);
                    if (const auto where = bytes ? Image::decode(bytes->data(), bytes->size()) : std::nullopt) dye(sheet, *where, dress);
                    else SD_WARN("{} is missing: that part keeps its colours", mask);
                }
            }};
}

} // namespace wl
