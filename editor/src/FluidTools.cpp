// Liquids in the editor: create commands, the preset row, gizmos and the wave preview
// (FluidTools.h).
#include "FluidTools.h"
#include "Theme.h"
#include "app/Application.h"
#include "app/Scene.h"
#include "fluid/Fluid.h"
#include "fluid/FluidSystem.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <vector>

namespace sd::editor {

namespace {

float uiScale() { return ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }

FluidSystem& fluids(Editor& ed) { return ed.app().scene()->fluids(); }

// The selected Fluid, for a new emitter or drain to work on.
Entity selectedFluid(Editor& ed) {
    World& w = ed.world();
    for (Entity e : ed.selection())
        if (w.valid(e) && !w.pendingDestroy(e) && w.has<Fluid>(e)) return e;
    return kNullEntity;
}

// The colour a liquid's icon and lines get: its own, brightened so it reads on any scene.
ImVec4 lookColor(const LiquidLook& look) {
    vec3 c = look.emissiveIntensity > 0.0f ? look.emissive : look.color;
    const float m = std::max(c.r, std::max(c.g, c.b));
    c = m > 0.05f ? c / m : vec3(0.35f, 0.7f, 1.0f);
    c = glm::mix(c, vec3(1.0f), 0.25f);
    return ImVec4(c.r, c.g, c.b, 1.0f);
}

void icon(ImDrawList* dl, ImVec2 at, float r, const char* glyph, const ImVec4& c, float alpha, bool selected) {
    dl->AddCircleFilled(at, r, ImGui::ColorConvertFloat4ToU32(ImVec4(0.07f, 0.08f, 0.10f, 0.8f * alpha)), 20);
    dl->AddCircle(at, r, theme::u32(c, 0.9f * alpha), 20, selected ? 2.0f : 1.5f);
    if (!theme::fonts().icons) return;
    ImFont* font = ImGui::GetFont();
    const float fs = r * 1.1f;
    const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, glyph);
    dl->AddText(font, fs, ImVec2(at.x - ts.x * 0.5f, at.y - ts.y * 0.5f), theme::u32(c, alpha), glyph);
}

// Keeps where the liquid is and what it may touch; replaces how it moves and looks.
Fluid withPreset(const Fluid& current, const std::string& name) {
    Fluid f = Fluid::preset(name);
    f.simulate = current.simulate;
    f.maxParticles = current.maxParticles;
    f.fillSize = current.fillSize;
    f.fillOffset = current.fillOffset;
    f.boundsSize = current.boundsSize;
    f.boundsOffset = current.boundsOffset;
    f.lifetime = current.lifetime;
    f.killHeight = current.killHeight;
    f.collidesWith = current.collidesWith;
    f.pushBodies = current.pushBodies;
    f.visible = current.visible;
    return f;
}

// The preset whose simulation and look the Fluid has now, or -1.
int matchingPreset(const Fluid& fluid) {
    const std::vector<std::string>& names = Fluid::presetNames();
    for (size_t i = 0; i < names.size(); ++i)
        if (withPreset(fluid, names[i]) == fluid) return static_cast<int>(i);
    return -1;
}

std::string titled(std::string name) {
    if (!name.empty()) name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
    return name;
}

void drawFluidInspector(Editor& ed, Entity e, void* component) {
    Fluid& fluid = *static_cast<Fluid*>(component);
    const float s = uiScale();
    ImGui::Spacing();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Preset");
    ImGui::SetItemTooltip("Sets how the liquid moves and looks. Its fill, bounds and limits stay as they are");
    ImGui::SameLine(0, 10.0f * s);
    const std::vector<std::string>& names = Fluid::presetNames();
    const int current = matchingPreset(fluid);
    const std::string preview = current >= 0 ? titled(names[static_cast<size_t>(current)]) : std::string("Custom");
    ImGui::SetNextItemWidth(std::round(150.0f * s));
    if (ImGui::BeginCombo("##fluidPreset", preview.c_str())) {
        for (size_t i = 0; i < names.size(); ++i) {
            const bool selected = static_cast<int>(i) == current;
            if (ImGui::Selectable(titled(names[i]).c_str(), selected) && !selected) {
                ed.recordUndo("Fluid Preset");
                fluid = withPreset(fluid, names[i]);
                ed.markDirty();
            }
        }
        ImGui::EndCombo();
    }
    // What the settings come to: how much liquid there is.
    const vec3 fill = glm::abs(fluid.fillSize);
    const float spacing = std::max(fluid.particleRadius, 0.005f) * 2.0f;
    const size_t live = fluids(ed).particleCount(e);
    const double wanted = static_cast<double>(fill.x / spacing) * (fill.y / spacing) * (fill.z / spacing);
    ImGui::SameLine(0, 10.0f * s);
    ImGui::AlignTextToFramePadding();
    if (wanted > static_cast<double>(std::max(fluid.maxParticles, 0)) * 1.05) {
        ImGui::TextColored(theme::palette().warn, "%zu particles (fill cut short)", live);
        ImGui::SetItemTooltip("The fill box holds about %.0f particles of this size, more than Max Particles (%d).\n"
                              "Raise the limit, shrink the box or use a larger Particle Radius",
                              wanted, fluid.maxParticles);
    } else {
        ImGui::TextDisabled("%zu particles, %.0f litres", live, static_cast<double>(live) * spacing * spacing * spacing * 1000.0);
        ImGui::SetItemTooltip("Simulation cost grows with the particle count: a few thousand is cheap,\n"
                              "tens of thousands take several milliseconds per step");
    }
}

} // namespace

Entity createFluidEntity(Editor& ed, const std::string& kind, Entity parent) {
    const bool isFluid = kind == "fluid", isWater = kind == "water", isEmitter = kind == "fluidEmitter", isDrain = kind == "fluidDrain";
    if (!isFluid && !isWater && !isEmitter && !isDrain) return kNullEntity;
    const Entity feeds = selectedFluid(ed);
    ed.recordUndo(isFluid ? "Create Fluid" : isWater ? "Create Water Volume" : isEmitter ? "Create Fluid Emitter" : "Create Fluid Drain");
    World& w = ed.world();
    Transform t;
    const bool child = parent != kNullEntity && w.valid(parent);
    if (!child) {
        // Where the camera looks: on the ground plane, or 6 m ahead.
        const Camera& cam = ed.viewport().camera;
        const vec3 f = cam.forward();
        float dist = isWater ? 14.0f : 6.0f;
        if (f.y < -0.05f) dist = math::clamp(-cam.position.y / f.y, 1.0f, isWater ? 60.0f : 30.0f);
        t.position = glm::round((cam.position + f * dist) * 2.0f) / 2.0f;
        if (isFluid) t.position.y = std::max(t.position.y, 0.0f);
        if (isEmitter) t.position.y = std::max(t.position.y, 2.0f);
        if (isDrain) t.position.y = std::max(t.position.y, 0.25f);
    }
    Entity e = w.create(t, isFluid ? "Fluid" : isWater ? "Water" : isEmitter ? "Fluid Emitter" : "Fluid Drain");
    if (isFluid) {
        // A cubic metre of water, held by an invisible box so it stays put on an empty scene too.
        Fluid fluid = Fluid::preset("water");
        fluid.fillSize = vec3(1.0f);
        fluid.fillOffset = vec3(0.0f, 0.5f, 0.0f);
        fluid.boundsSize = vec3(3.0f, 2.0f, 3.0f);
        fluid.boundsOffset = vec3(0.0f, 1.0f, 0.0f);
        w.add<Fluid>(e, fluid);
    } else if (isWater) {
        w.add<WaterVolume>(e, WaterVolume{});
    } else if (isEmitter) {
        FluidEmitter emitter;
        emitter.fluid = feeds;
        w.add<FluidEmitter>(e, emitter);
    } else {
        FluidDrain drain;
        drain.fluid = feeds;
        drain.size = vec3(1.0f, 0.5f, 1.0f);
        w.add<FluidDrain>(e, drain);
    }
    if (child) w.setParent(e, parent, false);
    ed.select(e);
    ed.markDirty();
    if ((isEmitter || isDrain) && w.view<Fluid>().begin() == w.view<Fluid>().end())
        ed.notify(isEmitter ? "The scene has no Fluid for the emitter to pour into yet (Entity > Fluid)"
                            : "The scene has no Fluid for the drain yet (Entity > Fluid)",
                  NotifyKind::Info);
    return e;
}

void registerFluidCommands(CommandRegistry& r) {
    struct Kind {
        const char* id;
        const char* label;
        const char* icon;
    };
    const Kind kinds[] = {{"fluid", "Create Fluid", ICON_FA_DROPLET},
                          {"water", "Create Water Volume", ICON_FA_WATER},
                          {"fluidEmitter", "Create Fluid Emitter", ICON_FA_FAUCET},
                          {"fluidDrain", "Create Fluid Drain", ICON_FA_FILTER}};
    for (const Kind& k : kinds) {
        const std::string kind = k.id;
        r.add({.id = "entity.create." + kind, .label = k.label, .category = "Entity", .icon = k.icon,
               .run = [kind](Editor& ed) { createFluidEntity(ed, kind); }});
    }
    r.add({.id = "view.fluidGizmos", .label = "Toggle Fluid Gizmos", .category = "View", .icon = ICON_FA_DROPLET,
           .run = [](Editor& ed) { ed.viewport().showFluids = !ed.viewport().showFluids; },
           .checked = [](Editor& ed) { return ed.viewport().showFluids; }});
}

void registerFluidInspectors() { registerComponentInspector("Fluid", drawFluidInspector); }

void updateFluidPreview(Editor& ed, float dt) {
    if (ed.mode() == Mode::Edit) fluids(ed).advancePreview(dt);
}

void drawFluidGizmos(Editor& ed, ImDrawList* dl, const GizmoProjector& pj, float r) {
    World& w = ed.world();
    const FluidSystem& system = fluids(ed);
    const ImVec4 waterColor(0.35f, 0.7f, 1.0f, 1.0f), emitterColor(1.0f, 0.68f, 0.3f, 1.0f), drainColor(1.0f, 0.45f, 0.4f, 1.0f);
    auto shown = [&](Entity e) { return !w.pendingDestroy(e) && !ed.isHidden(e) && w.has<Transform>(e); };

    // The shapes of the selection (fill and bounds boxes, nozzles, drain and water boxes),
    // and every drain's box faintly: nothing else shows where a drain is.
    std::vector<DebugLine> lines;
    for (auto [e, drain] : w.view<FluidDrain>().each()) {
        if (!shown(e) || ed.isSelected(e)) continue;
        lines.clear();
        system.debugLines(lines, e);
        for (const DebugLine& l : lines) pj.line(l.a, l.b, theme::u32(drainColor, drain.enabled ? 0.4f : 0.2f), 1.0f);
    }
    for (Entity e : ed.selection()) {
        if (!w.valid(e) || !shown(e)) continue;
        if (!w.has<Fluid>(e) && !w.has<FluidEmitter>(e) && !w.has<FluidDrain>(e) && !w.has<WaterVolume>(e)) continue;
        lines.clear();
        system.debugLines(lines, e);
        for (const DebugLine& l : lines)
            pj.line(l.a, l.b, ImGui::ColorConvertFloat4ToU32(ImVec4(l.color.r, l.color.g, l.color.b, l.color.a * 0.9f)), 1.5f);
    }

    // Icons (clickable: the viewport picks entities without a mesh by their icon).
    auto place = [&](Entity e, ImVec2& at) { return shown(e) && pj.project(vec3(w.worldMatrix(e)[3]), at); };
    ImVec2 at;
    for (auto [e, fluid] : w.view<Fluid>().each())
        if (place(e, at)) icon(dl, at, r, ICON_FA_DROPLET, lookColor(fluid.look), fluid.visible ? 1.0f : 0.5f, ed.isSelected(e));
    for (auto [e, water] : w.view<WaterVolume>().each())
        if (!w.has<Fluid>(e) && place(e, at))
            icon(dl, at, r, ICON_FA_WATER, lookColor(water.look), water.visible ? 1.0f : 0.5f, ed.isSelected(e));
    for (auto [e, emitter] : w.view<FluidEmitter>().each())
        if (!w.has<Fluid>(e) && place(e, at)) icon(dl, at, r, ICON_FA_FAUCET, emitterColor, emitter.enabled ? 1.0f : 0.5f, ed.isSelected(e));
    for (auto [e, drain] : w.view<FluidDrain>().each())
        if (!w.has<Fluid>(e) && !w.has<FluidEmitter>(e) && place(e, at))
            icon(dl, at, r, ICON_FA_FILTER, drainColor, drain.enabled ? 1.0f : 0.5f, ed.isSelected(e));
}

} // namespace sd::editor
