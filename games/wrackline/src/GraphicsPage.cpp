#include "GraphicsPage.h"
#include "Fittings.h"
#include <memory>

namespace wl {

namespace {

constexpr char kFullscreenRow[] = "Fullscreen (F11)";
constexpr float kText = 19.0f, kNameWide = 172.0f;

struct Page {
    GraphicsActions actions;
    GraphicsSettings g;
    std::array<UiButton*, kQualities> qualities{};
    UiSlider *scale = nullptr, *effects = nullptr;

    UiToggle* fullscreen = nullptr;

    void set() {
        // F11 also updates the switch while the page is open.
        g.fullscreen = fullscreen->on();
        if (actions.set) actions.set(g);
    }
    void markQuality() const {
        for (int i = 0; i < kQualities; ++i) {
            UiStyle& s = qualities[static_cast<size_t>(i)]->style;
            const bool chosen = static_cast<int>(g.quality) == i;
            if (chosen) ceramicLook(s);
            else buttonLook(s);
            s.bold = true;
            s.fontSize = kText;
        }
    }
};

} // namespace

// The main menu can retain its rows while the pause menu has its own copy.
void syncFullscreenRows(UiNode& root, bool enabled) {
    static const std::string id = std::string("graphics/") + kFullscreenRow;
    if (root.removed()) return;
    if (root.id() == id)
        if (auto* row = dynamic_cast<UiToggle*>(&root)) row->setOn(enabled);
    for (const auto& child : root.children()) syncFullscreenRows(*child, enabled);
}

UiNode& graphicsPage(UiNode& parent, const GraphicsActions& actions) {
    parent.clearChildren();
    const auto page = std::make_shared<Page>(); // the rows' callbacks keep it: it is gone when they are
    page->actions = actions;
    if (actions.now) page->g = actions.now();
    const GraphicsSupport there = actions.support ? actions.support() : GraphicsSupport{};

    section(parent, "settings", "Graphics", 21.0f);
    const auto row = [&](const char* name) -> UiNode& {
        UiNode& r = parent.add<UiNode>();
        r.row().setGap(12.0f).setAlign(UiAlign::Center);
        label(r, name, kText, kSoft).setWidth(px(kNameWide));
        return r;
    };

    UiNode& quality = row("Quality");
    UiNode& four = quality.add<UiNode>();
    four.row().setGap(6.0f).setWidth(fill());
    for (int i = 0; i < kQualities; ++i) {
        UiButton& b = four.add<UiButton>(qualityName(static_cast<Quality>(i)));
        b.setId(std::string("graphics/") + qualityName(static_cast<Quality>(i)));
        b.setPadding(UiEdges(4.0f, 7.0f)).setWidth(fill());
        page->qualities[static_cast<size_t>(i)] = &b;
        b.onClick([page, i] {
            page->g = withQuality(page->g, static_cast<Quality>(i));
            page->scale->setValue(page->g.renderScale);
            page->effects->setValue(page->g.effects);
            page->markQuality();
            page->set();
        });
    }
    page->markQuality();

    const auto slider = [&](const char* name, const char* id, float least, float GraphicsSettings::*field) -> UiSlider& {
        UiNode& r = row(name);
        UiSlider& s = r.add<UiSlider>(0.0f, 1.0f, page->g.*field, 0.05f); // 0 to 1, so that it says percent
        s.setId(id);
        s.setWidth(fill());
        s.style.fontSize = kText;
        s.style.normal.accent = s.style.hover.accent = s.style.pressed.accent = s.style.focused.accent = kCream;
        s.onChange([page, field, least, &s](float v) {
            if (v < least) s.setValue(v = least);
            if (page->g.*field == v) return;
            page->g.*field = v;
            page->set();
        });
        return s;
    };
    page->scale = &slider("Picture size", "graphics/size", 0.5f, &GraphicsSettings::renderScale);
    page->effects = &slider("Amount of effects", "graphics/effects", 0.25f, &GraphicsSettings::effects);

    const auto toggle = [&](const char* name, const char* about, bool GraphicsSettings::*field) -> UiToggle& {
        UiToggle& t = parent.add<UiToggle>(name, page->g.*field);
        t.setId(std::string("graphics/") + name);
        t.setWidth(percent(100)).setPadding(UiEdges(0.0f, 2.0f, 10.0f, 2.0f)); // in line with the names above
        t.style.fontSize = kText;
        for (UiVisual* v : {&t.style.normal, &t.style.hover, &t.style.pressed, &t.style.focused}) v->text = kSoft, v->accent = kCream, v->border = kTrack;
        t.style.hover.text = t.style.focused.text = kCream;
        t.setTooltip(about);
        t.onChange([page, field](float v) {
            page->g.*field = v > 0.5f;
            page->set();
        });
        return t;
    };
    page->fullscreen = &toggle(kFullscreenRow, "Borderless at desktop resolution", &GraphicsSettings::fullscreen);
    toggle("Bloom", "The glow round very bright things", &GraphicsSettings::bloom);
    toggle("Light shafts", "Light that shows in the haze", &GraphicsSettings::lightShafts);
    toggle("Rain and wet ground", "The sky changes either way", &GraphicsSettings::weather);
    toggle("Hits and water on the picture", "What being hit, close to death or under water does to the picture", &GraphicsSettings::screenEffects);
    toggle("Motion blur", "Of what moves fast, and a little when the view turns", &GraphicsSettings::motionBlur);
    slider("Depth of field", "graphics/focus", 0.0f, &GraphicsSettings::focusBlur)
        .setTooltip("Softens out-of-focus distances and the world behind menus. Set to 0% to turn it off.");
    toggle("Film grain", "", &GraphicsSettings::grain);
    if (there.dlss) toggle("DLSS", "Enlarges a smaller picture with the graphics card's help", &GraphicsSettings::dlss);
    if (there.rayTracing) toggle("Ray tracing", "Takes a lot of the graphics card", &GraphicsSettings::rayTracing);
    return *page->qualities[static_cast<size_t>(page->g.quality)];
}

} // namespace wl
