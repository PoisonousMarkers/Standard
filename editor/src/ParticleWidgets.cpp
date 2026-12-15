// ParticleEmitter authoring: gradient and curve widgets for the inspector, the edit-mode
// particle preview, and physics wireframes for the edit-mode viewport (see ParticleWidgets.h).
#include "ParticleWidgets.h"
#include "Theme.h"
#include "physics/PhysicsComponents.h"
#include <imgui_internal.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <unordered_map>

namespace sd::editor {

namespace {

constexpr int kGradientMax = ColorGradient::kMaxKeys;
constexpr int kCurveMax = FloatCurve::kMaxKeys;

size_t at(int i) { return static_cast<size_t>(i); }
int keyCount(int count, int max) { return std::clamp(count, 1, max); }
float uiScale() { return ImGui::GetFontSize() / theme::kFontSize; }
ImU32 rgba(float r, float g, float b, float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, a)); }
ImU32 opaque(const vec4& c) { return rgba(math::saturate(c.r), math::saturate(c.g), math::saturate(c.b), 1.0f); }
ImU32 withAlpha(const vec4& c) { return rgba(math::saturate(c.r), math::saturate(c.g), math::saturate(c.b), math::saturate(c.a)); }

// Grey checkerboard behind translucent colours.
void checkerboard(ImDrawList* dl, ImVec2 a, ImVec2 b, float cell) {
    dl->AddRectFilled(a, b, rgba(0.78f, 0.78f, 0.8f, 1.0f));
    int row = 0;
    for (float y = a.y; y < b.y; y += cell, ++row) {
        int col = row & 1;
        for (float x = a.x; x < b.x; x += cell, ++col)
            if (col & 1) dl->AddRectFilled(ImVec2(x, y), ImVec2(std::min(x + cell, b.x), std::min(y + cell, b.y)), rgba(0.55f, 0.55f, 0.58f, 1.0f));
    }
}

} // namespace

// --- Key operations ----------------------------------------------------------------------------

int gradientAddKey(ColorGradient& g, float t) {
    const int n = keyCount(g.count, kGradientMax);
    if (n >= kGradientMax) return -1;
    t = math::saturate(t);
    const vec4 color = g.evaluate(t);
    int index = n;
    while (index > 0 && g.times[at(index - 1)] > t) {
        g.times[at(index)] = g.times[at(index - 1)];
        g.colors[at(index)] = g.colors[at(index - 1)];
        --index;
    }
    g.times[at(index)] = t;
    g.colors[at(index)] = color;
    g.count = n + 1;
    return index;
}

int gradientMoveKey(ColorGradient& g, int index, float t) {
    const int n = keyCount(g.count, kGradientMax);
    if (index < 0 || index >= n) return index;
    g.times[at(index)] = math::saturate(t);
    while (index > 0 && g.times[at(index - 1)] > g.times[at(index)]) {
        std::swap(g.times[at(index - 1)], g.times[at(index)]);
        std::swap(g.colors[at(index - 1)], g.colors[at(index)]);
        --index;
    }
    while (index + 1 < n && g.times[at(index + 1)] < g.times[at(index)]) {
        std::swap(g.times[at(index + 1)], g.times[at(index)]);
        std::swap(g.colors[at(index + 1)], g.colors[at(index)]);
        ++index;
    }
    return index;
}

bool gradientRemoveKey(ColorGradient& g, int index) {
    const int n = keyCount(g.count, kGradientMax);
    if (n <= 1 || index < 0 || index >= n) return false;
    for (int i = index; i + 1 < n; ++i) {
        g.times[at(i)] = g.times[at(i + 1)];
        g.colors[at(i)] = g.colors[at(i + 1)];
    }
    g.count = n - 1;
    return true;
}

int curveAddKey(FloatCurve& c, float t, float value) {
    const int n = keyCount(c.count, kCurveMax);
    if (n >= kCurveMax) return -1;
    t = math::saturate(t);
    int index = n;
    while (index > 0 && c.keys[at(index - 1)].x > t) {
        c.keys[at(index)] = c.keys[at(index - 1)];
        --index;
    }
    c.keys[at(index)] = vec2(t, value);
    c.count = n + 1;
    return index;
}

int curveMoveKey(FloatCurve& c, int index, vec2 key) {
    const int n = keyCount(c.count, kCurveMax);
    if (index < 0 || index >= n) return index;
    c.keys[at(index)] = vec2(math::saturate(key.x), key.y);
    while (index > 0 && c.keys[at(index - 1)].x > c.keys[at(index)].x) {
        std::swap(c.keys[at(index - 1)], c.keys[at(index)]);
        --index;
    }
    while (index + 1 < n && c.keys[at(index + 1)].x < c.keys[at(index)].x) {
        std::swap(c.keys[at(index + 1)], c.keys[at(index)]);
        ++index;
    }
    return index;
}

bool curveRemoveKey(FloatCurve& c, int index) {
    const int n = keyCount(c.count, kCurveMax);
    if (n <= 1 || index < 0 || index >= n) return false;
    for (int i = index; i + 1 < n; ++i) c.keys[at(i)] = c.keys[at(i + 1)];
    c.count = n - 1;
    return true;
}

// --- Gradient widget -------------------------------------------------------------------------

namespace {

struct GradientState {
    int selected = 0;
    int dragging = -1;
    int picker = 0;       // key the colour picker popup edits
    double fullUntil = 0; // "all keys in use" hint shown until this time
};

std::unordered_map<ImGuiID, GradientState>& gradientStates() {
    static std::unordered_map<ImGuiID, GradientState> states;
    return states;
}

// The gap between keys (or the ends) that is widest: where "+" adds a key.
float widestGap(const float* times, int n) {
    float best = 0.5f, bestLen = -1.0f, prev = 0.0f;
    for (int i = 0; i <= n; ++i) {
        const float next = i < n ? times[i] : 1.0f;
        if (next - prev > bestLen) {
            bestLen = next - prev;
            best = (prev + next) * 0.5f;
        }
        prev = next;
    }
    return best;
}

} // namespace

bool gradientEdit(const char* id, ColorGradient& g, bool* released) {
    ImGui::PushID(id);
    GradientState& st = gradientStates()[ImGui::GetID("##state")];
    g.count = keyCount(g.count, kGradientMax);
    bool changed = false;
    auto release = [&] {
        if (released) *released = true;
    };
    const float s = uiScale();
    const float width = std::max(ImGui::CalcItemWidth(), 80.0f * s);
    const float barH = std::round(ImGui::GetFrameHeight() * 0.95f);
    const float markW = std::round(10.0f * s), markH = std::round(12.0f * s);
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const float inset = markW * 0.5f + 1.0f; // room for the end markers
    const ImVec2 b0(p0.x + inset, p0.y), b1(p0.x + width - inset, p0.y + barH);
    const float span = std::max(b1.x - b0.x, 1.0f);

    ImGui::InvisibleButton("##gradient", ImVec2(width, barH + markH + 4.0f * s));
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    auto keyX = [&](int i) { return b0.x + g.times[at(i)] * span; };
    auto timeAt = [&](float x) { return math::saturate((x - b0.x) / span); };

    // The marker under the mouse (the selected one wins when they overlap).
    int hot = -1;
    if (hovered && mouse.y >= b1.y - 1.0f) {
        float best = FLT_MAX;
        for (int i = 0; i < g.count; ++i) {
            const float d = std::abs(mouse.x - keyX(i));
            if (d <= markW * 0.5f + 2.0f && (d < best || i == st.selected)) {
                best = i == st.selected ? -1.0f : d;
                hot = i;
            }
        }
    }

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        if (hot >= 0) {
            st.selected = st.dragging = hot;
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                st.picker = hot;
                st.dragging = -1;
                ImGui::OpenPopup("##keypicker");
            }
        } else {
            const int added = gradientAddKey(g, timeAt(mouse.x));
            if (added >= 0) {
                st.selected = st.dragging = added;
                changed = true;
            } else {
                st.fullUntil = ImGui::GetTime() + 1.5;
            }
        }
    }
    if (st.dragging >= 0 && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        if (mouse.y > b1.y + markH + 28.0f * s && g.count > 1) {
            // Dragged off the bar: the key goes.
            gradientRemoveKey(g, st.dragging);
            st.selected = std::min(st.dragging, g.count - 1);
            st.dragging = -1;
            changed = true;
        } else {
            const float t = timeAt(mouse.x);
            if (t != g.times[at(st.dragging)]) {
                st.dragging = st.selected = gradientMoveKey(g, st.dragging, t);
                changed = true;
            }
        }
    }
    if (ImGui::IsItemDeactivated()) {
        st.dragging = -1;
        release();
    }
    if (hovered && hot >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        if (gradientRemoveKey(g, hot)) {
            st.selected = std::min(hot, g.count - 1);
            changed = true;
            release();
        }
    }
    st.selected = std::clamp(st.selected, 0, g.count - 1);

    // Bar: the gradient over a checkerboard (alpha shows through), in 64 strips.
    ImDrawList* dl = ImGui::GetWindowDrawList();
    checkerboard(dl, b0, b1, std::round(5.0f * s));
    constexpr int kStrips = 64;
    for (int i = 0; i < kStrips; ++i) {
        const float t0 = static_cast<float>(i) / kStrips, t1 = static_cast<float>(i + 1) / kStrips;
        const ImU32 c0 = withAlpha(g.evaluate(t0)), c1 = withAlpha(g.evaluate(t1));
        dl->AddRectFilledMultiColor(ImVec2(b0.x + t0 * span, b0.y), ImVec2(b0.x + t1 * span + 0.5f, b1.y), c0, c1, c1, c0);
    }
    dl->AddRect(ImVec2(b0.x - 1.0f, b0.y - 1.0f), ImVec2(b1.x + 1.0f, b1.y + 1.0f), ImGui::GetColorU32(ImGuiCol_Border), 2.0f * s);
    if (hovered && hot < 0 && mouse.y < b1.y && g.count < kGradientMax) // where a click would add a key
        dl->AddLine(ImVec2(mouse.x, b0.y), ImVec2(mouse.x, b1.y), rgba(1, 1, 1, 0.6f), 1.0f);

    // Markers: an upward-pointing tab under each key, filled with its colour; the lower part
    // shows its alpha (white = opaque).
    const ImU32 accent = theme::u32(theme::palette().accent);
    for (int pass = 0; pass < 2; ++pass) // the selected marker on top
        for (int i = 0; i < g.count; ++i) {
            if ((i == st.selected) != (pass == 1)) continue;
            const float x = std::round(keyX(i));
            const float top = b1.y + 2.0f * s, shoulder = top + markW * 0.45f, bottom = b1.y + markH + 2.0f * s;
            const ImVec2 pts[5] = {ImVec2(x, top), ImVec2(x + markW * 0.5f, shoulder), ImVec2(x + markW * 0.5f, bottom),
                                   ImVec2(x - markW * 0.5f, bottom), ImVec2(x - markW * 0.5f, shoulder)};
            const vec4 c = g.colors[at(i)];
            dl->AddConvexPolyFilled(pts, 5, opaque(c));
            const float a = math::saturate(c.a);
            const float split = bottom - (bottom - shoulder) * 0.42f;
            dl->AddRectFilled(ImVec2(x - markW * 0.5f + 1.0f, split), ImVec2(x + markW * 0.5f - 1.0f, bottom - 1.0f), rgba(a, a, a, 1.0f));
            const bool sel = i == st.selected;
            dl->AddPolyline(pts, 5, sel ? accent : (i == hot ? rgba(1, 1, 1, 0.9f) : rgba(0.05f, 0.05f, 0.06f, 0.9f)), ImDrawFlags_Closed,
                            sel ? 2.0f : 1.0f);
            if (sel) dl->AddLine(ImVec2(x, b0.y), ImVec2(x, b1.y), rgba(1, 1, 1, 0.35f), 1.0f); // where the key sits on the bar
        }

    if (hovered && st.dragging < 0) {
        if (ImGui::GetTime() < st.fullUntil)
            ImGui::SetTooltip("All %d keys are in use: remove one first (right-click it)", kGradientMax);
        else if (hot >= 0)
            ImGui::SetTooltip("Key %d at %.0f%% of the life\nDrag to move, drag down or right-click to remove,\ndouble-click for colour and alpha",
                              hot + 1, g.times[at(hot)] * 100.0f);
        else if (mouse.y < b1.y)
            ImGui::SetTooltip(g.count < kGradientMax ? "Click to add a key (%d of %d used)" : "All %d keys are in use", g.count, kGradientMax);
    }

    // Double-click: colour and alpha of one key, in a popup under the bar that stays on screen.
    {
        const float popupW = std::round(250.0f * s);
        const ImVec2 display = ImGui::GetMainViewport()->WorkSize;
        ImGui::SetNextWindowPos(ImVec2(std::clamp(keyX(std::clamp(st.picker, 0, g.count - 1)) - popupW * 0.5f, 0.0f, display.x - popupW - 4.0f * s),
                                       b1.y + markH + 6.0f * s),
                                ImGuiCond_Appearing);
        ImGui::SetNextWindowSize(ImVec2(popupW, 0.0f));
    }
    if (ImGui::BeginPopup("##keypicker")) {
        const int k = std::clamp(st.picker, 0, g.count - 1);
        ImGui::TextDisabled("Key %d of %d, at %.0f%% of the life", k + 1, g.count, g.times[at(k)] * 100.0f);
        vec4 c = g.colors[at(k)];
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::ColorPicker4("##pick", &c.x, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf | ImGuiColorEditFlags_NoSidePreview)) {
            g.colors[at(k)] = c;
            changed = true;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) release();
        ImGui::EndPopup();
    }

    // The selected key: colour swatch, time, add / remove.
    const int k = st.selected;
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Key %d/%d", k + 1, g.count);
    ImGui::SameLine();
    vec4 c = g.colors[at(k)];
    if (ImGui::ColorEdit4("##keycolor", &c.x,
                          ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf)) {
        g.colors[at(k)] = c;
        changed = true;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) release();
    ImGui::SetItemTooltip("Colour and alpha of the selected key");
    ImGui::SameLine();
    const float buttons = (ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x) * 2.0f;
    ImGui::SetNextItemWidth(std::max(p0.x + width - ImGui::GetCursorScreenPos().x - buttons, 50.0f * s));
    float pct = g.times[at(k)] * 100.0f;
    if (ImGui::DragFloat("##time", &pct, 0.5f, 0.0f, 100.0f, "at %.0f%%", ImGuiSliderFlags_AlwaysClamp)) {
        st.selected = gradientMoveKey(g, k, pct / 100.0f);
        changed = true;
    }
    if (ImGui::IsItemDeactivated()) release();
    ImGui::SetItemTooltip("Time of the selected key, in %% of the particle's life");
    const bool icons = theme::fonts().icons;
    ImGui::SameLine();
    ImGui::BeginDisabled(g.count >= kGradientMax);
    if (ImGui::Button(icons ? ICON_FA_PLUS : "+", ImVec2(ImGui::GetFrameHeight(), 0))) {
        const int added = gradientAddKey(g, widestGap(g.times.data(), g.count));
        if (added >= 0) {
            st.selected = added;
            changed = true;
            release();
        }
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Add a key in the widest gap");
    ImGui::SameLine();
    ImGui::BeginDisabled(g.count <= 1);
    if (ImGui::Button(icons ? ICON_FA_TRASH_CAN : "x", ImVec2(ImGui::GetFrameHeight(), 0)) && gradientRemoveKey(g, k)) {
        st.selected = std::min(k, g.count - 1);
        changed = true;
        release();
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("Remove the selected key");
    ImGui::PopID();
    return changed;
}

// --- Curve widget --------------------------------------------------------------------------------

namespace {

struct CurveState {
    int selected = 0;
    int dragging = -1;
    float lo = 0.0f, hi = 1.0f; // value range shown; kept while a key is dragged
};

std::unordered_map<ImGuiID, CurveState>& curveStates() {
    static std::unordered_map<ImGuiID, CurveState> states;
    return states;
}

void fitRange(const FloatCurve& c, CurveState& st) {
    float lo = 0.0f, hi = 1.0f;
    for (int i = 0; i < keyCount(c.count, kCurveMax); ++i) {
        lo = std::min(lo, c.keys[at(i)].y);
        hi = std::max(hi, c.keys[at(i)].y);
    }
    const float pad = (hi - lo) * 0.08f;
    st.lo = lo < 0.0f ? lo - pad : lo;
    st.hi = hi + pad;
}

// The plot. large: the popup editor (clicking empty space adds a key); otherwise a click
// on empty space sets *openLarge.
bool curvePlot(FloatCurve& c, ImVec2 size, bool large, CurveState& st, float minValue, bool* released, bool* openLarge) {
    bool changed = false;
    const float s = uiScale();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##plot", size);
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    if (st.dragging < 0) fitRange(c, st);

    const float pad = (large ? 10.0f : 6.0f) * s;
    const float left = large ? ImGui::CalcTextSize("00.00").x + 6.0f * s : 0.0f; // value labels
    const ImVec2 r0(p0.x + pad + left, p0.y + pad), r1(p0.x + size.x - pad, p0.y + size.y - pad - (large ? ImGui::GetTextLineHeight() : 0.0f));
    const float w = std::max(r1.x - r0.x, 1.0f), h = std::max(r1.y - r0.y, 1.0f);
    const float range = std::max(st.hi - st.lo, 1e-4f);
    auto toScreen = [&](vec2 k) { return ImVec2(r0.x + k.x * w, r1.y - (k.y - st.lo) / range * h); };
    auto fromScreen = [&](ImVec2 p) { return vec2(math::saturate((p.x - r0.x) / w), st.lo + (r1.y - p.y) / h * range); };
    const int n = keyCount(c.count, kCurveMax);

    int hot = -1;
    if (hovered) {
        float best = (large ? 9.0f : 7.0f) * s;
        for (int i = 0; i < n; ++i) {
            const ImVec2 q = toScreen(c.keys[at(i)]);
            const float d = std::hypot(q.x - mouse.x, q.y - mouse.y);
            if (d <= best) {
                best = d;
                hot = i;
            }
        }
    }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        if (hot >= 0) {
            st.selected = st.dragging = hot;
        } else if (large) {
            const vec2 k = fromScreen(mouse);
            const int added = curveAddKey(c, k.x, std::max(k.y, minValue));
            if (added >= 0) {
                st.selected = st.dragging = added;
                changed = true;
            }
        } else if (openLarge) {
            *openLarge = true;
        }
    }
    if (st.dragging >= 0 && ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f)) {
        vec2 k = fromScreen(mouse);
        k.y = std::max(k.y, minValue);
        if (ImGui::GetIO().KeyCtrl) k.y = std::round(k.y * 20.0f) / 20.0f; // Ctrl: steps of 0.05
        if (k != c.keys[at(st.dragging)]) {
            st.dragging = st.selected = curveMoveKey(c, st.dragging, k);
            changed = true;
        }
    }
    if (ImGui::IsItemDeactivated()) {
        if (st.dragging >= 0 && released) *released = true;
        st.dragging = -1;
    }
    if (hovered && hot >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && curveRemoveKey(c, hot)) {
        st.selected = std::min(hot, keyCount(c.count, kCurveMax) - 1);
        changed = true;
        if (released) *released = true;
    }
    st.selected = std::clamp(st.selected, 0, keyCount(c.count, kCurveMax) - 1);

    // Drawing.
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, ImVec2(p0.x + size.x, p0.y + size.y), ImGui::GetColorU32(ImGuiCol_FrameBg), ImGui::GetStyle().FrameRounding);
    if (hovered && !large) dl->AddRect(p0, ImVec2(p0.x + size.x, p0.y + size.y), ImGui::GetColorU32(ImGuiCol_Border), ImGui::GetStyle().FrameRounding);
    const ImU32 gridColor = ImGui::GetColorU32(ImGuiCol_Text, 0.07f), axisColor = ImGui::GetColorU32(ImGuiCol_Text, 0.2f);
    for (int i = 0; i <= 4; ++i) {
        const float x = r0.x + w * static_cast<float>(i) / 4.0f;
        dl->AddLine(ImVec2(x, r0.y), ImVec2(x, r1.y), i == 0 || i == 4 ? axisColor : gridColor);
    }
    // Horizontal lines at 0, 1 and the range's ends (labels that would overlap are left out).
    std::vector<float> labelled;
    for (float v : {0.0f, 1.0f, st.hi, st.lo}) {
        if (v < st.lo - 1e-4f || v > st.hi + 1e-4f) continue;
        const float y = toScreen(vec2(0.0f, v)).y;
        dl->AddLine(ImVec2(r0.x, y), ImVec2(r1.x, y), v == 0.0f || v == 1.0f ? axisColor : gridColor);
        if (std::any_of(labelled.begin(), labelled.end(), [&](float ly) { return std::abs(ly - y) < ImGui::GetTextLineHeight(); })) continue;
        labelled.push_back(y);
        if (large) {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%.2f", v);
            dl->AddText(ImVec2(p0.x + pad, y - ImGui::GetTextLineHeight() * 0.5f), ImGui::GetColorU32(ImGuiCol_TextDisabled), buf);
        }
    }
    if (large) {
        const char* labels[] = {"0%", "50%", "100%"};
        for (int i = 0; i < 3; ++i) {
            const ImVec2 ts = ImGui::CalcTextSize(labels[i]);
            const float x = std::clamp(r0.x + w * static_cast<float>(i) * 0.5f - ts.x * 0.5f, r0.x, r1.x - ts.x);
            dl->AddText(ImVec2(x, r1.y + 3.0f * s), ImGui::GetColorU32(ImGuiCol_TextDisabled), labels[i]);
        }
    }

    // The curve: flat before the first and after the last key, filled down to the floor of the range.
    std::vector<ImVec2> line;
    line.push_back(toScreen(vec2(0.0f, c.keys[0].y)));
    for (int i = 0; i < n; ++i) line.push_back(toScreen(c.keys[at(i)]));
    line.push_back(toScreen(vec2(1.0f, c.keys[at(n - 1)].y)));
    const ImVec4 accentV = theme::palette().accent;
    const ImU32 curveColor = theme::u32(theme::mix(accentV, ImVec4(0.5f, 0.95f, 0.6f, 1.0f), 0.55f));
    const ImU32 fillColor = theme::u32(theme::mix(accentV, ImVec4(0.5f, 0.95f, 0.6f, 1.0f), 0.55f), 0.16f);
    const float floorY = toScreen(vec2(0.0f, std::max(st.lo, 0.0f))).y;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        const ImVec2 a = line[i], b = line[i + 1];
        if (b.x - a.x < 0.5f) continue;
        const ImVec2 quad[4] = {a, b, ImVec2(b.x, floorY), ImVec2(a.x, floorY)};
        dl->AddConvexPolyFilled(quad, 4, fillColor);
    }
    dl->AddPolyline(line.data(), static_cast<int>(line.size()), curveColor, ImDrawFlags_None, large ? 2.0f * s : 1.5f * s);
    const float kr = (large ? 5.0f : 3.5f) * s;
    for (int i = 0; i < n; ++i) {
        const ImVec2 q = toScreen(c.keys[at(i)]);
        const bool sel = i == st.selected && (large || st.dragging >= 0);
        dl->AddCircleFilled(q, kr + (i == hot ? 1.0f : 0.0f), sel ? rgba(1, 1, 1, 1) : curveColor, 16);
        dl->AddCircle(q, kr + 1.0f, rgba(0.05f, 0.05f, 0.06f, 0.9f), 16, 1.0f);
    }
    if (!large && hovered) { // the range, small, on the right
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.3g .. %.3g", st.lo, st.hi);
        const ImVec2 ts = ImGui::CalcTextSize(buf);
        dl->AddText(ImVec2(p0.x + size.x - ts.x - 6.0f * s, p0.y + size.y - ts.y - 3.0f * s), ImGui::GetColorU32(ImGuiCol_TextDisabled), buf);
    }
    if (hovered && st.dragging < 0) {
        if (hot >= 0)
            ImGui::SetTooltip("Key %d: %.0f%% of the life, x%.2f\nDrag to move (Ctrl snaps), right-click to remove", hot + 1,
                              c.keys[at(hot)].x * 100.0f, c.keys[at(hot)].y);
        else if (large)
            ImGui::SetTooltip(n < kCurveMax ? "Click to add a key (%d of %d used)" : "All %d keys are in use", n, kCurveMax);
        else
            ImGui::SetTooltip("Click to edit the curve; drag a key to move it, right-click to remove it");
    } else if (st.dragging >= 0) {
        ImGui::SetTooltip("%.0f%%  x%.2f", c.keys[at(st.dragging)].x * 100.0f, c.keys[at(st.dragging)].y);
    }
    return changed;
}

} // namespace

bool curveEdit(const char* id, FloatCurve& c, const char* title, bool* released, float minValue) {
    ImGui::PushID(id);
    c.count = keyCount(c.count, kCurveMax);
    const float s = uiScale();
    bool changed = false;
    bool openLarge = false;
    CurveState& inlineState = curveStates()[ImGui::GetID("##inline")];
    const float width = std::max(ImGui::CalcItemWidth(), 80.0f * s);
    changed |= curvePlot(c, ImVec2(width, std::round(ImGui::GetFrameHeight() * 2.4f)), false, inlineState, minValue, released, &openLarge);
    if (openLarge) ImGui::OpenPopup("##curve");

    // The editor opens under the small plot, right-aligned with it, so both stay in view.
    const float popupW = std::round(440.0f * s);
    if (openLarge) ImGui::SetNextWindowPos(ImVec2(ImGui::GetItemRectMax().x - popupW, ImGui::GetItemRectMax().y + 4.0f * s));
    ImGui::SetNextWindowSize(ImVec2(popupW, 0.0f));
    if (ImGui::BeginPopup("##curve")) {
        CurveState& st = curveStates()[ImGui::GetID("##large")];
        ImGui::PushFont(theme::fonts().bold, 0.0f);
        ImGui::TextUnformatted(title);
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextDisabled("over the particle's life");
        changed |= curvePlot(c, ImVec2(ImGui::GetContentRegionAvail().x, std::round(220.0f * s)), true, st, minValue, released, nullptr);

        // The selected key's numbers.
        const int k = std::clamp(st.selected, 0, c.count - 1);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Key %d/%d", k + 1, c.count);
        ImGui::SameLine();
        vec2 key = c.keys[at(k)];
        float pct = key.x * 100.0f;
        const float fieldW = std::round(110.0f * s);
        ImGui::SetNextItemWidth(fieldW);
        bool edited = ImGui::DragFloat("##time", &pct, 0.5f, 0.0f, 100.0f, "at %.0f%%", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemDeactivated() && released) *released = true;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(fieldW);
        edited |= ImGui::DragFloat("##value", &key.y, 0.01f, minValue, 1.0e6f, "x%.3f", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemDeactivated() && released) *released = true;
        if (edited) {
            st.selected = curveMoveKey(c, k, vec2(pct / 100.0f, key.y));
            changed = true;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(c.count <= 1);
        if (ImGui::Button(theme::fonts().icons ? ICON_FA_TRASH_CAN "  Remove" : "Remove") && curveRemoveKey(c, k)) {
            st.selected = std::min(k, c.count - 1);
            changed = true;
            if (released) *released = true;
        }
        ImGui::EndDisabled();

        // Presets.
        ImGui::Separator();
        ImGui::TextDisabled("Presets");
        struct Preset {
            const char* name;
            FloatCurve curve;
        };
        const Preset presets[] = {{"Constant", FloatCurve{vec2(0.0f, 1.0f)}},
                                  {"Grow", FloatCurve{vec2(0.0f, 0.0f), vec2(1.0f, 1.0f)}},
                                  {"Shrink", FloatCurve{vec2(0.0f, 1.0f), vec2(1.0f, 0.0f)}},
                                  {"Pop", FloatCurve{vec2(0.0f, 0.2f), vec2(0.15f, 1.0f), vec2(1.0f, 0.6f)}},
                                  {"Swell", FloatCurve{vec2(0.0f, 0.0f), vec2(0.3f, 1.0f), vec2(0.7f, 1.0f), vec2(1.0f, 0.0f)}}};
        for (const Preset& p : presets) {
            ImGui::SameLine();
            if (ImGui::SmallButton(p.name)) {
                c = p.curve;
                st.selected = 0;
                changed = true;
                if (released) *released = true;
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return changed;
}

// --- Inspector rows ---------------------------------------------------------------------------

void editEmitters(Editor& ed, const std::vector<Entity>& targets, const std::string& label, const std::string& mergeKey,
                  const std::function<void(ParticleEmitter&)>& change) {
    ed.recordUndo(label, mergeKey);
    World& w = ed.world();
    for (Entity e : targets)
        if (ParticleEmitter* em = w.tryGet<ParticleEmitter>(e)) change(*em);
    ed.markDirty();
}

namespace {

std::string emitterKey(Entity e, const char* what) { return std::to_string(static_cast<u32>(entt::to_integral(e))) + "/ParticleEmitter/" + what; }

void drawColorRow(Editor& ed, const std::vector<Entity>& targets, void* component) {
    ColorGradient g = static_cast<ParticleEmitter*>(component)->colorOverLife;
    bool released = false;
    if (gradientEdit("##color", g, &released))
        editEmitters(ed, targets, "Edit ParticleEmitter.Color over Life", emitterKey(targets.front(), "Color over Life"),
                     [&](ParticleEmitter& em) { em.colorOverLife = g; });
    if (released) ed.endUndoMerge();
}

void drawSizeRow(Editor& ed, const std::vector<Entity>& targets, void* component) {
    FloatCurve c = static_cast<ParticleEmitter*>(component)->sizeOverLife;
    bool released = false;
    if (curveEdit("##size", c, "Size over Life", &released, 0.0f))
        editEmitters(ed, targets, "Edit ParticleEmitter.Size over Life", emitterKey(targets.front(), "Size over Life"),
                     [&](ParticleEmitter& em) { em.sizeOverLife = c; });
    if (released) ed.endUndoMerge();
}

std::vector<std::string> numbered(const char* prefix, int count, const char* suffix = "") {
    std::vector<std::string> out;
    for (int i = 1; i <= count; ++i) out.push_back(std::string(prefix) + std::to_string(i) + suffix);
    return out;
}

} // namespace

void registerParticleInspectors() {
    std::vector<std::string> colorFields{"Color Keys"};
    for (int i = 1; i <= kGradientMax; ++i) {
        colorFields.push_back("Color " + std::to_string(i));
        colorFields.push_back("Color " + std::to_string(i) + " Time");
    }
    registerFieldGroupWidget("ParticleEmitter", {.label = "Color over Life",
                                                 .tooltip = "Colour and alpha over each particle's life (sRGB, times Intensity)",
                                                 .fields = colorFields,
                                                 .draw = drawColorRow});
    std::vector<std::string> sizeFields{"Size Keys"};
    for (const std::string& f : numbered("Size ", kCurveMax)) sizeFields.push_back(f);
    registerFieldGroupWidget("ParticleEmitter", {.label = "Size over Life",
                                                 .tooltip = "Multiplier of the start size over each particle's life",
                                                 .fields = sizeFields,
                                                 .draw = drawSizeRow});
}

// --- Edit-mode preview ---------------------------------------------------------------------------

std::vector<Entity> previewEmitters(Editor& ed) {
    World& w = ed.world();
    std::vector<Entity> out;
    std::vector<Entity> stack(ed.selection().rbegin(), ed.selection().rend());
    while (!stack.empty()) {
        const Entity e = stack.back();
        stack.pop_back();
        if (!w.valid(e) || w.pendingDestroy(e)) continue;
        if (w.has<ParticleEmitter>(e) && std::find(out.begin(), out.end(), e) == out.end()) out.push_back(e);
        const std::vector<Entity> kids = w.children(e);
        stack.insert(stack.end(), kids.rbegin(), kids.rend());
    }
    return out;
}

void restartParticleSimulation(Editor& ed) {
    Editor::ViewportState& v = ed.viewport();
    v.simulateParticles = true;
    v.simulatePaused = false;
    v.simulateTime = 0.0f;
    World& w = ed.world();
    for (Entity e : previewEmitters(ed))
        if (ParticleEmitter* em = w.tryGet<ParticleEmitter>(e)) em->restart();
}

void setParticleSimulation(Editor& ed, bool on) {
    if (on) {
        restartParticleSimulation(ed);
        return;
    }
    Editor::ViewportState& v = ed.viewport();
    v.simulateParticles = false;
    v.simulatePaused = false;
    v.simulateTime = 0.0f;
    for (auto [e, em] : ed.world().view<ParticleEmitter>().each()) {
        (void)e;
        em.stop(true);
    }
}

void updateParticleSimulation(Editor& ed, float dt) {
    Editor::ViewportState& v = ed.viewport();
    World& w = ed.world();
    const std::vector<Entity> previewed = v.simulateParticles ? previewEmitters(ed) : std::vector<Entity>{};
    const float step = std::clamp(dt, 0.0f, 0.1f) * std::clamp(v.simulateSpeed, 0.0f, 10.0f);
    for (auto [e, em] : w.view<ParticleEmitter>().each()) {
        const bool on = std::find(previewed.begin(), previewed.end(), e) != previewed.end() && w.has<Transform>(e) && !ed.isHidden(e);
        if (!on) {
            if (em.alive() || em.particleCount() > 0) em.stop(true); // not previewed: no particles left over
            continue;
        }
        if (v.simulatePaused) continue;
        if (!em.alive()) em.restart(); // new in the preview, or a one-shot that finished: (again) from the start
        em.update(w.worldMatrix(e), step, &w, nullptr, static_cast<u32>(entt::to_integral(e)) + 1u);
    }
    if (v.simulateParticles && !v.simulatePaused) v.simulateTime += step;
}

size_t particleCount(World& w) {
    size_t n = 0;
    for (auto [e, em] : w.view<ParticleEmitter>().each()) {
        (void)e;
        n += em.particleCount();
    }
    return n;
}

// --- Physics wireframes ---------------------------------------------------------------------------

namespace {

struct Lines {
    std::vector<DebugLine>& out;
    void line(const vec3& a, const vec3& b, const vec4& c) { out.push_back({a, b, c}); }
    void circle(const vec3& centre, const vec3& u, const vec3& v, float r, const vec4& c, int segments = 24, float a0 = 0.0f,
                float a1 = math::kTau) {
        vec3 prev = centre + (u * std::cos(a0) + v * std::sin(a0)) * r;
        for (int i = 1; i <= segments; ++i) {
            const float a = a0 + (a1 - a0) * static_cast<float>(i) / static_cast<float>(segments);
            const vec3 p = centre + (u * std::cos(a) + v * std::sin(a)) * r;
            line(prev, p, c);
            prev = p;
        }
    }
    void cross(const vec3& p, float s, const vec4& c) {
        line(p - vec3(s, 0, 0), p + vec3(s, 0, 0), c);
        line(p - vec3(0, s, 0), p + vec3(0, s, 0), c);
        line(p - vec3(0, 0, s), p + vec3(0, 0, s), c);
    }
    void box(const vec3& centre, const vec3& ax, const vec3& ay, const vec3& az, const vec3& h, const vec4& c) {
        vec3 corners[8];
        for (int i = 0; i < 8; ++i) corners[i] = centre + ax * (i & 1 ? h.x : -h.x) + ay * (i & 2 ? h.y : -h.y) + az * (i & 4 ? h.z : -h.z);
        for (int i = 0; i < 8; ++i)
            for (int bit = 1; bit < 8; bit <<= 1)
                if (!(i & bit)) line(corners[i], corners[i | bit], c);
    }
};

} // namespace

void physicsShapeLines(World& w, std::vector<DebugLine>& out) {
    Lines sink{out};
    const vec4 kStatic(0.62f, 0.62f, 0.62f, 1.0f), kDynamic(0.35f, 1.0f, 0.45f, 1.0f), kKinematic(1.0f, 0.85f, 0.2f, 1.0f),
        kSensor(0.85f, 0.45f, 1.0f, 1.0f), kAnchor(1.0f, 0.55f, 0.1f, 1.0f), kAxis(0.2f, 0.95f, 1.0f, 1.0f);
    for (auto [e, t, rb, shape] : w.view<Transform, RigidBody, CollisionShape>().each()) {
        (void)t;
        if (w.pendingDestroy(e)) continue;
        vec4 c = kStatic;
        if (rb.isSensor) c = kSensor;
        else if (rb.type == RigidBody::Type::Kinematic) c = kKinematic;
        else if (rb.type == RigidBody::Type::Dynamic) c = kDynamic;
        const Transform wt = Transform::fromMatrix(w.worldMatrix(e));
        const vec3 s = glm::max(glm::abs(wt.scale), vec3(1.0e-4f));
        const vec3 ax = wt.rotation * vec3(1, 0, 0), ay = wt.rotation * vec3(0, 1, 0), az = wt.rotation * vec3(0, 0, 1);
        const vec3 centre = wt.position + wt.rotation * (shape.offset * s);
        switch (shape.type) {
        case CollisionShape::Type::Box: sink.box(centre, ax, ay, az, glm::abs(shape.halfExtents) * s, c); break;
        case CollisionShape::Type::Sphere: {
            const float r = std::abs(shape.radius) * std::max(s.x, std::max(s.y, s.z));
            sink.circle(centre, ax, ay, r, c);
            sink.circle(centre, ay, az, r, c);
            sink.circle(centre, az, ax, r, c);
            break;
        }
        case CollisionShape::Type::Capsule: {
            const float r = std::abs(shape.radius) * std::max(s.x, s.z);
            const float hh = std::abs(shape.halfHeight) * s.y;
            const vec3 top = centre + ay * hh, bottom = centre - ay * hh;
            sink.circle(top, ax, az, r, c);
            sink.circle(bottom, ax, az, r, c);
            for (const vec3& side : {ax, -ax, az, -az}) sink.line(top + side * r, bottom + side * r, c);
            sink.circle(top, ax, ay, r, c, 10, 0.0f, math::kPi);
            sink.circle(top, az, ay, r, c, 10, 0.0f, math::kPi);
            sink.circle(bottom, ax, ay, r, c, 10, math::kPi, math::kTau);
            sink.circle(bottom, az, ay, r, c, 10, math::kPi, math::kTau);
            break;
        }
        case CollisionShape::Type::HeightField: break; // a terrain: it is its own picture
        case CollisionShape::Type::ConvexHull:
        case CollisionShape::Type::Mesh: {
            const CollisionGeometry* geo = shape.geometry.get();
            if (!geo || geo->points.empty()) { // the physics falls back to a unit box
                sink.box(centre, ax, ay, az, vec3(0.5f) * s, c);
                break;
            }
            auto toWorld = [&](const vec3& p) { return wt.position + wt.rotation * ((shape.offset + p) * s); };
            if (shape.type == CollisionShape::Type::Mesh && geo->indices.size() >= 3) {
                const size_t tris = std::min<size_t>(geo->indices.size() / 3, 4000);
                for (size_t i = 0; i < tris; ++i) {
                    const u32 i0 = geo->indices[i * 3], i1 = geo->indices[i * 3 + 1], i2 = geo->indices[i * 3 + 2];
                    if (i0 >= geo->points.size() || i1 >= geo->points.size() || i2 >= geo->points.size()) continue;
                    const vec3 a = toWorld(geo->points[i0]), b = toWorld(geo->points[i1]), d = toWorld(geo->points[i2]);
                    sink.line(a, b, c);
                    sink.line(b, d, c);
                    sink.line(d, a, c);
                }
            } else {
                vec3 lo(FLT_MAX), hi(-FLT_MAX);
                for (const vec3& p : geo->points) {
                    lo = glm::min(lo, p);
                    hi = glm::max(hi, p);
                }
                const vec3 mid = toWorld((lo + hi) * 0.5f);
                sink.box(mid, ax, ay, az, (hi - lo) * 0.5f * s, c);
            }
            break;
        }
        }
    }
    for (auto [e, joint] : w.view<PhysicsJoint>().each()) {
        if (w.pendingDestroy(e) || !w.has<Transform>(e)) continue;
        const mat4 m = w.worldMatrix(e);
        const vec3 anchor = vec3(m * vec4(joint.anchor, 1.0f));
        const bool otherValid = joint.other != kNullEntity && w.valid(joint.other) && w.has<Transform>(joint.other);
        vec3 other = anchor;
        if (joint.type == PhysicsJoint::Type::Distance)
            other = otherValid ? vec3(w.worldMatrix(joint.other) * vec4(joint.otherAnchor, 1.0f)) : joint.otherAnchor;
        else if (otherValid)
            other = vec3(w.worldMatrix(joint.other)[3]);
        sink.cross(anchor, 0.08f, kAnchor);
        if (other != anchor) {
            sink.cross(other, 0.08f, kAnchor);
            sink.line(anchor, other, kAnchor);
        }
        if (joint.type == PhysicsJoint::Type::Hinge || joint.type == PhysicsJoint::Type::Slider || joint.type == PhysicsJoint::Type::Cone) {
            const vec3 axis = Transform::fromMatrix(m).rotation * (glm::length(joint.axis) > 1e-6f ? glm::normalize(joint.axis) : vec3(0, 1, 0));
            sink.line(anchor - axis * 0.5f, anchor + axis * 0.5f, kAxis);
        }
    }
}

} // namespace sd::editor
