#include "StorybookScene.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sd::sandbox {

namespace {
const vec3 kCameraPos{-1.2f, 1.75f, 9.5f};
const vec3 kCameraTarget{0.4f, 1.15f, 0.0f};
const vec3 kDeerCameraPos{1.5f, 1.4f, 3.5f};
const vec3 kDeerCameraTarget{0.55f, 1.05f, 0.6f};
const vec3 kFlankCameraPos{0.95f, 1.2f, 2.1f};
const vec3 kFlankCameraTarget{0.55f, 1.0f, 0.6f};

quat yawRotation(float degrees) { return glm::angleAxis(glm::radians(degrees), math::kUp); }

float hashf(int i) {
    u32 h = static_cast<u32>(i) * 2654435761u;
    h = (h ^ (h >> 15)) * 2246822519u;
    return static_cast<float>((h ^ (h >> 13)) & 0xffff) / 65535.0f;
}
} // namespace

Entity StorybookScene::part(Entity parent, MeshRef mesh, const vec3& position, const vec3& scale, const vec4& color,
                            const quat& rotation, float roughness) {
    Entity e = world().create(Transform{position, rotation, scale});
    Material m{color};
    m.roughness = roughness;
    world().add<MeshRenderer>(e, std::move(mesh), m);
    if (parent != kNullEntity) world().setParent(e, parent, false);
    return e;
}

// A round apple tree: a leaning trunk, a canopy of overlapping leaf balls and a few apples.
void StorybookScene::appleTree(const vec3& base, float size, int seed) {
    Entity tree = world().create(Transform{base, yawRotation(hashf(seed) * 360.0f), vec3(size)}, "Apple tree");
    const quat lean = glm::angleAxis(glm::radians(6.0f), glm::normalize(vec3(1, 0, 0.4f)));
    part(tree, m_cube, {0.0f, 0.9f, 0.0f}, {0.22f, 1.8f, 0.22f}, color::hex(0x6b4a2f, 1.0f), lean, 0.9f);
    part(tree, m_cube, {0.25f, 1.6f, 0.0f}, {0.12f, 0.8f, 0.12f}, color::hex(0x6b4a2f, 1.0f),
         glm::angleAxis(glm::radians(-35.0f), vec3(0, 0, 1)), 0.9f);
    const vec3 greens[3] = {color::hex(0x4f7a3a), color::hex(0x5f8f43), color::hex(0x6f9c4a)};
    const vec3 balls[6] = {{0.0f, 2.35f, 0.0f}, {0.6f, 2.1f, 0.2f}, {-0.55f, 2.05f, -0.15f},
                           {0.1f, 2.0f, 0.6f},  {-0.1f, 2.15f, -0.6f}, {0.2f, 2.8f, 0.1f}};
    for (int i = 0; i < 6; ++i) {
        const float r = 1.05f + 0.35f * hashf(seed * 13 + i);
        part(tree, m_sphere, balls[i], vec3(r, r * 0.85f, r), vec4(greens[(seed + i) % 3], 1.0f), quat(1, 0, 0, 0), 0.85f);
    }
    for (int i = 0; i < 9; ++i) {
        const float a = hashf(seed * 31 + i) * 6.2831f;
        const float h = 1.75f + hashf(seed * 7 + i) * 0.9f;
        const vec3 p{std::cos(a) * 0.95f, h, std::sin(a) * 0.95f};
        part(tree, m_sphere, p, vec3(0.16f), color::hex(0xc8452d, 1.0f), quat(1, 0, 0, 0), 0.45f);
    }
}

// A deer from simple shapes, facing +X before `yaw`.
Entity StorybookScene::deer(const vec3& base, float yaw) {
    Entity d = world().create(Transform{base, yawRotation(yaw)}, "Deer");
    const vec4 coat = color::hex(0xa8683a, 1.0f), belly = color::hex(0xe9d3a8, 1.0f), dark = color::hex(0x3a2a1f, 1.0f);
    part(d, m_sphere, {0.0f, 1.0f, 0.0f}, {1.25f, 0.62f, 0.55f}, coat);                 // body
    part(d, m_sphere, {0.05f, 0.86f, 0.0f}, {0.9f, 0.32f, 0.45f}, belly);              // belly
    part(d, m_cube, {0.58f, 1.35f, 0.0f}, {0.2f, 0.62f, 0.2f}, coat,
         glm::angleAxis(glm::radians(-28.0f), vec3(0, 0, 1)));                          // neck
    part(d, m_sphere, {0.8f, 1.68f, 0.0f}, {0.42f, 0.26f, 0.24f}, coat);               // head
    part(d, m_sphere, {1.0f, 1.63f, 0.0f}, {0.12f, 0.1f, 0.1f}, dark, quat(1, 0, 0, 0), 0.4f); // nose
    for (float z : {-0.11f, 0.11f}) {
        part(d, m_sphere, {0.72f, 1.85f, z * 1.6f}, {0.08f, 0.2f, 0.06f}, coat,
             glm::angleAxis(glm::radians(z > 0 ? -25.0f : 25.0f), vec3(1, 0, 0)));      // ears
        part(d, m_sphere, {0.88f, 1.72f, z}, vec3(0.05f), dark, quat(1, 0, 0, 0), 0.2f); // eyes
    }
    for (float x : {-0.42f, 0.42f})
        for (float z : {-0.15f, 0.15f}) part(d, m_cube, {x, 0.42f, z}, {0.1f, 0.84f, 0.1f}, coat); // legs
    part(d, m_sphere, {-0.62f, 1.12f, 0.0f}, {0.14f, 0.2f, 0.12f}, belly);             // tail
    return d;
}

Entity StorybookScene::hare(const vec3& base, float yaw) {
    Entity h = world().create(Transform{base, yawRotation(yaw)}, "Hare");
    const vec4 fur = color::hex(0x9a8064, 1.0f);
    part(h, m_sphere, {0.0f, 0.2f, 0.0f}, {0.42f, 0.34f, 0.28f}, fur);
    part(h, m_sphere, {0.22f, 0.36f, 0.0f}, {0.2f, 0.18f, 0.17f}, fur);
    for (float z : {-0.04f, 0.04f})
        part(h, m_sphere, {0.18f, 0.55f, z}, {0.05f, 0.24f, 0.04f}, fur, glm::angleAxis(glm::radians(-12.0f), vec3(0, 0, 1)));
    part(h, m_sphere, {-0.22f, 0.24f, 0.0f}, vec3(0.1f), color::hex(0xf6e7c8, 1.0f));
    return h;
}

void StorybookScene::setCamera() {
    if (m_shot == 2) {
        camera.position = kFlankCameraPos;
        camera.lookAt(kFlankCameraTarget);
    } else if (m_shot == 1) {
        camera.position = kDeerCameraPos;
        camera.lookAt(kDeerCameraTarget);
    } else {
        camera.position = kCameraPos;
        camera.lookAt(kCameraTarget);
    }
}

void StorybookScene::onEnter() {
    auto& r = app().renderer();
    m_cube = r.createMesh(primitives::cube());
    m_sphere = r.createMesh(primitives::sphere(0.5f, 40, 20));
    m_ground = r.createMesh(primitives::plane(220.0f, 220.0f, 1));

    // A warm summer afternoon (the GDD's summer palette: 4F7A3A E2A72E 8FB3C9 F6E7C8).
    environment.sun = true;
    environment.sky = true;
    environment.skyHaze = 0.5f;
    environment.skyIntensity = 2.0f;
    // Low sun from the left, a little behind the orchard: long shadows across the path and
    // lit rims on the canopies, which gives the brush something to describe.
    environment.sunDirection = glm::normalize(vec3(0.7f, -0.62f, -0.25f));
    environment.sunIntensity = 3.4f;
    environment.sunColor = color::hex(0xffe2b0);
    environment.ambient = color::hex(0x9fc0d8);
    environment.ambientIntensity = 1.0f;
    environment.fog = true;
    environment.fogColor = color::hex(0xdfe6d2);
    environment.fogDensity = 0.0035f;
    environment.fogNoise = 0.0f;
    environment.sunVolumetric = 0.35f;
    environment.groundColor = color::hex(0x6f8f43);
    PostProcess& pp = environment.post;
    pp.tonemapper = Tonemapper::AgX;
    pp.exposure = 1.3f;
    pp.contrast = 1.04f;
    pp.saturation = 1.42f;
    pp.temperature = 0.02f;
    pp.shadowTint = vec3(0.02f, 0.03f, 0.07f);
    pp.highlightTint = vec3(0.05f, 0.03f, 0.0f);
    pp.vignette = 0.08f;
    pp.filmGrain = 0.0f;
    pp.chromaticAberration = 0.0f;
    pp.sharpen = 0.0f;
    pp.painterly = 1.0f;
    if (const char* v = SDL_getenv("SD_STORYBOOK_PAINT")) pp.painterly = static_cast<float>(std::atof(v));
    m_painterly = pp.painterly > 0.0f ? pp.painterly : 1.0f;
    if (const char* v = SDL_getenv("SD_STORYBOOK_SHOT")) m_shot = std::atoi(v);

    // Ground and the hills around the orchard.
    {
        Material grass{color::hex(0x7da653, 1.0f)};
        grass.roughness = 0.95f;
        grass.macroVariation = 0.9f;
        world().add<MeshRenderer>(world().create("Meadow"), m_ground, grass);
        const vec3 hills[5] = {{-30, -9, -45}, {10, -14, -60}, {40, -10, -40}, {-55, -12, -20}, {60, -16, -15}};
        const unsigned shades[5] = {0x6f9c4a, 0x5f8f43, 0x7da653, 0x4f7a3a, 0x6f9c4a};
        for (int i = 0; i < 5; ++i) {
            const float s = 38.0f + 10.0f * hashf(i + 50);
            Entity hill = part(kNullEntity, m_sphere, hills[i], vec3(s * 1.6f, s * 0.7f, s), color::hex(shades[i], 1.0f), quat(1, 0, 0, 0), 0.95f);
            world().get<MeshRenderer>(hill).material.macroVariation = 0.8f;
        }
        // A worn path through the grass.
        Material dirt{color::hex(0xc9a774, 1.0f)};
        dirt.roughness = 0.95f;
        dirt.macroVariation = 0.6f;
        Entity path = world().create(Transform{{1.5f, 0.01f, 2.0f}, yawRotation(-18.0f), {1.0f, 1.0f, 1.0f}}, "Path");
        world().add<MeshRenderer>(path, r.createMesh(primitives::plane(2.2f, 30.0f, 1)), dirt);
    }

    // A few fair-weather clouds.
    {
        const vec4 clouds[5] = {{-60, 42, -150, 26}, {-10, 55, -170, 34}, {55, 38, -140, 22}, {110, 50, -160, 30}, {-120, 36, -130, 20}};
        for (int i = 0; i < 5; ++i) {
            const float s = clouds[i].w;
            for (int j = 0; j < 4; ++j) {
                const vec3 o{(static_cast<float>(j) - 1.5f) * s * 0.55f, (hashf(i * 9 + j + 200) - 0.3f) * s * 0.3f, hashf(i * 5 + j + 300) * 6.0f};
                const float r = s * (0.6f + 0.5f * hashf(i * 7 + j + 400));
                Entity cloud = part(kNullEntity, m_sphere, vec3(clouds[i]) + o, vec3(r, r * 0.55f, r * 0.6f), color::hex(0xfff6e6, 1.0f), quat(1, 0, 0, 0), 1.0f);
                Material& cm = world().get<MeshRenderer>(cloud).material;
                cm.castShadows = false;
                cm.emissive = color::hex(0xfff2dc);
                cm.emissiveIntensity = 0.7f;
            }
        }
    }

    // Apple trees.
    const vec4 trees[7] = {{-4.5f, 0, -1.5f, 1.15f}, {4.2f, 0, -4.0f, 1.0f}, {-1.5f, 0, -7.0f, 1.1f}, {-8.0f, 0, -6.0f, 1.2f},
                           {8.5f, 0, -9.0f, 1.25f},  {-5.5f, 0, -13.0f, 1.0f}, {3.0f, 0, -14.0f, 1.15f}};
    for (int i = 0; i < 7; ++i) appleTree(vec3(trees[i]), trees[i].w, i + 1);

    // The keeper's stone cottage.
    {
        Entity house = world().create(Transform{{9.0f, 0.0f, -3.0f}, yawRotation(-30.0f)}, "Keeper's House");
        part(house, m_cube, {0, 1.3f, 0}, {4.2f, 2.6f, 3.2f}, color::hex(0xc9bba2, 1.0f), quat(1, 0, 0, 0), 0.9f);
        // Roof: two slabs meeting at the ridge.
        for (float s : {-1.0f, 1.0f})
            part(house, m_cube, {0, 3.25f, s * 0.92f}, {4.6f, 0.18f, 2.15f}, color::hex(0x8a3b2a, 1.0f),
                 glm::angleAxis(glm::radians(s * 38.0f), vec3(1, 0, 0)), 0.85f);
        part(house, m_cube, {0, 3.2f, 0}, {4.1f, 1.2f, 0.1f}, color::hex(0xc9bba2, 1.0f));  // gable fill
        part(house, m_cube, {-0.6f, 0.95f, 1.62f}, {0.9f, 1.9f, 0.08f}, color::hex(0x6b4a2f, 1.0f));
        Entity window = part(house, m_cube, {1.2f, 1.5f, 1.62f}, {0.8f, 0.7f, 0.06f}, color::hex(0xe2a72e, 1.0f));
        world().get<MeshRenderer>(window).material.emissive = color::hex(0xe2a72e);
        world().get<MeshRenderer>(window).material.emissiveIntensity = 0.6f;
        part(house, m_cube, {1.4f, 3.9f, -0.5f}, {0.5f, 1.2f, 0.5f}, color::hex(0x8a7d6c, 1.0f));  // chimney
    }

    // A fence along the path.
    {
        Entity fence = world().create(Transform{{-2.8f, 0.0f, 3.5f}, yawRotation(-18.0f)}, "Fence");
        for (int i = 0; i < 7; ++i) {
            const float x = -6.0f + static_cast<float>(i) * 1.6f;
            part(fence, m_cube, {x, 0.55f, 0}, {0.12f, 1.1f, 0.12f}, color::hex(0x7a5c3a, 1.0f),
                 glm::angleAxis(glm::radians((hashf(i + 90) - 0.5f) * 8.0f), vec3(0, 0, 1)));
        }
        for (float y : {0.45f, 0.85f}) part(fence, m_cube, {-1.2f, y, 0.0f}, {9.8f, 0.08f, 0.06f}, color::hex(0x8a6a44, 1.0f));
    }

    // The animals. The deer is made: its paint is coming off.
    m_deer = deer({0.6f, 0.0f, 0.6f}, -20.0f);
    PaintLayer flaking;
    flaking.loss = 0.35f;
    flaking.flakeSize = 0.14f;
    flaking.seed = 3.0f;
    flaking.underColor = color::hex(0xe9e4d8);
    flaking.seamColor = color::hex(0xb87333);
    flaking.seamGlow = 0.0f;
    flaking.underGrid = 0.8f;
    world().add<PaintLayer>(m_deer, flaking);
    m_hare = hare({-2.2f, 0.0f, 4.2f}, 140.0f);

    // A scarecrow (skinned, the example figure): made too, flaking a little.
    m_figure = r.loadModel("models/figure.glb");
    if (m_figure) {
        m_scarecrow = world().create(Transform{{-3.2f, 0.0f, 0.8f}, yawRotation(25.0f), vec3(1.0f)}, "Scarecrow");
        world().add<ModelRenderer>(m_scarecrow, ModelRenderer{m_figure, color::hex(0xe2a72e, 1.0f)});
        world().add<Animator>(m_scarecrow, m_figure, "idle");
        PaintLayer scare = flaking;
        scare.loss = 0.2f;
        scare.seed = 11.0f;
        scare.flakeSize = 0.1f;
        world().add<PaintLayer>(m_scarecrow, scare);
    }

    setCamera();
    app().window().setRelativeMouse(false);
}

void StorybookScene::fixedUpdate(float dt) { m_time += dt; }

void StorybookScene::update(float dt) {
    Input& in = app().input();
    if (in.pressed(SDL_SCANCODE_ESCAPE)) app().quit();
    if (in.pressed(SDL_SCANCODE_H)) m_help = !m_help;
    PostProcess& pp = environment.post;
    if (in.pressed(SDL_SCANCODE_P)) pp.painterly = pp.painterly > 0.0f ? 0.0f : m_painterly;
    const float losses[5] = {0.0f, 0.15f, 0.35f, 0.6f, 1.0f};
    const SDL_Scancode keys[5] = {SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5};
    for (int i = 0; i < 5; ++i)
        if (in.pressed(keys[i]))
            if (auto* paint = world().tryGet<PaintLayer>(m_deer)) paint->loss = losses[i];
    if (in.pressed(SDL_SCANCODE_G))
        if (auto* paint = world().tryGet<PaintLayer>(m_deer)) paint->seamGlow = paint->seamGlow > 0.0f ? 0.0f : 3.0f;
    if (in.pressed(SDL_SCANCODE_B)) pp.boil = pp.boil > 0.0f ? 0.0f : 6.0f;
    if (in.pressed(SDL_SCANCODE_LEFTBRACKET)) pp.brushSize = std::max(1.0f, pp.brushSize - 1.0f);
    if (in.pressed(SDL_SCANCODE_RIGHTBRACKET)) pp.brushSize = std::min(24.0f, pp.brushSize + 1.0f);
    if (in.pressed(SDL_SCANCODE_C)) {
        m_shot = (m_shot + 1) % 3;
        setCamera();
    }
    if (in.pressed(SDL_SCANCODE_F1)) {
        m_freeCam = !m_freeCam;
        if (m_freeCam) m_freeController.syncFrom(camera);
        else setCamera();
    }
    if (m_freeCam) m_freeController.update(camera, in, app().window(), dt);
}

void StorybookScene::renderOverlay(Renderer& r) {
    if (!m_help) return;
    Overlay2D& ov = r.overlay();
    const PostProcess& pp = environment.post;
    const auto* paint = world().tryGet<PaintLayer>(m_deer);
    char line[160];
    std::snprintf(line, sizeof(line), "Painterly %s   brush %.0f px   deer paint loss %.2f%s", pp.painterly > 0.0f ? "on" : "off",
                  pp.brushSize, paint ? paint->loss : 0.0f, pp.boil > 0.0f ? "   boiling" : "");
    ov.text({16, 100}, line, vec4(1.0f, 0.97f, 0.9f, 0.9f), 2.0f);
    ov.text({16, 124}, "P painterly  1-5 paint loss  G seam glow  B boil  [ ] brush  C camera  F1 fly  H hide",
            vec4(1.0f, 0.97f, 0.9f, 0.7f), 1.5f);
}

} // namespace sd::sandbox
