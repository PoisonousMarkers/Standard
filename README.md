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

Or open the folder in Visual Studio (File > Open > Folder), pick the `windows` preset, choose `sandbox.exe` as the startup item and press F5. All libraries (SDL3, GLM, EnTT, spdlog, stb, fastgltf, Jolt Physics, Luau, doctest) are downloaded by CMake on the first configure, which takes a few minutes.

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

(Linux: `./build/debug/bin/editor`.) It opens `editor/assets/scenes/example.scene.json` and saves scenes into `editor/assets/`, so they can be committed. Use `--project <folder>` to edit another project's assets and `--scene <file>` to open a scene. The example project also holds a skinned figure (`models/figure.glb`, idle / walk / wave), a script (`scripts/spinner.luau`), two textures and a few material assets to try the script, animation and material tools with.

- **Viewport:** hold right mouse and use WASD/QE to fly (Shift is faster, the wheel while flying changes speed), wheel to dolly, middle mouse to pan. Click to select (click again to cycle through what is under the cursor), Ctrl/Shift+click to add or remove, drag to box-select, Ctrl+A for everything, Esc to deselect, F to frame the selection. W/E/R switch the gizmo between move, rotate and scale; Ctrl toggles snapping while dragging. With several entities selected the gizmo moves them together as one undo step, around the active (last selected) entity or, with the Pivot / Center button in the corner, around the centre of the selection.
- **Viewport overlay:** the menus in the viewport's top-left corner switch the view (Perspective, Top, Front, Right... — also numpad 7 / 1 / 3, Ctrl for the opposite side, 5 for orthographic; the axis widget in the top-right corner does the same with a click), the shading (Lit, Unlit, Wireframe, Lighting Only, Normals, Depth and the other buffers, the Light Complexity and Probe Influence lighting views, plus work light, fog, post-processing and shadow toggles that only affect the editor's view), the gizmos (grid size and fade, icons, trigger boxes, probes, outlines) and the camera (speed, field of view, game camera alignment, bookmarks). Ctrl+1..9 saves the view as a bookmark for the scene and 1..9 goes back to it. End drops the selection onto the surface below it; the arrow button (or Ctrl+Shift while dragging the move gizmo) snaps the selection onto whatever surface is under the cursor. The gauge button shows FPS, the GPU time (median of recent frames, and the slowest pass), draw calls and triangles. Click the game camera's icon to move it with the gizmo.
- **Hierarchy:** click, Ctrl+click and Shift+click to select; arrow keys move the selection. Drag entities onto a row to parent them, or between rows to reorder (the order is saved with the scene); drop on the empty area to move them to the top level. F2 or double-click renames. Right-click for create child, duplicate, delete, group, copy/paste, focus, select children. The eye hides an entity in the editor and the padlock stops it being picked in the viewport; neither is saved or changes the game. The search box (Ctrl+F while the hierarchy has focus) matches name words, `t:Light` (component type), `tag:Enemy` (`tag:` alone = untagged) and `layer:3` or `layer:interactable`, combined with AND; matches are listed with their ancestors (dimmed), the matched letters highlighted, and **Select all** (or Ctrl+A) selects them. Esc clears the search. **Find Entity (Ctrl+Shift+F, `edit.findEntity`)** runs the same query over the whole scene in a palette: Enter selects and frames one, Ctrl+Enter selects all matches.
- **Scene tabs:** every open scene is a tab above the viewport, with its own selection, undo history, camera and unsaved state (a dot). Opening a scene opens a tab (or switches to it); Ctrl+N opens a new untitled tab; drag tabs to reorder; middle-click, the tab's x or Ctrl+W closes one (Save / Don't Save / Cancel when it has changes); Ctrl+Shift+T reopens the last closed one; Ctrl+PgUp / PgDn switch tabs. Right-click a tab for Save, Close, Close Other Tabs, Copy Path and Show in Assets. The open tabs and the active one are saved in the preferences and reopened on the next start (not with `--scene`). Play plays the active tab; tabs can't be switched while playing.
- **Tags and layers:** the inspector header has a **Tag** (Untagged, the project's tag list, or a new one typed in, which is added to the list) and a **Layer** (the eight physics layers by their Project Settings names). Both are one undo step for the whole selection and are stored as the hidden `Tag` / `Layer` components (`sd::EntityTag`, `sd::EntityLayer`; saved with the scene, absent when untagged / layer 0). `World::findAllByTag("Enemy")` finds tagged entities. A RigidBody left on the Default layer uses its entity's Layer.
- **Inspector:** every component on the selected entity, with Add Component. With several entities selected it shows the components they share: an edit applies to all of them (one undo step) and values that differ show a dash. The `...` button (or right-click) on a component header has Reset, Copy Component, Paste Values and Remove.
- **Assets:** the project's files. A folder tree on the left, the current folder as tiles (or a details list) on the right, with a path bar, back / forward / up, a size slider (Ctrl+wheel) and sort by name, type, date or size. Models (`.glb` / `.gltf`) and prefabs show a rendered preview, material assets a sphere, images show themselves, everything else an icon for its type. Typing in the search box, or picking a type chip (Models, Textures, Materials, Scenes, Prefabs, Scripts, Sounds, Data), lists matches from every folder below the current one. Double-click (or Enter) opens a folder or a scene, plays a sound, shows the Game Data window for `data/` files, opens a script in the script editor, applies a material asset to the selected renderers, and places a prefab or model in front of the camera. Drag a prefab or model into the viewport to place it on the surface under the cursor (else on the ground plane), or onto a hierarchy row to make it a child; drag files onto a folder to move them. Right-click for Rename (F2), Duplicate, Delete (Del: files move to the project's `.trash` folder), New Folder, New Scene, New Script, New Material, Show in Folder Tree, Copy Path, Show in File Manager. Arrow keys, Home / End, Backspace (up), Alt+Left / Right, Ctrl+A and Ctrl+F work as in a file manager. Listings refresh when a folder changes on disk. "Built-in Meshes" holds the renderer's meshes (drag one into the viewport or onto a Mesh field).
- **Prefabs:** a prefab is an entity with its children saved as `<name>.prefab.json` (the same entity-list format copy / paste uses, with the root at position 0). Create one by dragging an entity from the hierarchy into the asset browser, or with Create Prefab (hierarchy context menu, Entity menu, command palette); the entity becomes an instance of it. Instances have a blue name with a prefab icon in the hierarchy and a prefab header in the inspector: **Select** shows the file, **Apply** (Apply All) writes the instance to the file and updates every other instance in the scene, **Revert** (Revert All) drops all of the instance's overrides and added entities, **Unpack** removes the link. Ctrl+Shift+A (Place Prefab or Model) searches the project's prefabs and models and places one. Everything is one undo step (the file itself is not rolled back). A prefab placed inside another prefab is stored flattened. The link is the `PrefabInstance` component (`Source`: the file's path in the project; `Parts`: which entities come from the file, by child-index path; `Overrides`), saved with the scene; games can ignore it.
- **Prefab overrides (as in Unity):** an instance owns its root's Transform, Name and place in the hierarchy. Any other value that differs from the prefab file is an override, per entity and per component field, however it was changed (inspector, gizmo, script, remote control): the inspector shows it with a bold label and a blue bar at its left edge, and the component header gets the bar too. Right-click an overridden field for **Revert to Prefab** / **Apply to Prefab** (apply writes just that value to the file; the other instances update and keep their own overrides). A component added to or removed from an entity of the instance is an override of the whole component (right-click its header). Entities created under an instance are **added objects**: a green plus in the hierarchy, and Apply / Revert in the inspector and the hierarchy's context menu. The header's **N overrides** pill opens the list of all of them, each with Revert and Apply, plus Revert All and Apply All. When a scene is opened, or another instance is applied, instances are refreshed from their files and keep their overrides and added objects; entities keep their ids, so references to them stay valid. Overrides are found by comparing the instance with the file (cached per change), and recorded in `PrefabInstance` with every undo step and save. Not tracked: deleting an entity of the prefab from an instance (it comes back on the next refresh) and reordering the prefab's entities inside an instance; edit a prefab file outside the editor only while no scene that uses it is open (changes made then would look like overrides of the open scene's instances).
- **Thumbnails** are made a few per frame in an offscreen pass of their own (`Renderer::renderPreview`: the model or prefab scaled to fit, a fixed three-quarter camera, neutral studio lighting, transparent background), so browsing never stalls or disturbs the viewport. They are cached in `<project>/.thumbs/` by path, modification time and size; delete the folder to rebuild them.
- **Console (Ctrl+Shift+C, View > Console):** every log line of the engine, the editor and the game (spdlog, any thread; the last 5000), with its time, level, source (Editor, the engine folder such as Scene or Render, Script for Luau scripts with their `file:line` as a link, Game, or the logger's name) and file and line (`SD_INFO` and friends record where they were called). Toggles with counts for messages, warnings and errors; a search box (Ctrl+F) over the message, source and file; **Collapse** shows a repeated message once with how many times it was logged; **Clear on Play** (saved in the preferences); Clear (Ctrl+L). The list follows new lines while it is scrolled to the bottom; scroll up and it stays put, with a "N new" button to jump back. Click, Ctrl+click and Shift+click select lines, Up / Down move, Ctrl+C copies them (`[time] [level] source: message`; right-click for Copy Message Only and Select All); the pane below shows the selected message in full (several lines, selectable text). The status bar shows the warning and error counts; click them to open the Console. Commands: `window.console`, `console.clear`, `console.collapse`, `console.clearOnPlay`.
- **Scripts (Luau):** the Script component's inspector picks the script from the project's `.luau` files (or drop one from the Assets panel on it), lists the functions the file defines and, while playing, whether its instance runs or was stopped by an error. **New Script** (the file icon) writes `scripts/<Name>.luau` from a template (a table with `start` / `fixedUpdate` / `update` / `onContact` / `destroy` stubs and what each is for) and assigns it to every selected Script (one undo step); **Open** opens it in the external editor. Preferences > Editor > Script editor is the command that opens a file, with `{file}` and `{line}` replaced (`code -g {file}:{line}`, `subl {file}:{line}`; empty = the system's default app). In the Assets panel scripts are their own kind (a Scripts chip): double-click opens one, right-click has Check for Errors, and New > New Script makes one in the current folder. Script messages show in the Console with the source **Script**; an error's `file:line` is a link (also double-click the row, or Open in the details pane) that opens the script at that line. In edit mode, saving a script the scene uses checks it at once (compiled and run in a scratch sandbox: errors go to the Console, the result to a toast); while playing, the engine's hot reload shows a toast too. The engine exposes no per-script properties, so there is no property list: keep values on `self` (set in `start`).
- **Animation preview:** select an entity with a skinned model (a ModelRenderer with a glTF armature) and its clips are listed in the Animator inspector (or the ModelRenderer's, with Add Animator, when it has none) and in a panel in the viewport's bottom-right corner: click a clip to play it in edit mode, with pause, back to start, stop, loop, a speed (negative plays backwards) and a timeline to scrub (with the time and frame). The preview is editor-only: its pose is swapped into the entity just for the editor's draw, so the Animator's own values and the scene file never change; it ends on Play, when the entity is deselected or deleted, and with Stop. The Animator's **Clip** and **Loop** (what the game starts with) are edited above it and saved. Gizmos > Bones draws the skeleton of the selected skinned models in the pose shown.
- **Timeline (View > Timeline, `window.timeline`; File > New Timeline):** edits cutscene timelines (`.timeline.json`, see [Cutscenes](#cutscenes)), docked with the Console. The toolbar has New / Open / Save (Ctrl+S while the window has focus; an unsaved file shows `*`), the transport (start, play / pause with **Space**, end, loop), the playhead in seconds and frames, the timeline's length and frame rate, frame **snapping** (Shift while dragging moves freely), **Preview** and **Camera** toggles and Fit. Below, one row per track: the header (type icon and colour, label, mute and lock; a warning colour when its target is not in the scene) and the track's keys (diamonds, squares for Step keys, joined by a line), clips (bars with their name, fades and blends drawn as ramps, loop icon) or events (flags with the function name) on a time axis with a ruler: click or drag the ruler to scrub (Left / Right step a frame, Home / End), Ctrl+wheel zooms around the mouse, Shift+wheel or middle-drag pans. **+ Track** adds a Transform, Animation, Audio, Camera, Event or Activation track, bound to the selected entity. Double-click a row (or right-click > Add ... Here) to add a key, clip or event there: a key takes the target's current transform, an Animation clip the model's first clip and its length, an Audio clip the sound's length; drop a sound from the Assets panel on an Audio row for a clip of it. Drag keys, events and clip bodies to move them, a clip's edges to trim it (trimming an animation clip's start keeps its frames in place by moving its offset); right-click a key for its interpolation, Set from Target and Delete, a clip for Duplicate, Match Length to Source and Delete, a header for rename, retarget to the selection, duplicate, move up / down, mute, lock and delete (or drag headers to reorder). **K** (or the details pane's Key at Playhead, `timeline.addKey`) keys the selected entity's transform at the playhead, on its Transform track (made if it has none); the same frame replaces the key. The **details pane** on the right edits what is selected: a track's name, target (a searchable list of the scene's names, or Use Selected Entity), bus and 3D for audio; a key's time, position, rotation, scale and interpolation, with Set from Target and Apply to Target (moves the entity to the key, as a scene undo step); a clip's animation clip (from the target's model), sound (from the project, or dropped from Assets) or camera entity, start, length, speed, offset, loop, volume, pitch, fades, field of view and blend; an event's time, function and argument; with nothing selected, the timeline's notes. The file has its own undo history (Ctrl+Z / Ctrl+Y, Del, Ctrl+D act on it while the window has focus). **Preview:** in edit mode the viewport shows the pose at the playhead (transforms, animation clips with their blends, activation), swapped into the entities just for the editor's draw like the animation preview, so the scene and its undo history never change; to key a pose, move the entity (the gizmo works on its scene pose) and press K. **Camera** (`timeline.cameraView`) looks through the Camera track's shot at the playhead, blends included. Playing the preview plays its Audio clips through the mixer; events never fire in edit mode. While the game runs, the playhead follows the `CutscenePlayer` that plays the open file (read-only). The CutscenePlayer inspector has **Open in Timeline** (or **New Timeline** when it has none; drop a `.timeline.json` on it to assign one) and, while playing, Play / Stop and its time. In the Assets panel double-click a `.timeline.json` to open it; New > New Timeline makes one in the current folder.
- **UI Editor (File > New UI, View > UI Editor, `window.uiEditor`):** edits game UI documents (`.ui.json`, see [UI documents](#ui)) in a tab beside the viewport; **Shift+Space** (or the toolbar's expand button, `ui.maximize`) spreads it over the whole dock space. Several documents open as tabs, each with its own undo history (Ctrl+Z / Ctrl+Y, Ctrl+S, Ctrl+D, Ctrl+C / Ctrl+V and Delete act on the UI Editor while it has focus) and an unsaved dot. The **canvas** renders the document with the game's own UI renderer (`Renderer::renderUi`) at a screen size from the toolbar (1920x1080, 1280x720, 2560x1440, 1080x1920 portrait, 2400x1080 phone, 1024x768 or custom; the swap button turns it), scaled by the document's reference resolution and match like the game. Wheel zooms around the cursor, middle mouse or Space+drag pans, Ctrl+0 fits, Ctrl+1 is 100%; toggles for a pixel grid, snapping, safe-area guides (title safe 90%, action safe 95%), node outlines and the background colour behind the UI. **Widgets:** click one in the palette (panel, label, button, image, toggle, slider, progress bar, text input, dropdown, scroll view, column, row, container) to add it to the selected container, or drag it onto the canvas (dropped where it lands) or onto a hierarchy row. In the root, or in a container whose children are all anchored, new widgets are anchored; inside a layout container they join the flow. **Canvas editing:** click selects (Ctrl / Shift adds), drag moves an anchored node or reorders a flow node among its siblings (an insertion line shows where), the eight handles resize (Shift keeps the aspect), arrows nudge by 1 (Shift: 10). Moves and resizes snap to the parent's edges and centre, the siblings' edges and centres and the grid, with magenta guide lines (Alt moves freely); a size readout follows the drag, and the selected node shows its anchor point and pivot. **Hierarchy:** the node tree with type icons, text hints, a pin for anchored nodes and an eye to hide; drag rows to reparent or reorder (before / inside / after), F2 or double-click renames, right-click for add child, duplicate, copy / paste, move up / down, select parent and delete. **Inspector:** the node's name, then **Rect** with a Unity-style **anchor preset grid** (top / middle / bottom / stretch x left / center / right / stretch; Shift+click also moves the node to the anchor), anchor, pivot, offset, width / height with their unit (auto, px, %, fill), min / max and margin, or "Put in Layout Flow" / "Anchor It"; **Layout** of the children (direction, align, justify, gap, padding, wrap); **Text** (rich-text tags listed) with font size, bold, alignment, colour, wrap; the widget's own values (image texture by path or dropped from Assets, tint, UVs, 9-slice; toggle state; slider range, step and value; progress; placeholder; dropdown options); **Style** per state (all states at once, or normal / hover / pressed / focused / disabled: background, border, text and accent colours, border width, scale, offset), corner radius, shadow, transition time, 9-slice image, Reset to Theme; and **Behaviour** (visible, enabled, focusable, modal, blocks input, tooltip). With several nodes selected an edit applies to all of them; a drag in a field or on the canvas is one undo step. With nothing selected the inspector shows the document: its reference resolution and match. **Preview** (`ui.preview`) makes the canvas the running UI: hover, press, drag sliders, type, move focus with the keys; clicks and changes are reported in the corner; Stop puts the document back as it was. **Show in Play** (`ui.showInPlay`) puts the document over the game in the running scene's `ui()` while playing (edits update it live; the viewport comes forward on Play). In the Assets panel `.ui.json` files are their own kind (a UI chip, a rendered thumbnail of the document); double-click opens one, New > New UI makes one in the current folder. The example project has `ui/pause_menu.ui.json` (title, buttons, a volume slider, a toggle) and `ui/hud.ui.json`.
- **Material editor:** a MeshRenderer's material is one group in the inspector: a live preview sphere (rendered with `Renderer::renderPreview`, cached and re-rendered at most ten times a second while values change), base colour, metallic and roughness (with Matte / Plastic / Metal / Mirror presets), emission (colour and intensity) and the texture maps (albedo, normal, metal / rough, occlusion, emissive) with thumbnails: click a slot to pick one of the project's images, drop an image from the Assets panel on it, or clear it. Every edit applies to all selected renderers, a drag is one undo step, and prefab overrides are marked on the group (right-click its name to revert or apply). Texture maps are saved in the scene by path (`"Albedo Map": "textures/bricks.png"`). Each MeshRenderer has its own material (the engine has no shared material asset): **Save as Asset** writes the values to `materials/<name>.material.json`, and applying an asset (the Apply Asset list, dropping it on the preview, or double-clicking it in the Assets panel with renderers selected) copies its values in, as one undo step; it is not a link. Material assets have sphere thumbnails, a Materials chip, and New > New Material. A ModelRenderer lists its model's materials (read-only: they come from the glTF file; Tint multiplies them).
- **Particle effects:** a ParticleEmitter's colour keys are edited as a **gradient**: a bar over a checkerboard (so alpha shows) with a marker per key. Click the bar to add a key (up to 4), drag a marker to move it (drag it well below the bar, or right-click it, to remove it), double-click it for a colour and alpha picker; the row below edits the selected key's colour and time. Its size keys are a **curve**: a small plot over the particle's life with draggable keys (right-click removes one, Ctrl snaps the value) whose value range fits the keys; click the plot for a larger editor with key fields and presets (Constant, Grow, Shrink, Pop, Swell). Both write the emitter's fixed `Color N` / `Color N Time` / `Size N` fields (kept sorted by time), so scene files, multi-select (an edit sets every selected emitter; "(differs)" marks a mismatch) and prefab overrides (bold name and blue bar; right-click the name to revert or apply) work as for any field, and a drag is one undo step. Games can do the same for their own components with `registerFieldGroupWidget`.
- **Particle preview in edit mode:** selecting an emitter (or a parent of emitters) shows a panel in the viewport's bottom-right corner: **Simulate** (Alt+S) runs the selected emitters without entering Play, with pause, restart (Alt+R), stop, a speed multiplier, the time and the particle count; finished one-shot effects start again so a burst can be watched over and over. Only the selection simulates, nothing is saved, and the particles go when the preview stops or the selection moves on. Emitters show a flame icon in their particles' colour (click it to select the emitter, even one on a mesh) and the selected one its spawn shape and direction (Gizmos > Particle Emitters). The stats overlay counts particles.
- **Physics debug draw (Alt+C, Gizmos > Physics Debug Draw, `view.physicsDebug`):** collision shapes as wireframes (grey static, green dynamic, yellow kinematic, purple sensor) and joints (orange anchors, cyan axes). In edit mode they are drawn from the components; while playing the game's own physics draws them. Editor view only, saved in the preferences. A selected entity's PhysicsJoint always shows its anchor, axis, limits (slider range, cone) and a dashed line to what it is attached to (Gizmos > Joints).
- **Audio Mixer (Ctrl+Shift+M, View > Audio > Audio Mixer, `window.audioMixer`):** a strip per bus (Master, Music, Ambience, Sfx, Voice) with a dB fader (-60 to +6 dB; double-click for 0 dB), Mute and Solo, and a live meter (RMS bar with green / yellow / red zones, a decaying peak line, a 0 dB mark, peak readout below). The header shows the voice count (real / virtual) and whether the limiter is working. Bus volumes apply at once, in edit mode and while playing; with **Save to project** (a preference) they are written to `project.json` (`"audio": {"busVolumes": ...}`) and applied by `applyProjectSettings`, otherwise Revert puts them back. Mute and Solo are editor-only. Edit mode is silent: AudioSources only play on Play.
- **Sound preview:** sounds (`.wav`, `.ogg`) have waveform thumbnails in the Assets panel; hover a tile for a play button (a stop button with a progress ring while it plays), or double-click. The AudioSource inspector has **Preview / Stop** (2D, through the source's bus, volume, pitch and loop), the sound's duration, channels and sample rate, and a waveform strip with the playhead. Drop a sound from the Assets panel onto the Sound field. `audio.stopPreview` stops any preview.
- **Audio gizmos (Gizmos > Audio, `view.audioGizmos`):** speaker icons for AudioSources (click to select), listener and reverb-zone icons; the selected source shows its min and max distance spheres, a selected ReverbZone its box or sphere and the blend distance around it.
- **Navigation (Ctrl+Shift+N, View > Navigation, `window.navigation`):** bake settings (agent radius / height / climb / slope, voxel size, tile size, region sizes, which geometry: static bodies, `NavMeshSource` meshes, and by default every visible static mesh), **Bake** (`nav.bake`) in the background with a progress bar and Cancel (the build is time-sliced, a few milliseconds per frame, and the old navmesh stays usable until it finishes), **Clear** (`nav.clear`). The navmesh is saved next to the scene (`scenes/level.navmesh` for `scenes/level.scene.json`; after the first save for a new scene), loaded with it and carried into Play. Gizmos > Navmesh (`view.navmesh`) draws it as translucent blue polygons with their edges. **Test Path** (`nav.testPath`): click to place the start, click again (or Shift+click) for the end; the path is drawn with its corner count and length, red when only a partial path exists. Esc clears it.
- **Terrain (Entity > Terrain, View > Terrain, `entity.create.terrain`, `terrain.tool`):** Create Terrain adds a flat 128 m terrain with four material layers. The mountain button in the viewport toolbar (or a brush button in the Terrain panel) turns the **terrain tool** on: the left mouse button then paints on the terrain under the cursor instead of selecting, with a circle on the ground showing the brush (the inner circle is where the falloff starts). Brushes: **Raise**, **Lower** (Shift swaps the two), **Smooth**, **Flatten** (to the height where the stroke starts; Ctrl+click picks a fixed height), **Noise**, **Paint** (the layer selected in the panel), **Foliage** (scatters the selected foliage layer where its slope / height / material rules allow) and **Erase** foliage. `[` and `]` or Ctrl+wheel change the radius, Shift+wheel the strength, Esc leaves the tool; the plain wheel, right mouse and Alt+drag still move the camera. Each stroke is **one undo step** in the normal history (the touched region is kept before and after, so undo is cheap even on a large terrain). The **Terrain panel** has the brush settings, the material layers (albedo and normal texture pickers with the built-in procedural textures and the project's images, or drop an image from Assets; tint, tiling, roughness, height blend), the foliage layers (mesh, density, scale, slope and height range, allowed materials, cull distance, wind, tree colliders; Scatter Everywhere / Clear), **Import Heightmap** (PNG, 16 or 8 bit, any size) and Generate / Paint by Slope / Erode. Saving the scene writes each terrain's sidecar file (`terrain/<scene>.terrain` unless the component's Path says otherwise); Play uses a copy of the unsaved heights. `editor --terrain-demo` opens with a generated terrain and the tool on.
- **Liquids (Entity > Fluid / Water Volume / Fluid Emitter / Fluid Drain, `entity.create.fluid`, `.water`, `.fluidEmitter`, `.fluidDrain`):** each makes a ready entity where the camera looks: a cubic metre of water held by an invisible bounds box, a 20 m water volume, a tap (tied to the selected Fluid) or a drain. The Fluid inspector has a **Preset** row (water, oil, honey, slime, lava, milk, mud, blood: it changes how the liquid moves and looks and keeps its fill, bounds and limits) and shows the particle count and litres, with a warning when the fill box holds more than Max Particles. In Edit mode a Fluid shows its **initial fill** exactly as it will start, and water volumes keep their waves moving; the liquid itself runs in Play. The viewport draws an icon per Fluid, emitter, drain and water volume (click to select) and the selected ones' fill box, bounds, nozzle, drain box or water box (Gizmos > Fluids, `view.fluidGizmos`). `editor --fluid-demo` opens with a small example.
- **Lighting (Ctrl+Shift+L, View > Lighting, `window.lighting`):** the scene's lighting in one dockable window, every change one undo step (a drag is one step). **Presets** Day, Overcast, Dusk, Night and Interior (`lighting.preset.day`...) set sky, sun, ambient, fog, exposure and tonemapping in one step. **Environment** (sky, haze, background, ground and ambient colour and intensity), **Sun** (on / off, a compass to drag the sun around, azimuth and elevation, colour with a Kelvin picker, intensity, angular size, shadows, light shafts), **Fog**, **Exposure** (compensation, auto exposure and its range, tonemapper, bloom, white balance), **Shadows** (per scene: sun shadow distance and softness; the machine's shadow quality is shown below them), **Probes** and **Lights** (each light with its colour, on / off and **Solo** (`lighting.solo`), plus All On / All Off). Light colours in the inspector have a Kelvin button (1000-12000 K, with common presets). Entity > Spot Light / Reflection Probe / Light Probe Volume create them.
- **Light gizmos:** the selected point light shows its range sphere with a radius handle (drag it outward / inward), a spot light its cone with a radius handle at the tip and an angle handle on the rim, and both an intensity handle (the diamond on a stem below the light: longer is brighter). A readout follows the drag; each drag is one undo step. Light icons take the light's colour (dimmed when off).
- **Reflection probes and baking:** a **Reflection Probe** (`ReflectionProbe` component) is a box (size, blend distance, intensity, capture offset, box projection) with handles on its faces; a **Light Probe Volume** (`LightProbeVolume`) is a box with a grid of probes (counts per axis). Both turn with their entity: the box, its face handles (they drag along the box's own axes), the blend box, the volume's probe grid and the capture offset follow the rotation, and the selected box shows its axes. A scene can have any number of volumes. **Bake Lighting** (`lighting.bake`, in the Lighting window and the probe inspectors) captures every reflection probe into a prefiltered cube map (128 px by default; roughness in the mip chain) and every probe of every volume into L2 spherical harmonics, one capture per frame, so the editor keeps running, with a progress bar, the time left and **Cancel** (`lighting.cancel`). **Bake Selected** (`lighting.bakeSelected`, also **Bake This** in the probe inspectors and the probe list's right-click menu) re-captures only the selected probes and volumes and keeps the rest of the bake (reflection probes keep the size already baked). Before a bake the window shows its captures and an estimate of its time (measured from the last captures, scaled by resolution; a first guess from the frame time before any). A bake never touches the lighting in use until it is done: Cancel (or Play, or switching scenes) leaves the previous bake as it was, and the file is written to a temporary file and renamed, so it is never half-written; probes deleted while baking are left out, and a capture that answers another request is never taken. The result is saved next to the scene (`scenes/level.lighting` for `scenes/level.scene.json`, after the first save of a new scene), loaded with it, carried into Play and used by games (see [Baked lighting](#baked-lighting)). **Clear** (`lighting.clear`, the bin button) deletes it. The probe list shows what each holds (cube size, grid counts) and marks it baked, unbaked, stale (moved, turned or resized since the bake), or, during a bake, baking / captured. Gizmos > Probes (`view.probes`) shows the probe boxes, a chrome sphere at each reflection probe and a small sphere per volume probe, lit by what was baked.
- **Lighting debug views (Shading > Lighting):** **Light Complexity** colours each pixel by how many lights reach it (blue few, through green and yellow, to red for 8+); **Probe Influence** colours surfaces by the baked reflection probe they use (fading over the blend distance), tinted teal where a light probe volume applies, grey where only the sky / camera probe does.
- **Snapping:** the snap popover (the caret next to the magnet) has the move / rotate / scale increments, or **separate move increments per axis** (`gizmo.snapPerAxis`). **Snap Selection to Grid** (Ctrl+Shift+G, Edit menu, `edit.snapToGrid`) rounds the selection's positions to those increments as one undo step. **Vertex snap:** hold V while dragging the move gizmo: the selection's vertex nearest the cursor (an orange square) jumps onto the vertex under the cursor (a green circle) of any other entity. Vertices come from the CPU copy of meshes in the MeshLibrary (the built-in meshes and loaded ones); models and meshes without one use the corners of their bounds, and empties their pivot.
- **Scene:** which game scene runs on Play, the environment (colours, fog) and the game camera.
- **Play (F5 or Alt+P; F6 pause, F7 step, Shift+F5 stop):** copies the scene into the game's registered scene class and runs it in the viewport (click it to give the game the keyboard). Stop throws away everything that happened while playing; the editor's chrome is tinted and the viewport framed in the play-mode colour while playing (amber while paused; colour in Preferences). Esc in a game ends Play instead of closing the editor. The toolbar has Play / Stop, **Play from Here**, Pause, Step and the game speed:
  - **Play from Here (Ctrl+F5, `play.fromHere`):** the game camera starts at the editor camera, and the scene's `PlayerStart` (if it has one) is moved onto the ground under it, facing the same way, before the game's `onEnter`, so games that spawn the player at the PlayerStart start there (the example game does). Without a PlayerStart only the camera moves (a toast says so). The edit scene is not changed.
  - **Step (F7)** runs exactly one fixed step and pauses; the status bar and the viewport show the **frame counter** (fixed steps since Play) and the game time.
  - **Game speed:** the `1x` button next to Step (or Play > Game Speed, Alt+, slower, Alt+. faster, Alt+/ normal) sets the time scale of the running game, 0.05x to 4x (`Application::setTimeScale`: fixed steps, updates, animation, particles and scene tweens; audio and the editor keep real time). Kept between plays.
  - **Keep Changes:** while playing, right-click entities in the hierarchy (or Play > Keep Changes of Selection on Stop, `play.keepChanges`) to mark them (a pin in the hierarchy). When Play stops, the component values they have then are copied into the edit scene as one undo step ("Keep Play Mode Changes"); everything else is thrown away as usual. The hierarchy itself (parents) is left as it is, and entities created while playing can't be kept.
- **Profiler (Ctrl+Alt+P, View > Profiler, `window.profiler`):** a graph of the last 300 frames' CPU time (16.7 / 33.3 ms guides; hover for a frame's time) and, for the selected frame, a tree of its `SD_PROFILE_SCOPE` zones with total ms, self ms, % of the frame and call count (same-named siblings merged). Click a bar (or Left / Right) to inspect a frame; that pauses recording, Record resumes (`profiler.pause`), Clear empties it. Works in edit mode (the editor's own panels are scopes) and while playing (the game's fixed steps, update and render). Recording only runs while the panel is open. The graph has a second line, the GPU time of each frame (the **GPU** checkbox hides it; frames not measured leave a gap), and next to the scope tree (or in a **GPU passes** tab when the panel is narrow) a table of the selected frame's render passes: Upload, Shadows, Sun shadows, Reflection probe, Prepass, SSAO, Lighting, Transparent, Fog, TAA, Camera effects, Bloom, Exposure, Tonemap, Lines + overlay and UI + present, each with its GPU ms, share of the frame's GPU time and the CPU time spent recording it. See [GPU timing](#gpu-timing) for how it is measured.
- **History (Ctrl+H, Edit > History, View > History, `window.history`):** a dockable list of the undo steps, by label: the current step is highlighted, steps that can be redone are dimmed, and the state saved on disk has a "saved" mark. Click a step to undo or redo to it in one go. Frozen while playing.
- **Project Settings (File > Project Settings, Ctrl+Shift+,, `window.projectSettings`):** per-project settings, separate from the per-user Preferences, saved to `<project>/project.json` a moment after each change (the engine's `sd::ProjectSettings`; not part of scene undo). **General:** name and startup scene. **Input:** named actions bound to keys, mouse buttons and gamepad buttons; **+** opens "press to bind" (press a key or gamepad button, click in the box for a mouse button, Esc cancels), click a binding to remove it. **Tags:** the project's tag list (rename, reorder, remove, add; with how many entities of the open scene use each). **Physics:** gravity, the fixed rate, names for the eight layer bits and a layer collision matrix (which layers can collide at all, on top of each body's own masks). **Rendering:** the render settings a built game starts with. Changes apply to the editor's app at once (the next Play uses them). The example project's `project.json` defines `move_forward` / `move_back` / `move_left` / `move_right` / `interact`; the example game moves the Player through them.
- **Build (File > Build..., Ctrl+Shift+B; Ctrl+B builds right away):** pick a target (the CMake build folder's executables; games first), a configuration and an output folder (default `<source>/dist/<target>-<config>`). Build runs `cmake --build` in a background process (SDL's process API on a worker thread; the editor keeps running) and streams its output into the dialog, with a progress bar from Ninja's `[n/m]`, and into the Console (source "Build"); Cancel kills it; a toast reports success or failure. On a single-config generator another configuration builds in a sibling folder (`build-release`...), configured the first time. Then the executable, `shaders/` (and `fonts/` for the editor) and `assets/` (the build's own assets, plus the project's scenes, data and `project.json` unless turned off) are copied into the output folder, which is then a standalone game: **Open Output Folder** and **Run** use it. Games load the shipped `project.json` with `app.loadProjectSettings(sd::assets::root())` (the sandbox does).
- **Command palette (Ctrl+Shift+P):** fuzzy search over every editor command. **Ctrl+P** goes to an entity (selects and frames it) or opens a scene; **Ctrl+O** lists the project's scenes; **Ctrl+Shift+A** lists prefabs and models to place. Help > Keyboard Shortcuts (F1) lists everything.
- **Preferences (Edit > Preferences, Ctrl+,):** dark / light theme, accent colour, UI scale, play-mode tint (chrome and viewport frame), autosave interval (a `<scene>.autosave.json` backup next to the scene, never the scene itself), the script editor command and the default fly speed. Saved with the recent scenes in `editor_prefs.json` next to `editor_layout.ini`.
- Ctrl+S save, Ctrl+Shift+S save as, Ctrl+N new, Ctrl+Z / Ctrl+Y undo and redo, Ctrl+D duplicate, Ctrl+G group under a new parent, Ctrl+C / Ctrl+V copy and paste, Delete, F focus, Ctrl+A select all, Esc deselect. They act on everything selected.
- Commands are registered in `ed.commands()` (id, label, icon, shortcut, action), so a game can add its own to the command palette: `ed.commands().add({.id = "game.bake", .label = "Bake", .run = [](sd::editor::Editor& ed) { ... }}); ed.runCommand("game.bake");`
- UI fonts: [Inter](https://github.com/rsms/inter) and [Font Awesome 6 Free](https://fontawesome.com) Solid icons (both SIL OFL 1.1, in `editor/fonts` with their licences; icon names from [IconFontCppHeaders](https://github.com/juliettef/IconFontCppHeaders), zlib). Without them the editor falls back to ImGui's built-in font.

### Claude in the editor (MCP)

`tools/mcp/standard_mcp` connects Claude Code or Claude Desktop to a running editor, so Claude can inspect and edit the scene, play it, take screenshots, build and run tests. Install it with `powershell -ExecutionPolicy Bypass -File tools\mcp\install.ps1`; see [tools/mcp/README.md](tools/mcp/README.md).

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

Field types: bool, int, float, std::string, vec2/3/4, quat, Entity, MeshRef, enums (with names), std::vector<std::string>; hints for colours, angles, ranges and tooltips. Without the editor, a game loads a scene with `sd::loadSceneFile(sd::assets::path("scenes/level.scene.json"), world(), &settings, {.meshes = &app().renderer().meshes()})` and finds its entities by name or component in `onEnter`. Give the context `.loadModel` and `.loadTexture` (e.g. `[&](const std::string& p, bool srgb) { return app().renderer().loadTexture(p, srgb); }`) to load ModelRenderer models and MeshRenderer texture maps; without them they are kept by path only when saving. `editor/app/main.cpp` is a complete example.
## Model viewer

Looks at a game's models as the engine draws them, painted storybook look included, and plays their animations.

```powershell
cmake --build --preset windows-release --target model_viewer
.\build\windows\bin\RelWithDebInfo\model_viewer.exe
```

(Linux: `./build/release/bin/model_viewer`.) The list at the top left offers every game in `games/` that has an `assets` folder, plus the sandbox's and the editor's models; the folder button opens any other folder, and a folder or a `.glb` / `.gltf` can be dropped on the window. It opens where it was left. Models with animations show a running figure and how many clips they have; **Animated only** hides the rest.

- **View:** drag to turn, right- or middle-drag to move, wheel to zoom, F (or a double-click) to frame, T for a turntable, Up / Down for the next model.
- **Animations:** click a clip to play it. Space plays and pauses, Left / Right step one frame (1/30 s), `[` / `]` change clip, L toggles Loop, and the timeline can be dragged. Speed goes below zero to play backwards; Blend is how long one clip takes to fade into the next.
- **Look:** Painted uses Hollow Orchard's light and post-processing for a season and time of day (`tools/model_viewer/src/Looks.cpp`, kept in step with the game by hand); Studio is neutral light without paint (P switches). Below them: colours only, normals, roughness, light on clay, wireframe.
- **Show:** ground, grid (G), bones (B, with joint names under the mouse) and a 1.7 m person for scale, next to the model's size, triangles, textures and joints.

A model that is exported again while it is on screen is reloaded in place. `--folder DIR --model NAME --clip NAME --time S` open it on something in particular, and with the engine's `--frames N --capture file.png` save a picture of it; `src/main.cpp` lists all options. `--self-test` (ctest `gameplay: model-viewer`) checks loading and playback.

## Tuning panel

Sliders over a running game, for finding the values that feel right. `tools/tuning_panel` is an `AppLayer`, like the editor; Hollow Orchard has it for movement, view, hand, focus, light, paint and quality. Any struct described with `ComponentBuilder` can be a section, and so can the engine's `PostProcess`, `Environment` and `RenderSettings` (`scene/SettingsReflection.h`).

```cpp
cfg.srgbSwapchain = false; // before the Application is made: the panel draws straight to the swapchain

auto panel = std::make_unique<sd::TuningPanel>(sd::TuningPanel::Config{.file = prefPath + "tuning.json"});
panel->add({.name = "Movement", .info = &moveInfo(), .object = [&] { return &g_move; }, .open = true});
panel->add({.name = "Look", .info = &sd::postProcessInfo(), .object = [&] { return &scene->environment.post; }, .except = {"Exposure"}});
app.attachLayer(std::move(panel));
```

`only` picks the fields to show and their order; `except` leaves some out, such as those the game writes every frame. The game has to read the values as it runs, not once at the start. The panel uses the editor's ImGui, so it is only built with `SD_BUILD_EDITOR`: link `Standard::TuningPanel` inside `if(TARGET Standard::TuningPanel)`, as `games/hollow_orchard/CMakeLists.txt` does.

- **Keys:** F1 (`Config::key`) opens the panel and frees the mouse. Click the game to play with the panel still up, F1 to go back to the sliders, F1 or Esc there to close it. Ctrl+click a slider to type a value.
- **Saved:** only the values that differ from the game's own, as JSON in `Config::file`, just after each change. They are put back at the next start. Without a file nothing is kept.
- **Making them the defaults:** **Copy changes** puts the same JSON on the clipboard. Write those numbers into the code, then press **Reset all**: until then the file still wins over the code.

`ctest -R tuning-panel` (with `SD_RENDER_TESTS`) drives it with key and mouse events.

## Tests

Unit tests use doctest; every `tests/test_*.cpp` is picked up automatically (re-run configure after adding a file). Each `TEST_CASE` is its own CTest entry, labelled `unit` plus its `TEST_SUITE` name.

```bash
ctest --preset ninja-debug -L unit              # all unit tests
ctest --preset ninja-debug -R "unit: .*camera"  # by name
```

**Sanitizers.** `cmake --preset ninja-asan && cmake --build --preset ninja-asan && ctest --preset ninja-asan` builds everything with Clang AddressSanitizer + UndefinedBehaviorSanitizer (`SD_SANITIZE=address,undefined`; on MSVC pass `-DSD_SANITIZE=address`).

**Render tests.** `SD_RENDER_TESTS=ON` (the `ninja-render` preset) adds tests that run the sandbox's scenes for a fixed number of frames, capture the last frame and compare it with `tests/render/golden/*.png` (small per-pixel tolerance). The goldens are rendered by Mesa lavapipe (software Vulkan), as in CI:

```bash
SD_GPU_DRIVER=vulkan xvfb-run -a -s "-screen 0 1600x1000x24" ctest --preset ninja-render -L render
```

Captures and red-highlighted diffs go to `build/render/render_out/`. After an intended visual change, look at the captures and accept them with `SD_BLESS=1` in front of the same command, then commit the new goldens.

**Gameplay self-tests.** A game or tool with a scripted self-test mode registers it with `sd_add_selftest(<name> TARGET <app> ARGS <flags>)` (from `cmake/Testing.cmake`); it becomes the CTest entry `gameplay: <name>` and passes when the app exits 0. The editor's `--self-test` is registered this way. Like the render tests they need `SD_RENDER_TESTS=ON`: `ctest --preset ninja-render -L gameplay` under the same `xvfb-run` line.

**Benchmarks.** `bench/` holds CPU benchmarks for engine systems (ECS, collision queries, the first-person controller, liquids, tweens, text layout, mesh generation, glTF parsing). Build `engine_bench` in Release and run `./build/release/bin/engine_bench` (`--filter world`, `--json out.json`). Add one with `BENCH("area/what") { for (std::uint64_t i = 0; i < state.iters; ++i) { ... } }` in `bench/bench_main.cpp`.

**CI** (`.github/workflows/ci.yml`) runs on every pull request and push to `main`: Windows MSVC Debug and RelWithDebInfo, Linux GCC Debug, Clang Release, Clang ASan+UBSan, render and gameplay tests on lavapipe, and the benchmarks (table on the run's summary page, JSON in the `benchmarks` artifact). The render job uploads its captures and diffs as the `render-captures` artifact. Pushes to `game/**` and `demo/**` branches run CI too.

## Profiling

Mark code with the macros from `core/Profile.h` (included by `Standard.h`):

```cpp
void fixedUpdate(float dt) override {
    SD_PROFILE_FUNCTION();                         // zone named after the function
    { SD_PROFILE_SCOPE("Enemy AI"); updateEnemies(dt); }
    SD_PROFILE_PLOT("Enemies", m_enemies.size());  // a value graph in Tracy
}
```

The engine already marks the main loop (events, fixed steps, scene update and render, `Renderer::endFrame` with its main passes and the swapchain wait), `World::render`, raycasts and overlap queries, and asset loading (glTF parsing, image decoding, texture uploads).

**Built-in timer.** Every scope also feeds `sd::ProfileStats`, which keeps per-frame totals for the last 120 frames. The F3 overlay lists the slowest scopes (average ms per frame; nested scopes overlap, so a parent includes its children). `ProfileStats::global().top(n)` gives the same numbers to your own UI.

**Frame recorder.** `sd::ProfileRecorder::global()` keeps the nested scopes of the last 300 frames (name, start, duration, depth, parent) for one thread: `setEnabled(true)` from that thread starts it (off by default, so scopes cost one branch), `SD_PROFILE_FRAME` closes each frame, and `frame(i)` / `latest()` read them back. The editor's Profiler panel draws it. Frames also carry the GPU time of their render passes (`Frame::gpuMs`, `gpuPasses`; `gpuMs < 0` when not measured): the renderer attaches them with `attachGpu(index, ...)` when they arrive, a frame or two late (`recordingIndex()` is the index the frame being recorded will get).

<a id="gpu-timing"></a>**GPU timing.** `renderer.setGpuTiming(true)` measures the GPU time of every render pass (off by default; the editor turns it on while the Profiler, the viewport stats or the Stats panel are shown). SDL3's GPU API (3.4) has no timestamp queries and doesn't expose the native command buffers, so the renderer (`render/GpuTimer.h`) records each pass into a command buffer of its own and submits it with a fence as soon as it is recorded; a waiter thread polls the fences in order and notes when each signals. A pass's time is `signal - max(submit, previous pass's signal)`: from when the GPU could start on it to when it finished. That is execution plus submission and wake-up latency (tens of microseconds on desktop drivers), so tiny passes read a little high; with a software rasteriser (lavapipe) the "GPU" shares the CPU and the numbers are rougher. The frame's GPU time is the sum of its passes (GPU busy time). Frames that read back from the GPU (PNG captures, lighting bake captures) are not split and not measured. The cost: about 17 submissions per frame instead of one, and the lighting pass is split in two render passes (opaque, transparent). `renderer.gpuFrameTiming()` is the newest measured frame (`gpuMs`, `spanMs` from first submission to last fence, `cpuMs` recording time, `passes`).

**Tracy.** For a full timeline, build with the Tracy client:

```bash
cmake --preset ninja-debug -DSD_PROFILE=ON      # Windows: cmake --preset windows -DSD_PROFILE=ON
cmake --build --preset ninja-debug
```

Download the Tracy GUI (`tracy-profiler`, version 0.15.0 to match the client) from the [Tracy releases](https://github.com/wolfpld/tracy/releases), start the game, and click *Connect* in Tracy (it finds games on the local network on its own). Collection only runs while the GUI is connected (`TRACY_ON_DEMAND`). With `SD_PROFILE=OFF` (the default) nothing from Tracy is compiled in.

## Hot reload

In Debug builds the engine watches the files of loaded assets and reloads them when they change on disk (checked about twice a second):

- textures from `Renderer::loadTexture` and models from `Renderer::loadModel` are rebuilt and swapped into the existing objects, so every `TextureRef` / `ModelRef` (and every `ModelRenderer` and `Animator`) shows the new version; a file that fails to load keeps the old one;
- Luau scripts (`Script` components) are recompiled and their instances restarted with their data kept; a script with an error keeps the old version running (see Scripting);
- your own files: `app().assetWatcher().watch("levels/cave.txt", [this] { reloadLevel(); });` (paths relative to the assets folder, or absolute). `watch` returns an id for `unwatch`.

Reloads run at the start of a frame and are logged at info level. Games read assets from the copy next to the executable (`build/.../bin/assets`), so edit that copy or point the game at its source folder with `assets::setRoot` (the editor already uses the project folder). Turn it on or off with `AppConfig::hotReload` (default: on in Debug, off in Release) or at runtime with `app().assetWatcher().setEnabled(...)`.

## Animation

A glTF file with a skin (a Blender armature export, say) loads as a skinned model: `Model::skeleton` holds its joints and `Model::animations` its clips. Give the entity an `Animator` next to its `ModelRenderer` to play them:

```cpp
void onEnter() override {
    ModelRef hero = app().renderer().loadModel("models/hero.glb");
    m_hero = world().create("Hero");
    world().add<ModelRenderer>(m_hero, ModelRenderer{hero});
    world().add<Animator>(m_hero, hero, "idle");            // loop "idle" from the start
}

void fixedUpdate(float dt) override {
    Animator& anim = world().get<Animator>(m_hero);
    if (startedMoving) anim.play("walk", 0.25f);            // cross-fade over 0.25 s, looping
    if (jumped) anim.play("jump", 0.1f, false);             // play once...
    if (anim.clip() == "jump" && anim.finished()) anim.play("idle", 0.3f);   // ...then go back
    anim.speed = running ? 1.6f : 1.0f;
}

void update(float dt) override {
    // Attach something to a joint: its world transform, in this frame's pose.
    world().get<Transform>(m_sword) = Transform::fromMatrix(jointWorldMatrix(world(), m_hero, "hand.R"));
}
```

- `play(clip, fadeSeconds, loop)` cross-fades from whatever is showing (the outgoing clip keeps playing during the fade; `fadeSeconds = 0` cuts) and returns false if the model has no clip of that name. `stop(fade)` returns to the rest pose. Also: `speed` (negative plays backwards), `paused`, `time()` / `setTime()`, `duration()`, `finished()`, `fading()` / `fadeWeight()`, `clipNames()`.
- The Application advances every `Animator` once per rendered frame with the real frame time, after the fixed steps and before `Scene::update` (the `Animation` profile scope), so `update` sees the pose that is about to be drawn. Give an entity you place on a joint the `NoInterpolation` tag.
- `World::render` draws skinned models with GPU skinning in every pass (shadows, prepass, lighting, reflection probe). A skinned model without an `Animator` stands in its rest pose. Skinned meshes are drawn one by one rather than instanced; static meshes are batched exactly as before. Drawing by hand: `renderer.drawSkinnedMesh(mesh, transform, material, animator.skinMatrices())`.
- Supported: up to four joints per vertex, translation / rotation / scale channels with LINEAR and STEP interpolation (CUBICSPLINE plays as linear, with a warning), several skins and non-joint nodes above the skeleton root. Not supported: morph targets, and node animation of meshes that are not skinned.
- The data is plain CPU code in `animation/Skeleton.h` if you need it directly: `AnimationClip::sample` fills a `Pose`, `blendPoses` mixes poses (two, or any number with normalised weights), and `computeJointMatrices` / `computeSkinMatrices` turn a pose into matrices.
- Hot reload works for skinned models too: an `Animator` finds its clips again by name after the file changes.

`tools/make_skinned_models.py` writes the sandbox's `models/figure.glb` (idle / walk / wave) and the test asset `tests/data/arm.glb`; it needs only the Python standard library.

## Cutscenes

A **timeline** is an authored cutscene: tracks laid out on one time axis, each driving one entity of the scene, which is named by its `Name` (as the gameplay actions do). Timelines are JSON files in the project (`cutscenes/intro.timeline.json`, extension `.timeline.json`) played by a `CutscenePlayer` component; the editor's Timeline window edits them (see Editor). `cinematic/Timeline.h` has the data and the sampling functions, `cinematic/Cutscene.h` the player.

```json
{
  "duration": 8,
  "frameRate": 30,
  "tracks": [
    {"type": "Transform", "target": "Crate", "keys": [
        {"time":0,"position":[-3,0.5,0]},
        {"time":2,"position":[-1.5,0.5,1.5],"rotation":[0,90,0],"interp":"EaseInOut"}
      ]},
    {"type": "Animation", "target": "Figure", "clips": [
        {"start":0,"duration":3,"name":"walk","loop":true},
        {"start":3,"duration":3,"name":"wave","blendIn":0.3}
      ]},
    {"type": "Camera", "clips": [
        {"start":0,"duration":4,"name":"Shot Wide","fov":55},
        {"start":4,"duration":4,"name":"Shot Close","fov":40,"blendIn":1.5}
      ]},
    {"type": "Event", "target": "Door", "events": [
        {"time":4.5,"function":"open","arg":"slow"}
      ]}
  ]
}
```

Every track has `type`, an optional `name` (its label; else the target's name), `target`, `muted` (skipped when playing) and `locked` (not editable in the editor). Keys, clips and events are kept sorted by time; a file is written with one of them per line so diffs stay readable. The track types:

| Track | Holds | Fields |
|---|---|---|
| `Transform` | `keys` | `time`, `position`, `rotation` (euler degrees), `scale`, `interp` toward the next key: `Smooth` (Catmull-Rom, the default: passes through each key without stopping), `Linear`, `EaseInOut` (slows into and out of both keys) or `Step` (holds until the next key). Held before the first and after the last key. Sets the target's local Transform without interpolation smear |
| `Animation` | `clips` | `name` (the target `Animator`'s clip), `speed`, `offset` (seconds into the clip at the start), `loop` (else held on its last frame), `blendIn` (cross-fade from what played before). Outside the clips the Animator is left alone; an entity with a skinned `ModelRenderer` but no `Animator` gets one |
| `Audio` | `clips` | `name` (WAV path), `volume`, `pitch`, `blendIn` / `blendOut` (fades). The track's `bus` (`master`, `music`, `ambience`, `sfx`, `voice`) and `spatial` (3D at the target, following it). A sound starts when the playhead enters its clip and stops at the clip's end; seeking into the middle of a clip does not start it |
| `Camera` | `clips` (shots) | `name` (the entity to look through: its world position and rotation), `fov` (degrees), `blendIn` (smooth blend of position, rotation and field of view from the shot before). No `target` |
| `Event` | `events` | `time`, `function`, `arg`: calls `function(self, arg)` on the target's Luau script, and the player's `onEvent` handler. A missing function is a warning |
| `Activation` | `clips` | The target is shown (`World::setActive`: renderers, light, colliders) while a clip covers the playhead and hidden outside them |

**CutscenePlayer** (Add Component > Cinematic): `Timeline` (the file), `Play On Start`, `Wrap` (at the end: `Once` stops, leaving what the tracks set last; `Loop` starts again; `Hold` stays on the last frame, camera included, until stopped), `Speed` (negative plays backwards without events or sounds), `Control Camera` (Camera tracks drive the scene camera) and `Play Audio`. The Application calls `updateCutscenes(world, dt, camera, audio, scripts)` for the active scene once per frame, **after** `Scene::update` and the scripts' `update` (so a playing cutscene's camera wins over the game's camera code) and before the scene's tweens. Events in `[previous time, time)` fire once each, including those exactly at the end; a seek or a pause fires none.

```cpp
Entity director = world().create("Intro");
CutscenePlayer& p = world().add<CutscenePlayer>(director);
p.timeline = "cutscenes/intro.timeline.json";
p.onEvent = [](const TimelineEvent& e, const TimelineTrack&) { if (e.function == "shake") shakeCamera(); };
p.play();                     // from the start, at the next update
p.pause(true); p.setTime(2.5f); p.stop();
bool busy = cutsceneActive(world()); // any player playing: ignore player input meanwhile
p.setData(std::make_shared<Timeline>(myTimeline)); // a timeline built in code
```

From Luau, the `cutscene` library: `cutscene.play(e)`, `cutscene.stop(e)`, `cutscene.pause(e, paused?)`, `cutscene.playing(e)`, `cutscene.time(e)`, `cutscene.setTime(e, seconds)`, `cutscene.duration(e)` (for an entity with a `CutscenePlayer`) and `cutscene.active()`. `TimelinePlayback` evaluates a timeline at any time without a player (the editor's preview uses it). The example project's `scenes/cutscene_demo.scene.json` plays `cutscenes/intro.timeline.json` on start: two camera shots with a blend, the figure walking and waving, a crate moved by keys, ambience and blips, a door opened by an event (`scripts/cutscene_door.luau`) and a ghost shown by an Activation track.

## Sandbox controls

WASD move, Z/X lantern radius, Space spawn bubbles (with a sound), T pop the player (tween), M fade music, C crossfade between two music loops, F1 free-fly camera (hold right mouse to look), F3 stats, Tab switch scene, 2 first-person walk room (WASD + mouse, Shift run, E use, L lock, F5 quicksave, F9 quickload, 1 back), 3 physics playground (WASD + mouse, Shift run, F or right mouse jump, Space or left mouse throw a ball, hold E to carry what you look at, F2 show physics shapes, F5 quicksave, F9 quickload, R reset, F1 free camera, 1 back), 4 skeletal animation (Z idle, X walk, C wave: the middle figure cross-fades to that clip; Space pause, Up/Down speed, Left/Right fade time, F1 free camera, 1 back), 5 Luau scripts (Space throw a ball, R reset, 1 back; the scripts are in `sandbox/assets/scripts/`), 6 particle presets (Z X C V B N toggle the six emitters, Space a burst of sparks, F1 free camera, 1 back), 7 navigation (WASD + mouse, Space jump, left mouse or G sends the blue agents to the point under the crosshair, B drops or lifts a barrier obstacle, F2 shows the navmesh and paths, 1 back; the orange agent follows you), 8 3D audio (WASD + mouse; a campfire, wind chimes, a generator behind a wall (occlusion), a drone circling fast (doppler) and a cave with a reverb zone and dripping water; F claps at your feet, M mutes the SFX bus, B the ambience bus, [ and ] master volume, F2 range rings, 1 back), 9 world streaming (a camera tour over a 6x6-cell level streamed around it; T toggles the tour, WASD + mouse fly, K kicks nearby crates, F2 cell bounds, F5 quicksave, F9 quickload, 1 back), 0 game UI (main menu, settings, HUD, dialogue, inventory; mouse, keyboard or gamepad; in game T talk, I inventory, H / J damage / heal, Esc pause; 1 back), F6 terrain (a generated valley with five painted layers, grass, pines, bushes and rocks; WASD + mouse, Shift run, Space jump, left / right mouse raise / lower the ground under the crosshair, F smooth, [ and ] brush size, F2 navmesh, 1 back; the blue agents wander the valley floor), F7 reading room (see [Ray tracing and DLSS](#ray-tracing-and-dlss)), F8 liquids (a pool with floating crates, a dam break, a stream and lava; WASD + mouse, Shift run, Space jump, left mouse throws a crate, right mouse pours liquid where you look, Q picks which liquid, E makes a splash or a blast, G releases the dam again, F2 fluid bounds, 1 back), Esc quit. `SD_SANDBOX_SCENE=walk`, `physics`, `anim`, `script`, `particles`, `nav`, `audio`, `stream`, `ui`, `terrain`, `room`, `fluid`, `storybook`, `machines` or `title` picks the starting scene (`SD_UI_SCREEN=settings`, `game`, `inventory` or `dialogue` opens that screen of the UI demo).

Command line: `--frames N` quits after N frames, `--capture out.png` saves the last frame, `--novsync`, `--hidden`, `--gpu-debug`. Set `SD_GPU_DRIVER=vulkan` or `direct3d12` to force a backend. `sandbox --split-scene <scene> <outputDir> [cellSize] [name]` splits a scene file into streaming cells and exits (see [Streaming](#streaming)).

## Layout

```
engine/src/
  core/      logging, asserts, fixed-timestep accumulator, tweens and timers, profiling, JobSystem (worker threads), wall clock (offsettable for tests)
  math/      GLM setup, Transform, AABB/Sphere/Ray, contacts, raycasts, slide, BigNum (numbers past 1e308, number formatting)
  platform/  window (SDL3)
  input/     keyboard, mouse and gamepads: pressed / held / released, fixed-step latching, sticks, typed text; InputMap (named actions)
  rhi/       GPU device: SDL GPU setup, shader loading, buffers
  render/    meshes and primitives, textures, glTF models, camera, materials, point and spot lights, fog, 2D overlay with text
  ui/        game UI: TrueType SDF text, rich text, widget tree with flex layout, focus navigation, themes
  animation/ skeletons, animation clips, pose blending, the Animator component
  scene/     World (EnTT registry), built-in components, interpolated rendering
  app/       Application main loop and Scene base class
  debug/     free-fly camera
  physics/   rigid bodies, raycasts, contact events and a walking character controller (Jolt Physics, hidden behind sd:: types)
  navigation/ navmesh building, path queries, NavAgent crowds, obstacles (Recast & Detour, hidden behind sd:: types)
  scripting/ Luau scripts on entities: Script component, ScriptEngine (sandbox, bindings, hot reload)
  save/      save games: SaveGame (capture / restore a running scene), SaveSystem (slots, quicksave, autosave, globals)
  streaming/ WorldStreamer (cells of a big level loaded around the player), manifest, grid scene splitter
  fluid/     liquids: Fluid (particle liquid solver), FluidEmitter, FluidDrain, WaterVolume (waves, ripples, buoyancy), FluidSystem
  terrain/   Terrain component, TerrainData (heights, material weights, foliage, sidecar file), brushes and generation, LOD selection
  audio/     WAV and Ogg Vorbis loading, software mixer (buses, reverb, limiter), 3D voices, occlusion, AudioSource / AudioListener / ReverbZone, music and ambience
  cinematic/ timelines (cutscenes): tracks, keys and clips, the CutscenePlayer component
  assets/    asset paths and file loading, hot reload (AssetWatcher), AsyncLoader (decode on workers, upload within a budget)
  scene/     also Reflection (component registry), SceneFile (JSON scenes), SceneRegistry (scene types for Play)
  Standard.h one include for games
editor/      Dear ImGui editor (library + app)
tools/model_check/ lists the parts, lights and draws of a model (see Models built from parts)
tools/tuning_panel/ live settings panel that games can attach (F1)
shaders/     HLSL sources, compiled to DXIL and SPIR-V at build time
sandbox/     test app
games/       games built on the engine: lamplit/ (LAMPLIT, an idle game with big numbers, a Luau UI and
             offline progress; see games/lamplit/README.md)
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

**Lights.** `PointLightComponent` is a point light, or a spot light when `spotAngle` is set (it shines along the entity's -Z, or along `direction` relative to the entity). Scripts use `e:addLight{...}` (see Scripting). A world may hold any number: each frame the renderer draws the `Renderer::kMaxPointLights` (32) that matter most to the camera, scored by brightness times reach and falling off with the distance from the camera to the edge of each light's range (`lightImportance`, `keepImportantLights`), so far or dim lights go first; lights kept the frame before score a little higher (`kKeptLightBonus`, matched by `PointLight::id`, which `World::render` sets from the entity), so lights near the cut-off don't flicker in and out as the camera moves. It logs a warning the first time it has to drop some, and `RenderStats::droppedLights` counts them per frame. The brightest few near the camera also get shadow maps (`castShadows`, `Renderer::kMaxShadowedLights`). Glowing props without a light of their own: `Material::emissive` and `emissiveIntensity` (`e:setEmissive` from Luau).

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

**Assets folder per app.** Every executable is built into the same `bin/`, so two apps that each copy their assets to `bin/assets` overwrite each other's files. The sandbox keeps the default `bin/assets`; give every other app its own folder with `sd_add_assets` (`cmake/Assets.cmake`, available to every CMakeLists after `engine/`) and point the app at it with `AppConfig::assetsFolder` (relative to the executable; `""` keeps `assets/`, or a root set earlier with `assets::setRoot`):

```cmake
add_executable(mygame src/main.cpp)
target_link_libraries(mygame PRIVATE Standard::Engine)
sd_add_assets(mygame ${CMAKE_CURRENT_SOURCE_DIR}/assets)          # -> bin/mygame_assets (FOLDER <name> to choose)
```
Building the target keeps the copy a mirror of the folder whenever a file in it was added, edited or deleted, even when no code changed (edit a script, rebuild, run): only changed files are rewritten, and files deleted from the sources are deleted from the copy, so don't keep anything else in `bin/mygame_assets`. New and deleted files are found when CMake re-runs, which the build does by itself.
```cpp
AppConfig cfg;
cfg.assetsFolder = "mygame_assets";   // before the Application is made: scripts, data, fonts all load from there
```

**Quitting.** `app().quit(exitCode)` (or `app.quit(code)` from Luau) ends the loop at the end of the frame and `run()` returns the code (`quit()` returns 0). Closing the window, Esc in a game that calls `quit`, and the end of a `--frames` run all go the same way: the scripts' `onQuit(self)`, then `Scene::onQuit()`, then the save requests still pending (so `save.save` in `onQuit` is written), and only then `onExit`. A scene that is merely replaced gets `onExit` but not `onQuit`.

**In the background.** While the window is unfocused the loop keeps running at full speed (vsync paces it). While it is minimised nothing is drawn and the loop sleeps about 16 ms per frame, but the simulation keeps running in real time. A frame longer than 0.25 s (the OS suspended the process, a laptop slept, a debugger break) adds at most 0.25 s of fixed steps, while `update(dt)` gets the real time. Idle games should therefore measure time away with the wall clock (`os.time()`, `core/WallClock.h`), never by counting frames.

## Project settings and input actions

`<assets>/project.json` (written by the editor's Project Settings window) holds a project's input map, gravity, fixed rate, physics layer names and collision matrix, and default render settings. `app.loadProjectSettings(sd::assets::root())` loads and applies it (nothing happens without the file); `app.applyProjectSettings(settings)` applies a `sd::ProjectSettings` you built in code. Gravity and the layer matrix are given to every scene's `PhysicsWorld` before its `onEnter` (`PhysicsWorld::setLayerCollisionMatrix`). Game code then asks for actions instead of keys:

```cpp
const sd::InputMap& map = app().inputMap();
if (map.pressed("jump", app().input())) jump();          // the first binding going down
float x = (map.down("move_right", app().input()) ? 1.0f : 0.0f) - (map.down("move_left", app().input()) ? 1.0f : 0.0f);
app().inputMap().bind("jump", sd::InputBinding::gamepad(SDL_GAMEPAD_BUTTON_SOUTH)); // or in code
```

The file also holds the five audio bus volumes (`audio.busVolumes`), set with `Audio::setBusVolume` on apply. Bindings are saved as `"key:Space"`, `"mouse:Left"`, `"pad:a"` (SDL's scancode and gamepad button names). `app().setTimeScale(0.5f)` slows the game down (the editor's game speed uses it).

## Audio

`app().audio()` mixes everything in software into one SDL3 output stream: float32 stereo, five buses (`Master`, `Music`, `Ambience`, `Sfx`, `Voice` for dialogue and UI), a Freeverb-style reverb on an aux send and a soft peak limiter on the master, so the output never clips. WAVs of any format, rate and channel count, and Ogg Vorbis files (`.ogg`, decoded with stb_vorbis; the format is told by the file's first bytes, not its name), are converted to float once when loaded; resampling, pitch and doppler are done by the mixer. Ogg suits long music and ambience loops: the whole file is decoded at load, so a loop is still exact to the sample.

```cpp
Audio& audio = app().audio();
SoundRef spark = audio.load("sounds/spark.wav");     // from assets/ (loadCached: once per path)
audio.play(spark, 0.8f);                             // 2D one-shot on the SFX bus: volume
audio.play(spark, 0.8f, 1.2f);                       // volume, pitch
audio.playMusic(audio.load("music/cave.ogg"), 0.5f, 2.0f); // loop on the Music bus, 2 s fade in
audio.fadeMusicTo(0.2f, 0.5f);                       // duck
audio.stopMusic(1.5f);                               // 1.5 s fade out
audio.crossfadeMusic(boss, 0.5f, 1.0f, 1.0f, 0.3f);  // out 1 s, 0.3 s gap, in 1 s
audio.playAmbience(audio.load("sounds/wind.wav"), 0.3f, 2.0f); // second loop, Ambience bus

// 3D: a voice at a world position. Moving it gives doppler; out of range it goes virtual.
VoiceId engine = audio.play3D(motor, pos, {.volume = 0.8f, .loop = true, .maxDistance = 40.0f, .occlusion = true});
audio.setVoicePosition(engine, newPos);
audio.stop(engine, 0.3f);                            // 0.3 s fade out

// Spammy sounds: random variant, pitch and volume, a cooldown and an instance limit.
SoundGroup steps{{audio.load("sounds/step1.wav"), audio.load("sounds/step2.wav"), audio.load("sounds/step3.wav")}};
audio.play3D(steps, feet, {.volumeVariation = 0.1f, .pitchVariation = 0.08f, .cooldown = 0.1f, .maxInstances = 4});

audio.setBusVolume(Bus::Music, 0.3f, 2.0f);          // fade a bus over 2 s
audio.setBusMuted(Bus::Sfx, true);
audio.setMasterVolume(0.8f);
```

`PlayParams` fields: `volume`, `pitch`, `bus`, `loop`, `priority` (0-255), `volumeVariation`, `pitchVariation`, `cooldown`, `maxInstances`, `fadeIn`, and for 3D `spatial`, `minDistance`, `maxDistance`, `rolloff` (`Inverse`, `Linear`, `Exponential`; all reach silence at `maxDistance`), `spread` (0 point source, 1 no panning), `dopplerFactor`, `airAbsorption` (distance low-pass), `occlusion`, `reverbSend`. `voiceInfo(id)` reports a voice's gain, panning, distance, doppler, low-pass, occlusion and whether it is virtual; `stats()` the voice counts, peak meter, limiter and current reverb.

How a 3D voice is placed: equal-power panning from the direction in the listener's space (blended to the centre within half the min distance), distance attenuation, doppler from the source's and the listener's velocities (computed from how far they moved; jumps after a pause or faster than 200 m/s count as teleports), a two-pole low-pass for air absorption that gets darker with distance and a little behind the head, and occlusion: a voice with `occlusion` gets a raycast from the listener at 10 Hz (round robin, `AudioConfig::occlusionRateHz`); when something solid is in the way it fades (over about 0.1 s) to -12 dB and a 700 Hz low-pass.

Voice management: up to 32 voices are mixed (`AudioConfig::maxRealVoices`), up to 256 exist (`maxVoices`). Each frame the audible ones are ranked by priority, then loudness; the rest are virtual: not mixed, but their play position keeps running, so a looping river that comes back into range continues where it would be. Silent voices (out of range, a muted bus) are always virtual. Past `maxVoices` the lowest-priority, oldest voice is cut; a new voice with lower priority than everything playing is refused (`kNoVoice`). Music and ambience have the top priority.

Components (all reflected: editor inspector and scene files). The Application calls `updateAudio()` for the active scene once per frame before `Audio::update()`:

```cpp
Entity head = world().create("Ears");
world().add<AudioListener>(head);                // the first enabled one; none = the scene camera
AudioSource fire;
fire.sound = "sounds/fire.wav";                  // variants = {...}: pick one at random per play
fire.loop = true;                                // autoPlay (default): starts when the entity appears
fire.maxDistance = 25.0f;
fire.occlusion = true;
world().add<AudioSource>(campfire, fire);        // follows the entity; stops when it (or the component) goes
world().get<AudioSource>(campfire).stop();       // play() restarts it
ReverbZone cave;                                 // box (size) or sphere (radius), follows the entity's transform
cave.size = {12, 5, 20};
cave.decay = 3.5f;                               // seconds (RT60)
cave.wet = 0.45f;
cave.damping = 0.4f;                             // higher = darker tail
world().add<ReverbZone>(caveEntity, cave);       // the listener inside blends to it over blendDistance metres
```

Metering: `audio.busMeter(Bus::Sfx)` gives a bus's level after its volume (`peak`, held and decaying, and `rms`, smoothed over about 0.3 s; Master is the final output after the limiter), measured by the mixer as it renders and collected in `update()`. The editor's Audio Mixer shows them.

Threading: SDL pulls audio from its own thread through one stream callback, which mixes `Mixer::kBlock` (256) frames at a time under a mutex. The main thread does all the work that can allocate or take time (loading, 3D maths, raycasts, voice ranking) in `update()` and only takes the mutex for short copies, and the callback never allocates. With no device (or `AudioConfig{.device = false}` for tests and tools) everything works the same and `render()` mixes on demand. Profile scopes: "Audio scene" (`updateAudio`) and "Audio" (`Audio::update`). The sandbox's audio scene (key 8) shows all of it; its sounds come from `tools/make_sandbox_sounds.py` (standard library only).

## Particles

Fire, smoke, sparks, dust motes, rain and magic: a `ParticleEmitter` component (`particles/Particles.h`) on any entity. It is reflected, so the editor's inspector edits it (Add Component > Rendering) and scene files save it.

```cpp
Entity torch = world().create(Transform{{0, 1, 0}}, "Torch");
world().add<ParticleEmitter>(torch, ParticleEmitter::preset("fire")); // fire smoke sparks dust rain magic

auto& fx = world().get<ParticleEmitter>(torch);
fx.rate = 150.0f;   // any field, any time
fx.emit(40);        // a one-off burst at the next update
fx.stop();          // stop emitting; living particles fade out (stop(true) removes them)
fx.play();          // restart the cycle
```

- **Emission:** `rate` per second, up to four `bursts` (time into the cycle, count), `maxParticles` as a hard cap, `lifetime` range. `duration` is one cycle; `looping` repeats it (bursts fire again), otherwise the emitter stops after one. `prewarm` starts a looping emitter as if a cycle had already run. `autoPlay` off waits for `play()`.
- **Shape:** `Point` (within `angle` degrees of `direction`; 180 = all round), `Sphere` (inside `radius`, outwards), `Box` (inside `boxSize`), `Cone` (from a disc of `radius`, spreading up to `angle`). `direction` is in the entity's space.
- **Motion:** `speed` range, `gravity` (times 9.81 m/s² down; negative rises, like hot air), `drag`, `inheritVelocity` (share of the entity's own velocity), start `rotation` and `angularVelocity` ranges in degrees. `space = Local` keeps the particles in the entity's space, so they move and turn with it.
- **Look:** start `size` range times `sizeOverLife` (a curve of up to four (time, multiplier) keys), `colorOverLife` (up to four sRGB + alpha keys) times `intensity` (HDR: additive fire at 4-10 blooms nicely). `texture` is an optional PNG from the assets folder (otherwise a soft round dot), optionally a flipbook of `flipbookColumns` x `flipbookRows` frames played at `flipbookFps` (0 = once per life). `blend`: `Additive` (light; order-free), `Alpha` (smoke, dust; sorted back to front within the emitter) or `Premultiplied` (a premultiplied texture that can both cover and glow). `renderMode = Stretched` draws quads along the velocity (sparks, rain; `stretch` is the seconds of motion one covers). `softness` fades particles into the geometry behind them over that many metres. `lit` from 0 (pure emissive) to 1 tints them by the ambient light, the sun and the point lights.
- **Collision** (off by default, world space only): `Ground` bounces off the plane y = 0, `Physics` raycasts each particle's step against the physics bodies (or the `Collider`s without a `PhysicsWorld`); `bounce` and `friction` set what is kept.
- **Determinism:** every emitter has its own random sequence from `seed` (0 = derived from the entity id), so a scene replays identically with the same frame times (the render tests rely on it).

The Application advances every emitter once per rendered frame with the frame time, after the fixed steps (profiled as "Particles"), at the entity's interpolated position; nothing moves while paused. Emitters in a `World` you step yourself need `updateParticles(world, dt)`. Simulation is on the CPU in structure-of-arrays buffers. `World::render` skips emitters whose bounds are off screen and draws each of the others as one instanced draw of camera-facing quads in the HDR pass, after the opaque and transparent meshes (depth-tested, no depth writes), so bloom, TAA and fog apply. Particles fog themselves at their own depth; with volumetric fog, the share of the pixel they cover is kept out of the fog composited behind them. `RenderStats::particles` and `particleDraws` count what was drawn.

The sandbox's particle scene (key 6, `SD_SANDBOX_SCENE=particles`) shows every preset.

## Physics

Rigid-body physics is [Jolt Physics](https://github.com/jrouwe/JoltPhysics) (MIT) behind the engine's own types; game code never sees a Jolt header. Every `Scene` has a `physics()` world. An entity with `Transform` + `RigidBody` + `CollisionShape` gets a body; the Application steps the simulation after each `fixedUpdate` and writes the result back into the `Transform`, so rendering interpolates as usual. Scenes that use no physics pay nothing.

```cpp
void onEnter() override {
    World& w = world();
    Entity floor = w.create(Transform{{0, -0.5f, 0}});
    w.add<RigidBody>(floor, RigidBody::fixed());                       // static level geometry
    w.add<CollisionShape>(floor, CollisionShape::box({20, 0.5f, 20})); // half extents

    m_crate = w.create(Transform{{0, 3, 0}});
    w.add<MeshRenderer>(m_crate, m_cube, Material{});
    w.add<RigidBody>(m_crate, RigidBody::dynamic(5.0f));               // 5 kg
    w.add<CollisionShape>(m_crate, CollisionShape::box(vec3(0.5f)));

    physics().setContactCallback([this](const ContactEvent& ev) {     // main thread, after each step
        if (ev.type == ContactEvent::Type::Begin && ev.speed > 3.0f) app().audio().play(m_thud);
    });
}

void fixedUpdate(float dt) override {
    if (app().input().pressedSinceLastStep(SDL_SCANCODE_SPACE)) physics().addImpulse(m_crate, {0, 20, 0});
    if (RayHit hit = physics().raycast(Ray{camera.position, camera.forward()}, 50.0f)) { /* hit.entity, hit.point, hit.normal */ }
    m_player.fixedUpdate(wishDirection * 4.0f, jumpPressed, dt);       // CharacterController m_player{physics(), feet};
}
```

- **Body types:** `Static` never moves; `Dynamic` is simulated; `Kinematic` is moved by gameplay through its `Transform` (or `setLinearVelocity`) and pushes dynamic bodies. Writing the `Transform` of a dynamic body teleports it; `physics().teleport` does the same without an interpolation smear.
- **Shapes:** `box`, `sphere`, `capsule`, `convexHull(meshData)`, and `mesh(meshData)` (exact triangles, for static level geometry). Shapes scale with the entity. `CollisionShape::fromMesh(renderer.meshes(), "rock")` and `CollisionShape::fromModel("models/cave.glb", CollisionShape::Type::Mesh)` build the same from a named mesh or a model file and remember where the points came from, so scene files save the reference (`"Geometry": "mesh:rock"` / `"model:models/cave.glb"`) and rebuild the shape on load. Custom library meshes need their CPU copy registered with `MeshLibrary::setData(name, meshData)`; the built-ins always work.
- **Parents:** a `Static` or `Kinematic` body may sit under a `Parent`: its body follows the entity's world transform from the hierarchy (a moving parent sweeps a kinematic child, which carries what stands on it). A `Dynamic` body is simulated in world space, so a dynamic entity with a `Parent` is detached from it (keeping its world pose) when its body is built, with a warning. Physics never writes into a parented entity's `Transform`.
- **Layers:** `RigidBody::layer` and `collidesWith` use the same `kLayer*` bits as `Collider`; every query takes a layer mask. `isSensor` makes a trigger volume that only reports contacts.
- **Queries:** `raycast` (nearest hit), `raycastAll` (every body on the ray, nearest first), the shape casts `sphereCast`, `boxCast` and `capsuleCast` (first body the swept shape touches; a shape that starts inside something hits at distance 0), and `overlapSphere` / `overlapBox` (every entity touching the shape, sorted by id). Casts skip sensors unless asked; overlaps include them unless asked not to.
- **Joints:** a `PhysicsJoint` component connects the entity's body to another entity's body, or to the world when `other` is null. Types: `Fixed`, `Hinge` (axis, limits in degrees, velocity motor), `Slider` (axis, limits in metres, motor), `Distance` (min / max length, optional spring: ropes and springs), `Point` (ball socket) and `Cone` (ball socket with a swing limit). `anchor` and `axis` are in the entity's local space (the anchor scales with it). A joint is built by the same pass as the bodies once both exist, from their poses at that moment (the rest pose: angle 0); edits rebuild it, except motor, limits and spring edits, which apply in place. It goes away with the component or either body, and the two bodies don't collide unless `collideConnected`. With `breakForce` set, a joint whose holding force goes over it is switched off, `broken` is set, and a `JointBreakEvent` is reported (`physics().jointBreaks()` or `setJointBreakCallback`); clear `broken` to rejoin. `jointPosition(e)` reads the hinge angle or slider position, `jointForce(e)` the force of the last step. One joint per entity: chains are one joint per link (`PhysicsJoint` is named so to stay apart from the skeleton's `Joint`).

```cpp
PhysicsJoint hinge = PhysicsJoint::hinge(kNullEntity, {-0.5f, 0, 0}, {0, 1, 0}); // door: left edge, vertical axis
hinge.limited = true;
hinge.minLimit = -100.0f;
hinge.maxLimit = 100.0f;
w.add<PhysicsJoint>(door, hinge);
w.add<PhysicsJoint>(link, PhysicsJoint::point(previousLink, {0, 0.5f, 0}));      // chain link hanging from its top
w.add<PhysicsJoint>(lamp, PhysicsJoint::distance(kNullEntity, 0.0f, 3.0f, {}, ceilingPoint)); // slack rope to the world
```

- **Debug drawing:** `physics().setDebugDraw(true)` (F2 in the sandbox's physics scene; the editor can flip the same switch) draws every body as wireframe after the scene: grey static, green awake dynamic, blue sleeping, yellow kinematic, purple sensor, plus the last step's contact points (red) and joint anchors and axes (orange, cyan). `debugLines(out)` gives the same list without a renderer. The lines go through `Renderer::drawLine(a, b, colour)` / `drawLines(span<DebugLine>)`, a general depth-tested, unlit line batch any system can use between `beginFrame` and `endFrame`.
- **Body control:** `addForce`, `addImpulse`, `setLinearVelocity`, `setAngularVelocity`, `teleport`, `wake`; read back with `linearVelocity`, `angularVelocity`, `sleeping`.
- **Contacts:** `ContactEvent` Begin / End per pair of entities, through the callback or polled with `physics().contacts()` after the step.
- **`CharacterController`:** a capsule that walks on slopes and stairs, jumps, rides moving bodies and pushes dynamic ones. The sandbox's physics scene (key 3) uses it, next to a hinged door, a hanging chain, a motorised turntable and a grab tool (hold E: the body under the crosshair hangs from a kinematic anchor in front of the camera through a point joint).
- `Collider`, `World::raycast` and `FirstPersonController` are unchanged and independent of the physics world.

Jolt is compiled for SSE4.2 by default; configure with `-DSD_PHYSICS_AVX2=ON` if every target machine has AVX2.

## Navigation

AI navigation is [Recast & Detour](https://github.com/recastnavigation/recastnavigation) (zlib) behind the engine's own types. Every `Scene` has a `navigation()`; it costs nothing until a navmesh is built or loaded.

```cpp
void onEnter() override {
    // ... level made of static bodies ...
    NavMeshSettings s;                 // agentRadius 0.4, agentHeight 1.8, maxClimb 0.4, maxSlopeDegrees 45, cellSize 0.2
    navigation().build(s);             // or navigation().load(Navigation::pathForScene("levels/yard.scene"))

    m_guard = world().create(Transform{{0, 0, 5}});
    world().add<NavAgent>(m_guard);    // radius, height, maxSpeed, acceleration, stoppingDistance, avoidance
}

void fixedUpdate(float) override {
    if (navigation().arrived(m_guard))
        if (auto p = navigation().randomPoint(world().get<Transform>(m_guard).position, 10.0f))
            navigation().setDestination(m_guard, *p);
}
```

- **Building:** `build(settings)` takes the triangles of every entity with a `Static` (non-sensor) `RigidBody` + `CollisionShape` (box, sphere, capsule, hull or mesh, on the layers in `settings.layerMask`), plus the meshes of `MeshRenderer` entities tagged `NavMeshSource` (level art without bodies; the CPU copy comes from the `MeshLibrary`). With `settings.includeAllMeshes` it also takes every other visible `MeshRenderer` that is not on a dynamic body or a NavAgent (the editor bakes this way by default). It runs synchronously over a grid of tiles (`tileSize` cells per side): tens of milliseconds for a small level. To spread it over frames, `beginBuild(settings)` gathers the geometry and `buildStep(budgetMs)` builds tiles until the budget is used (`building()`, `buildProgress()`, `cancelBuild()`, `buildSucceeded()`); the current navmesh keeps answering queries until the new one replaces it. `debugTriangles(out)` gives the detail triangles for drawing. `save(path)` / `load(path)` write and read the built navmesh as a binary file; `Navigation::pathForScene("levels/a.scene")` is `levels/a.navmesh`, the place next to the scene. A loaded navmesh needs no geometry.
- **Queries:** `findPath(from, to)` returns the corner points of the shortest walkable path (empty if either end is off the navmesh or the end can't be reached; pass `allowPartial` to get the way to the closest reachable point), `isReachable`, `nearestPoint(p)`, `randomPoint(centre, radius)` (reachable, within the radius; seeded with `setSeed`), `randomPoint()` anywhere, and `raycast(from, to)`, which walks the straight segment along the navmesh surface and reports the first wall or drop.
- **Agents:** an entity with `Transform` + `NavAgent` joins a DetourCrowd at the next fixed step. `setDestination(e, point)`, `stop(e)`, `arrived(e)` (true within `stoppingDistance` of the destination, or as close as the navmesh allows, and while there is none), `velocity(e)`, `agentPath(e)`. The crowd steers agents along their corridors, avoids other agents (`avoidance`) and writes the `Transform` directly: the position is the feet, snapped to the navmesh surface, and the rotation turns toward the walking direction (`faceMovement`). This was picked over driving a `CharacterController` because it never leaves the navmesh and has no physics cost; give an agent a `Kinematic` body if it should push physics objects. Moving an agent's `Transform` yourself teleports it. Keep agents at the root of the hierarchy (their `Transform` is used as a world pose); put the visuals on children, as the sandbox does.
- **Changes after the build:** tiles are rebuilt one by one at the next step (or at once with `updateTiles()`). `addBoxObstacle(centre, halfExtents, yaw)` / `addCylinderObstacle(base, radius, height)` carve a temporary obstacle (grown by the agent radius) into the tiles under it until `removeObstacle(id)`. With `settings.trackStatics` (on by default) a static body that is added, moved or removed rebuilds the tiles under its old and new bounds, so opening a door made of a static body reroutes agents. Tiles only exist inside the bounds of the build (`settings.bounds`, or the geometry's): add a margin there if the level will grow.
- **Order:** the Application steps navigation after `Scene::fixedUpdate` and the scripts' `fixedUpdate` and before the physics step, profiled as "Navigation".
- **Debug drawing:** `navigation().setDebugDraw(true)` (F2 in the sandbox's navigation scene) draws the navmesh polygons (blue, outer edges brighter), the obstacles (red) and every agent's path and destination (yellow) with `Renderer::drawLines`; `debugLines(out)` gives the same list without a renderer.
- **Scripts:** `entity:addNavAgent(opts)`, `nav.findPath`, `nav.nearest`, `nav.randomPoint`, `nav.setDestination`, `nav.arrived`, `nav.stop` and more (see the API table under Scripting).

## Terrain

A `Terrain` component (`terrain/Terrain.h`) is a heightmap with painted material layers and foliage. Its entity's position is the terrain's corner: it covers `size.x` by `size.y` metres from there along +X and +Z (rotation and scale are ignored).

```cpp
Entity e = world().create(Transform{{-128, 0, -128}}, "Terrain");
Terrain& t = world().add<Terrain>(e);
t.size = {256, 256};  t.heightScale = 48;  t.resolution = 257;          // 33, 65, 129 ... 2049 samples per side
t.layers = {TerrainLayer::builtin("grass"), TerrainLayer::builtin("rock", 6.0f)};
TerrainData& data = t.ensureData();                                    // terrain/TerrainData.h
terrain::generateFbm(data, {.seed = 11, .valley = 1.0f});              // terrain/TerrainTools.h
const terrain::TerrainPaintRule rules[] = {{.layer = 1, .minSlope = 30.0f}};
terrain::autoPaint(data, rules);                                       // rock on everything steep

FoliageLayer grass;                                                    // "builtin:grass": blades that sway
grass.density = 1.5f;  grass.slope = {0, 30};  grass.layerMask = 1u << 0;
t.foliage = {grass};
terrain::scatterFoliage(data, 0, grass, /*seed*/ 1);

float y = terrain::height(world(), x, z);                              // world queries, no physics needed
terrain::raise(data, {.center = {40, 60}, .radius = 8}, 2.0f);         // brushes work in terrain-local metres
```

- **Data** (`TerrainData`): 16 bit heights (0..`heightScale`), up to eight material weights per sample (bytes summing to 255) and foliage instances in a grid of 16 m cells. `height(x, z)` is bilinear, `normal`, `slope`, `raycast`, `getHeights` / `setHeights(rect)`. Every change bumps a revision per channel (heights, weights, foliage) and records the rectangle of samples it touched; `dirtySince(channel, revision)` is what the renderer, the physics and the navmesh use to update only that part. `capture(rect)` / `restore(region)` copy a region out and back (the editor's undo).
- **Sidecar file:** the data is saved in a versioned binary file next to the scene (`Terrain::path`, relative to the assets folder; `save()` / `load()`), so the scene JSON only holds the settings, layers and foliage layers. Loading a scene loads the sidecar; a missing or newer-version file is reported and the terrain starts flat. `importHeightmapFile(png)` reads a 16 bit (or 8 bit) greyscale PNG of any size.
- **Tools** (`terrain/TerrainTools.h`, what the editor's brushes call): `raise`, `smooth`, `flatten`, `noise` (fBm), `erode` (thermal), `paint`, `placeFoliage` / `eraseFoliage` with a `TerrainBrush{center, radius, strength, falloff}`; whole-terrain `generateFbm`, `autoPaint` (rules by slope and height) and `scatterFoliage`. Foliage placement obeys the layer's slope range, height range and material mask, and the same seed gives the same instances.
- **Rendering:** `World::render` draws it. A quadtree picks chunks by distance (`lodDistance`), each drawn with one shared 33 x 33 vertex patch whose vertex shader reads the height texture, so sculpting uploads only the dirty rectangle. Neighbouring chunks differ by at most one level and the finer one uses an index buffer that skips every other vertex on that edge: no cracks, no skirts. Chunks are frustum culled per pass and drawn in the depth prepass, the lit pass, the sun's shadow cascades, point light shadows and reflection probes. The pixel shader blends up to eight layers (two RGBA weight maps; albedo and normal texture arrays) with per-layer tiling, tint, roughness and height blend (the albedo's alpha is the height), `triplanar` mapping on steep slopes, `antiTiling` and a large-scale `macroVariation`. Layer textures are asset paths or `builtin:grass`, `dirt`, `rock`, `sand`, `snow`, `forest` (procedural), resized to `textureSize`.
- **Foliage:** each `FoliageLayer` names a mesh: `builtin:grass` (blade tufts drawn instanced straight from a GPU buffer, swaying with `wind`), `builtin:tree`, `builtin:bush`, `builtin:rock`, `mesh:<MeshLibrary name>` or a model file. Instances are culled per 16 m cell and by `cullDistance`, shrinking away as they near it. `collider` gives every instance an upright capsule in the terrain's body (tree trunks).
- **Physics:** the scene's `PhysicsWorld` gives a terrain with `collision` a static Jolt height field (it adds a `RigidBody` and a `CollisionShape` of type `HeightField` to the entity; set friction or the layer there). It is rebuilt at the next step after the heights change, or when the stroke ends while `TerrainData::beginEdit()` / `endEdit()` bracket one. Raycasts, shape casts and the `CharacterController` work on it as on any body.
- **Navigation:** the height field is a static body, so `navigation().build()` includes its triangles; sculpting marks the tiles under the changed area dirty (with `NavMeshSettings::trackStatics`). For a large terrain set `NavMeshSettings::bounds` to the area agents use: the whole of a 2 km terrain at 0.2 m cells is a long bake.
- **Streaming:** use one `Terrain` per streaming cell, sized to the cell and placed at the cell's corner, each with its own sidecar; the entity is an ordinary root entity, so `splitScene` puts it in its cell and the `WorldStreamer` loads and unloads it (and with it the height field body and the navmesh tiles under it). Neighbouring tiles must share their border samples: `terrain::matchEdges(a, b, side)` averages the shared edge of two tiles of the same resolution (do it once when authoring, then save both). Keep the same `lodDistance` on all tiles; LOD levels are chosen per tile, so across a tile border a crack of at most the LOD error can show at distance.
- **Scripts:** `terrain.height`, `terrain.normal`, `terrain.layer`, `terrain.raycast`, `terrain.raise`, `terrain.smooth`, `terrain.flatten`, `terrain.paint` (see the API table under Scripting).
- **Editor:** the terrain tool and panel (see Editor above). **Sandbox:** F6 or `SD_SANDBOX_SCENE=terrain`.

## Fluids

Two kinds of liquid, which work together (`fluid/Fluid.h`). A **`Fluid`** is a simulated particle liquid: it pours, splashes, fills containers, flows around obstacles and carries physics bodies. A **`WaterVolume`** is a box of standing water with waves (a pond, a pool, a lake): bodies float in it, things touching the surface leave ripples, and particle liquid that falls in joins it.

```cpp
Entity tank = world().create(Transform{{0, 0, 0}}, "Tank");
Fluid water = Fluid::preset("water");      // or oil, honey, slime, lava, milk, mud, blood
water.fillSize = {2, 1, 2};                // a 2 x 1 x 2 m block of liquid to start with
water.fillOffset = {0, 0.5f, 0};
world().add<Fluid>(tank, water);

Entity tap = world().create(Transform{{0, 3, 0}}, "Tap");
world().add<FluidEmitter>(tap, FluidEmitter{.fluid = tank, .radius = 0.1f, .speed = 2.0f});

Entity lake = world().create(Transform{{40, 2, 0}}, "Lake");   // the resting surface is at y = 2
world().add<WaterVolume>(lake, WaterVolume{.size = {60, 60}, .depth = 8});

fluids().spawnSphere(tank, {0, 2, 0}, 0.3f);                    // runtime: Scene::fluids() (fluid/FluidSystem.h)
if (fluids().countInBox(cupBox, tank) > 400) cupIsFull();
WaterSample s = fluids().sampleWater(player);                   // surface height, depth, normal, current
fluids().splash(player, 0.2f);
```

- **Solver** (`fluid/FluidSolver.h`): Position Based Fluids on the CPU. Particles rest `2 * particleRadius` apart (default 10 cm, so 1000 particles per cubic metre; half the radius is 8 times the particles). Each fixed step runs `substeps` passes of `iterations` density iterations, then viscosity, `cohesion` (surface tension), `vorticity`, `friction` against surfaces and `drag`. Neighbours come from a counting-sort grid, the inner loops are SSE, and the work is spread over the `JobSystem`; the result does not depend on the number of threads. A liquid at rest **sleeps** (`allowSleep`) until something near it moves or liquid is added. `engine_bench --filter fluid`: one step of 10,000 sloshing particles takes about 26 ms on one core of a 4-core cloud machine and 15 ms with the job system; budget a few thousand particles per liquid for 60 Hz on a slow CPU, a few tens of thousands on a fast desktop. `maxParticles` is a hard cap.
- **Collision:** a Fluid collides with every `RigidBody` + `CollisionShape` that is not a sensor (boxes, spheres, capsules, convex hulls, triangle meshes, terrain height fields; static, kinematic and dynamic) and with plain `Collider`s, filtered by `collidesWith`. Dynamic bodies are **pushed and carried** by the liquid (`pushBodies`; the push scales with the liquid's `density`). `boundsSize` adds an invisible box that keeps the liquid in, `killHeight` and `lifetime` remove strays. For solids that are not physics bodies (a character capsule, a wall moved in code), add `FluidCollider`s to `fluids().colliders()`. Liquid placed inside a solid is dropped, not shot out.
- **Emitters and drains:** a `FluidEmitter` pours from its entity through a round nozzle (`radius`, `speed`, `direction`, `spread`, an optional total `limit`; toggle `enabled`). A `FluidDrain` removes what enters its box. `fluids().emitted(e)` / `drained(e)` count particles.
- **Queries and control** (`FluidSystem`): `spawnBox`, `spawnSphere`, `clear`, `countInBox`, `countInSphere`, `litresInBox`, `wet(point)`, `addVelocity` (a paddle, wind), `addBlast` (an explosion), `asleep`, `reset()`, and `solver(e)` for the particle arrays themselves.
- **Water volumes:** six wave trains set by `waveHeight`, `waveLength`, `waveSpeed` and `windAngle` (the same on the CPU and in the shader, so floating things ride the waves that are drawn), fading out toward the edges; **interactive ripples** on a grid that follows the camera on large water (`ripples`, `rippleCell`); **buoyancy** and drag from a lattice of points per body, so a crate floats at the depth its mass and size give, tilts and rights itself, and heavy things sink; a `flow` current; `absorbFluid` turns particle liquid that falls in into a splash.
- **Rendering:** `World::render` draws both after the opaque scene. Particle liquids use screen-space fluid rendering: particles are drawn as sphere depths and a half-resolution thickness, the depth is smoothed with an edge-keeping blur, and the surface is shaded from it. Water volumes are a camera-facing grid displaced by the waves and ripples. Both share one liquid shader: refraction of what is behind, colour absorbed with distance through the liquid (`look.color` over `look.tintDistance`), `opacity` for murky liquids, sun and point light highlights with shadows, reflections from the sky / probes and the screen, foam on fast or airy liquid and at shores, and `emissive` for lava. Under the surface of a water volume the view is tinted and fogged.
- **Scripts:** the `fluid` and `water` tables (see the API table under Scripting).
- **Editor:** create entries, the preset row, gizmos and the Edit mode preview (see Editor above). **Sandbox:** F8 or `SD_SANDBOX_SCENE=fluid`: a courtyard with a pool of floating crates, a dam break behind glass, a stream running into the pool and a lava crucible.
- **Limits:** particle positions are runtime state, so a scene file or save game stores the components and a loaded scene starts its liquids again from their initial fill. With ray tracing on, liquids are drawn rasterised over the traced image (they are not in the traced reflections), and they write no motion vectors, so DLSS and TAA can ghost slightly on fast liquid. Orthographic cameras draw liquids without correct depth effects (like fog and SSAO). One Fluid does not mix with another: each is its own liquid.

## Baked lighting

Local reflection probes and light probe volumes, baked offline (by the editor's Bake Lighting) and loaded with the scene:

```cpp
#include <Standard.h> // render/BakedLighting.h

// After loading "levels/cave.scene.json" into a scene (missing file: nullptr, nothing baked is used):
scene.bakedLighting = sd::BakedLighting::loadShared(sd::BakedLighting::pathForScene("levels/cave.scene.json")); // levels/cave.lighting
```

- **Components:** `ReflectionProbe` (box `size` centred on the entity, times its scale, turned by its rotation; `blendDistance`, `intensity`, `captureOffset` (turned with the entity), `boxProjection`) and `LightProbeVolume` (box `size`, likewise oriented, `countX/Y/Z` probes laid out in the box's own frame, `intensity`, `blendDistance`). `probeBox(worldMatrix, size)` and `probeCapturePoint(worldMatrix, probe)` give the box and the capture point. `World::render` submits them each frame (`Renderer::addReflectionProbe`, `addLightProbeVolume`); without baked data they do nothing.
- **Oriented boxes:** `OrientedBox` (centre, half extents, rotation) holds the maths the shader repeats per pixel: `toLocal` / `toWorld`, `contains`, `influence(p, blend)` (1 inside, fading to 0 over `blend` metres at the faces), `projectDirection(p, dir, capture)` (box projection in the box's frame), `closestPoint`, `corners`, `bounds` and `overlaps(aabb)` (separating axes).
- **Data:** `Scene::bakedLighting` (a `std::shared_ptr<const BakedLighting>`) is handed to the renderer by the Application every frame (`Renderer::setBakedLighting`; uploaded once per change). A `BakedLighting` holds `BakedReflectionProbe`s (cube map texels as RGBA16F, mip-major, plus the probe's irradiance as SH9) and `volumes`, `BakedLightVolume`s (an `OrientedBox`, counts, an SH9 per probe; `probePosition`, `sample(p)` interpolates trilinearly in the box's frame). `findProbe` / `findVolume` look them up; `sampleVolumes(p, blend, &weight)` blends every volume at a point as the renderer does and `volumeAt(p)` picks the one a point is lit by most. Probes and volumes are matched to entities by entity id, which scene files keep. `save` / `load` / `loadShared` read and write the binary `.lighting` file ("SDLB" version 2: oriented boxes and any number of volumes; version 1 files, one axis-aligned volume, still load; a missing or bad file gives nullptr; `save` writes a temporary file and renames it). `sh::` has the SH maths (projection of a cube map, irradiance, evaluation).
- **Rendering:** up to 8 baked probes are used per frame (`Renderer::kMaxLocalProbes`, the ones nearest the camera). Each mesh uses the smallest probe box that holds the centre of its bounds: its reflections are box-projected onto that box (in the box's frame) and fade to the camera probe over the blend distance, and the probe's irradiance replaces part of the bounce light. All baked volumes are packed into one 3D texture atlas (stacked along z, 7 slabs of SH coefficients each); up to 8 are used per frame (`Renderer::kMaxLightVolumes`, the nearest), and each mesh reads the ones its bounds touch: per pixel, the ambient light comes from their spherical harmonics, a weighted average by each volume's fade where they overlap, fading to the flat ambient at their outer edges. With `Environment::realtimeProbe` off the camera probe is not re-rendered while baked probes are in use. `RenderStats::localProbes`, `probeInstances`, `lightVolumes`, `volumeInstances` (and `lightVolume`, any in use) report what was used.
- **Capturing:** `Renderer::requestProbeCapture({position, size, id})` renders the scene into a cube map at the next frame, prefilters it and reads it back; `takeProbeCapture()` returns it with the request's `id` (`cancelProbeCapture()`). The editor's bake is a loop over these.
- **Environment:** besides sky, sun, ambient and fog, `Environment` has `shadowDistance` (0 = the render settings' default) and `shadowSoftness` (a multiplier), saved per scene. `color::fromKelvin(k)` gives the colour of a black body at k kelvin.

## Painted storybook look

The renderer can paint the frame like a storybook illustration: `RenderSettings::painterly` (on by default) allows it and `PostProcess::painterly` (0 to 1, off by default, so existing scenes look the same) sets how strong it is. At half resolution, a structure tensor finds the picture's edges, an anisotropic Kuwahara filter flattens it into patches along them, and each place looks up the brush dab that lies on it; the repaint at full resolution then draws the dabs, the ink lines (from the depth and normal buffers) and the paper. Nothing is fixed to the screen: dabs, paper and pen pressure are laid out in 3D on the world, on the mesh itself for things that move or are skinned, and on the directions of the sky, in sizes that follow the distance. The passes run under TAA and DLSS, which keep strokes and lines smooth while the view moves (after DLSS with Ray Reconstruction). All of it is in the scene's post-process settings (scene file, inspector, remote control):

| Field | Default | |
|---|---|---|
| `painterly` | 0 | strength of the whole effect |
| `brushSize` | 8 | dab radius in pixels at 1080p (scales with the resolution, 1 to 24) |
| `brushTexture` | 0.5 | bristle streaks inside the dabs |
| `detail` | 0.6 | how much of the picture's small detail the brush keeps: 0 paints everything with the one brush size; towards 1, busy and far-off places (leaves, blossom, stones, slates) get smaller dabs and a smaller filter, the fine structure is put back into the strokes, gentler creases get an ink line, far lines thin out, and dabs vary more in colour and loading. Calm areas keep the broad strokes |
| `inkLines`, `inkWidth`, `inkColor` | 0.8, 1.8, dark brown | outline strength, width in pixels at 1080p and colour |
| `pigmentEdges` | 0.4 | darker pigment pooling at the edges of colour areas |
| `paperGrain` | 0.3 | paper texture showing through, on the painted things |
| `wobble` | 1.5 | how far the lines wander, in pixels |
| `boil` | 0 | redraws the wobble this many times a second (hand-animated "boiling" lines); 0 keeps it still |

The editor's viewport menu has a **Painterly** toggle to look at the unpainted frame; buffer debug views and wireframe skip the pass.

**Paint that flakes off.** A `PaintLayer` component (Rendering) on an entity, or on any parent of it, makes its meshes and models look like painted things that are losing their paint: `loss` (0 to 1) is how much has come off, `flakeSize` the size of the chips in metres, `seed` picks another pattern. Under the paint is a clean, too-perfect surface: `underColor`, `underRoughness` and a fine grid (`underGrid`); `seamColor` with `seamGlow` lights the cracks along the edge of the paint. Bare surface skips the brush strokes and ink, so the made thing underneath reads clean against the painted world. From Luau: `e:setPaintLoss(0.4, {flakeSize = 0.1, seamGlow = 2})` and `e:paintLoss()`. The flakes are placed on the mesh, not the screen, so they stay put as things move and animate (skinned models included).

**Storybook orchard** (`SD_SANDBOX_SCENE=storybook`): an orchard with a deer, a hare and a scarecrow that are slowly losing their paint. P turns the painted look on and off, 1 to 5 set how much paint the deer has lost, G lights the seams, B boils the lines, [ and ] change the brush size, C switches between three camera shots, F1 free camera, H hides the help. `SD_STORYBOOK_SHOT=0`..`2` holds a shot and `SD_STORYBOOK_PAINT` sets the strength, for captures.

Limits: as you walk towards something its dabs give way to finer ones one at a time, so a little of the pattern changes while you move; surfaces seen edge on lose their dabs and paper, which would shimmer there; the under-grid only resolves within a few metres at 720p; only opaque meshes are kept clean of brush strokes where their paint is gone. The code: `render/RendererPasses.cpp` (`passPaintMask`, `passPainterly`) and, in `shaders/`, `painterly.hlsli` (how patterns are anchored), `paint_tensor`, `paint_guide`, `paint_flat`, `paint_dabs` and `painterly.frag.hlsl` in the order they run, and `paint.hlsli` for the flakes.

## Ray tracing and DLSS

On Windows with Direct3D 12 and a DXR 1.1 GPU, `RenderSettings::rayTracing` ("Ray Tracing" in the render settings, off by default) lights the opaque scene by tracing rays: soft shadows from every light, bounce light, reflections and ambient occlusion, in place of the shadow maps, SSAO, SSR, the reflection probes and the baked light. `rtSamples` (paths per pixel) and `rtBounces` trade speed for quality. `AntiAliasing::DLSS` with `dlssMode` renders at a lower resolution and upscales (DLAA: full resolution, anti-aliasing only). With both on, DLSS Ray Reconstruction also removes the noise (`rayReconstruction`); otherwise a built-in filter does. Where something is missing the renderer falls back to the rasterizer or to TAA: `renderer.rayTracingSupported()` and `dlssSupported()` tell, and `RenderStats` says what was on.

DLSS needs an RTX GPU and NVIDIA's SDK, which is not in this repository and must not be added to it. Accept its license and unpack [github.com/NVIDIA/DLSS](https://github.com/NVIDIA/DLSS) into `build/nvidia-dlss-<version>` (or set `SD_DLSS_SDK_DIR`), then configure again. Without it everything else builds the same. Read the license before shipping a game with it: it asks for attribution and for notice to NVIDIA before a commercial release.

Command line, for any game: `--rt` / `--no-rt`, `--rt-samples N`, `--rt-bounces N`, `--dlss off|dlaa|quality|balanced|performance|ultra`, `--no-rr`, and `--benchmark S` (runs S seconds after a 3 s warm-up, logs the frame rate and quits; `--gpu-timing` adds the time of each pass).

Glass and liquids: `Material::glass` (set for glTF materials with `KHR_materials_transmission`) bends and reflects light through a closed mesh by its `ior`, and tints it with the base colour once per `tintDistance` metres. Shadows through it are tinted but not focused into caustics. Without ray tracing it is blended with the colour's alpha.

Limits: transparent meshes and particles are still rasterized and don't show up in reflections; grass receives ray traced light but casts no shadow; terrain is traced as a simplified mesh with averaged colours; normal maps are not used at the far end of a ray. Debug views and wireframe use the rasterizer.

**Reading room** (F7 in the sandbox, or `SD_SANDBOX_SCENE=room`): a photorealistic interior made to show all of this off, by day and by lamplight, as a tour of twelve camera shots. Its furniture is photo-scanned (Poly Haven, CC0) and not in the repository: `python tools/fetch_showcase_assets.py` downloads about 190 MB into `build/showcase_assets`; without it the room is there but nearly empty. Five more props are our own Blender models (armillary sphere, decanter set, writing desk, ornate mirror, telescope): put their `.glb` files in `build/showcase_assets/blender`; simpler ones stand in for the desk and the mirror when they are missing. Left / Right change the shot, Tab walks around (hold the right mouse button to zoom in; the focus follows what you look at), R ray tracing, U DLSS mode, L lamplight, F depth of field, H hides the help. `SD_ROOM_SHOT=0`..`11` holds one shot, for captures and benchmarks.

Depth of field works after the upscaler: `dof_coc` keeps the blur size steady over time (the depth buffer moves by a fraction of a pixel every frame), `dof_prefilter` and `dof_gather` blur at half resolution, and `camerafx` mixes the result in.

The code: `render/RayTracingD3D12.cpp` and `render/DlssNgx.cpp` record native Direct3D 12 commands into SDL's command buffers (`rhi/D3D12Interop.h`, through a few functions `cmake/SdlInterop.cmake` appends to SDL's source), `render/RendererRt.cpp` connects them to the frame, and `shaders/rt_*.hlsl` do the work.

## Scripting

Gameplay can be written in [Luau](https://luau.org) (MIT; the VM and compiler are built into the engine, game code never sees a Luau header). Give an entity a `Script` component with the path of a `.luau` file in the assets folder:

```cpp
Entity door = world().create("Door");
world().add<Script>(door, Script{"scripts/door.luau"});   // or add a Script in the editor's inspector
```

```lua
-- assets/scripts/door.luau
local Door = {}

function Door.start(self)                 -- once, before the first update
    self.closed = self.entity:position()
    self.open = 0                         -- 0 closed .. 1 open
    self.wanted = 0
end

function Door.fixedUpdate(self, dt)       -- every fixed step (60 Hz)
    if input.pressed("E") then self.wanted = 1 - self.wanted end
    self.open = math.clamp(self.open + (self.wanted * 2 - 1) * dt, 0, 1)
    self.entity:setPosition(self.closed + vec3(0, 2.5 * self.open, 0))
end

function Door.onContact(self, other, event)   -- needs a RigidBody + CollisionShape
    if event.type == "begin" then log.info(`{other:name()} hit the door at {event.speed} m/s`) end
end

return Door
```

A script file returns a table with any of `start(self)`, `fixedUpdate(self, dt)`, `update(self, dt)` (every rendered frame), `onContact(self, other, event)`, `destroy(self)`, `onSave(self)` / `onLoad(self)` (see Saving) and `onQuit(self)` (the app is about to close: save here). `self` is a table that belongs to one entity: keep state in it; `self.entity` is the entity, and the other functions of the returned table can be called as `self:name()`. The file itself runs once and is shared by all entities that use it, and every file has its own globals.

**Order.** In each fixed step: `Scene::fixedUpdate` (C++), then the scripts' `fixedUpdate`, then navigation (agents move), then the physics step, then `onContact` for that step's contacts. Scripts therefore see what the C++ gameplay did, and the velocities and impulses they set are simulated in the same step. Per frame: `Scene::update`, then the scripts' `update`. `destroy(self)` runs at the end of the frame in which the entity was destroyed, while the entity is still valid. Nothing runs while the simulation is paused (the editor's edit mode). A `Scene` creates its `ScriptEngine` (`scene.scripts()`) when the first `Script` component shows up; scenes without scripts pay nothing.

**Errors and safety.** Compile and runtime errors go to the log as `scripts/door.luau:12: message` and never take the engine down. The instance that raised a runtime error is stopped until its file is reloaded; other instances keep running. Each call into a script has a time budget (`scripts().setCallBudget(seconds)`, default 0.1 s, 0 = no limit), so an endless loop becomes an error instead of a hang; a script that legitimately needs longer (fast-forwarding hours of an idle game) calls `script.setBudget(seconds)`, which raises its own file's budget to at most 10 s. Scripts are sandboxed: there is no `io`, `os.execute` or `loadstring`, `require` and `data.load` read only files inside the assets folder (absolute paths and `..` are refused), the libraries are read-only, and `print` writes to the log. Calling anything on a destroyed entity raises a script error (`entity:valid()` asks first).

**Hot reload.** Script files are watched like other assets (see Hot reload). A changed file is recompiled; if it has an error, the error is logged and the old version keeps running. Otherwise every instance gets a new `self` that keeps the old one's data fields (everything except functions and coroutines), and `start(self)` runs again with the new code, so write `self.speed = self.speed or 2` in `start` for values that should survive. `destroy(self)` is not called on reload.

**Modules.** `require("scripts/econ.luau")` (the extension may be left out; paths are relative to the assets folder, like `Script` paths) runs another file once and returns what it returned, cached per scene's `ScriptEngine`; every file that requires it gets the same value (however the path is spelled: `./scripts//econ` is the same file). A file that is required again while it is still loading (a cycle) raises an error, and so does one that doesn't compile or raises an error (the message names the file and line; a failed load is not cached, so fixing the file is enough; the error is reported once, by the script whose `require` raised it, so `pcall(require, path)` can handle it). When a required file changes on disk it loads again and every script that required it (also through `pcall(require, ...)`), directly or through other modules, is reloaded too; a change that doesn't compile keeps the old version.

**API.** Angles are in degrees, colours are sRGB, vectors are Luau's native `vector` type.

| | |
|---|---|
| `vec3(x, y, z)` | a vector; `v.x`, `v.y`, `v.z`, `+ - * /`, and Luau's `vector` library (`vector.magnitude`, `normalize`, `dot`, `cross`, ...) |
| `quat.identity()`, `quat.euler(pitch, yaw, roll)` or `quat.euler(v)`, `quat.angleAxis(degrees, axis)`, `quat.look(direction, up?)` | make a rotation (a table `{x, y, z, w}`); `look` turns forward (-Z) to `direction` |
| `q * q`, `q * v`, `quat.mul(a, b)`, `quat.rotate(q, v)`, `quat.inverse(q)`, `quat.slerp(a, b, t)`, `quat.toEuler(q)` | combine, rotate a vector, convert back |
| `e:position()`, `e:setPosition(v)`, `e:rotation()`, `e:setRotation(q)`, `e:euler()`, `e:setEuler(v)`, `e:scale()`, `e:setScale(v or number)` | the entity's Transform. `euler()` may return other angles than were set for the same rotation (yaw stays within ±90) |
| `e:name()`, `e:setName(s)`, `e:valid()`, `e:destroy()` | `destroy` is deferred to the end of the frame, like `World::destroy` |
| `e:addMesh(name, color?)`, `e:setColor(color)` | a `MeshRenderer` with a mesh from the renderer's `MeshLibrary` (`"cube"`, `"sphere"`, `"plane"`, or one the game added) |
| `e:setPaintLoss(loss, options?)`, `e:paintLoss()` | how much paint has come off the entity (0 to 1; adds a `PaintLayer`, see [Painted storybook look](#painted-storybook-look)); `options`: `flakeSize`, `seed`, `seamGlow`, `underGrid` |
| `e:setEmissive(color, intensity?)` | the glow of the entity's `MeshRenderer` material (HDR intensity: flames 4-20); `false` if it has none. Colours here and below are `vec3`, `{r, g, b}` or `"#rrggbb"` |
| `e:addLight{color, intensity, range, type, angle, direction, offset, shadows, volumetric, softness}` | a point light (`type = "point"`, default) or a spot light (`type = "spot"`, `angle` = full cone in degrees, default 45, shining along `direction` relative to the entity, default its -Z). Shadows are off unless `shadows = true`. Replaces an existing light |
| `e:setLight{...}`, `e:light()`, `e:removeLight()` | change only the keys given (`false` if there is no light); read `{color, intensity, range, type, angle, enabled}` or `nil`; remove it |
| `e:addRigidBody(kind?, options?)` | `kind`: `"dynamic"` (default), `"static"`, `"kinematic"`, `"sensor"`; `options`: `mass`, `friction`, `restitution`, `linearDamping`, `angularDamping`, `gravityScale`, `sensor`, `continuous`, `lockRotation` |
| `e:addBoxShape(halfExtents?)`, `e:addSphereShape(radius?)`, `e:addCapsuleShape(radius?, halfHeight?)` | the body's `CollisionShape` |
| `e:addScript(path)` | attach a script; it starts at the next update |
| `world.find(name)`, `world.create(name?, position?)`, `world.destroy(e)` | `find` returns `nil` if no entity has that `Name` |
| `input.down(key)`, `input.pressed(key)` | keys by SDL name: `"W"`, `"Space"`, `"Left Shift"`, `"Return"`, `"Up"`, `"F1"`. In `fixedUpdate`, `pressed` is true in exactly one step per tap |
| `input.mouseDown("left" / "middle" / "right")`, `input.mouseDelta()` | `local dx, dy = input.mouseDelta()` (pixels this frame) |
| `time.now()`, `time.dt()` | simulated seconds since the scene's scripts started; `dt` of the current call |
| `os.time()`, `os.date(fmt?, t?)`, `time.wallClock()` | the wall clock (Unix seconds; `wallClock` with fractions) that save timestamps use too; `os.date()` formats now |
| `time.setWallClockOffset(seconds)`, `time.wallClockOffset()` | move the wall clock (process-wide) for self-tests: "the player was away 8 hours" without waiting. Put back to 0 when the scene's script engine goes (scene change, editor stop). C++: `setWallClockOffset` in `core/WallClock.h` |
| `env.get()`, `env.get(name)`, `env.set{name = value, ...}` | the scene's `Environment`: `clearColor`, `ambient`, `ambientIntensity`, `fog`, `fogColor`, `fogStart`, `fogEnd`, `fogDensity`, `fogAnisotropy`, `fogHeight`, `fogHeightFalloff`, `fogNoise`, `fogWind`, `fogLightScattering`, `sun`, `sunDirection`, `sunColor`, `sunIntensity`, `sunShadows`, `sunVolumetric`, `sky`, `skyIntensity`, `skyHaze`, `groundColor`, `reflectionIntensity`, `bounceLight`, and from its `post`: `exposure`, `autoExposure`, `bloomIntensity`, `contrast`, `saturation`, `temperature`, `tint`, `vignette`, `filmGrain`. `get()` returns them all as a table; `set` changes only the names given (colours as for lights), from the next frame; an unknown name or a bad value raises an error and changes nothing |
| `physics.raycast(origin, direction, maxDistance?, ignore?)` | `nil`, or `{entity, point, normal, distance}` of the nearest body |
| `physics.raycastAll(origin, direction, maxDistance?, ignore?)` | every hit on the ray, nearest first (an array of the tables above) |
| `physics.sphereCast(origin, radius, direction, maxDistance?, ignore?)`, `physics.boxCast(origin, halfExtents, direction, maxDistance?, ignore?, rotation?)`, `physics.capsuleCast(origin, radius, halfHeight, direction, maxDistance?, ignore?)` | first body the swept shape touches, as a hit table, or `nil` |
| `physics.overlapSphere(centre, radius, layerMask?)`, `physics.overlapBox(centre, halfExtents, layerMask?, rotation?)` | array of the entities touching the shape |
| `physics.addImpulse(e, v)`, `physics.setLinearVelocity(e, v)`, `physics.linearVelocity(e)` | body control (see Physics) |
| `physics.hinge(e, other, anchor, axis, options?)`, `physics.fixed(e, other, options?)`, `physics.distance(e, other, min?, max?, options?)`, `physics.joint(kind, e, other, options?)` | give `e` a `PhysicsJoint` to `other` (`nil` = the world). `kind`: `"fixed"`, `"hinge"`, `"slider"`, `"distance"`, `"point"`, `"cone"`. `options`: `anchor`, `axis`, `otherAnchor`, `min` / `max` (limits, turns them on), `motorSpeed` (turns the motor on), `motorForce`, `minDistance`, `maxDistance`, `spring`, `damping`, `coneAngle`, `breakForce`, `collide` |
| `physics.setMotor(e, speed?, maxForce?)`, `physics.removeJoint(e)`, `physics.jointBroken(e)`, `physics.jointPosition(e)` | motor in degrees/s (hinge) or m/s (slider), `nil` turns it off; hinge angle or slider position |
| `audio.play(path, volume?, pitch?)` | one-shot WAV or Ogg Vorbis from the assets folder; `true` if it started |
| `audio.play3D(path, position, options?)` | a 3D voice; returns its id or `nil`. `options`: `volume`, `pitch`, `bus` (`"master"`, `"music"`, `"ambience"`, `"sfx"`, `"voice"`), `loop`, `priority`, `volumeVariation`, `pitchVariation`, `cooldown`, `maxInstances`, `fadeIn`, `spatial`, `minDistance`, `maxDistance`, `rolloff` (`"inverse"`, `"linear"`, `"exponential"`), `spread`, `doppler`, `airAbsorption`, `occlusion`, `reverbSend` |
| `audio.stop(id, fade?)`, `audio.playing(id)`, `audio.setVoicePosition(id, position)` | control a voice from `play3D` |
| `audio.setBusVolume(bus, volume, fade?)`, `audio.busVolume(bus)`, `audio.setBusMuted(bus, muted)` | bus control (see Audio) |
| `e:addAudioSource(path, options?)` | an `AudioSource` on the entity; `options` as `play3D` plus `autoPlay` (default `true`) and `variants` (more paths, one picked per play) |
| `e:addParticles(preset?)` | a `ParticleEmitter` from a built-in preset: `"fire"`, `"smoke"`, `"sparks"`, `"dust"`, `"rain"`, `"magic"` (none = the default emitter) |
| `particles.emit(e, n)`, `particles.play(e)`, `particles.stop(e, clear?)`, `particles.playing(e)`, `particles.count(e)` | control the entity's emitter (see Particles); `emit` adds `n` particles at the next update, `stop` lets living particles fade out unless `clear` |
| `cutscene.play(e)`, `cutscene.stop(e)`, `cutscene.pause(e, paused?)`, `cutscene.playing(e)`, `cutscene.time(e)`, `cutscene.setTime(e, t)`, `cutscene.duration(e)`, `cutscene.active()` | control the entity's `CutscenePlayer` (see Cutscenes); `active` is true while any cutscene plays |
| `e:addNavAgent(options?)` | a `NavAgent` (see Navigation); `options`: `radius`, `height`, `maxSpeed`, `acceleration`, `stoppingDistance`, `avoidance`, `faceMovement` |
| `nav.findPath(from, to)`, `nav.isReachable(from, to)` | array of the path's corner points (empty when there is none); whether there is one |
| `nav.nearest(point)`, `nav.randomPoint(centre?, radius?)`, `nav.raycast(from, to)` | closest navmesh point or `nil`; a random reachable point within `radius` of `centre` (anywhere without one); `nil` if the straight walk is clear, else `{point, normal, t}` |
| `nav.setDestination(e, point)`, `nav.arrived(e)`, `nav.stop(e)`, `nav.velocity(e)` | drive a `NavAgent`; `setDestination` returns `false` if the entity has no `NavAgent` or the point is off the navmesh |
| `terrain.height(pos)` or `terrain.height(x, z)`, `terrain.normal(pos)`, `terrain.layer(pos)` | ground height (world y) under a position, or `nil` off the terrain; the surface normal (straight up off the terrain); the index (from 0) of the material layer that dominates there, or `nil` |
| `terrain.raycast(origin, direction, maxDistance?)` | `nil`, or `{entity, point, normal, distance}`: exact against the heightmap, without the physics |
| `terrain.raise(pos, radius, metres)`, `terrain.smooth(pos, radius, strength?)`, `terrain.flatten(pos, radius, strength?)`, `terrain.paint(pos, radius, layer, strength?)` | sculpt or paint the terrain under `pos` (negative `metres` digs; `flatten` goes toward `pos.y`); `true` if there was a terrain. The collision and the navmesh follow at the next step |
| `fluid.create(pos, preset?)`, `fluid.spawnBox(e, a, b, velocity?)`, `fluid.spawnSphere(e, centre, radius, velocity?)`, `fluid.clear(e)`, `fluid.reset()` | a new entity with a `Fluid` (`"water"`, `"oil"`, `"honey"`, `"slime"`, `"lava"`, `"milk"`, `"mud"`, `"blood"`; see Fluids); add liquid (returns the particles added); empty one liquid; put every liquid back to its initial fill |
| `fluid.count(e?)`, `fluid.countInBox(a, b, e?)`, `fluid.countInSphere(centre, radius, e?)`, `fluid.litresInBox(a, b, e?)`, `fluid.wet(point, radius?)`, `fluid.asleep(e)` | particles of one liquid or of all; how much is in a region (is the cup full, did the acid reach the door); whether liquid is at a point; whether the liquid is at rest |
| `fluid.push(centre, radius, velocity, e?)`, `fluid.blast(centre, radius, speed, e?)` | add velocity around a point, fading out to `radius`; or push the liquid away from it |
| `fluid.setEmitting(emitter, on)`, `fluid.emitted(emitter)`, `fluid.drained(drain)` | turn a `FluidEmitter` on or off; particles it has added / a `FluidDrain` has removed so far |
| `water.create(pos, sizeX, sizeZ, depth)`, `water.sample(point)`, `water.height(point)`, `water.depth(point)`, `water.underwater(point)`, `water.splash(point, strength?, radius?)` | a new `WaterVolume` entity; `nil` or `{entity, height, depth, normal, flow}` for the water at a point; the surface's world y (`nil` without water); metres under the surface (0 when not); a ring of ripples at a point |
| `save.set(key, value)`, `save.get(key, default?)` | the save game's globals (see Saving): booleans, numbers (full double precision; whole numbers that fit are stored as int), strings, vec3, `big`, and tables of those (arrays and maps, nested); `get` returns the same shape (a new table); `set(key, nil)` removes |
| `save.save(slot, summary?, {world = false, thumbnail = false}?)`, `save.load(slot)` | save / load a slot at the end of the frame (`world = false`: a data-only save, see Saving; `thumbnail = false`: no screenshot, for autosaves). `load` reads and checks the slot at once: `true`, or `false` and the reason (no save, a damaged file, a newer game version) and nothing happens, so a game can keep the bad file (`save.restoreBackup`) instead of saving over it |
| `save.peek(slot)` | the slot's globals as a table (`{key = value}`, values as `save.get` returns them) without loading it; or `nil` and the reason |
| `save.restoreBackup(slot)` | put the slot's previous save back (every save keeps one, see Saving); `true`, or `false` and the reason |
| `save.exists(slot)`, `save.delete(slot)`, `save.timestamp(slot)`, `save.info(slot)`, `save.list()` | does it exist; delete it (and its thumbnail and backup); its Unix time or `nil`; `{slot, summary, timestamp, playTime, gameVersion, dataOnly}` or `nil`; all of them, newest first |
| `save.quicksave()`, `save.quickload()` | save to / load from the quicksave slot at the end of the frame |
| `big(x)`, `big.new(mantissa, exponent)`, `big.zero`, `big.one` | numbers past 1e308 (see below): `x` a number, a big or a string such as `"1.5e400"` |
| `+ - * / // ^`, unary `-`, `==`, `<`, `<=`, `tostring(b)`, `..` | with a big or a number on either side (`^` takes fractional powers: `big("1e900") ^ 0.5`). Luau compares only two bigs with `==` / `<`: use `big.eq / lt / le / gt / ge(a, b)`, which take numbers and numeric strings too |
| `b:log10()`, `b:floor()`, `b:ceil()`, `b:abs()`, `b:tonumber()`, `b:tostring()`, `b:mantissa()`, `b:exponent()` | `tonumber` is `math.huge` past 1e308; `mantissa` is in [1, 10), `exponent` a whole number. Each also as `big.log10(x)` etc. |
| `big.max(a, b)`, `big.min(a, b)`, `big.pow(a, p)`, `big.isbig(v)` | |
| `big.sumGeometric(base, ratio, n)`, `big.maxAffordable(budget, base, ratio)` | idle-game prices: the cost of the next `n` items when the first costs `base` and each next one `ratio` times more (a big), and how many `budget` buys (a number); `base` and `budget` may be bigs, `n` up to ~1e15 |
| `fmt.number(x, notation?, digits?)` | `x` a number or big; below a million plainly with separators (`"1,234"`, `"12.5"`, `999.96` -> `"1,000"`), above in `"short"` (default: `1.50M`, K M B T Qa Qi Sx Sp Oc No Dc, then `aa`, `ab` .. `zz`), `"sci"` (`1.50e400`) or `"eng"` (`12.00e399`); `digits` decimals (default 2, at most 15) |
| `fmt.duration(seconds)` | `"45s"`, `"3m 20s"`, `"3h 12m"`, `"14h"`, `"2d 4h"` |
| `data.load(path)`, `data.decode(text)`, `data.encode(value, pretty?)` | a JSON file under the assets folder as a table (objects -> tables, arrays -> 1-based tables, `null` -> `nil`, `//` comments allowed); JSON text <-> value (bigs as `{"$big": "1.5e400"}`, `math.huge` and NaN as `{"$num": "inf"}`) |
| `require(path)` | another `.luau` file's return value (see Modules) |
| `app.quit(exitCode?)` | close the app at the end of the frame (`onQuit` runs first); `Application::run` returns `exitCode` (a whole number; NaN raises an error) |
| `script.setBudget(seconds)`, `script.budget()` | the call budget of the calling script's file (0.001 .. 10 s, applies to the running call too; from a required file's function, the budget of the entity script whose hook called it; not allowed at the top level of a required file); the budget of the running call |
| `ui.panel{...}`, `ui.button{...}`, `ui.label{...}`, `ui.slider{...}`, ... `ui.find(id)`, `node:setText(s)`, `node:show()` | build and drive the scene's game UI (see UI) |
| `log.info(...)`, `log.warn(...)`, `log.error(...)`, `print(...)` | to the engine log, prefixed `[script]` |
| `onSave(self)`, `onLoad(self)` | a save game is about to capture `self`; `self` was restored from a save (instead of `start`); the save's globals are already in place |
| `onQuit(self)` | the app is about to close; `save.save` here is still written |
| `onContact(self, other, event)` | `event.type` is `"begin"` or `"end"`; `point`, `normal` (from this entity toward `other`) and `speed` are set on `"begin"`. On `"end"`, `other` may already be destroyed |

**Big numbers.** Idle games outgrow doubles (1e308) quickly. `big` (C++: `BigNum` in `math/BigNum.h`) is a mantissa and a whole exponent, so it reaches about 10^(10^15) with a double's 16 digits of precision. Every finite double (above 2.2e-308) is stored as a plain double, so `big(1234) + 1 == big(1235)` and `big(1.37e300) == big("1.37e300")` exactly. `big("inf")` (also what `big.maxAffordable` returns for a series a budget buys out) stays infinite: `inf * 0.5`, `inf / 2` and `inf ^ 0.5` are `inf`, `x / inf` is 0. Dividing by zero, a negative number to a fractional power, `inf - inf`, `inf * 0`, `inf / inf`, a NaN (`big(0/0)`) and an unreadable string raise script errors. Bigs work in `save.set`, in `self` (save games and hot reload keep them) and in `data.encode`, and `fmt.number` writes them:

```lua
local glow = big(0)
local cost = big.sumGeometric(big("1e320"), 1.0711, 10)        -- price of the next 10 lamps
if big.ge(glow, cost) then glow = glow - cost end
local n = big.maxAffordable(glow, big("1e320"), 1.0711)        -- "Buy max"
label:setText(fmt.number(glow, settings.notation) .. " Glow")  -- "1.50e400", "25.00aa", "1,234"
```

From C++, `scene.scripts().run("print(world.find('Door'):position())")` runs a line of Luau in the same sandbox (a console, tests), and `errorCount()` / `lastError()` report what went wrong. The sandbox's script scene (key 5) shows spinning objects, a spawner that throws balls and a trigger zone, all in `sandbox/assets/scripts/`.

## UI

`engine/src/ui/` is a retained-mode toolkit for game menus, HUDs, dialogue boxes, inventories and settings screens (the editor's Dear ImGui is for tools only). Every `Scene` has a `UiContext` (`ui()`, created on first use): the Application gives it input before the fixed steps, so it can eat the clicks and keys it uses, and draws it after `render()` on top of everything (above `Overlay2D` shapes, below `Overlay2D` fades). The sandbox's UI demo (key 0, `sandbox/src/UiScene.cpp`) has all of it.

```cpp
void onEnter() override {
    UiContext& ui = this->ui();
    auto& menu = ui.root().add<UiPanel>();
    menu.anchorTo(anchor::Center).setPadding(40).setGap(12).setWidth(px(520));
    menu.setModal(true);                                  // focus and clicks stay inside
    menu.add<UiLabel>("<b>PAUSED</b>").setFontSize(48);
    menu.add<UiButton>("Resume").onClick([&] { menu.hide(UiTransition::Scale); });
    menu.add<UiSlider>(0.0f, 1.0f, app().audio().busVolume(Bus::Music))
        .onChange([this](float v) { app().audio().setBusVolume(Bus::Music, v); });
    menu.add<UiToggle>("Fullscreen").setTooltip("Uses the desktop resolution");
    menu.onBack([&] { menu.hide(); return true; });       // Esc / B
    ui.focusFirst();
}
```

**Text.** `Font::load("fonts/Inter-Regular.ttf")` loads a TrueType / OpenType font (stb_truetype); glyphs are rasterised on first use into a signed-distance-field atlas, so the same atlas draws crisp text at any size and scale. `layoutText(text, format, maxWidth)` handles UTF-8, kerning, word wrap (long words split), `\n`, alignment and rich-text tags: `<color=#rrggbb[aa]>`, `<b>` (the format's bold font), `<size=32>` / `<size=150%>`, `<br>`, `<<` for a literal `<`. The UI uses Inter Regular / SemiBold from `assets/fonts/` (SIL Open Font License, `LICENSE-Inter.txt`) unless the theme names other fonts. The old bitmap-font `Overlay2D` API is unchanged.

**Layout.** Sizes are UI units at a reference resolution (`setReferenceResolution({1920, 1080}, match)`; the scale is `(w/1920)^(1-match) * (h/1080)^match`, so `match` 0 follows the width, 1 the height, 0.5 both). A node lays its children out in a column (default) or `row()`, with `padding`, `margin`, `gap`, `justify` (main axis: start, center, end, space between / around) and `align` (cross axis: start, center, end, stretch). Widths and heights are `px(n)`, `percent(n)` of the parent's inner box, `fill(weight)` for a share of the leftover space, or `autoSize()` (content: text, children). `setWrap()` wraps rows into grids. `anchorTo(anchor::TopRight, offset)` takes a node out of the flow and pins it to a point of its parent (HUD corners; the pivot defaults to the same point).

**Widgets** (`ui/UiWidgets.h`): `UiPanel` (colour, rounded corners, border, soft shadow, or a 9-slice `style.image`), `UiLabel` (rich, wrapped), `UiImage`, `UiButton`, `UiToggle`, `UiSlider`, `UiProgressBar` (eases toward its value), `UiScrollView` / `UiList` (clipped; wheel, focus scrolls into view), `UiTextInput` (single line; typed text, Backspace, Enter submits), `UiDropdown` (a popup list), tooltips (`setTooltip`, after `tooltipDelay`), and `UiDialogueBox` (speaker, `Typewriter` reveal, choices: `say(speaker, text, {"Yes", "No"})` + `onChoice(fn)`; -1 = continue). Every node has `text()` / `setText`, `value()` / `setValue`, `onClick`, `onChange(float)`, `onSubmit(string)`, `onBack`, `onFocus`, `setVisible`, `setEnabled`, and `show(UiTransition::SlideUp)` / `hide(UiTransition::Fade)` (fade, slide, scale with tweens). `remove()` is deferred, so it is safe in callbacks.

**Styles.** A `UiTheme` (default `UiTheme::dark()`) has a `UiStyle` per widget kind; each style has `normal`, `hover`, `pressed`, `focused` and `disabled` visuals (background, border, text, accent colours, border width, scale and offset), a corner radius, shadow, font size, and optional hover / click sounds played on the UI bus (the `"ui"` alias of the voice bus). Widgets blend between states over `style.transition` seconds. `ui.setTheme(theme)` restyles everything; change `node.style` for one widget.

**Input.** Mouse: hover, press with capture (sliders keep dragging outside), wheel scrolls the list under the cursor. Keyboard and gamepad: arrows / d-pad / left stick move focus to the nearest focusable widget in that direction (with key repeat), Tab / Shift+Tab in order, Enter / Space / A activate (Space only while the focus ring shows: after a mouse click the clicked button keeps an invisible focus, and Space stays the game's), Esc / B call the focused node's `onBack`, then its ancestors', then `UiContext::onBack`. Sliders take left / right while focused. While a `setModal(true)` node is shown, focus and clicks stay inside it. The focus ring shows once keys or a gamepad are used. **Consumption:** while the cursor is over a panel or widget (or dragging one), `Input::held/pressed(MouseButton)` and `wheelDelta()` read false / 0 for gameplay (the `raw*` versions still work); keys and buttons the UI acts on are consumed with `Input::consumePress`, and typing into a text field eats key presses. A HUD panel that should let clicks through calls `setBlocksInput(false)`.

**Gamepads** (`Input`): pads connect and disconnect automatically (SDL3 gamepad API; numbered in connection order, `-1` = any pad). `held / pressed / released(SDL_GAMEPAD_BUTTON_SOUTH, pad)`, `pressedSinceLastStep` for fixed steps, `leftStick()`, `rightStick()`, `leftTrigger()`, `rightTrigger()` with `gamepadDeadZone` (0.2, rescaled), `gamepadCount()`, `gamepadsAddedThisFrame()`, and `lastDevice()` (keyboard / mouse or gamepad).

**Rendering.** `UiDrawList` (`Renderer::uiDrawList()`) batches quads for one pipeline (`shaders/ui.*.hlsl`): rounded rectangles with borders by signed distance, soft shadows, textured and 9-slice images and SDF text, with scissor clip rectangles for scroll views. You can draw on it directly for custom HUD elements.

**Scripts.** The `ui` library builds the same widgets from Luau; a widget is created on the root and `children = {...}` moves nodes into it:

```lua
ui.panel{id = "pause", anchor = "center", padding = 32, gap = 12, width = 520, modal = true,
    onBack = function() ui.find("pause"):hide() end,
    children = {
        ui.label{text = "<b>PAUSED</b>", fontSize = 48},
        ui.button{text = "Resume", onClick = function() ui.find("pause"):hide("scale") end},
        ui.slider{min = 0, max = 1, value = audio.busVolume("music"), onChange = function(v) audio.setBusVolume("music", v) end},
        ui.dropdown{options = {"Low", "High"}, value = 1},
    }}
```

Constructors: `ui.node`, `ui.panel`, `ui.label`, `ui.button`, `ui.toggle`, `ui.slider`, `ui.progress`, `ui.scroll`, `ui.input`, `ui.dropdown`, `ui.image` (a string argument sets the text). Props: `id`, `text`, `value`, `width` / `height` (number, `"50%"`, `"fill"`, `"auto"`), `minWidth`, `minHeight`, `maxHeight`, `padding` / `margin` (number, `{h, v}` or `{l, t, r, b}`), `gap`, `direction` (`"row"`, `"column"`), `align`, `justify`, `wrap`, `anchor` (`"center"`, `"topleft"`, `"bottomright"`, ... or `{x, y}`), `offset`, `pivot`, `visible`, `enabled`, `modal`, `blocksInput`, `focusable`, `tooltip`, `fontSize`, `bold`, `textAlign`, `color`, `background` (plus `hoverBackground`, `pressedBackground`, `disabledBackground`), `borderColor`, `borderWidth`, `shadow` (`false` or a colour), `radius`, `min`, `max`, `step`, `showValue`, `options`, `placeholder`, `maxLength`, `showText`, `image` (asset path, inside the assets folder like `data.load`'s: a `ui.image`'s picture, on any other node a 9-slice background tinted by `background`), `slice` (9-slice border in texture pixels: number or `{l, t, r, b}`), `sliceScale`, `tint`, `preserveAspect`, `nineSlice` (the last three for `ui.image`), `children`, and the callbacks `onClick()`, `onChange(value)`, `onSubmit(text)`, `onBack()` (return `false` to pass it on). `ui.root()`, `ui.find(id)`, `ui.focus(node)`, `ui.focused()`. Node methods: `setText`, `text`, `setValue`, `value`, `show(transition?, seconds?)`, `hide(...)` (`"fade"`, `"slideUp"`, `"slideDown"`, `"slideLeft"`, `"slideRight"`, `"scale"`, `"none"`), `setVisible`, `visible`, `setEnabled`, `set{props}`, `add(child)`, `find(id)`, `remove`, `clear`, `click`, `focus`, `id`, `type`, `index`, `setIndex(i)` (order among its siblings, from 1). Errors in callbacks are reported like other script errors; using a removed node raises one.


**UI documents** (`ui/UiDocument.h`) are UI trees saved as JSON (`.ui.json`), made in the editor's UI Editor or by hand, and loaded by the game:

```cpp
#include <Standard.h>   // ui/UiDocument.h
UiNode* menu = ui::loadDocumentFile("ui/pause_menu.ui.json", ui().root()); // assets-relative or absolute
menu->find("resume")->onClick([menu] { menu->hide(UiTransition::Fade); });
menu->find<UiSlider>("volume")->onChange([this](float v) { app().audio().setBusVolume(Bus::Master, v); });
```

From Luau: `local menu = ui.load("ui/pause_menu.ui.json")`. A document is `{"format": "standard.ui", "version": 1, "reference": [1920, 1080], "match": 0.5, "root": {...}}`; each node has a `type` (`node`, `panel`, `label`, `image`, `button`, `toggle`, `slider`, `progress`, `scroll`, `input`, `dropdown`), a `name` (what `find` looks up) and only the values that differ from a fresh node of its type under the theme: `text`, sizes (`200`, `"50%"`, `"fill"`, `"fill:2"`, `"auto"`), `padding` / `margin` (a number, `[h, v]` or `[l, t, r, b]`), `direction`, `align`, `justify`, `gap`, `anchor` / `pivot` / `offset` (an anchor makes the node absolute), `style` (`radius`, `fontSize`, `normal` / `hover` / `pressed` / `focused` / `disabled` with colours as `"#rrggbb[aa]"`...), the widget's values (`value`, `min`, `max`, `on`, `options`, `image`...) and `children`. `ui::saveDocument(node, info)` writes one back (the editor saves with it), `ui::nodeToJson` / `nodeFromJson` copy a single subtree. Images load through the Application's renderer (`ui::setDefaultTextureLoader`; `LoadOptions::loadTexture` for another one). Dialogue boxes are not saved in documents. `Renderer::renderUi(list, target, size, clear)` draws a `UiDrawList` into an offscreen `UiRenderTarget` (`renderUiImage` reads it back), as the editor's canvas and thumbnails do.

## Saving

Save games keep the play state of the running scene (checkpoints, quicksave, save slots); they are separate from the editor's scene files. `app().saves()` (`save/SaveSystem.h`) does it all:

```cpp
SaveSystem& saves = app().saves();
saves.setGameVersion(3, 2);                       // your data version; saves from 2 still load
saves.globals().setInt("quest.mill", 2);          // game-wide flags: bool, int, float, double, BigNum, string, vec3, JSON data
saves.save("slot1", *this, "Chapter 2 - The Mill");
for (const SaveMeta& m : saves.list()) ...        // newest first: slot, summary, timestamp, playTime, sceneName, thumbnail
if (SaveResult r = saves.load("slot1", *this); !r) showError(r.error);
saves.autosave(*this, 120.0);                     // no more than every two minutes of play
saves.requestLoad(SaveSystem::kQuickSlot);        // from mid-frame code: runs at the end of the frame
saves.save("idle", *this, "", {.world = false});  // data-only: globals, script data, data.game; no world
```

- **Where:** `SDL_GetPrefPath(AppConfig::orgName, AppConfig::appName)/saves/<slot>.save` (compact JSON) and `<slot>.png`, a 256-pixel-wide thumbnail captured from the next frame (`SaveOptions::thumbnail = false` skips it, for autosaves; saves made while the app quits never get one, as no frame follows). Writes go to a `.tmp` file that is renamed over the old save, so a crash or a full disk never destroys the previous save.
- **Backups:** before each write the previous file is copied to `<slot>.save.bak` if it is a readable save, so the backup always loads; `saves.restoreBackup(slot)` (Luau `save.restoreBackup`) puts it back, `hasBackup(slot)` asks. A previous file that doesn't read is moved aside to `<slot>.save.corrupt` instead (one is kept), never just overwritten. `remove(slot)` deletes all of them.
- **What:** every entity with its reflected components under its entity id (so `Parent`, `PhysicsJoint::other`, `Entity` fields and entities held in scripts keep pointing at the right thing), the camera and environment, body velocities and sleep state, `Animator` clip / time / cross-fade, `ParticleEmitter` play state (not the particles), `NavAgent` destinations, the data fields of every script's `self`, the globals, the play time and whatever `Scene::onSave(SaveData&)` writes into `data.game` (a JSON object: the player controller, timers, a `GameState`).
- **Load** restores *in place*: entities that aren't in the save are destroyed (what was destroyed since the level started stays destroyed), missing ones are created again with their saved id (spawned things come back), and every reflected component is replaced by the saved one. A component that saves exactly as it was saved is put back as it is, so meshes made in code and collision points survive on entities that still exist; register meshes in the `MeshLibrary` (`renderer.meshes().add(name, mesh)`) so spawned entities come back with theirs. Bodies and joints are rebuilt at the saved poses with the saved velocities, then `Scene::onLoad(const SaveData&)` runs, then each script's `onLoad(self)` (its `start` isn't called again). Joints are rebuilt from the restored pose, so hinge and slider limits count from there.
- **Same scene:** load into the scene the save came from. A save records `Scene::name` (set by `createScene`); a requested load of a save from another registered scene switches to it first. Build the level the same way every time (a scene file, or code that creates entities in a fixed order) so ids match. There is no separate save id: scene files keep entity ids and loads give them back.
- **Globals first:** a load puts the save's globals and play time in place *before* the scene is restored, so `Scene::onLoad` and the scripts' `onLoad(self)` read the loaded values (they are put back if the restore fails).
- **Globals' types:** `SaveGlobals` holds bool, int, float, double, `BigNum`, string, vec3 and free-form JSON data (`setData` / `getData`; Luau tables). The number types convert to each other on reading. From Luau, `save.set` stores whole numbers that fit as int and every other number as a full-precision double; files from before doubles existed (their `"float"` values) still load.
- **Data-only saves** (`{.world = false}`, Luau `save.save(slot, summary, {world = false})`) hold the globals, every script's `self` data and `data.game`, but no entities, camera or physics. Use them when the scene is built by code (or a scene file) that may change between versions of the game, as in an idle game whose state is all in scripts: a load leaves the world and the running scripts as they are, calls `Scene::onLoad`, and writes each script's saved `self` fields into the running `self` of the entity that now has the same name and script file (else the same id), then calls its `onLoad(self)`; other scripts are left alone (nothing starts again). Entity handles stored in `self` are not remapped. `restoreScene` / `load` handle both kinds (`SaveMeta::dataOnly` tells them apart).
- **From Luau:** `save.save / load / peek / restoreBackup / exists / delete / timestamp / info / list` (see Scripting); saves and loads run at the end of the frame, and a `save.save` made in `onQuit` is written before the app exits. `math.huge` and NaN, which JSON can't hold, are saved as `{"$num": "inf"}` inside tables and `self`.
- **Timestamps** come from the wall clock of `core/WallClock.h`, which tests move with `setWallClockOffset(seconds)` (Luau `time.setWallClockOffset`): offline progress ("you were away 3 hours") is testable without waiting.
- **Not saved:** tweens and timers, playing sounds, live particles, script module locals, and C++ members of your Scene (write them in `onSave`).
- **Errors:** a corrupt file, a file from a newer engine (`kSaveFormatVersion`) or a game version outside `setGameVersion` is refused with a message in `SaveResult::error` and skipped by `list()`; the scene is left untouched. Nothing throws.
- Lower level: `captureScene(scene)` / `restoreScene(scene, data)` and `saveDataToString` / `saveDataFromString` (`save/SaveGame.h`) work without an Application (tests, tools).

The sandbox's physics playground and walk room quicksave with F5 and quickload with F9.

## Jobs

`app().jobs()` (`core/Jobs.h`) is a small pool of worker threads (cores - 2, at least one; `AppConfig::jobWorkers`) for work that must not stall a frame: file reads, parsing, decoding.

```cpp
auto data = std::make_shared<LevelData>();
JobHandle h = app().jobs().submit([data] { *data = parseLevel(readFile("big.json")); }, // on a worker
                                  [this, data] { spawn(*data); });                     // main thread, later
if (h.done()) ...             // finished (or dropped by shutdown: h.cancelled())
app().jobs().wait(h);         // blocks, running queued jobs itself meanwhile (no deadlock from inside a job)
app().jobs().runOnMainThread([] { ... });  // from any thread
```

- A job must not touch the World, physics, the Renderer or anything else that is main-thread only; do that in the continuation. Continuations run once per frame, right after the asset watcher, for at most `AppConfig::jobContinuationBudgetMs` (2 ms; at least one per frame), so a burst spreads over frames.
- `SD_PROFILE_SCOPE` works in jobs: a Tracy zone on the worker's own thread with `SD_PROFILE=ON`; `ProfileStats` (the F3 overlay) is main-thread only and leaves worker scopes out.
- Shutdown (end of the Application, or `shutdown()`) drops jobs that haven't started and every queued continuation, finishes the running ones and joins the workers. `JobSystem(0)` runs every job inline (tools, deterministic tests).

**Async assets.** `renderer.loadModelAsync(path)` and `loadTextureAsync(path, srgb)` return at once: the glTF is parsed (or the image decoded) on a worker and uploaded to the GPU on the main thread within a per-frame budget (`renderer.asyncLoader().setBudget(bytes, ms)`, default 24 MiB / 4 ms, at least one upload per frame). Until then a model has no parts and `Model::loading` is true (it draws nothing), a texture is a 1x1 placeholder. They share the cache with `loadModel` / `loadTexture`, so an asset loads once, and a synchronous load of an asset that is still in flight finishes it on the spot. `AsyncLoader` (`assets/AsyncLoader.h`) is GPU-free and can load a game's own asset types the same way; `asyncLoader().stats()` has the queue lengths and the last frame's upload bytes and time.

## Streaming

For levels bigger than one scene: the level is cut into cells, each an ordinary scene file plus its bounds, and a `WorldStreamer` (`streaming/WorldStreamer.h`) loads the cells around one or more sources (the player, the camera) and unloads the ones left behind.

```cpp
// Once, offline or at build time: cut a big scene into 64 m cells.
SceneSplitOptions opts;
opts.cellSize = 64.0f;
opts.outputDir = "assets/levels/island";
opts.name = "island";                                // island_<x>_<z>.scene + island.streaming.json
splitSceneFile("assets/levels/island.scene", opts);  // or: sandbox --split-scene island.scene out 64 island

// In the level's Scene:
Renderer& r = app().renderer();
m_streamer = std::make_unique<WorldStreamer>(world(), &app().jobs(), SerializeContext{
    .meshes = &r.meshes(),
    .loadModel = [&r](const std::string& p) { return r.loadModelAsync(p); },
    .loadTexture = [&r](const std::string& p, bool srgb) { return r.loadTextureAsync(p, srgb); }});
m_streamer->loadManifest(assets::path("levels/island/island.streaming.json"));
m_player = m_streamer->addSource(camera.position);
m_streamer->flush();                                 // the start area, before the first frame
// each frame (update):
m_streamer->setSource(m_player, playerPosition);
m_streamer->update();
```

- **Manifest** (`StreamingManifest`, JSON `standard.streaming`): `loadRadius`, `unloadRadius` and the cells, each with `id`, `file` (relative to the manifest), `min` / `max` bounds and a `priority`. A cell starts loading when a source comes within `loadRadius` of its bounds and unloads when every source is farther than `unloadRadius`; the gap between the two is hysteresis, so walking along a border doesn't thrash.
- **Loading order and budget:** in range cells load highest priority first, then nearest first, at most `maxConcurrentLoads` (4) at a time. A worker reads and parses the file and lists the models and textures it uses; the main thread requests them (through the context: async above) and, with `waitForAssets`, waits until the models are uploaded so a cell appears whole. Then the entities are created on the main thread within `instantiateBudgetMs` (3 ms; at least one cell per update). A cell is created in one go, so keep cells to a few hundred entities.
- **Cells' entities** get a `StreamedCell{cellId}` component; unloading destroys every entity with the tag (and their children). Tag an entity you spawn to have it saved and unloaded with that cell. `onCellLoaded` / `onCellUnloading` callbacks let gameplay hook in.
- **Physics** bodies come and go with the entities. **Navigation** with `NavMeshSettings::trackStatics` (the default) rebuilds the tiles under static bodies that arrive or leave: build the navmesh with `NavMeshSettings::bounds` covering the whole level (tiles exist only inside the first build's bounds) and spread the work with `navigation().setTileBudget(n)` (tiles per fixed step).
- **Changes persist:** when a cell has loaded, a hash of its serialized entities is kept; when it unloads it is serialized again and, if anything differs (a crate was pushed, something destroyed, a tagged entity spawned), the serialized cell is kept in memory and loaded instead of the file next time. A box you moved stays moved. (Dynamic bodies settling by a hair after a load count as a change too; that only costs the snapshot's memory.) `trackChanges = false` turns this off; `discardSnapshot(id)` resets a cell.
- **Save games:** the entities of loaded cells are saved like any others (with their tag). `saveState()` holds the rest, the snapshots of changed cells and the load hashes; write it in `Scene::onSave` (`data.game["streaming"] = m_streamer->saveState()`) and pass it to `restoreState` in `Scene::onLoad`. After a load the cells whose entities came back count as loaded, loads in flight are forgotten, the snapshots are the saved ones, and the next `update()` streams in and out from there. So every cell is exactly as it was at save time: loaded cells from the save, unloaded changed cells from their snapshots, the rest from their files.
- **Splitter:** `splitScene` / `splitSceneFile` / `splitWorld` (`streaming/SceneSplitter.h`) put every root entity, with all of its children, into the grid cell its position falls in, keep components and ids exactly (it works on the JSON, no GPU needed) and write the cell files plus the manifest; an optional filter leaves always-loaded entities out.
- `stats()` (loaded / loading / changed cells, entity count, time spent instantiating and unloading last frame) and `debugLines()` (cell boxes: green loaded, yellow loading, grey unloaded) are for HUDs; the sandbox's key 9 scene shows both.

## Models from Blender

1. In Blender: File > Export > glTF 2.0. Format **glTF Binary (.glb)**, keep **+Y Up** checked (the default), and under Include tick **Selected Objects** if you only want part of the scene. Apply modifiers if you use any.
2. Put the .glb in your game's `assets/models/` folder.
3. Load and place it:

```cpp
ModelRef crate = app().renderer().loadModel("models/crate.glb");   // cached by path
Entity e = world().create(Transform{{0, 0, 0}});
world().add<ModelRenderer>(e, ModelRenderer{crate});
```

Supported: meshes (triangles), node hierarchy transforms, base color (factor and texture, PNG/JPG embedded or external), emissive (with emissive strength), alpha blend, unlit. Also normal, metal/roughness and occlusion maps, skins and animation clips (see Animation), empties, and point and spot lights. Not yet: KTX2 textures, Draco compression. Blender units are metres, matching the engine. `tools/make_sandbox_models.py` generates the sandbox's crate.glb.

### Models built from parts

For machines and guns whose parts move, glow, break off or are swapped on their own. Add a `ModelParts` (`scene/ModelParts.h`) next to the `ModelRenderer` and everything goes by the names in the file:

```cpp
auto& parts = world().add<ModelParts>(e, rover);
parts.move("turret", Transform{{}, aim});             // a bone, an object or an empty, with all that hangs on it
parts.follow("wheel_FL", wheelEntity);                // or carried by an entity (physics)
parts.glow("eye_lamp", red, 4.0f);                    // its glowing material and the real light named after it
parts.fit("barrel", longBarrel);                      // another model on the empty "slot_barrel"
Loose plate = breakOff(world(), e, "plate_front");    // an entity of its own; "scar_plate_front" shows
mat4 muzzle = nodeWorldMatrix(world(), e, "muzzle");  // the fitted barrel's, if that has one
```

| Name in Blender | What it does |
| --- | --- |
| `plate_front` | A piece. |
| `plate_front.bolts` | More of the same piece: moves, hides and breaks off with it (on a bone of its own, it moves with that bone). In the same material it is joined into the same draw. |
| `plate_front.detail_wires` | The same, but only drawn up close, without a shadow. |
| `plate_front.lod1`, `.lod2` | Drawn instead of the whole piece when the model is small on screen (`DetailSteps`). |
| `scar_plate_front` | Hidden until `plate_front` has broken off. `wreck_...` is hidden until the game shows it. |
| `eye_lamp.light` | A point or spot light that goes with the piece, its glow included. |
| `slot_barrel`, `mount` | An empty that takes another model; the empty in that model that goes on it (without one, its origin). |

- **Cost:** a piece on one bone or object is drawn instanced, so a hundred machines take about as many draw calls as one. Only a piece skinned to several bones is a draw of its own per machine. Linked duplicates (Alt+D) share their mesh.
- **Lights:** tick **Punctual Lights** and set Lighting Mode to **Unitless** when exporting; then 12.6 W is a brightness of 1 at one metre. They cast no shadows and fade out with distance. A frame draws 32 point and spot lights in all, so give a machine one or two and switch off what armour covers.
- `model_check file.glb` lists pieces, draws, triangles, lights and slots, and names what won't work.

**Interchangeable gun parts** (`gameplay/Loadout.h`): a JSON file of the game lists the slots of each gun, the parts, and what each part changes (`set`, `mul`, `add`). `fitPart` keeps to the rules or says why not, `applyLoadout` changes any struct described with `reflect` by field name, and `showLoadout` puts the models in the slots. All sets come first, then multiplications, then additions, then the limits, so the order of fitting never matters.

`SD_SANDBOX_SCENE=machines` shows all of it with boxes from `tools/make_part_models.py`.

Textures on their own: `Material{color, emissive, unlit, app().renderer().loadTexture("textures/stone.png")}`.

Conventions: right-handed, +Y up, cameras look down -Z, colors are sRGB, gameplay runs in `fixedUpdate` at a fixed 60 Hz and rendering interpolates between steps.
