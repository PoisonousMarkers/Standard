# Standard

A 3D game engine in C++20, built on SDL3 and the SDL GPU API (Direct3D 12 and Vulkan on Windows, Vulkan on Linux, Metal later).

## Build (Windows)

### One-time setup

1. Install **Visual Studio 2026** (Community is free) with the **Desktop development with C++** workload. That workload includes CMake, the MSVC compiler and the Windows SDK (which provides `dxc` for shaders). From PowerShell:
   ```powershell
   winget install Microsoft.VisualStudio.Community --override "--add Microsoft.VisualStudio.Workload.NativeDesktop --includeRecommended --passive"
   ```
2. Install Git if you don't have it: `winget install Git.Git`.

CMake from Visual Studio is only on PATH inside **Developer PowerShell for VS 2026** (Start menu). Use that window for the commands below, or install a standalone CMake 4.2+ (`winget install Kitware.CMake`) and reopen your terminal.

### Build and run

```powershell
cmake --preset windows
cmake --build --preset windows-debug
ctest --preset windows-debug
.\build\windows\bin\Debug\sandbox.exe
```

Or open the folder in Visual Studio (File > Open > Folder), pick the `windows` preset, choose `sandbox.exe` as the startup item and press F5. All libraries (SDL3, GLM, EnTT, spdlog, stb, fastgltf, doctest) are downloaded by CMake on the first configure, which takes a few minutes.

## Build (Linux)

```bash
cmake --preset ninja-debug
cmake --build --preset ninja-debug
ctest --preset ninja-debug
./build/debug/bin/sandbox
```

Needs CMake 3.25+, a C++20 compiler, `glslangValidator` (or the prebuilt SPIR-V in `shaders/prebuilt` is used) and the usual SDL3 X11/Wayland dev packages.

## Sandbox controls

WASD move, Z/X lantern radius, Space spawn bubbles (with a sound), T pop the player (tween), M fade music, C crossfade between two music loops, F1 free-fly camera (hold right mouse to look), F3 stats, Tab switch scene, 2 first-person walk room (WASD + mouse, Shift run, E use, L lock, 1 back), Esc quit. `SD_SANDBOX_SCENE=walk` or `title` picks the starting scene.

Command line: `--frames N` quits after N frames, `--capture out.png` saves the last frame, `--novsync`, `--hidden`, `--gpu-debug`. Set `SD_GPU_DRIVER=vulkan` or `direct3d12` to force a backend.

## Layout

```
engine/src/
  core/      logging, asserts, fixed-timestep accumulator, tweens and timers
  math/      GLM setup, Transform, AABB/Sphere/Ray, contacts, raycasts, slide
  platform/  window (SDL3)
  input/     keyboard and mouse: pressed / held / released, fixed-step latching
  rhi/       GPU device: SDL GPU setup, shader loading, buffers
  render/    meshes and primitives, textures, glTF models, camera, materials, point lights, fog, 2D overlay with text
  scene/     World (EnTT registry), built-in components, interpolated rendering
  app/       Application main loop and Scene base class
  debug/     free-fly camera
  audio/     WAV loading, one-shot sounds, looping music with fades and crossfades, ambience (SDL3 audio streams)
  assets/    asset paths and file loading
  Standard.h one include for games
shaders/     HLSL sources, compiled to DXIL and SPIR-V at build time
sandbox/     test app
games/       games (relief)
tests/       unit tests (doctest)
```

## Writing a game

```cpp
#include <Standard.h>
#include <SDL3/SDL_main.h>
using namespace sd;

class Level : public Scene {
    MeshRef cube;
    Entity player;
    void onEnter() override {
        cube = app().renderer().createMesh(primitives::cube());
        player = world().create("Player");
        world().add<MeshRenderer>(player, cube, Material{{1, 0.8f, 0.4f, 1}});
        world().add<PointLightComponent>(player, PointLightComponent{{1, 0.8f, 0.5f}, 2.0f, 8.0f});
        camera.position = {0, 5, 8};
        camera.lookAt({0, 0, 0});
    }
    void fixedUpdate(float dt) override {   // 60 Hz
        auto& t = world().get<Transform>(player);
        t.position.x += app().input().axis(SDL_SCANCODE_A, SDL_SCANCODE_D) * 4.0f * dt;
    }
};

int main(int argc, char** argv) {
    Application app(AppConfig{}, argc, argv);
    app.setScene(std::make_unique<Level>());
    return app.run();
}
```

Audio:

```cpp
SoundRef spark = app().audio().load("sounds/spark.wav");  // from assets/
app().audio().play(spark, 0.8f);          // volume
app().audio().play(spark, 0.8f, 1.2f);    // volume, pitch
app().audio().playMusic(app().audio().load("music/cave.wav"), 0.5f, 2.0f); // loop, 2 s fade in
app().audio().fadeMusicTo(0.2f, 0.5f);    // duck
app().audio().stopMusic(1.5f);            // 1.5 s fade out
app().audio().crossfadeMusic(boss, 0.5f, 1.0f, 1.0f, 0.3f); // out 1 s, 0.3 s gap, in 1 s
app().audio().playAmbience(app().audio().load("sounds/wind.wav"), 0.3f, 2.0f); // second loop
```

Tweens and timers (`Scene::tweens` dies with the scene, `app().tweens()` survives scene switches):

```cpp
tweens.to(m_fade, 1.0f, 0.5f);                                   // float/vec2/vec3/vec4/quat, inOutQuad
tweens.custom(0.4f, [this](float t) {                            // components: look up by entity
    if (auto* tr = world().tryGet<Transform>(player)) tr->scale = vec3(math::lerp(1.0f, 1.3f, t));
}, ease::outBack).loops(2).yoyo(true).onComplete([] { /* ... */ });
tweens.after(2.0f, [] { /* once */ });
TweenId tick = tweens.every(0.5f, [] { /* repeat */ });
tweens.cancel(tick);
```

`to()` holds a raw reference: the target must outlive the tween or the tween must be cancelled.

## Models from Blender

1. In Blender: File > Export > glTF 2.0. Format **glTF Binary (.glb)**, keep **+Y Up** checked (the default), and under Include tick **Selected Objects** if you only want part of the scene. Apply modifiers if you use any.
2. Put the .glb in your game's `assets/models/` folder.
3. Load and place it:

```cpp
ModelRef crate = app().renderer().loadModel("models/crate.glb");   // cached by path
Entity e = world().create(Transform{{0, 0, 0}});
world().add<ModelRenderer>(e, ModelRenderer{crate});
```

Supported: meshes (triangles), node hierarchy transforms, base color (factor and texture, PNG/JPG embedded or external), emissive (with emissive strength), alpha blend, unlit. Not yet: animation, skinning, normal/roughness maps, KTX2 textures, Draco compression. Blender units are metres, matching the engine. `tools/make_sandbox_models.py` generates the sandbox's crate.glb.

Textures on their own: `Material{color, emissive, unlit, app().renderer().loadTexture("textures/stone.png")}`.

Conventions: right-handed, +Y up, cameras look down -Z, colors are sRGB, gameplay runs in `fixedUpdate` at a fixed 60 Hz and rendering interpolates between steps.
