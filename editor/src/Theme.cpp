#include "Theme.h"
#include <assets/Assets.h>
#include <core/Log.h>
#include <algorithm>
#include <cmath>
#include <filesystem>

namespace fs = std::filesystem;

namespace sd::editor::theme {

namespace {

ImVec4 hex(unsigned rgb, float a = 1.0f) {
    return ImVec4(static_cast<float>((rgb >> 16) & 0xff) / 255.0f, static_cast<float>((rgb >> 8) & 0xff) / 255.0f,
                  static_cast<float>(rgb & 0xff) / 255.0f, a);
}

ImVec4 withAlpha(ImVec4 c, float a) {
    c.w = a;
    return c;
}

ImVec4 lighten(const ImVec4& c, float amount) {
    return ImVec4(std::min(1.0f, c.x + (1.0f - c.x) * amount), std::min(1.0f, c.y + (1.0f - c.y) * amount),
                  std::min(1.0f, c.z + (1.0f - c.z) * amount), c.w);
}

ImVec4 darken(const ImVec4& c, float amount) {
    return ImVec4(c.x * (1.0f - amount), c.y * (1.0f - amount), c.z * (1.0f - amount), c.w);
}

Palette g_palette;
ImVec4 g_baseColors[ImGuiCol_COUNT];
bool g_tinted = false;
float g_tintKey[4] = {-1, -1, -1, -1};

// The colours the play tint blends (window chrome, not content).
constexpr ImGuiCol kTinted[] = {ImGuiCol_MenuBarBg, ImGuiCol_TitleBg, ImGuiCol_TitleBgActive, ImGuiCol_TitleBgCollapsed,
                                ImGuiCol_Tab, ImGuiCol_TabDimmed, ImGuiCol_DockingEmptyBg, ImGuiCol_WindowBg,
                                ImGuiCol_TabSelected, ImGuiCol_TabDimmedSelected, ImGuiCol_PopupBg};

std::string findFontDir() {
    std::vector<std::string> dirs;
    dirs.push_back(assets::baseDir() + "fonts/");
#ifdef SD_EDITOR_FONTS_DIR
    dirs.push_back(std::string(SD_EDITOR_FONTS_DIR) + "/");
#endif
    std::error_code ec;
    for (const std::string& d : dirs)
        if (fs::exists(d + "Inter-Regular.ttf", ec)) return d;
    return {};
}

} // namespace

Fonts& fonts() {
    static Fonts f;
    return f;
}

ImU32 u32(const ImVec4& c, float alphaMul) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * alphaMul)); }

ImVec4 mix(const ImVec4& a, const ImVec4& b, float t) {
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

std::string label(const char* icon, const char* text) {
    if (!icon || !*icon || !fonts().icons) return text;
    return std::string(icon) + "  " + text;
}

const Palette& palette() { return g_palette; }

void pushHeaderColors() {
    const bool dark = g_baseColors[ImGuiCol_WindowBg].x < 0.5f;
    ImGui::PushStyleColor(ImGuiCol_Header, dark ? hex(0x2b2d32) : hex(0xe2e3e7));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, dark ? hex(0x34363c) : hex(0xd8dade));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, dark ? hex(0x3b3e45) : hex(0xcfd1d6));
}

void popHeaderColors() { ImGui::PopStyleColor(3); }

const char* componentIcon(const std::string& name) {
    struct Entry {
        const char* name;
        const char* icon;
    };
    static const Entry table[] = {
        {"Transform", ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT}, {"MeshRenderer", ICON_FA_CUBE}, {"ModelRenderer", ICON_FA_CUBES},
        {"PointLight", ICON_FA_LIGHTBULB}, {"LightFlicker", ICON_FA_FIRE}, {"Collider", ICON_FA_VECTOR_SQUARE},
        {"CollisionShape", ICON_FA_VECTOR_SQUARE}, {"RigidBody", ICON_FA_WEIGHT_HANGING}, {"Name", ICON_FA_TAG},
        {"Parent", ICON_FA_SITEMAP}, {"Interactable", ICON_FA_HAND_POINTER}, {"Trigger", ICON_FA_BULLSEYE},
        {"Area", ICON_FA_DRAW_POLYGON}, {"Item", ICON_FA_GEM}, {"NpcSpawn", ICON_FA_PERSON}, {"PlayerStart", ICON_FA_STREET_VIEW},
        {"Spin", ICON_FA_ARROWS_SPIN}, {"Bob", ICON_FA_ANGLES_UP}, {"ParticleEmitter", ICON_FA_FIRE_FLAME_CURVED}, {"CutscenePlayer", ICON_FA_FILM},
        {"PhysicsJoint", ICON_FA_LINK}, {"Fluid", ICON_FA_DROPLET}, {"FluidEmitter", ICON_FA_FAUCET}, {"FluidDrain", ICON_FA_FILTER},
        {"WaterVolume", ICON_FA_WATER},
    };
    for (const Entry& e : table)
        if (name == e.name) return e.icon;
    return ICON_FA_PUZZLE_PIECE;
}

std::string componentHeaderLabel(const std::string& name) {
    if (!fonts().icons) return name;
    return std::string(componentIcon(name)) + "  " + name + "###" + name;
}

void loadFonts() {
    Fonts& f = fonts();
    ImGuiIO& io = ImGui::GetIO();
    f.dir = findFontDir();
    auto addIcons = [&]() -> bool {
        const std::string path = f.dir + "fa-solid-900.ttf";
        std::error_code ec;
        if (!fs::exists(path, ec)) return false;
        static const ImWchar ranges[] = {ICON_MIN_FA, ICON_MAX_16_FA, 0};
        ImFontConfig cfg;
        cfg.MergeMode = true;
        cfg.PixelSnapH = true;
        cfg.GlyphRanges = ranges;
        // Icons a little smaller than the text, a fixed advance so they line up in
        // menus and lists, nudged down to sit on the text's optical centre.
        const float size = kFontSize * 0.86f;
        cfg.GlyphMinAdvanceX = kFontSize * 1.15f;
        cfg.GlyphOffset = ImVec2(0.0f, 0.5f);
        return io.Fonts->AddFontFromFileTTF(path.c_str(), size, &cfg) != nullptr;
    };
    if (!f.dir.empty()) {
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 2;
        // Inter has a few glyphs in the private use area; the icon font owns it.
        static const ImWchar privateUse[] = {0xe000, 0xf8ff, 0};
        cfg.GlyphExcludeRanges = privateUse;
        f.regular = io.Fonts->AddFontFromFileTTF((f.dir + "Inter-Regular.ttf").c_str(), kFontSize, &cfg);
        if (f.regular) {
            f.icons = addIcons();
            std::error_code ec;
            if (fs::exists(f.dir + "Inter-SemiBold.ttf", ec)) {
                f.bold = io.Fonts->AddFontFromFileTTF((f.dir + "Inter-SemiBold.ttf").c_str(), kFontSize, &cfg);
                if (f.bold && f.icons) addIcons();
            }
        }
    }
    f.loaded = f.regular != nullptr;
    if (!f.loaded) {
        SD_WARN("Editor fonts not found (looked for fonts/Inter-Regular.ttf); using ImGui's default font");
        ImFontConfig cfg;
        cfg.SizePixels = 13.0f;
        f.regular = io.Fonts->AddFontDefault(&cfg);
        f.icons = false;
        // Icon codepoints in labels (e.g. window titles) render as blanks instead of '?'.
        if (f.regular) f.regular->FallbackChar = static_cast<ImWchar>(' ');
    }
    if (!f.bold) f.bold = f.regular;
    io.FontDefault = f.regular;
}

void apply(const EditorPrefs& prefs, float dpiScale) {
    const bool dark = prefs.theme != ThemeKind::Light;
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    if (dark) ImGui::StyleColorsDark(&s);
    else ImGui::StyleColorsLight(&s);

    // --- Sizes -------------------------------------------------------------------
    s.WindowPadding = ImVec2(8, 8);
    s.FramePadding = ImVec2(7, 4);
    s.CellPadding = ImVec2(6, 3);
    s.ItemSpacing = ImVec2(6, 5);
    s.ItemInnerSpacing = ImVec2(5, 4);
    s.TouchExtraPadding = ImVec2(0, 0);
    s.IndentSpacing = 16.0f;
    s.ScrollbarSize = 11.0f;
    s.GrabMinSize = 9.0f;
    s.WindowBorderSize = 1.0f;
    s.ChildBorderSize = 1.0f;
    s.PopupBorderSize = 1.0f;
    s.FrameBorderSize = 0.0f;
    s.TabBorderSize = 0.0f;
    s.TabBarBorderSize = 1.0f;
    s.TabBarOverlineSize = 2.0f;
    s.WindowRounding = 4.0f;
    s.ChildRounding = 3.0f;
    s.FrameRounding = 3.0f;
    s.PopupRounding = 4.0f;
    s.ScrollbarRounding = 4.0f;
    s.GrabRounding = 2.0f;
    s.TabRounding = 3.0f;
    s.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    s.WindowMenuButtonPosition = ImGuiDir_None; // cleaner dock tab bars (the tab list button stays)
    s.TabCloseButtonMinWidthSelected = 0.0f;    // close buttons on hover only
    s.TabCloseButtonMinWidthUnselected = 0.0f;
    s.SeparatorTextBorderSize = 1.0f;
    s.SeparatorTextPadding = ImVec2(10, 2);
    s.DockingSeparatorSize = 2.0f;
    s.SelectableTextAlign = ImVec2(0.0f, 0.5f);
    s.FontSizeBase = fonts().loaded ? kFontSize : 13.0f;
    s.FontScaleMain = prefs.uiScale;
    s.FontScaleDpi = dpiScale;

    // --- Colours -----------------------------------------------------------------
    const ImVec4 accent(prefs.accent[0], prefs.accent[1], prefs.accent[2], 1.0f);
    Palette& p = g_palette;
    ImVec4* c = s.Colors;
    if (dark) {
        const ImVec4 bg = hex(0x1f2024);      // panels
        const ImVec4 bgDeep = hex(0x17181b);  // chrome, inactive tabs, empty dock space
        const ImVec4 bgPopup = hex(0x26272c);
        const ImVec4 frame = hex(0x2c2e33);
        const ImVec4 border = hex(0x0f1012);
        const ImVec4 line = hex(0x2e3035);
        p.text = hex(0xdcdde0);
        p.textDim = hex(0x8b8e96);
        p.textFaint = hex(0x5d6068);
        p.chrome = bgDeep;
        p.chromeEdge = border;
        p.buttonOn = withAlpha(accent, 0.30f);

        c[ImGuiCol_Text] = p.text;
        c[ImGuiCol_TextDisabled] = p.textDim;
        c[ImGuiCol_WindowBg] = bg;
        c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_PopupBg] = withAlpha(bgPopup, 0.98f);
        c[ImGuiCol_Border] = border;
        c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_FrameBg] = frame;
        c[ImGuiCol_FrameBgHovered] = hex(0x35373d);
        c[ImGuiCol_FrameBgActive] = hex(0x3b3e45);
        c[ImGuiCol_TitleBg] = bgDeep;
        c[ImGuiCol_TitleBgActive] = bgDeep;
        c[ImGuiCol_TitleBgCollapsed] = bgDeep;
        c[ImGuiCol_MenuBarBg] = bgDeep;
        c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab] = hex(0x3a3c42);
        c[ImGuiCol_ScrollbarGrabHovered] = hex(0x4a4d55);
        c[ImGuiCol_ScrollbarGrabActive] = hex(0x5a5e67);
        c[ImGuiCol_CheckMark] = lighten(accent, 0.15f);
        c[ImGuiCol_SliderGrab] = withAlpha(accent, 0.85f);
        c[ImGuiCol_SliderGrabActive] = lighten(accent, 0.2f);
        c[ImGuiCol_Button] = hex(0x313338);
        c[ImGuiCol_ButtonHovered] = hex(0x3c3f45);
        c[ImGuiCol_ButtonActive] = hex(0x474a52);
        c[ImGuiCol_Header] = withAlpha(accent, 0.30f);
        c[ImGuiCol_HeaderHovered] = hex(0xffffff, 0.06f);
        c[ImGuiCol_HeaderActive] = withAlpha(accent, 0.45f);
        c[ImGuiCol_Separator] = line;
        c[ImGuiCol_SeparatorHovered] = withAlpha(accent, 0.65f);
        c[ImGuiCol_SeparatorActive] = accent;
        c[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ResizeGripHovered] = withAlpha(accent, 0.5f);
        c[ImGuiCol_ResizeGripActive] = accent;
        c[ImGuiCol_InputTextCursor] = p.text;
        c[ImGuiCol_Tab] = bgDeep;
        c[ImGuiCol_TabHovered] = hex(0x2c2e33);
        c[ImGuiCol_TabSelected] = bg;
        c[ImGuiCol_TabSelectedOverline] = accent;
        c[ImGuiCol_TabDimmed] = bgDeep;
        c[ImGuiCol_TabDimmedSelected] = bg;
        c[ImGuiCol_TabDimmedSelectedOverline] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_DockingPreview] = withAlpha(accent, 0.55f);
        c[ImGuiCol_DockingEmptyBg] = hex(0x131416);
        c[ImGuiCol_PlotLines] = p.textDim;
        c[ImGuiCol_PlotLinesHovered] = accent;
        c[ImGuiCol_PlotHistogram] = accent;
        c[ImGuiCol_PlotHistogramHovered] = lighten(accent, 0.2f);
        c[ImGuiCol_TableHeaderBg] = hex(0x26282c);
        c[ImGuiCol_TableBorderStrong] = border;
        c[ImGuiCol_TableBorderLight] = line;
        c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_TableRowBgAlt] = hex(0xffffff, 0.022f);
        c[ImGuiCol_TextLink] = lighten(accent, 0.25f);
        c[ImGuiCol_TextSelectedBg] = withAlpha(accent, 0.35f);
        c[ImGuiCol_TreeLines] = line;
        c[ImGuiCol_DragDropTarget] = accent;
        c[ImGuiCol_NavCursor] = accent;
        c[ImGuiCol_NavWindowingHighlight] = hex(0xffffff, 0.7f);
        c[ImGuiCol_NavWindowingDimBg] = hex(0x000000, 0.35f);
        c[ImGuiCol_ModalWindowDimBg] = hex(0x000000, 0.45f);
    } else {
        const ImVec4 bg = hex(0xf3f3f5);
        const ImVec4 bgDeep = hex(0xdfe0e4);
        const ImVec4 frame = hex(0xffffff);
        const ImVec4 border = hex(0xc3c5cb);
        const ImVec4 line = hex(0xd2d4d9);
        s.FrameBorderSize = 1.0f; // white fields on a light background need an edge
        p.text = hex(0x1d1e22);
        p.textDim = hex(0x6b6e76);
        p.textFaint = hex(0x9a9ca3);
        p.chrome = bgDeep;
        p.chromeEdge = border;
        p.buttonOn = withAlpha(accent, 0.25f);

        c[ImGuiCol_Text] = p.text;
        c[ImGuiCol_TextDisabled] = p.textDim;
        c[ImGuiCol_WindowBg] = bg;
        c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_PopupBg] = withAlpha(hex(0xfbfbfc), 0.99f);
        c[ImGuiCol_Border] = border;
        c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_FrameBg] = frame;
        c[ImGuiCol_FrameBgHovered] = hex(0xe9eaee);
        c[ImGuiCol_FrameBgActive] = hex(0xe1e3e8);
        c[ImGuiCol_TitleBg] = bgDeep;
        c[ImGuiCol_TitleBgActive] = bgDeep;
        c[ImGuiCol_TitleBgCollapsed] = bgDeep;
        c[ImGuiCol_MenuBarBg] = bgDeep;
        c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab] = hex(0xc4c6cc);
        c[ImGuiCol_ScrollbarGrabHovered] = hex(0xafb2b9);
        c[ImGuiCol_ScrollbarGrabActive] = hex(0x9a9da5);
        c[ImGuiCol_CheckMark] = darken(accent, 0.1f);
        c[ImGuiCol_SliderGrab] = accent;
        c[ImGuiCol_SliderGrabActive] = darken(accent, 0.15f);
        c[ImGuiCol_Button] = hex(0xe3e4e8);
        c[ImGuiCol_ButtonHovered] = hex(0xd6d8dd);
        c[ImGuiCol_ButtonActive] = hex(0xc9cbd1);
        c[ImGuiCol_Header] = withAlpha(accent, 0.22f);
        c[ImGuiCol_HeaderHovered] = hex(0x000000, 0.06f);
        c[ImGuiCol_HeaderActive] = withAlpha(accent, 0.35f);
        c[ImGuiCol_Separator] = line;
        c[ImGuiCol_SeparatorHovered] = withAlpha(accent, 0.65f);
        c[ImGuiCol_SeparatorActive] = accent;
        c[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ResizeGripHovered] = withAlpha(accent, 0.5f);
        c[ImGuiCol_ResizeGripActive] = accent;
        c[ImGuiCol_InputTextCursor] = p.text;
        c[ImGuiCol_Tab] = bgDeep;
        c[ImGuiCol_TabHovered] = hex(0xeaebee);
        c[ImGuiCol_TabSelected] = bg;
        c[ImGuiCol_TabSelectedOverline] = accent;
        c[ImGuiCol_TabDimmed] = bgDeep;
        c[ImGuiCol_TabDimmedSelected] = bg;
        c[ImGuiCol_TabDimmedSelectedOverline] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_DockingPreview] = withAlpha(accent, 0.45f);
        c[ImGuiCol_DockingEmptyBg] = hex(0xd5d6db);
        c[ImGuiCol_PlotLines] = p.textDim;
        c[ImGuiCol_PlotLinesHovered] = accent;
        c[ImGuiCol_PlotHistogram] = accent;
        c[ImGuiCol_PlotHistogramHovered] = darken(accent, 0.15f);
        c[ImGuiCol_TableHeaderBg] = hex(0xe6e7ea);
        c[ImGuiCol_TableBorderStrong] = border;
        c[ImGuiCol_TableBorderLight] = line;
        c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_TableRowBgAlt] = hex(0x000000, 0.025f);
        c[ImGuiCol_TextLink] = darken(accent, 0.1f);
        c[ImGuiCol_TextSelectedBg] = withAlpha(accent, 0.3f);
        c[ImGuiCol_TreeLines] = line;
        c[ImGuiCol_DragDropTarget] = accent;
        c[ImGuiCol_NavCursor] = accent;
        c[ImGuiCol_NavWindowingHighlight] = hex(0x000000, 0.5f);
        c[ImGuiCol_NavWindowingDimBg] = hex(0x000000, 0.2f);
        c[ImGuiCol_ModalWindowDimBg] = hex(0x000000, 0.25f);
    }
    p.accent = accent;
    p.accentHover = dark ? lighten(accent, 0.12f) : darken(accent, 0.08f);
    p.accentActive = dark ? lighten(accent, 0.22f) : darken(accent, 0.16f);
    p.play = hex(0x3fb96b);
    p.pause = hex(0xe0a526);
    p.warn = dark ? hex(0xf0c14b) : hex(0xb7791f);
    p.error = dark ? hex(0xf26d6d) : hex(0xc53030);
    p.success = dark ? hex(0x5fd38d) : hex(0x2f855a);
    p.tintedChrome = p.chrome;

    s.ScaleAllSizes(dpiScale * prefs.uiScale);

    std::copy(std::begin(s.Colors), std::end(s.Colors), std::begin(g_baseColors));
    g_tinted = false;
    g_tintKey[0] = -1.0f;
}

void setPlayTint(const EditorPrefs& prefs, bool playing) {
    const bool want = playing && prefs.playModeTint;
    const float key[4] = {want ? 1.0f : 0.0f, prefs.playTint[0], prefs.playTint[1], prefs.playTint[2]};
    if (want == g_tinted && std::equal(std::begin(key), std::end(key), std::begin(g_tintKey))) return;
    std::copy(std::begin(key), std::end(key), std::begin(g_tintKey));
    g_tinted = want;
    ImGuiStyle& s = ImGui::GetStyle();
    const ImVec4 tint(prefs.playTint[0], prefs.playTint[1], prefs.playTint[2], 1.0f);
    for (ImGuiCol col : kTinted) {
        const ImVec4 base = g_baseColors[col];
        const float amount = col == ImGuiCol_WindowBg || col == ImGuiCol_PopupBg ? 0.06f : 0.16f;
        s.Colors[col] = want ? ImVec4(base.x + (tint.x - base.x) * amount, base.y + (tint.y - base.y) * amount,
                                      base.z + (tint.z - base.z) * amount, base.w)
                             : base;
    }
    g_palette.tintedChrome = want ? mix(g_palette.chrome, tint, 0.22f) : g_palette.chrome;
}

} // namespace sd::editor::theme
