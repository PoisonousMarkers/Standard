#include "GunBench.h"
#include <cstdio>

namespace wl {

namespace {

// The menus' look (Menu.cpp).
const vec4 kWhite = color::hex(0xf2f4f5, 1.0f), kSoft = color::hex(0xaeb7bb, 1.0f), kAmber = color::hex(0xffa326, 1.0f);
const vec4 kGain = color::hex(0x9fdc9a, 1.0f), kCost = color::hex(0xff9d8a, 1.0f);

vec4 faded(vec4 c, bool on) { return {c.r, c.g, c.b, on ? c.a : 0.45f * c.a}; }
vec4 verdictColour(int verdict) { return verdict > 0 ? kGain : verdict < 0 ? kCost : kSoft; }

UiLabel& label(UiNode& parent, const std::string& text, float size, vec4 colour, bool bold = false) {
    UiLabel& l = parent.add<UiLabel>(text);
    l.setFontSize(size).setColor(colour);
    l.style.bold = bold;
    return l;
}

// `chosen`: the part on the gun, the gun being looked at.
UiButton& button(UiNode& parent, const std::string& text, bool chosen) {
    UiButton& b = parent.add<UiButton>(text);
    UiStyle& s = b.style;
    s.radius = 6.0f;
    s.shadowColor = vec4(0.0f);
    s.fontSize = 22.0f;
    s.bold = true;
    s.normal.background = chosen ? vec4(kAmber.r, kAmber.g, kAmber.b, 0.14f) : vec4(1.0f, 1.0f, 1.0f, 0.035f);
    s.normal.text = kWhite;
    s.normal.border = chosen ? vec4(kAmber.r, kAmber.g, kAmber.b, 0.55f) : vec4(1.0f, 1.0f, 1.0f, 0.05f);
    s.normal.borderWidth = 1.0f;
    s.normal.scale = 1.0f;
    s.normal.offset = vec2(0.0f);
    s.disabled = s.normal;
    s.hover = s.normal;
    s.hover.background = chosen ? vec4(kAmber.r, kAmber.g, kAmber.b, 0.24f) : vec4(1.0f, 1.0f, 1.0f, 0.08f);
    s.hover.border = kAmber;
    s.focused = s.hover;
    s.pressed = s.hover;
    s.pressed.scale = 0.985f;
    return b;
}

std::string heading(GunSlot slot) {
    std::string s = slotName(slot);
    s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}

std::string value(const SheetRow& r) {
    char b[48];
    const bool close = r.unit.empty() || r.unit == "°" || r.unit == "%";
    std::snprintf(b, sizeof(b), "%.*f%s%s", r.decimals, static_cast<double>(r.value), close ? "" : " ", r.unit.c_str());
    return b;
}

} // namespace

struct GunBench::Impl {
    UiContext* ui = nullptr;
    UiNode *page = nullptr, *panel = nullptr, *bar = nullptr;
    UiLabel* barText = nullptr;
    UiProgressBar* barFill = nullptr;
    GunBenchActions actions;
    const GunLoadout* loadout = nullptr;
    int gun = kHalyard;
    bool atBench = false, open = false;
    std::string message;
    bool refused = false;        // the message says why not
    std::string at;              // the button that has the focus after a rebuild, by its key
    UiNode* target = nullptr;    // that button

    // All the buttons come through here, so the focus finds its way back.
    void clickable(UiButton& b, std::string key, std::function<void()> fn) {
        b.setId("bench/" + key);
        if (key == at) target = &b;
        b.onClick([this, key = std::move(key), fn = std::move(fn)] {
            at = key;
            fn();
        });
    }

    bool has(const std::string& part) const { return !actions.has || actions.has(gun, part); }

    void close() {
        if (actions.close) actions.close();
    }

    void choose(GunSlot slot, const std::string& id, const std::string& name) {
        std::string why;
        const Sim::FitAnswer answer = actions.fit ? actions.fit(gun, slot, id, &why) : Sim::FitAnswer::Refused;
        if (answer == Sim::FitAnswer::Started) {
            close();
            return;
        }
        refused = answer == Sim::FitAnswer::Refused;
        message = refused ? why : name + " fitted";
        rebuild();
    }

    void card(UiNode& row, GunSlot slot, const GunMod* mod, bool allowed) {
        const bool on = loadout->fitted(gun, slot) == mod;
        const std::string id = mod ? mod->id : std::string(), name = mod ? mod->name : std::string("Standard ") + slotName(slot);
        UiButton& b = button(row, "", on);
        b.setWidth(fill()).setPadding(UiEdges(14.0f, 8.0f)).setGap(1.0f);
        b.setEnabled(allowed);
        UiNode& top = b.add<UiNode>();
        top.row().setGap(8.0f).setAlign(UiAlign::Center);
        label(top, name, 20.0f, faded(kWhite, allowed), true).setWidth(fill());
        if (on) label(top, "On the gun", 16.0f, faded(kAmber, allowed), true);
        if (!mod) {
            label(b, "What the gun comes with", 16.0f, faded(kSoft, allowed));
        } else {
            // Against the standard part in the same slot, with everything else as it is on the gun now.
            const auto changes = compare(loadout->with(gun, slot, nullptr), loadout->with(gun, slot, mod));
            for (const int verdict : {1, 0, -1})
                for (const SheetChange& c : changes)
                    if (c.verdict == verdict) label(b, (verdict > 0 ? "+ " : verdict < 0 ? "- " : "~ ") + c.text(), 16.0f, faded(verdictColour(verdict), allowed));
        }
        clickable(b, std::string(slotName(slot)) + "/" + id, [this, slot, id, name] { choose(slot, id, name); });
    }

    void slots(UiNode& parent) {
        const GunModCatalog& c = loadout->catalog();
        if (c.mods.empty()) label(parent, "There are no gun parts: gun_mods.json is missing or has a mistake.", 20.0f, kSoft);
        for (const GunSlot slot : c.slots[static_cast<size_t>(gun)]) {
            const bool allowed = atBench || c.inTheField(slot);
            UiNode& head = parent.add<UiNode>();
            head.row().setGap(14.0f).setAlign(UiAlign::Center);
            label(head, heading(slot), 20.0f, faded(kAmber, allowed), true);
            const char* note = !allowed ? "Only at the gun bench" : slot == GunSlot::Magazine ? "Changing it empties the gun. The rounds go back to your pack." : "";
            if (*note) label(head, note, 16.0f, kSoft).setWidth(fill());
            UiNode& row = parent.add<UiNode>();
            row.row().setGap(10.0f);
            card(row, slot, nullptr, allowed);
            int more = 0;
            for (const GunMod& mod : c.mods)
                if (mod.gun == gun && mod.slot == slot) {
                    if (loadout->fitted(gun, slot) != &mod && !has(mod.id)) continue;
                    card(row, slot, &mod, allowed);
                    ++more;
                }
            if (more == 0 && allowed && actions.has) label(row, "No other one in your pack", 16.0f, kSoft).setWidth(fill(2.0f));
        }
    }

    void sheet(UiNode& parent) {
        const std::vector<SheetRow> was = gunSheet(loadout->standard(gun)), now = gunSheet(loadout->numbers(gun));
        const auto line = [&](const std::string& name, const std::string& a, const std::string& b, vec4 left, vec4 right, bool bold) {
            UiNode& row = parent.add<UiNode>();
            row.row().setGap(10.0f);
            label(row, name, 17.0f, left, bold).setWidth(fill());
            label(row, a, 17.0f, kSoft).setAlign(TextAlign::Right).setWidth(px(92.0f));
            label(row, b, 17.0f, right, true).setAlign(TextAlign::Right).setWidth(px(92.0f));
        };
        line(weaponName(gun), "Standard", "Now", kAmber, kSoft, true);
        for (size_t i = 0; i < was.size(); ++i) {
            const std::string a = value(was[i]), b = value(now[i]);
            const int verdict = was[i].better * (now[i].value > was[i].value ? 1 : -1);
            line(was[i].name, a, b, kSoft, a == b ? kWhite : was[i].better == 0 ? kAmber : verdictColour(verdict), false);
        }
    }

    void rebuild() {
        panel->clearChildren(); // gone after this frame, so a button may do this from its own click
        target = nullptr;

        UiNode& head = panel->add<UiNode>();
        head.row().setGap(24.0f).setAlign(UiAlign::Center);
        UiNode& title = head.add<UiNode>();
        title.setWidth(fill()).setGap(0.0f);
        label(title, atBench ? "Gun bench" : "Change a part", 38.0f, kWhite, true);
        char field[128];
        std::snprintf(field, sizeof(field), "Stand still for %g s while you change a part. Moving or shooting stops it.", static_cast<double>(loadout->catalog().fieldTime));
        label(title, atBench ? "One part in each slot. Changes are made at once." : field, 18.0f, kSoft);
        for (int g = 0; g < kWeaponCount; ++g) {
            if (actions.has && !actions.has(g, "")) continue;
            UiButton& tab = button(head, weaponName(g), g == gun);
            tab.setPadding(UiEdges(26.0f, 10.0f));
            const std::string key = "gun/" + std::to_string(g);
            clickable(tab, key, [this, g] {
                gun = g;
                message.clear();
                rebuild();
            });
            if (g == gun && !target) target = &tab; // unless a button further on is the one
        }

        UiNode& columns = panel->add<UiNode>();
        columns.row().setGap(36.0f).setAlign(UiAlign::Start);
        UiNode& left = columns.add<UiNode>();
        left.setWidth(fill()).setGap(7.0f);
        slots(left);
        UiNode& right = columns.add<UiNode>();
        right.setWidth(px(420.0f)).setGap(5.0f);
        sheet(right);

        UiNode& foot = panel->add<UiNode>();
        foot.row().setGap(24.0f).setAlign(UiAlign::Center);
        label(foot, message.empty() ? "+ better   - worse   ~ different, next to the standard part" : message, 18.0f, message.empty() ? kSoft : refused ? kCost : kGain, !message.empty()).setWidth(fill());
        UiButton& done = button(foot, "Back to the game", false);
        done.setPadding(UiEdges(26.0f, 10.0f));
        clickable(done, "close", [this] { close(); });
        ui->setFocus(target);
    }
};

void GunBench::build(Scene& scene, GunBenchActions actions) {
    UiContext& ui = scene.ui();
    m = std::make_shared<Impl>();
    m->ui = &ui;
    m->actions = std::move(actions);
    Impl* self = m.get(); // the callbacks live in the tree; a copy of the shared pointer there would never end

    UiPanel& page = ui.root().add<UiPanel>();
    m->page = &page;
    page.layout.absolute = true;
    page.setSize(percent(100), percent(100)).setAlign(UiAlign::Center).setJustify(UiJustify::Center).setPadding(UiEdges(0.0f));
    page.style.normal.background = page.style.hover.background = vec4(0.02f, 0.025f, 0.03f, 0.5f);
    page.style.normal.border = page.style.hover.border = vec4(0.0f);
    page.style.shadowColor = vec4(0.0f);
    page.style.radius = 0.0f;
    page.setModal(true);
    page.onBack([self] {
        self->close();
        return true;
    });

    UiPanel& panel = page.add<UiPanel>();
    m->panel = &panel;
    panel.setWidth(percent(96)).setPadding(UiEdges(34.0f, 24.0f)).setGap(14.0f);
    panel.layout.maxSize.x = 1780.0f;
    panel.style.normal.background = panel.style.hover.background = vec4(0.055f, 0.066f, 0.072f, 0.95f);
    panel.style.normal.border = panel.style.hover.border = vec4(1.0f, 1.0f, 1.0f, 0.03f);
    panel.style.radius = 10.0f;
    page.setVisible(false);

    // Over the game, out of the way of the dot.
    UiPanel& bar = ui.root().add<UiPanel>();
    m->bar = &bar;
    bar.anchorTo(anchor::Bottom, vec2(0.0f, -190.0f)).setWidth(px(420.0f)).setPadding(UiEdges(20.0f, 12.0f)).setGap(8.0f);
    bar.style.normal.background = bar.style.hover.background = vec4(0.035f, 0.045f, 0.05f, 0.72f);
    bar.style.normal.border = bar.style.hover.border = vec4(0.0f);
    bar.style.shadowColor = vec4(0.0f);
    bar.style.radius = 8.0f;
    bar.setBlocksInput(false);
    m->barText = &label(bar, "", 20.0f, kWhite, true);
    m->barFill = &bar.add<UiProgressBar>(0.0f);
    m->barFill->setHeight(px(8.0f));
    m->barFill->fillColor = kAmber;
    m->barFill->smoothing = 0.0f;
    bar.setVisible(false);
}

void GunBench::show(const GunLoadout& loadout, int gun, bool atBench) {
    if (!m) return;
    m->loadout = &loadout;
    m->gun = math::clamp(gun, 0, kWeaponCount - 1);
    m->atBench = atBench;
    m->message.clear();
    m->at = "gun/" + std::to_string(m->gun);
    m->bar->setVisible(false);
    m->rebuild();
    if (m->open) return;
    m->open = true;
    m->page->show(UiTransition::Fade, 0.12f);
}

void GunBench::refresh(const std::string& message, bool mistake) {
    if (!m || !m->open) return;
    m->message = message;
    m->refused = mistake;
    m->rebuild();
}

void GunBench::hide() {
    if (!m || !m->open) return;
    m->open = false;
    m->ui->setFocus(nullptr); // so Space and Enter are the game's again
    m->page->hide(UiTransition::Fade, 0.10f);
}

bool GunBench::visible() const { return m && m->open; }

void GunBench::update() {
    // A click on empty space takes the focus away; the arrows need somewhere to start again.
    if (m && m->open && !m->ui->focused()) m->ui->setFocus(m->target);
}

void GunBench::progress(const PartChange& change, const GunLoadout& loadout, float share) {
    if (!m) return;
    const bool shown = change.active() && share < 1.0f && !m->open;
    m->bar->setVisible(shown);
    if (!shown) return;
    const GunMod* mod = loadout.catalog().find(change.id());
    m->barText->setText("Fitting: " + (mod ? mod->name : std::string("standard ") + slotName(change.slot())));
    m->barFill->setValue(share);
}

} // namespace wl
