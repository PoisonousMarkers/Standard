// The Uplands cabinets are part of the site. Their moving parts share pivots and grip dimensions with WorkMotion.
#include "RaidProps.h"
#include <cmath>

namespace wl {
namespace {
enum Finish { Steel, Black, Ivory, Bronze, Enamel, FinishCount };
struct Surface { u32 color; float roughness, metal; };
constexpr Surface kLook[] = {
    {0x9a9b93, 0.36f, 0.78f}, {0x252a29, 0.76f, 0.08f}, {0xe0dbc5, 0.44f, 0.08f},
    {0xb19062, 0.38f, 0.7f}, {0x45675b, 0.53f, 0.22f}};
static_assert(std::size(kLook) == FinishCount);
constexpr vec3 kFront{0, 0, 1};
const quat kAcross = glm::angleAxis(-0.5f * math::kPi, kFront);
const quat kFace = glm::angleAxis(0.5f * math::kPi, math::kRight);

// One mesh per finish on each side of a joint, including the small fasteners.
struct Parts {
    std::array<MeshData, FinishCount> mesh;
    void box(Finish f, vec3 at, vec3 size, quat turn = {1, 0, 0, 0}) {
        mesh[f].append(primitives::box(size * 0.5f), Transform{at, turn}.matrix());
    }
    void shaft(Finish f, vec3 at, float diameter, float length, quat turn = kFace, int sides = 24) {
        mesh[f].append(Art::tube(0.5f, sides), Transform{at, turn, {diameter, length, diameter}}.matrix());
    }
    void hoop(Finish f, float z, float radius, float tube) {
        MeshData& m = mesh[f];
        const u32 base = static_cast<u32>(m.vertices.size());
        constexpr u32 n = 48, k = 12;
        for (u32 i = 0; i <= n; ++i) {
            const float u = static_cast<float>(i) / n;
            const vec3 radial(std::cos(u * math::kTau), std::sin(u * math::kTau), 0);
            for (u32 j = 0; j <= k; ++j) {
                const float v = static_cast<float>(j) / k;
                const vec3 normal = radial * std::cos(v * math::kTau) + kFront * std::sin(v * math::kTau);
                m.vertices.push_back({radial * radius + kFront * z + normal * tube, normal, {u, v}});
                if (i == n || j == k) continue;
                const u32 a = base + i * (k + 1) + j, b = a + k + 1;
                m.indices.insert(m.indices.end(), {a, b, b + 1, a, b + 1, a + 1});
            }
        }
    }
};

void wheel(Parts& frame, Parts& moving, bool intake) {
    frame.shaft(Steel, {0, 0, -0.042f}, 0.25f, 0.065f);
    frame.shaft(Black, {0, 0, -0.014f}, 0.154f, 0.046f);
    moving.shaft(Bronze, {0, 0, 0.035f}, 0.104f, 0.112f);
    moving.shaft(Steel, {0, 0, 0.101f}, 0.062f, 0.024f, kFace, 6);
    if (!intake) {
        // Sliding bronze sleeve over a keyed spindle, exposed only when pulled out.
        frame.shaft(Steel, {0, 0, 0.066f}, 0.065f, 0.15f, kFace, 8);
        moving.shaft(Bronze, {0, 0, -0.026f}, 0.085f, 0.106f, kFace, 12);
        for (int i = 0; i < 4; ++i) {
            const quat tooth = glm::angleAxis(static_cast<float>(i) * 0.5f * math::kPi, kFront);
            moving.box(Ivory, tooth * vec3(0, 0.068f, 0.038f), {0.024f, 0.046f, 0.065f}, tooth);
        }
    }
    moving.hoop(intake ? Bronze : Steel, 0.055f, 0.235f, 0.024f);
    moving.hoop(Black, 0.046f, 0.235f, 0.019f);
    const int spokes = intake ? 6 : 4;
    for (int i = 0; i < spokes; ++i) {
        const quat q = glm::angleAxis(static_cast<float>(i) * math::kTau / static_cast<float>(spokes), kFront);
        moving.shaft(Enamel, q * vec3(0, 0.134f, 0.055f), 0.026f, 0.19f, q, 12);
        moving.shaft(Steel, q * vec3(0, 0.197f, 0.055f), 0.041f, 0.043f, q, 12);
        frame.shaft(Bronze, q * vec3(0, 0.096f, -0.002f), 0.027f, 0.024f, kFace, 6);
    }
    // Witness line at twelve o'clock. The second stop is on the right for the inlet.
    moving.box(Ivory, {0, 0.237f, 0.055f}, {0.051f, 0.053f, 0.053f});
    for (int i = 0; i <= 12; ++i) {
        const float angle = (intake ? -1.0f : 1.0f) * static_cast<float>(i) * math::kPi / 24.0f;
        const quat q = glm::angleAxis(angle, kFront);
        frame.box(Ivory, q * vec3(0, 0.354f, -0.056f), {0.014f, i % 3 == 0 ? 0.078f : 0.04f, 0.012f}, q);
    }
}

void lever(Parts& frame, Parts& moving, bool press) {
    const float length = press ? 0.36f : 0.24f;
    const float width = press ? 0.14f : 0.17f;
    moving.shaft(Steel, {}, 0.076f, 0.668f, kAcross);
    moving.shaft(Bronze, {0, length, 0}, 0.046f, 0.57f, kAcross);
    for (float sign : {-1.0f, 1.0f}) {
        const float x = sign * 0.27f;
        frame.box(Enamel, {x, 0, -0.084f}, {0.11f, 0.21f, 0.176f});
        frame.shaft(Steel, {x, 0, 0}, 0.148f, 0.094f, kAcross);
        moving.shaft(Bronze, {sign * 0.335f, 0, 0}, 0.102f, 0.034f, kAcross, 6);
        const float arm = sign * (press ? 0.047f : 0.205f);
        moving.box(press ? Bronze : Steel, {arm, length * 0.5f, 0}, {0.034f, length, 0.046f});
        moving.shaft(Enamel, {arm, 0, 0}, 0.095f, 0.047f, kAcross);
        moving.shaft(Black, {sign * width, length, 0}, 0.067f, 0.135f, kAcross);
        for (int i = -4; i <= 4; ++i)
            moving.shaft(i == 4 ? Ivory : Black, {sign * (width + 0.014f * static_cast<float>(i)), length, 0}, 0.072f, 0.007f, kAcross);
    }
}

void drawer(Parts& frame, Parts& moving, bool archive) {
    const float reach = archive ? 0.105f : 0.085f;
    const float depth = archive ? 0.157f : 0.344f;
    const float width = archive ? 0.73f : 0.99f;
    // Only the rear of the tray remains in the optics cabinet at full extension.
    moving.box(Steel, {0, -0.118f, -depth * 0.5f}, {width, 0.022f, depth});
    moving.box(Enamel, {0, 0, 0}, {width, 0.272f, 0.036f});
    moving.box(Black, {0, 0, 0.021f}, {0.47f, 0.163f, 0.015f});
    moving.shaft(Ivory, {0, 0, reach}, 0.043f, 0.428f, kAcross);
    for (float sign : {-1.0f, 1.0f}) {
        const float x = sign * (0.5f * width - 0.015f);
        moving.box(Steel, {x, 0, -depth * 0.5f}, {0.028f, 0.225f, depth});
        moving.shaft(Bronze, {sign * 0.211f, 0, 0.5f * reach}, 0.048f, reach);
        for (float y : {-0.084f, 0.084f})
            moving.shaft(Steel, {x - sign * 0.027f, y, 0.021f}, 0.028f, 0.014f, kFace, 6);
        frame.box(Steel, {sign * 0.516f, 0, -0.073f}, {0.053f, 0.314f, 0.148f});
    }
    if (archive) {
        moving.box(Black, {0, 0, -0.077f}, {0.674f, 0.236f, 0.135f});
        for (int j = -7; j <= 7; ++j)
            moving.box(Bronze, {0.039f * static_cast<float>(j), 0.119f, -0.097f}, {0.019f, 0.005f, 0.072f});
    } else {
        for (int i = -2; i <= 2; ++i) {
            const float x = 0.159f * static_cast<float>(i);
            moving.shaft(Black, {x, -0.042f, -0.125f}, 0.132f, 0.156f, {1, 0, 0, 0});
            moving.shaft(Bronze, {x, 0.041f, -0.125f}, 0.139f, 0.034f, {1, 0, 0, 0});
            moving.shaft(Enamel, {x, 0.062f, -0.125f}, 0.117f, 0.011f, {1, 0, 0, 0});
        }
    }
}

void selector(Parts& frame, Parts& moving, bool dial) {
    if (dial) {
        frame.shaft(Steel, {0, 0, -0.03f}, 0.39f, 0.053f);
        frame.shaft(Black, {0, 0, -0.002f}, 0.35f, 0.011f);
        for (int i = -1; i <= 1; ++i) {
            const quat turn = glm::angleAxis(static_cast<float>(i) * math::kPi / 3.0f, kFront);
            frame.box(Ivory, turn * vec3(0, 0.148f, 0.007f), {0.015f, 0.048f, 0.009f}, turn);
        }
        moving.shaft(Bronze, {0, 0, 0.018f}, 0.242f, 0.026f);
        moving.shaft(Black, {0, 0, 0.033f}, 0.211f, 0.018f);
        moving.box(Ivory, {0, 0.025f, 0.051f}, {0.038f, 0.172f, 0.02f});
        moving.shaft(Enamel, {0, 0.085f, 0.06f}, 0.072f, 0.066f);
    } else {
        frame.box(Steel, {0, 0, -0.036f}, {0.57f, 0.207f, 0.047f});
        frame.box(Black, {0, 0, -0.011f}, {0.42f, 0.059f, 0.012f});
        for (int i = -1; i <= 1; ++i)
            frame.box(Ivory, {static_cast<float>(i) * 0.16f, 0.069f, -0.009f}, {0.019f, 0.049f, 0.014f});
        moving.shaft(Steel, {0, 0, 0.026f}, 0.049f, 0.087f);
        moving.box(Black, {0, 0, 0.07f}, {0.066f, 0.156f, 0.056f});
        moving.box(Ivory, {0, 0, 0.099f}, {0.017f, 0.132f, 0.006f});
    }
}
} // namespace

void RaidProps::buildControls(const Art& art) {
    const MeshRef lens = art.make(Art::tube(0.5f, 24));
    for (size_t i = 0; i < m_controls.size(); ++i) {
        const Device device = static_cast<Device>(i);
        const vec3 at = Raid::station(device).anchor;
        Hardware& hardware = m_controls[i];
        Prop panel = prop(at);
        hardware.moving = prop(at);
        Parts frame, moving;
        switch (device) {
        case Device::Archive:
        case Device::Optics: drawer(frame, moving, device == Device::Archive); break;
        case Device::Relay:
        case Device::Press: lever(frame, moving, device == Device::Press); break;
        case Device::Single:
        case Device::Double: selector(frame, moving, device == Device::Single); break;
        case Device::Intake:
        case Device::Return: wheel(frame, moving, device == Device::Intake); break;
        case Device::Count: break;
        }

        const bool code = device == Device::Single || device == Device::Double;
        const bool mill = device >= Device::Intake || device == Device::Relay;
        const float diameter = mill ? 0.151f : 0.091f;
        for (int j = 0; j < (code ? 3 : 1); ++j) {
            const float x = code ? 0.28f * static_cast<float>(j - 1) : device == Device::Archive ? 0.63f : device == Device::Relay ? 0.696f : 0.0f;
            const float y = mill ? 0.63f : device == Device::Archive ? 0.13f : 0.28f;
            const float back = device == Device::Relay ? -0.17f : mill ? -0.07f : -0.06f;
            frame.shaft(Steel, {x, y, back * 0.5f}, diameter * 1.39f, -back);
            frame.shaft(Black, {x, y, 0.006f}, diameter * 1.2f, 0.019f);
            const Entity light = piece(panel, lens, {x, y, 0.024f}, {diameter, 0.026f, diameter}, 0x43514b);
            m_world->get<Transform>(light).rotation = kFace;
            hardware.lamps.push_back(light);
            // Match the stripes on the remote specimen racks.
            if (code)
                for (int k = 0; k <= j; ++k)
                    frame.box(Ivory, {x + 0.098f + 0.031f * static_cast<float>(k), y, -0.043f}, {0.016f, 0.079f, 0.017f});
        }

        const auto upload = [&](Prop& onto, const Parts& parts) {
            for (size_t j = 0; j < parts.mesh.size(); ++j) {
                if (parts.mesh[j].vertices.empty()) continue;
                const Entity e = piece(onto, art.make(parts.mesh[j]), {}, vec3(1.0f), kLook[j].color);
                Material& surface = m_world->get<MeshRenderer>(e).material;
                surface.metallic = kLook[j].metal;
                surface.roughness = kLook[j].roughness;
            }
        };
        upload(panel, frame);
        upload(hardware.moving, moving);
    }
    controls(nullptr, {}, true);
}

void RaidProps::controls(const Raid* raid, const std::optional<WorkMotion>& motion, bool jump) {
    if (!m_map.lockdown || m_controls.front().moving.root == kNullEntity) return;
    // Keep the old lamps through the stroke. A resumed raid has no stroke and goes straight to its saved setting.
    const auto state = [&](Device d) {
        if (motion && motion->device == d) return motion->t < motion->duration() - 0.32f ? motion->before : motion->after;
        if (raid) return raid->control(d).before;
        return d == Device::Single || d == Device::Double ? 1 : 0;
    };
    const bool pressure = state(Device::Press) || (state(Device::Intake) && state(Device::Return) &&
        ((raid && raid->ready(Device::Press)) || (motion && motion->device == Device::Return && motion->after == 1)));
    const bool vent = state(Device::Intake) && state(Device::Return) && !pressure;
    for (size_t i = 0; i < m_controls.size(); ++i) {
        Hardware& hardware = m_controls[i];
        const Device d = static_cast<Device>(i);
        const int value = state(d);
        const WorkMotion rest{d, Raid::station(d).anchor, 0, value, value};
        const Transform at = motion && motion->device == d ? motion->control() : rest.control();
        if (jump) m_world->setTransformImmediate(hardware.moving.root, at);
        else m_world->get<Transform>(hardware.moving.root) = at;
        if (d == Device::Archive)
            for (Entity e : hardware.moving.pieces) m_world->get<MeshRenderer>(e).visible = value == 0;

        constexpr u32 green = 0x93ffb9, amber = 0xffa326, off = 0x43514b;
        for (size_t j = 0; j < hardware.lamps.size(); ++j) {
            bool on = value != 0;
            if (d == Device::Single || d == Device::Double) on = value == static_cast<int>(j) + 1;
            if (d == Device::Optics) on = !value && raid && raid->ready(d);
            if (d == Device::Press) on = pressure;
            if (d == Device::Archive) on = value == 0;
            const u32 shade = d >= Device::Intake && vent ? amber : on ? green : off;
            Material& glass = m_world->get<MeshRenderer>(hardware.lamps[j]).material;
            const vec3 tint(color::hex(shade, 1.0f));
            glass.color = vec4(shade == off ? tint : 0.35f * tint, 1.0f);
            glass.roughness = 0.21f;
            glass.emissive = tint;
            glass.emissiveIntensity = shade == off ? 0.0f : 2.4f;
        }
    }
}
} // namespace wl
