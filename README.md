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

Or open the folder in Visual Studio (File > Open > Folder), pick the `windows` preset, choose `sandbox.exe` as the startup item and press F5. All libraries (SDL3, GLM, EnTT, spdlog, stb, doctest) are downloaded by CMake on the first configure, which takes a few minutes.

## Build (Linux)

```bash
cmake --preset ninja-debug
cmake --build --preset ninja-debug
ctest --preset ninja-debug
./build/debug/bin/sandbox
```

Needs CMake 3.25+, a C++20 compiler, `glslangValidator` (or the prebuilt SPIR-V in `shaders/prebuilt` is used) and the usual SDL3 X11/Wayland dev packages.

## Editor

```powershell
cmake --build --preset windows-debug --target editor
.\build\windows\bin\Debug\editor.exe
```

(Linux: `./build/debug/bin/editor`.) It opens `editor/assets/scenes/example.scene.json` and saves scenes into `editor/assets/`, so they can be committed. Use `--project <folder>` to edit another project's assets and `--scene <file>` to open a scene.

- **Viewport:** hold right mouse and use WASD/QE to fly (Shift is faster, the wheel while flying changes speed), wheel to dolly, middle mouse to pan. Click to select, F to focus. W/E/R switch the gizmo between move, rotate and scale; Ctrl toggles snapping while dragging.
- **Hierarchy:** drag entities onto each other to parent them; right-click to create, duplicate, rename or delete.
- **Inspector:** every component on the selected entity, with Add Component.
- **Assets:** project files (double-click a scene to open it, play .wav files) and the mesh list (drag a mesh into the viewport or onto a Mesh field).
- **Scene:** which game scene runs on Play, the environment (colours, fog) and the game camera.
- **Play (F5 or Ctrl+P):** copies the scene into the game's registered scene class and runs it in the viewport (click it to give the game the keyboard). Stop throws away everything that happened while playing. Esc in a game ends Play instead of closing the editor.
- Ctrl+S save, Ctrl+Shift+S save as, Ctrl+N new, Ctrl+Z / Ctrl+Y undo and redo, Ctrl+D duplicate, Ctrl+C / Ctrl+V copy and paste, Delete.

### Making a game editable

Register your components and your scene class, then attach the editor (link `Standard::Editor`):

```cpp
struct Door { std::string key; bool open = false; sd::Entity target = sd::kNullEntity; };

sd::reflect<Door>("Door").category("Puzzle")
    .field("Key", &Door::key)
    .field("Open", &Door::open)
    .field("Target", &Door::target);            // pick another entity in the inspector
sd::registerScene<MyLevel>("MyLevel");            // runs on Play when chosen in the Scene panel

app.attachLayer(std::make_unique<sd::editor::Editor>(options));   // e.g. behind a --editor flag
```

Field types: bool, int, float, std::string, vec2/3/4, quat, Entity, MeshRef, enums (with names), std::vector<std::string>; hints for colours, angles, ranges and tooltips. Without the editor, a game loads a scene with `sd::loadSceneFile(sd::assets::path("scenes/level.scene.json"), world(), &settings, {.meshes = &app().renderer().meshes()})` and finds its entities by name or component in `onEnter`. `editor/app/main.cpp` is a complete example.

## Sandbox controls

WASD move, Z/X lantern radius, Space spawn bubbles (with a sound), M fade music, F1 free-fly camera (hold right mouse to look), F3 stats, Tab switch scene, Esc quit.

Command line: `--frames N` quits after N frames, `--capture out.png` saves the last frame, `--novsync`, `--hidden`, `--gpu-debug`. Set `SD_GPU_DRIVER=vulkan` or `direct3d12` to force a backend.

## Layout

```
engine/src/
  core/      logging, asserts, fixed-timestep accumulator
  math/      GLM setup, Transform, AABB/Sphere/Ray, contacts, raycasts, slide
  platform/  window (SDL3)
  input/     keyboard and mouse: pressed / held / released, fixed-step latching
  rhi/       GPU device: SDL GPU setup, shader loading, buffers
  render/    meshes and primitives, camera, materials, point lights, fog, 2D overlay with text
  scene/     World (EnTT registry), built-in components, interpolated rendering
  app/       Application main loop and Scene base class
  debug/     free-fly camera
  audio/     WAV loading, one-shot sounds, looping music with fades (SDL3 audio streams)
  assets/    asset paths and file loading
  scene/     also Reflection (component registry), SceneFile (JSON scenes), SceneRegistry (scene types for Play)
  Standard.h one include for games
editor/      Dear ImGui editor (library + app)
shaders/     HLSL sources, compiled to DXIL and SPIR-V at build time
sandbox/     test app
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
```

Conventions: right-handed, +Y up, cameras look down -Z, colors are sRGB, gameplay runs in `fixedUpdate` at a fixed 60 Hz and rendering interpolates between steps.
