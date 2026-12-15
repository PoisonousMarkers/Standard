// Profiler panel (window.profiler): a frame time graph of the last ProfileRecorder::kFrames
// frames (CPU bars, GPU line) and, for one of them, the nested SD_PROFILE_SCOPE timings and
// the GPU time of each render pass. The recorder (core/Profile.h) runs while the panel is
// open and not paused; click a bar to look at that frame (recording pauses so it stays),
// Resume follows the newest frame again. GPU times come from the renderer's fence-based pass
// timing (render/GpuTimer.h), on while the panel is open.
#include "Editor.h"
#include "Theme.h"
#include <imgui.h>
#include <imgui_internal.h> // FindWindowByName, DockId
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace sd::editor {

namespace {

struct ProfilerState {
    bool paused = false;
    bool showGpu = true;    // the GPU line in the graph
    u64 selected = 0;      // ProfileRecorder::Frame::index of the inspected frame; 0 = the newest
    int selectRequest = -2; // selectProfilerFrame (index into the kept frames); -2 = none
    bool expandAll = true;
};

ProfilerState& state() {
    static ProfilerState st;
    return st;
}

// One row of the table: the scopes with the same name under the same parent, merged.
struct Node {
    const char* name = "";
    float total = 0.0f, self = 0.0f, start = 0.0f;
    int calls = 0;
    std::vector<int> children;
};

std::vector<Node> buildTree(const ProfileRecorder::Frame& frame) {
    std::vector<Node> nodes(1); // 0: the frame itself
    nodes[0].name = "Frame";
    nodes[0].total = frame.ms;
    std::vector<int> zoneNode(frame.zones.size(), 0);
    for (size_t i = 0; i < frame.zones.size(); ++i) {
        const ProfileRecorder::Zone& z = frame.zones[i];
        const int parent = z.parent >= 0 && static_cast<size_t>(z.parent) < i ? zoneNode[static_cast<size_t>(z.parent)] : 0;
        int found = -1;
        for (int c : nodes[static_cast<size_t>(parent)].children)
            if (std::strcmp(nodes[static_cast<size_t>(c)].name, z.name) == 0) found = c;
        if (found < 0) {
            found = static_cast<int>(nodes.size());
            Node n;
            n.name = z.name;
            n.start = z.startMs;
            nodes.push_back(n);
            nodes[static_cast<size_t>(parent)].children.push_back(found);
        }
        nodes[static_cast<size_t>(found)].total += z.ms;
        nodes[static_cast<size_t>(found)].calls++;
        zoneNode[i] = found;
    }
    for (Node& n : nodes) {
        float kids = 0.0f;
        for (int c : n.children) kids += nodes[static_cast<size_t>(c)].total;
        n.self = std::max(0.0f, n.total - kids);
    }
    for (Node& n : nodes)
        std::sort(n.children.begin(), n.children.end(),
                  [&](int a, int b) { return nodes[static_cast<size_t>(a)].total > nodes[static_cast<size_t>(b)].total; });
    return nodes;
}

ImVec4 frameColor(float ms) {
    const theme::Palette& p = theme::palette();
    if (ms <= 1000.0f / 60.0f + 0.5f) return p.success;
    if (ms <= 1000.0f / 30.0f + 0.5f) return p.warn;
    return p.error;
}

void drawNode(const std::vector<Node>& nodes, int index, float frameMs, bool expandAll) {
    const Node& n = nodes[static_cast<size_t>(index)];
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_DrawLinesToNodes;
    if (n.children.empty()) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (expandAll) ImGui::SetNextItemOpen(true, ImGuiCond_Appearing);
    ImGui::PushID(index);
    const bool open = ImGui::TreeNodeEx("##scope", flags, "%s", n.name);
    const float share = frameMs > 0.0f ? n.total / frameMs : 0.0f;
    ImGui::TableSetColumnIndex(1);
    // A bar behind the time: the share of the frame.
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImVec4 bar = theme::palette().accent;
    bar.w = 0.28f;
    ImGui::GetWindowDrawList()->AddRectFilled(a, ImVec2(a.x + w * std::clamp(share, 0.0f, 1.0f), a.y + ImGui::GetTextLineHeight()),
                                              theme::u32(bar), 2.0f);
    ImGui::Text("%.3f", n.total);
    ImGui::TableSetColumnIndex(2);
    ImGui::Text("%.3f", n.self);
    ImGui::TableSetColumnIndex(3);
    ImGui::Text("%.1f%%", share * 100.0f);
    ImGui::TableSetColumnIndex(4);
    ImGui::Text("%d", n.calls);
    if (open && !n.children.empty()) {
        for (int c : n.children) drawNode(nodes, c, frameMs, expandAll);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

} // namespace

void setProfilerPaused(bool paused) {
    state().paused = paused;
    if (!paused) state().selected = 0;
    ProfileRecorder::global().setEnabled(!paused && panels().profiler); // at once, not at the next draw
}
bool profilerPaused() { return state().paused; }
void selectProfilerFrame(int index) { state().selectRequest = index; }

void drawProfiler(Editor& ed) {
    ProfileRecorder& rec = ProfileRecorder::global();
    ProfilerState& st = state();
    bool& open = panels().profiler;
    if (!open) {
        if (rec.enabled()) rec.setEnabled(false);
        return;
    }
    rec.setEnabled(!st.paused);
    // First time: docked with the Console (the bottom row).
    if (ImGuiWindow* console = ImGui::FindWindowByName(kConsoleWindow); console && console->DockId &&
        !ImGui::FindWindowSettingsByID(ImHashStr(kProfilerWindow)))
        ImGui::SetNextWindowDockID(console->DockId, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(kProfilerWindow, &open)) {
        ImGui::End();
        return;
    }
    const theme::Palette& p = theme::palette();
    const bool icons = theme::fonts().icons;
    const float s = ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain;
    const size_t count = rec.frameCount();

    if (st.selectRequest != -2) {
        if (st.selectRequest >= 0 && static_cast<size_t>(st.selectRequest) < count) {
            st.selected = rec.frame(static_cast<size_t>(st.selectRequest)).index;
            st.paused = true;
            rec.setEnabled(false);
        } else {
            st.selected = 0;
        }
        st.selectRequest = -2;
    }

    // The inspected frame: the selected one while it is still kept, else the newest.
    const ProfileRecorder::Frame* frame = rec.latest();
    size_t frameSlot = count ? count - 1 : 0;
    if (st.selected != 0) {
        for (size_t i = 0; i < count; ++i)
            if (rec.frame(i).index == st.selected) {
                frame = &rec.frame(i);
                frameSlot = i;
            }
        if (!frame || frame->index != st.selected) st.selected = 0;
    }

    // --- Toolbar ---
    {
        const char* pauseLabel = st.paused ? (icons ? ICON_FA_PLAY "  Record" : "Record") : (icons ? ICON_FA_PAUSE "  Pause" : "Pause");
        if (ImGui::Button(pauseLabel)) setProfilerPaused(!st.paused);
        ImGui::SetItemTooltip(st.paused ? "Record frames again (follows the newest frame)" : "Stop recording; the frames stay to look at");
        ImGui::SameLine();
        if (ImGui::Button(icons ? ICON_FA_BAN "  Clear" : "Clear")) {
            rec.clear();
            st.selected = 0;
        }
        ImGui::SameLine();
        ImGui::Checkbox("Expand all", &st.expandAll);
        ImGui::SameLine();
        ImGui::Checkbox("GPU", &st.showGpu);
        ImGui::SetItemTooltip("GPU time per frame in the graph (fence-timed render passes, see the GPU passes table)");
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        if (!st.paused) ImGui::TextColored(p.error, "%s", icons ? ICON_FA_CIRCLE " REC" : "REC");
        else ImGui::TextColored(p.textDim, "%s", "Paused");
        ImGui::SameLine();
        ImGui::TextDisabled("%s mode", ed.mode() == Mode::Edit ? "Edit" : ed.mode() == Mode::Play ? "Play" : "Paused game");
        if (count > 0) {
            float sum = 0.0f, worst = 0.0f;
            for (size_t i = 0; i < count; ++i) {
                sum += rec.frame(i).ms;
                worst = std::max(worst, rec.frame(i).ms);
            }
            const float avg = sum / static_cast<float>(count);
            char buf[96];
            std::snprintf(buf, sizeof(buf), "avg %.2f ms (%.0f fps)   max %.2f ms   %zu frames", avg, avg > 0.0f ? 1000.0f / avg : 0.0f,
                          worst, count);
            ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 12.0f * s, ImGui::GetWindowWidth() - ImGui::CalcTextSize(buf).x - 14.0f * s));
            ImGui::TextDisabled("%s", buf);
        }
    }

    // --- Frame graph ---
    const float graphH = std::round(std::clamp(ImGui::GetContentRegionAvail().y * 0.32f, 48.0f * s, 110.0f * s));
    const ImVec2 g0 = ImGui::GetCursorScreenPos();
    const float graphW = std::max(ImGui::GetContentRegionAvail().x, 50.0f);
    ImGui::InvisibleButton("##graph", ImVec2(graphW, graphH));
    const bool graphHovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 g1(g0.x + graphW, g0.y + graphH);
    dl->AddRectFilled(g0, g1, ImGui::GetColorU32(ImGuiCol_FrameBg), 3.0f);
    float scaleMs = 1000.0f / 30.0f;
    for (size_t i = 0; i < count; ++i) scaleMs = std::max({scaleMs, rec.frame(i).ms, st.showGpu ? rec.frame(i).gpuMs : 0.0f});
    scaleMs = std::min(scaleMs * 1.1f, 250.0f);
    auto yFor = [&](float ms) { return g1.y - std::min(ms / scaleMs, 1.0f) * (graphH - 4.0f); };
    // 60 and 30 fps guides (when there is room for their labels), and the graph's scale.
    float lastLabelY = g1.y;
    for (float guide : {1000.0f / 60.0f, 1000.0f / 30.0f}) {
        const float y = yFor(guide);
        dl->AddLine(ImVec2(g0.x, y), ImVec2(g1.x, y), theme::u32(p.textFaint, 0.6f), 1.0f);
        if (lastLabelY - y < ImGui::GetFontSize() + 2.0f) continue;
        char buf[24];
        std::snprintf(buf, sizeof(buf), "%.1f ms", guide);
        dl->AddText(ImVec2(g0.x + 4.0f, y - ImGui::GetFontSize() - 1.0f), theme::u32(p.textFaint), buf);
        lastLabelY = y;
    }
    {
        char buf[24];
        std::snprintf(buf, sizeof(buf), "%.0f ms", scaleMs);
        dl->AddText(ImVec2(g0.x + 4.0f, g0.y + 2.0f), theme::u32(p.textFaint), buf);
    }
    const float barW = graphW / static_cast<float>(ProfileRecorder::kFrames);
    int hoveredSlot = -1;
    // Newest frame at the right edge.
    const float firstX = g1.x - barW * static_cast<float>(count);
    for (size_t i = 0; i < count; ++i) {
        const ProfileRecorder::Frame& f = rec.frame(i);
        const float x0 = firstX + barW * static_cast<float>(i);
        const float x1 = x0 + std::max(barW - (barW > 3.0f ? 1.0f : 0.0f), 1.0f);
        const bool hovered = graphHovered && ImGui::GetIO().MousePos.x >= x0 && ImGui::GetIO().MousePos.x < x0 + barW;
        if (hovered) hoveredSlot = static_cast<int>(i);
        const bool selected = frame && f.index == frame->index && (st.selected != 0 || st.paused);
        ImVec4 c = frameColor(f.ms);
        c.w = selected ? 1.0f : hovered ? 0.95f : 0.62f;
        dl->AddRectFilled(ImVec2(x0, yFor(f.ms)), ImVec2(x1, g1.y), theme::u32(c));
        if (selected) dl->AddRect(ImVec2(x0 - 1.0f, g0.y + 1.0f), ImVec2(x1 + 1.0f, g1.y), theme::u32(p.text), 0.0f, 0, 1.5f);
    }
    // GPU time: a line over the bars (gaps where a frame wasn't measured).
    const ImVec4 gpuColor = theme::mix(p.accent, ImVec4(0.75f, 0.55f, 1.0f, 1.0f), 0.55f);
    bool anyGpu = false;
    if (st.showGpu) {
        ImVec2 prev;
        bool havePrev = false;
        for (size_t i = 0; i < count; ++i) {
            const ProfileRecorder::Frame& f = rec.frame(i);
            if (f.gpuMs < 0.0f) {
                havePrev = false;
                continue;
            }
            anyGpu = true;
            const ImVec2 pt(firstX + barW * (static_cast<float>(i) + 0.5f), yFor(f.gpuMs));
            if (havePrev) dl->AddLine(prev, pt, theme::u32(gpuColor), 1.75f * s);
            else dl->AddCircleFilled(pt, 1.5f * s, theme::u32(gpuColor));
            prev = pt;
            havePrev = true;
        }
    }
    { // Legend, top right.
        const char* cpuText = "CPU frame";
        const char* gpuText = anyGpu ? "GPU passes" : "GPU: not measured yet";
        const float sw = 9.0f * s, gap = 6.0f * s;
        const float wCpu = sw + 4.0f * s + ImGui::CalcTextSize(cpuText).x, wGpu = sw + 4.0f * s + ImGui::CalcTextSize(gpuText).x;
        float x = g1.x - 8.0f * s - wCpu - gap - wGpu;
        const float y = g0.y + 3.0f * s, cy = y + ImGui::GetFontSize() * 0.5f;
        dl->AddRectFilled(ImVec2(x - 5.0f * s, g0.y + 1.0f), ImVec2(g1.x - 3.0f * s, y + ImGui::GetFontSize() + 3.0f * s),
                          ImGui::GetColorU32(ImGuiCol_FrameBg), 3.0f);
        dl->AddRectFilled(ImVec2(x, cy - sw * 0.5f), ImVec2(x + sw, cy + sw * 0.5f), theme::u32(p.success, 0.8f), 2.0f);
        dl->AddText(ImVec2(x + sw + 4.0f * s, y), theme::u32(p.textDim), cpuText);
        x += wCpu + gap;
        dl->AddLine(ImVec2(x, cy), ImVec2(x + sw, cy), theme::u32(gpuColor, anyGpu ? 1.0f : 0.4f), 2.0f * s);
        dl->AddText(ImVec2(x + sw + 4.0f * s, y), theme::u32(p.textDim), gpuText);
    }
    if (count == 0)
        dl->AddText(ImVec2(g0.x + 10.0f * s, g0.y + graphH * 0.5f - ImGui::GetFontSize() * 0.5f), theme::u32(p.textDim),
                    st.paused ? "Paused. Press Record to collect frames." : "Recording...");
    if (hoveredSlot >= 0) {
        const ProfileRecorder::Frame& f = rec.frame(static_cast<size_t>(hoveredSlot));
        char gpu[48] = "GPU not measured";
        if (f.gpuMs >= 0.0f) std::snprintf(gpu, sizeof(gpu), "%.2f ms GPU (%zu passes)", f.gpuMs, f.gpuPasses.size());
        ImGui::SetTooltip("Frame %llu\n%.2f ms CPU (%.0f fps)\n%s\n%zu scopes\nClick to inspect", static_cast<unsigned long long>(f.index), f.ms,
                          f.ms > 0.0f ? 1000.0f / f.ms : 0.0f, gpu, f.zones.size());
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            st.selected = f.index;
            st.paused = true; // keep it from scrolling away
            rec.setEnabled(false);
            frame = &f;
            frameSlot = static_cast<size_t>(hoveredSlot);
        }
    }
    // Arrow keys step through the frames while the panel has focus.
    if (frame && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput && count > 0) {
        int step = 0;
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) step = -1;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) step = 1;
        if (step != 0) {
            const size_t next = static_cast<size_t>(std::clamp(static_cast<int>(frameSlot) + step, 0, static_cast<int>(count) - 1));
            frame = &rec.frame(next);
            frameSlot = next;
            st.selected = frame->index;
            st.paused = true;
            rec.setEnabled(false);
        }
    }

    // --- The selected frame ---
    ImGui::Spacing();
    if (!frame) {
        ImGui::TextDisabled("No frames yet.");
        ImGui::End();
        return;
    }
    ImGui::PushFont(theme::fonts().bold ? theme::fonts().bold : ImGui::GetFont(), 0.0f);
    ImGui::Text("Frame %llu", static_cast<unsigned long long>(frame->index));
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::TextColored(frameColor(frame->ms), "%.2f ms CPU", frame->ms);
    ImGui::SameLine();
    ImGui::TextDisabled("(%.0f fps)", frame->ms > 0.0f ? 1000.0f / frame->ms : 0.0f);
    ImGui::SameLine();
    if (frame->gpuMs >= 0.0f) ImGui::TextColored(gpuColor, "%.2f ms GPU", frame->gpuMs);
    else ImGui::TextDisabled("GPU not measured");
    ImGui::SameLine();
    ImGui::TextDisabled("  %s", st.selected == 0 ? "newest frame" : "Left / Right: other frames");

    const std::vector<Node> nodes = buildTree(*frame);
    auto scopesTable = [&] {
        const ImGuiTableFlags flags = ImGuiTableFlags_BordersV | ImGuiTableFlags_BordersOuterH | ImGuiTableFlags_Resizable |
                                      ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_NoBordersInBody;
        if (!ImGui::BeginTable("##scopes", 5, flags, ImVec2(0, 0))) return;
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("CPU scope", ImGuiTableColumnFlags_NoHide | ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Total ms", ImGuiTableColumnFlags_WidthFixed, std::round(90.0f * s));
        ImGui::TableSetupColumn("Self ms", ImGuiTableColumnFlags_WidthFixed, std::round(70.0f * s));
        ImGui::TableSetupColumn("% frame", ImGuiTableColumnFlags_WidthFixed, std::round(64.0f * s));
        ImGui::TableSetupColumn("Calls", ImGuiTableColumnFlags_WidthFixed, std::round(48.0f * s));
        ImGui::TableHeadersRow();
        if (nodes.size() <= 1) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("No SD_PROFILE_SCOPE ran in this frame.");
        }
        for (int c : nodes[0].children) drawNode(nodes, c, frame->ms, st.expandAll);
        ImGui::EndTable();
    };
    // GPU time of each render pass of the frame (and the CPU time spent recording it).
    auto gpuTable = [&] {
        const ImGuiTableFlags flags = ImGuiTableFlags_BordersV | ImGuiTableFlags_BordersOuterH | ImGuiTableFlags_RowBg |
                                      ImGuiTableFlags_ScrollY | ImGuiTableFlags_NoBordersInBody;
        if (!ImGui::BeginTable("##gpu", 4, flags, ImVec2(0, 0))) return;
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("GPU pass", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("GPU ms", ImGuiTableColumnFlags_WidthFixed, std::round(84.0f * s));
        ImGui::TableSetupColumn("% GPU", ImGuiTableColumnFlags_WidthFixed, std::round(56.0f * s));
        ImGui::TableSetupColumn("Record ms", ImGuiTableColumnFlags_WidthFixed, std::round(70.0f * s));
        ImGui::TableHeadersRow();
        if (frame->gpuPasses.empty()) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("Not measured for this frame (it read back from the GPU, or was recorded before timing started).");
            ImGui::PopStyleColor();
        }
        float worst = 0.0f;
        for (const GpuPassTime& g : frame->gpuPasses) worst = std::max(worst, g.gpuMs);
        for (const GpuPassTime& g : frame->gpuPasses) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(g.name);
            ImGui::TableSetColumnIndex(1);
            const float share = frame->gpuMs > 0.0f ? g.gpuMs / frame->gpuMs : 0.0f;
            const ImVec2 a = ImGui::GetCursorScreenPos();
            const float w = ImGui::GetContentRegionAvail().x;
            ImVec4 bar = gpuColor;
            bar.w = g.gpuMs >= worst && worst > 0.0f ? 0.5f : 0.28f;
            ImGui::GetWindowDrawList()->AddRectFilled(a, ImVec2(a.x + w * std::clamp(share, 0.0f, 1.0f), a.y + ImGui::GetTextLineHeight()),
                                                      theme::u32(bar), 2.0f);
            ImGui::Text("%.3f", g.gpuMs);
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%.1f%%", share * 100.0f);
            ImGui::TableSetColumnIndex(3);
            ImGui::TextDisabled("%.3f", g.cpuMs);
        }
        if (!frame->gpuPasses.empty()) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("Total (GPU busy)");
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%.3f", frame->gpuMs);
            ImGui::TableSetColumnIndex(3);
            float record = 0.0f;
            for (const GpuPassTime& g : frame->gpuPasses) record += g.cpuMs;
            ImGui::TextDisabled("%.3f", record);
        }
        ImGui::EndTable();
    };
    // Side by side when there is room, else two tabs.
    if (ImGui::GetContentRegionAvail().x >= 820.0f * s) {
        const float gpuW = std::round(std::max(300.0f * s, ImGui::GetContentRegionAvail().x * 0.36f));
        ImGui::BeginChild("##cpuSide", ImVec2(ImGui::GetContentRegionAvail().x - gpuW - 8.0f * s, 0));
        scopesTable();
        ImGui::EndChild();
        ImGui::SameLine(0, 8.0f * s);
        ImGui::BeginChild("##gpuSide", ImVec2(0, 0));
        gpuTable();
        ImGui::EndChild();
    } else if (ImGui::BeginTabBar("##profTabs")) {
        if (ImGui::BeginTabItem("CPU scopes")) {
            scopesTable();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("GPU passes")) {
            gpuTable();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

} // namespace sd::editor
