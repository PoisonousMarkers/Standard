// Viewport overlays: the compact toolbar in the top-left corner of the viewport (in
// the style of Godot's and Unreal's viewport menus), the view-axis gizmo and stats.
#include "ViewportOverlay.h"
#include "AnimationPreview.h"
#include "ParticleWidgets.h"
#include "TerrainTools.h"
#include "Theme.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

namespace sd::editor {

namespace {

float scale() { return ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }

ImU32 rgba(float r, float g, float b, float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, a)); }

// Translucent overlay button. `active` tints it with the accent colour.
bool overlayButton(const char* label, bool active, const char* tip, const char* shortcut = nullptr) {
    const theme::Palette& p = theme::palette();
    const ImVec4 bg(0.08f, 0.09f, 0.11f, 0.78f);
    ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.55f) : bg);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.7f) : ImVec4(0.20f, 0.22f, 0.26f, 0.92f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.8f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.93f, 0.95f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.07f));
    const bool clicked = ImGui::Button(label);
    ImGui::PopStyleColor(5);
    if (tip && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
        if (ImGui::BeginTooltip()) {
            ImGui::TextUnformatted(tip);
            if (shortcut && *shortcut) {
                ImGui::SameLine();
                ImGui::TextDisabled("%s", shortcut);
            }
            ImGui::EndTooltip();
        }
    }
    return clicked;
}

// A dropdown button: opens popup `id` just below itself. Returns true while the popup is
// open (then call ImGui::EndPopup()).
bool dropdown(Editor& ed, const char* id, const std::string& label, const char* tip, bool active = false) {
    const float s = scale();
    const std::string text = label + "  " ICON_FA_ANGLE_DOWN "###" + id;
    if (overlayButton(text.c_str(), active, tip)) ImGui::OpenPopup(id);
    if (ed.viewport().openMenu == id && ImGui::GetFrameCount() > 10) { // after the first layout frames (they close popups)
        ImGui::OpenPopup(id);
        ed.viewport().openMenu.clear();
    }
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 4.0f * s));
    ImGui::SetNextWindowBgAlpha(0.97f);
    return ImGui::BeginPopup(id);
}

void menuHeader(const char* text) {
    ImGui::PushFont(theme::fonts().bold, 0.0f);
    ImGui::TextDisabled("%s", text);
    ImGui::PopFont();
}

const char* shadingIcon(ViewShading s) {
    switch (s) {
    case ViewShading::Lit: return ICON_FA_SUN;
    case ViewShading::Unlit: return ICON_FA_PALETTE;
    case ViewShading::Wireframe: return ICON_FA_DRAW_POLYGON;
    case ViewShading::LightingOnly: return ICON_FA_LIGHTBULB;
    case ViewShading::Normals: return ICON_FA_COMPASS;
    case ViewShading::Depth: return ICON_FA_LAYER_GROUP;
    case ViewShading::LightComplexity: return ICON_FA_FIRE;
    case ViewShading::ProbeInfluence: return ICON_FA_CIRCLE_HALF_STROKE;
    default: return ICON_FA_FLASK;
    }
}

const char* viewIcon(ViewAxis a, bool ortho) {
    if (a == ViewAxis::Perspective || (a == ViewAxis::User && !ortho)) return ICON_FA_CUBE;
    return ICON_FA_VECTOR_SQUARE;
}

} // namespace

bool drawViewportToolbar(Editor& ed, ImVec2 pos, ImVec2 size) {
    Editor::ViewportState& v = ed.viewport();
    Camera& cam = v.camera;
    const float s = scale();
    (void)size;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f * s, 4.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f * s, 4.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 6.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * s, 8.0f * s));
    ImGui::SetCursorScreenPos(ImVec2(pos.x + 8.0f * s, pos.y + 8.0f * s));
    const ImVec2 start = ImGui::GetCursorScreenPos();
    bool menuOpen = false;

    // --- View ---
    {
        std::string label = std::string(viewIcon(v.viewAxis, cam.orthographic)) + "  " +
                            (v.viewAxis == ViewAxis::User ? (cam.orthographic ? "Orthographic" : "Perspective") : viewAxisName(v.viewAxis));
        if (dropdown(ed, "View", label, "View direction and projection")) {
            menuOpen = true;
            menuHeader("View");
            struct Item {
                ViewAxis axis;
                const char* keys;
            };
            const Item items[] = {{ViewAxis::Perspective, ""},       {ViewAxis::Top, "Num 7"},   {ViewAxis::Bottom, "Ctrl+Num 7"},
                                  {ViewAxis::Front, "Num 1"},        {ViewAxis::Back, "Ctrl+Num 1"}, {ViewAxis::Right, "Num 3"},
                                  {ViewAxis::Left, "Ctrl+Num 3"}};
            for (const Item& it : items) {
                const bool sel = v.viewAxis == it.axis;
                if (ImGui::MenuItem(viewAxisName(it.axis), it.keys, sel)) ed.setViewAxis(it.axis);
                if (it.axis == ViewAxis::Perspective) ImGui::Separator();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Orthographic", "Num 5", cam.orthographic)) ed.setOrthographic(!cam.orthographic);
            if (ImGui::MenuItem("Frame Selected", "F", false, ed.isSelectedValid())) ed.focusSelection();
            ImGui::EndPopup();
        }
    }
    ImGui::SameLine();

    // --- Shading ---
    {
        const std::string label = std::string(shadingIcon(v.shading)) + "  " + viewShadingName(v.shading);
        if (dropdown(ed, "Shading", label, "Shading mode and render toggles (editor only, not saved)")) {
            menuOpen = true;
            menuHeader("Shading");
            auto mode = [&](ViewShading m, bool enabled = true, const char* why = nullptr) {
                std::string text = std::string(shadingIcon(m)) + "  " + viewShadingName(m);
                if (ImGui::MenuItem(text.c_str(), nullptr, v.shading == m, enabled)) v.shading = m;
                if (!enabled && why) ImGui::SetItemTooltip("%s", why);
            };
            mode(ViewShading::Lit);
            mode(ViewShading::Unlit);
            mode(ViewShading::Wireframe, ed.app().renderer().supportsWireframe(), "This GPU has no line fill mode");
            mode(ViewShading::LightingOnly);
            mode(ViewShading::Normals);
            mode(ViewShading::Depth, !cam.orthographic || v.gameCamera, "Perspective views only");
            if (ImGui::BeginMenu(ICON_FA_FLASK "  Buffers")) {
                for (ViewShading m : {ViewShading::Roughness, ViewShading::Metallic, ViewShading::AO, ViewShading::Shadows, ViewShading::Reflections})
                    if (ImGui::MenuItem(viewShadingName(m), nullptr, v.shading == m)) v.shading = m;
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu(ICON_FA_LIGHTBULB "  Lighting")) {
                if (ImGui::MenuItem(viewShadingName(ViewShading::LightComplexity), nullptr, v.shading == ViewShading::LightComplexity))
                    v.shading = ViewShading::LightComplexity;
                ImGui::SetItemTooltip("How many lights reach each pixel (the sun counts as one): blue for few, through green and yellow, to red for 8 or more");
                if (ImGui::MenuItem(viewShadingName(ViewShading::ProbeInfluence), nullptr, v.shading == ViewShading::ProbeInfluence))
                    v.shading = ViewShading::ProbeInfluence;
                ImGui::SetItemTooltip("Which baked reflection probe each surface uses (a colour per probe, fading at the blend\n"
                                      "distance), tinted teal where the light probe volume applies; grey: the sky / camera probe");
                ImGui::EndMenu();
            }
            ImGui::Separator();
            menuHeader("Show");
            ImGui::MenuItem(ICON_FA_LIGHTBULB "  Work Light", nullptr, &v.workLight);
            ImGui::SetItemTooltip("A light that follows the view, for dark scenes");
            ImGui::MenuItem(ICON_FA_SMOG "  Fog", nullptr, &v.showFog);
            ImGui::MenuItem(ICON_FA_WAND_MAGIC_SPARKLES "  Post-Processing", nullptr, &v.showPost);
            ImGui::MenuItem(ICON_FA_PAINTBRUSH "  Painterly", nullptr, &v.showPainterly);
            ImGui::SetItemTooltip("The scene's painted storybook look (Scene Settings > Post > Painterly)");
            ImGui::MenuItem(ICON_FA_CIRCLE_HALF_STROKE "  Shadows", nullptr, &v.showShadows);
            ImGui::EndPopup();
        }
    }
    ImGui::SameLine();

    // --- Gizmos ---
    {
        if (dropdown(ed, "Gizmos", ICON_FA_EYE, "Grid, icons and helpers drawn over the scene")) {
            menuOpen = true;
            menuHeader("Gizmos");
            ImGui::MenuItem(ICON_FA_BORDER_ALL "  Grid", nullptr, &v.showGrid);
            ImGui::BeginDisabled(!v.showGrid);
            ImGui::SetNextItemWidth(150.0f * s);
            ImGui::SliderFloat("Cell size", &v.gridSize, 0.1f, 10.0f, "%.2g m", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetNextItemWidth(150.0f * s);
            ImGui::SliderFloat("Fade distance", &v.gridFade, 0.25f, 4.0f, "x%.2g", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
            ImGui::EndDisabled();
            ImGui::Separator();
            ImGui::MenuItem(ICON_FA_LIGHTBULB "  Light Icons", nullptr, &v.showIcons);
            ImGui::MenuItem(ICON_FA_VIDEO "  Camera", nullptr, &v.showCameraIcons);
            ImGui::MenuItem(ICON_FA_FIRE_FLAME_CURVED "  Particle Emitters", nullptr, &v.showEmitterIcons);
            ImGui::SetItemTooltip("Emitter icons (click to select) and the selected emitter's shape");
            ImGui::MenuItem(ICON_FA_CUBES "  Trigger / Area Boxes", nullptr, &v.showVolumes);
            ImGui::MenuItem(ICON_FA_CIRCLE_HALF_STROKE "  Probes", nullptr, &v.showProbes);
            ImGui::SetItemTooltip("Reflection probes and light probe volumes: their boxes, and spheres showing what was baked");
            ImGui::MenuItem(ICON_FA_LINK "  Joints", nullptr, &v.showJoints);
            ImGui::SetItemTooltip("Anchor, axis and limits of the selected PhysicsJoints");
            ImGui::MenuItem(ICON_FA_BONE "  Bones", nullptr, &v.showBones);
            ImGui::SetItemTooltip("Skeletons of the selected skinned models, in the pose shown (animation preview included)");
            ImGui::MenuItem(ICON_FA_VOLUME_HIGH "  Audio", nullptr, &v.showAudio);
            ImGui::SetItemTooltip("AudioSource icons (click to select), the selected sources' min / max distance\nand ReverbZone shapes with their blend distance");
            ImGui::MenuItem(ICON_FA_DROPLET "  Fluids", nullptr, &v.showFluids);
            ImGui::SetItemTooltip("Fluid, emitter, drain and water volume icons (click to select),\nand the selected ones' fill, bounds, nozzle and boxes");
            ImGui::MenuItem(ICON_FA_ROUTE "  Navmesh", nullptr, &v.showNavMesh);
            ImGui::SetItemTooltip("The baked navmesh: walkable area and its edges (Navigation panel bakes it)");
            ImGui::MenuItem(ICON_FA_EXPAND "  Selection Outline", nullptr, &v.showOutline);
            ImGui::SetNextItemWidth(150.0f * s);
            ImGui::SliderFloat("Icon size", &v.iconScale, 0.5f, 2.0f, "x%.2g", ImGuiSliderFlags_AlwaysClamp);
            ImGui::Separator();
            menuHeader("Physics");
            if (const Command* c = ed.commands().find("view.physicsDebug");
                c && ImGui::MenuItem(ICON_FA_SHAPES "  Physics Debug Draw", c->shortcut.c_str(), ed.prefs().physicsDebug))
                ed.runCommand(c->id);
            ImGui::SetItemTooltip("Collision shapes and joints as wireframes (editor view only, saved in the preferences)");
            ImGui::EndPopup();
        }
    }
    ImGui::SameLine();

    // --- Camera ---
    {
        char speed[32];
        std::snprintf(speed, sizeof(speed), "%.3g m/s", v.moveSpeed);
        if (dropdown(ed, "Camera", std::string(ICON_FA_VIDEO "  ") + speed, "Camera speed, field of view, game camera and bookmarks")) {
            menuOpen = true;
            menuHeader("Camera");
            ImGui::SetNextItemWidth(170.0f * s);
            ImGui::SliderFloat("Speed", &v.moveSpeed, 0.25f, 200.0f, "%.3g m/s", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
            float fov = math::degrees(cam.fovY);
            ImGui::BeginDisabled(cam.orthographic);
            ImGui::SetNextItemWidth(170.0f * s);
            if (ImGui::SliderFloat("Field of view", &fov, 20.0f, 120.0f, "%.0f deg", ImGuiSliderFlags_AlwaysClamp)) cam.fovY = math::radians(fov);
            ImGui::EndDisabled();
            if (cam.orthographic) {
                ImGui::SetNextItemWidth(170.0f * s);
                ImGui::SliderFloat("View size", &cam.orthoSize, 0.1f, 1000.0f, "%.3g m", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
            }
            ImGui::Separator();
            menuHeader("Game Camera");
            if (ImGui::MenuItem(ICON_FA_VIDEO "  Preview Game Camera", nullptr, v.gameCamera)) v.gameCamera = !v.gameCamera;
            if (ImGui::MenuItem(ICON_FA_CAMERA "  Align Game Camera with View", nullptr, false, !ed.playing())) ed.alignGameCameraWithView();
            if (ImGui::MenuItem(ICON_FA_EYE "  Align View with Game Camera")) ed.alignViewWithGameCamera();
            ImGui::Separator();
            menuHeader("Bookmarks");
            bool anyMark = false;
            for (int i = 1; i <= 9; ++i) {
                if (!ed.hasBookmark(i)) continue;
                anyMark = true;
                char label[48], keys[8];
                std::snprintf(label, sizeof(label), ICON_FA_BOOKMARK "  Bookmark %d", i);
                std::snprintf(keys, sizeof(keys), "%d", i);
                if (ImGui::MenuItem(label, keys)) ed.recallBookmark(i);
            }
            if (!anyMark) ImGui::TextDisabled("None yet: Ctrl+1..9 saves the view");
            if (ImGui::BeginMenu(ICON_FA_FLOPPY_DISK "  Save View as Bookmark")) {
                for (int i = 1; i <= 9; ++i) {
                    char label[32], keys[16];
                    std::snprintf(label, sizeof(label), "Bookmark %d", i);
                    std::snprintf(keys, sizeof(keys), "Ctrl+%d", i);
                    if (ImGui::MenuItem(label, keys, ed.hasBookmark(i))) ed.storeBookmark(i);
                }
                ImGui::EndMenu();
            }
            ImGui::EndPopup();
        }
    }

    // --- Toggles ---
    ImGui::SameLine(0, 10.0f * s);
    if (!ed.playing()) {
        if (overlayButton(v.gizmoCenter ? ICON_FA_CROSSHAIRS "  Center" : ICON_FA_CROSSHAIRS "  Pivot", v.gizmoCenter,
                          "Gizmo position: the active entity's pivot, or the centre of the selection"))
            v.gizmoCenter = !v.gizmoCenter;
        ImGui::SameLine();
        if (overlayButton(ICON_FA_ARROWS_DOWN_TO_LINE "##surface", v.surfaceSnap,
                          "Snap to surface: moving with the gizmo drops the selection onto what is under the cursor\n"
                          "(hold Ctrl+Shift while dragging for the same). Drop to floor: End"))
            v.surfaceSnap = !v.surfaceSnap;
        ImGui::SameLine();
        drawTerrainToolbarButton(ed); // TerrainTools.cpp
        ImGui::SameLine();
    }
    if (overlayButton(ICON_FA_GAUGE_HIGH "##stats", v.showStats, "Frame stats: FPS, draw calls, triangles")) v.showStats = !v.showStats;
    ImGui::SameLine();
    overlayButton(ICON_FA_CIRCLE_QUESTION "##help", false, nullptr);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) && ImGui::BeginTooltip()) {
        menuHeader("Viewport controls");
        const char* rows[][2] = {{"Right mouse + WASD / QE", "Fly (wheel: speed, Shift: fast)"},
                                 {"Alt + left mouse", "Orbit"},
                                 {"Middle mouse", "Pan"},
                                 {"Wheel", "Zoom (toward the cursor)"},
                                 {"F", "Frame selected"},
                                 {"W / E / R", "Move / rotate / scale gizmo"},
                                 {"Left drag", "Box select (Ctrl / Shift adds)"},
                                 {"Ctrl / Shift + click", "Add or remove"},
                                 {"Num 1 / 3 / 7 (+Ctrl)", "Front / right / top view (opposite)"},
                                 {"Num 5", "Orthographic on / off"},
                                 {"Ctrl+1..9 / 1..9", "Save / recall a camera bookmark"},
                                 {"End", "Drop the selection to the floor"},
                                 {"Ctrl+Shift + drag gizmo", "Snap to surface"},
                                 {"V + drag move gizmo", "Snap a vertex onto the vertex under the cursor"},
                                 {"Ctrl+Shift+G", "Snap the selection to the grid"}};
        if (ImGui::BeginTable("##keys", 2, ImGuiTableFlags_SizingFixedFit)) {
            for (auto& r : rows) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(r[0]);
                ImGui::TableSetColumnIndex(1);
                ImGui::TextDisabled("%s", r[1]);
            }
            ImGui::EndTable();
        }
        ImGui::EndTooltip();
    }
    const ImVec2 end = ImGui::GetItemRectMax();
    ImGui::PopStyleVar(6);

    const ImVec2 m = ImGui::GetMousePos();
    const bool over = m.x >= start.x - 4.0f && m.y >= start.y - 4.0f && m.x <= end.x + 4.0f && m.y <= end.y + 4.0f;
    return over || menuOpen;
}

bool drawAxisGizmo(Editor& ed, ImDrawList* dl, ImVec2 center, float radius, const mat4& view) {
    Editor::ViewportState& v = ed.viewport();
    const ImVec2 mouse = ImGui::GetMousePos();
    const float dx = mouse.x - center.x, dy = mouse.y - center.y;
    const bool hovered = v.hovered && dx * dx + dy * dy <= (radius + 8.0f) * (radius + 8.0f);
    if (hovered) dl->AddCircleFilled(center, radius + 8.0f, rgba(1, 1, 1, 0.08f), 48);

    struct Handle {
        int axis;     // 0 x, 1 y, 2 z
        bool positive;
        ImVec2 at;
        float depth;  // view-space z (larger = nearer the viewer)
    };
    const mat3 rot(view);
    Handle handles[6];
    int n = 0;
    for (int i = 0; i < 3; ++i) {
        vec3 axis{0.0f};
        axis[i] = 1.0f;
        const vec3 d = rot * axis;
        for (int sign = 0; sign < 2; ++sign) {
            const float k = sign == 0 ? 1.0f : -1.0f;
            handles[n++] = {i, sign == 0, ImVec2(center.x + d.x * k * radius, center.y - d.y * k * radius), d.z * k};
        }
    }
    std::sort(handles, handles + 6, [](const Handle& a, const Handle& b) { return a.depth < b.depth; });
    const vec3 colors[3] = {{0.93f, 0.30f, 0.33f}, {0.45f, 0.80f, 0.25f}, {0.27f, 0.52f, 0.95f}};
    const float r = std::max(7.0f, radius * 0.24f);

    // Which handle the mouse is on (the nearest one wins).
    int hot = -1;
    if (hovered) {
        for (int i = 5; i >= 0; --i) {
            const float hx = mouse.x - handles[i].at.x, hy = mouse.y - handles[i].at.y;
            if (hx * hx + hy * hy <= r * r * 1.3f) {
                hot = i;
                break;
            }
        }
    }
    for (int i = 0; i < 6; ++i) {
        const Handle& h = handles[i];
        const vec3 c = colors[h.axis];
        const float fade = 0.55f + 0.45f * math::saturate(h.depth * 0.5f + 0.5f);
        if (h.positive) {
            dl->AddLine(center, h.at, rgba(c.r, c.g, c.b, 0.9f * fade), 2.0f);
            dl->AddCircleFilled(h.at, r, rgba(c.r * fade, c.g * fade, c.b * fade, 1.0f), 24);
            if (i == hot) dl->AddCircle(h.at, r + 1.0f, rgba(1, 1, 1, 0.95f), 24, 2.0f);
            const char label[2] = {static_cast<char>('X' + h.axis), 0};
            const ImVec2 ts = ImGui::CalcTextSize(label);
            dl->AddText(ImVec2(h.at.x - ts.x * 0.5f, h.at.y - ts.y * 0.5f), rgba(0.05f, 0.05f, 0.06f, 1.0f), label);
        } else {
            dl->AddCircleFilled(h.at, r * 0.8f, rgba(c.r, c.g, c.b, 0.25f * fade), 24);
            dl->AddCircle(h.at, r * 0.8f, rgba(c.r, c.g, c.b, 0.85f * fade), 24, 1.5f);
            if (i == hot) dl->AddCircleFilled(h.at, r * 0.8f, rgba(c.r, c.g, c.b, 0.6f), 24);
        }
    }
    // Centre: orthographic toggle.
    const float cr = r * 0.75f;
    const bool centerHot = hovered && hot < 0 && dx * dx + dy * dy <= cr * cr * 1.5f;
    if (hovered) dl->AddCircleFilled(center, cr, rgba(1, 1, 1, centerHot ? 0.35f : 0.12f), 24);
    if (centerHot) ImGui::SetTooltip(v.camera.orthographic ? "Switch to perspective (Num 5)" : "Switch to orthographic (Num 5)");
    else if (hot >= 0) {
        static const char* names[3][2] = {{"Left", "Right"}, {"Bottom", "Top"}, {"Back", "Front"}};
        ImGui::SetTooltip("%s view", names[handles[hot].axis][handles[hot].positive ? 1 : 0]);
    }

    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ed.playing()) {
        if (centerHot) {
            ed.setOrthographic(!v.camera.orthographic);
        } else if (hot >= 0) {
            // Clicking an axis looks along it from that side, e.g. +Y = from above.
            static const ViewAxis views[3][2] = {{ViewAxis::Left, ViewAxis::Right}, {ViewAxis::Bottom, ViewAxis::Top}, {ViewAxis::Back, ViewAxis::Front}};
            ed.setViewAxis(views[handles[hot].axis][handles[hot].positive ? 1 : 0]);
        }
    }
    return hovered;
}

bool drawParticlePreviewPanel(Editor& ed, ImVec2 bottomRight) {
    Editor::ViewportState& v = ed.viewport();
    const std::vector<Entity> emitters = previewEmitters(ed);
    if (emitters.empty() && !v.simulateParticles) return false;
    World& w = ed.world();
    size_t particles = 0;
    for (Entity e : emitters)
        if (const ParticleEmitter* em = w.tryGet<ParticleEmitter>(e)) particles += em->particleCount();

    const float s = scale();
    const ImVec2 pad(10.0f * s, 8.0f * s);
    const float width = std::round(268.0f * s);
    const float lh = ImGui::GetTextLineHeight();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f * s, 4.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f * s, 4.0f * s));
    const float frame = ImGui::GetFrameHeight();
    const float height = pad.y * 2.0f + lh + 6.0f * s + frame + 6.0f * s + lh;
    const ImVec2 a(bottomRight.x - width, bottomRight.y - height), b = bottomRight;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, rgba(0.06f, 0.07f, 0.085f, 0.86f), 6.0f * s);
    dl->AddRect(a, b, rgba(1.0f, 1.0f, 1.0f, 0.07f), 6.0f * s);

    // Title: what is previewed.
    char title[96];
    if (emitters.size() == 1) std::snprintf(title, sizeof(title), ICON_FA_FIRE_FLAME_CURVED "  %s", ed.entityLabel(emitters.front()).c_str());
    else std::snprintf(title, sizeof(title), ICON_FA_FIRE_FLAME_CURVED "  %zu particle emitters", emitters.size());
    ImGui::PushFont(theme::fonts().bold, 0.0f);
    dl->AddText(ImVec2(a.x + pad.x, a.y + pad.y), rgba(1.0f, 0.74f, 0.42f, 1.0f), title);
    ImGui::PopFont();
    const char* tag = v.simulateParticles ? (v.simulatePaused ? "PAUSED" : "SIMULATING") : "EDIT";
    const ImVec2 ts = ImGui::CalcTextSize(tag);
    dl->AddText(ImVec2(b.x - pad.x - ts.x, a.y + pad.y), v.simulateParticles && !v.simulatePaused ? rgba(0.45f, 0.9f, 0.45f, 1.0f) : rgba(0.7f, 0.72f, 0.76f, 0.9f), tag);

    // Play / pause, restart, stop, speed.
    ImGui::SetCursorScreenPos(ImVec2(a.x + pad.x, a.y + pad.y + lh + 6.0f * s));
    const bool running = v.simulateParticles && !v.simulatePaused;
    if (overlayButton(running ? ICON_FA_PAUSE "##simulate" : ICON_FA_PLAY "##simulate", running,
                      running ? "Pause the preview" : "Simulate the selected emitters without entering Play", "Alt+S")) {
        if (!v.simulateParticles) setParticleSimulation(ed, true);
        else v.simulatePaused = !v.simulatePaused;
    }
    ImGui::SameLine();
    if (overlayButton(ICON_FA_ROTATE_RIGHT "##restart", false, "Restart from the beginning", "Alt+R")) restartParticleSimulation(ed);
    ImGui::SameLine();
    ImGui::BeginDisabled(!v.simulateParticles);
    if (overlayButton(ICON_FA_STOP "##stopsim", false, "Stop and clear the particles")) setParticleSimulation(ed, false);
    ImGui::EndDisabled();
    ImGui::SameLine(0.0f, 8.0f * s);
    ImGui::SetNextItemWidth(b.x - pad.x - ImGui::GetCursorScreenPos().x);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.12f, 0.13f, 0.16f, 0.9f));
    ImGui::DragFloat("##simspeed", &v.simulateSpeed, 0.01f, 0.05f, 4.0f, "Speed x%.2g", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
    ImGui::PopStyleColor();
    ImGui::SetItemTooltip("Preview speed: drag, or double-click to type");
    const bool overWidgets = ImGui::IsItemActive();

    char info[96];
    std::snprintf(info, sizeof(info), "Time %.2f s     Particles %zu", v.simulateTime, particles);
    dl->AddText(ImVec2(a.x + pad.x, b.y - pad.y - lh), rgba(0.85f, 0.87f, 0.9f, 0.95f), info);
    ImGui::PopStyleVar(4);

    const ImVec2 m = ImGui::GetMousePos();
    return overWidgets || (m.x >= a.x && m.y >= a.y && m.x <= b.x && m.y <= b.y);
}

bool drawAnimationPreviewPanel(Editor& ed, ImVec2 bottomRight) {
    if (ed.playing()) return false;
    const AnimationPreviewState& st = animationPreview();
    const Entity e = st.active ? st.entity : ed.selected();
    const Model* model = animatedModel(ed, e);
    if (!model || model->animations.empty()) return false;

    const float s = scale();
    const ImVec2 pad(10.0f * s, 8.0f * s);
    const float width = std::round(300.0f * s);
    const float lh = ImGui::GetTextLineHeight();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f * s, 4.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f * s);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f * s, 4.0f * s));
    const float frame = ImGui::GetFrameHeight();
    const float barH = std::round(10.0f * s);
    const float height = pad.y * 2.0f + lh + 6.0f * s + frame + 8.0f * s + barH + 6.0f * s + lh;
    const ImVec2 a(bottomRight.x - width, bottomRight.y - height), b = bottomRight;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, rgba(0.06f, 0.07f, 0.085f, 0.86f), 6.0f * s);
    dl->AddRect(a, b, rgba(1.0f, 1.0f, 1.0f, 0.07f), 6.0f * s);

    char title[96];
    std::snprintf(title, sizeof(title), ICON_FA_PERSON_RUNNING "  %s", ed.entityLabel(e).c_str());
    ImGui::PushFont(theme::fonts().bold, 0.0f);
    dl->AddText(ImVec2(a.x + pad.x, a.y + pad.y), rgba(0.55f, 0.95f, 1.0f, 1.0f), title);
    ImGui::PopFont();
    const char* tag = st.active ? (st.playing ? "PREVIEW" : "PAUSED") : "REST POSE";
    const ImVec2 ts = ImGui::CalcTextSize(tag);
    dl->AddText(ImVec2(b.x - pad.x - ts.x, a.y + pad.y), st.active && st.playing ? rgba(0.45f, 0.9f, 0.45f, 1.0f) : rgba(0.7f, 0.72f, 0.76f, 0.9f), tag);

    // Play / pause, restart, stop, clip.
    ImGui::SetCursorScreenPos(ImVec2(a.x + pad.x, a.y + pad.y + lh + 6.0f * s));
    const bool running = st.active && st.playing;
    if (overlayButton(running ? ICON_FA_PAUSE "##animplay" : ICON_FA_PLAY "##animplay", running,
                      running ? "Pause the preview" : "Preview the clip without entering Play (not saved)")) {
        if (!st.active) startAnimationPreview(ed, e, model->animations.front().name);
        else if (!st.playing && !st.loop && st.time >= animationPreviewDuration(ed) - 1e-4f) {
            setAnimationPreviewTime(ed, 0.0f);
            pauseAnimationPreview(false);
        } else pauseAnimationPreview(st.playing);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!st.active);
    if (overlayButton(ICON_FA_BACKWARD_STEP "##animstart", false, "Back to the start")) setAnimationPreviewTime(ed, 0.0f);
    ImGui::SameLine();
    if (overlayButton(ICON_FA_STOP "##animstop", false, "Stop (back to the rest pose)")) stopAnimationPreview(ed);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (overlayButton(ICON_FA_REPEAT "##animloop", st.loop, st.loop ? "Looping" : "Playing once")) setAnimationPreviewLoop(!st.loop);
    ImGui::SameLine(0.0f, 8.0f * s);
    ImGui::SetNextItemWidth(b.x - pad.x - ImGui::GetCursorScreenPos().x);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.12f, 0.13f, 0.16f, 0.9f));
    const std::string current = st.active ? st.clip : std::string("(pick a clip)");
    bool overWidgets = false;
    if (ImGui::BeginCombo("##animclip", current.c_str())) {
        overWidgets = true;
        for (const AnimationClip& c : model->animations)
            if (ImGui::Selectable(c.name.c_str(), st.active && c.name == st.clip)) startAnimationPreview(ed, e, c.name);
        ImGui::EndCombo();
    }
    ImGui::PopStyleColor();

    // Scrub bar.
    const float duration = st.active ? animationPreviewDuration(ed) : 0.0f;
    const ImVec2 ba(a.x + pad.x, ImGui::GetCursorScreenPos().y + 4.0f * s), bb(b.x - pad.x, ba.y + barH);
    ImGui::SetCursorScreenPos(ba);
    ImGui::InvisibleButton("##animscrub", ImVec2(bb.x - ba.x, barH));
    static bool resume = false;
    if (ImGui::IsItemActivated()) resume = st.playing;
    if (ImGui::IsItemActive() && st.active && duration > 0.0f) {
        pauseAnimationPreview(true);
        setAnimationPreviewTime(ed, std::clamp((ImGui::GetIO().MousePos.x - ba.x) / (bb.x - ba.x), 0.0f, 1.0f) * duration);
        overWidgets = true;
    }
    if (ImGui::IsItemDeactivated() && resume) pauseAnimationPreview(false);
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    const theme::Palette& p = theme::palette();
    dl->AddRectFilled(ba, bb, rgba(0.12f, 0.13f, 0.16f, 0.95f), barH * 0.5f);
    if (duration > 0.0f) {
        const float x = ba.x + (bb.x - ba.x) * std::clamp(st.time / duration, 0.0f, 1.0f);
        dl->AddRectFilled(ba, ImVec2(x, bb.y), theme::u32(p.accent, 0.8f), barH * 0.5f);
        dl->AddCircleFilled(ImVec2(x, (ba.y + bb.y) * 0.5f), barH * 0.7f, rgba(0.95f, 0.96f, 0.98f, 1.0f), 16);
    }

    char info[96];
    if (st.active) std::snprintf(info, sizeof(info), "%.2f / %.2f s     x%.2g speed", st.time, duration, st.speed);
    else std::snprintf(info, sizeof(info), "%zu clips", model->animations.size());
    dl->AddText(ImVec2(a.x + pad.x, b.y - pad.y - lh), rgba(0.85f, 0.87f, 0.9f, 0.95f), info);
    ImGui::PopStyleVar(4);

    const ImVec2 m = ImGui::GetMousePos();
    return overWidgets || (m.x >= a.x && m.y >= a.y && m.x <= b.x && m.y <= b.y);
}

void drawViewportStats(Editor& ed, ImDrawList* dl, ImVec2 topRight) {
    const FrameTiming& t = ed.app().timing();
    const RenderStats& r = ed.app().renderer().stats();
    char lines[10][64];
    int n = 0;
    const double ms = t.fps > 0.0 ? 1000.0 / t.fps : t.frameSeconds * 1000.0; // smoothed, like the status bar
    std::snprintf(lines[n++], 64, "%.0f FPS  %.2f ms", t.fps, ms);
    // GPU time of the measured frames (render passes, fence-timed: render/GpuTimer.h): the
    // median of the last 31, so a hitch (or a shader compiled on first use) doesn't stick, and
    // the pass that took longest in the newest frame.
    static std::array<float, 31> gpuRing{};
    static size_t gpuCount = 0, gpuHead = 0;
    static u64 gpuFrame = 0;
    const GpuFrameTiming& gpu = ed.app().renderer().gpuFrameTiming();
    if (gpu.frame == 0) gpuCount = 0;
    else if (gpu.frame != gpuFrame) {
        gpuFrame = gpu.frame;
        gpuRing[gpuHead] = gpu.gpuMs;
        gpuHead = (gpuHead + 1) % gpuRing.size();
        gpuCount = std::min(gpuCount + 1, gpuRing.size());
    }
    const int gpuLine = n;
    if (gpuCount > 0) {
        std::array<float, 31> sorted = gpuRing;
        std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(gpuCount));
        const float median = sorted[gpuCount / 2];
        const char* top = "";
        float topMs = -1.0f;
        for (const GpuPassTime& p : gpu.passes)
            if (p.gpuMs > topMs) topMs = p.gpuMs, top = p.name;
        std::snprintf(lines[n++], 64, "GPU  %.2f ms  (%s %.2f)", static_cast<double>(median), top, static_cast<double>(topMs));
    } else {
        std::snprintf(lines[n++], 64, "GPU  measuring...");
    }
    std::snprintf(lines[n++], 64, "Draw calls  %u", r.drawCalls);
    std::snprintf(lines[n++], 64, "Triangles  %u", r.triangles);
    std::snprintf(lines[n++], 64, "Instances  %u", r.instances);
    std::snprintf(lines[n++], 64, "Lights  %u  (%u shadowed)", r.lights, r.shadowedLights);
    std::snprintf(lines[n++], 64, "Render  %d x %d", r.renderSize.x, r.renderSize.y);
    std::snprintf(lines[n++], 64, "Entities  %zu", ed.world().size());
    std::snprintf(lines[n++], 64, "Particles  %zu", particleCount(ed.world()));
    const float s = scale();
    const float lh = ImGui::GetTextLineHeight() + 1.0f * s;
    float w = 0.0f;
    for (int i = 0; i < n; ++i) w = std::max(w, ImGui::CalcTextSize(lines[i]).x);
    const ImVec2 a(topRight.x - w - 16.0f * s, topRight.y), b(topRight.x, topRight.y + lh * n + 10.0f * s);
    dl->AddRectFilled(a, b, rgba(0.05f, 0.06f, 0.07f, 0.72f), 5.0f * s);
    const ImU32 fpsColor = ms < 17.0 ? rgba(0.45f, 0.9f, 0.45f, 1.0f) : ms < 34.0 ? rgba(1.0f, 0.8f, 0.3f, 1.0f) : rgba(1.0f, 0.4f, 0.35f, 1.0f);
    for (int i = 0; i < n; ++i) {
        const float tw = ImGui::CalcTextSize(lines[i]).x;
        const ImU32 col = i == 0 ? fpsColor : i == gpuLine ? rgba(0.78f, 0.66f, 1.0f, 1.0f) : rgba(0.85f, 0.87f, 0.9f, 0.95f);
        dl->AddText(ImVec2(b.x - 8.0f * s - tw, a.y + 5.0f * s + lh * i), col, lines[i]);
    }
}

} // namespace sd::editor
