#include "GunBench.h"
#include "Fittings.h"
#include "GunArt.h"
#include "PackCues.h"
#include "UiSounds.h"
#include <algorithm>
#include <cstdio>
#include <utility>

namespace wl {

namespace {

const vec4 kGain = color::hex(0x9fd3a0, 1.0f), kCost = color::hex(0xe0a597, 1.0f);
constexpr float kPageWidth = 1180.0f, kPagePad = 28.0f, kSwapTime = 1.3f; // units; seconds at the bench, where it takes no time in the game

std::string heading(GunSlot slot) {
    std::string s = slotName(slot);
    s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}
const char* signOf(GunSlot slot) {
    switch (slot) {
    case GunSlot::Barrel: return "barrel";
    case GunSlot::Magazine: return "magazine";
    case GunSlot::Sight: return "sight";
    default: return "stock";
    }
}
std::string partName(GunSlot slot, const GunMod* mod) { return mod ? mod->name : std::string("Standard ") + slotName(slot); }
std::string fittedName(GunSlot slot, const GunMod* mod) { return mod ? mod->title() : partName(slot, nullptr); }

// The gun, and on top of it or behind it the one part that is on its way.
struct GunView : UiNode {
    TextureRef gun, part, well = art("well.png"), chart = art("chart.png"), light = art("glow.png");
    bool over = false;    // the part is in front of the gun
    vec2 moved{0.0f};     // of the part, in shares of the whole picture
    float seen = 1.0f;    // of the part
    const char* typeName() const override { return "gun view"; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
        constexpr float band = GunPictures::kBand;
        const float whole = std::min(p.rect.size.x, p.rect.size.y / band); // the picture is a square
        const vec2 at = p.rect.pos + 0.5f * (p.rect.size - vec2(whole));
        mat(list, p);
        const auto put = [&](const TextureRef& t, const vec2& by, float alpha) {
            if (t && alpha > 0.0f) list.image(t.get(), at + by * whole, vec2(whole), {1.0f, 1.0f, 1.0f, alpha * p.opacity});
        };
        if (!over) put(part, moved, seen);
        put(gun, vec2(0.0f), 1.0f);
        if (over) put(part, moved, seen);
        if (well) drawSlice(list, "frame.png", 40.0f, 0.62f * p.scale, p.rect, {1.0f, 1.0f, 1.0f, p.opacity}, vec4(0.0f));
    }

private:
    // The cutting mat of the bench under it, with a lamp above.
    void mat(UiDrawList& list, const UiPaint& p) const {
        if (!well) return;
        const float s = p.scale, line = std::max(1.0f, std::round(s)), step = 46.0f * s;
        const UiRect& r = p.rect;
        list.nineSlice(well.get(), glm::round(r.pos), glm::round(r.size), vec4(14.0f), {0.80f, 0.90f, 0.92f, p.opacity}, 0.62f * s);
        tiled(list, chart, {r.pos + vec2(6.0f * s), r.size - vec2(12.0f * s)}, 1.1f * s, {0.75f, 0.9f, 1.0f, 0.07f * p.opacity}, {0.2f, 0.4f});
        list.image(light.get(), r.center() - vec2(0.60f, 0.85f) * r.size, vec2(1.20f, 1.70f) * r.size, {0.72f, 0.80f, 0.84f, 0.34f * p.opacity});
        const vec4 thin(1.0f, 1.0f, 1.0f, 0.045f * p.opacity);
        for (float x = r.center().x - std::floor(0.5f * r.size.x / step) * step; x < r.max().x; x += step) list.rect({std::round(x), r.pos.y}, {line, r.size.y}, thin);
        for (float y = r.center().y - std::floor(0.5f * r.size.y / step) * step; y < r.max().y; y += step) list.rect({r.pos.x, std::round(y)}, {r.size.x, line}, thin);
    }
};

} // namespace

struct GunBench::Impl {
    UiContext* ui = nullptr;
    UiNode *page = nullptr, *panel = nullptr, *bar = nullptr;
    UiLabel *barText = nullptr, *line = nullptr;
    Bar *barFill = nullptr, *share = nullptr;
    GunView* view = nullptr;
    GunBenchActions actions;
    GunPictures pictures;
    const GunLoadout* loadout = nullptr;
    int gun = kHalyard; // or kOtherGun, the one on your back of two of a kind
    int turned = 0;     // GunLoadout::turned(), when the page was made
    GunSlot slot = GunSlot::Barrel; // the one looked at
    bool atBench = false, open = false;
    std::string message;
    bool refused = false;        // the message says why not
    struct { int gun = -1; GunSlot slot = GunSlot::Barrel; std::string id; } fitting; // away from the bench, for its sound
    std::string at;              // the button that has the focus after a rebuild, by its key
    UiNode* target = nullptr;    // that button

    // The part that is being swapped in the picture.
    struct Swap {
        bool on = false, live = false; // live: as far as the change in the game is
        int gun = 0;
        GunSlot slot = GunSlot::Barrel;
        std::string to;
        float t = 0.0f;
        TextureRef body, before, after;
    } swap;

    // All the buttons come through here, so the focus finds its way back.
    void clickable(UiButton& b, std::string key, std::function<void()> fn) {
        b.setId("bench/" + key);
        if (key == at) target = &b;
        b.onClick([this, key = std::move(key), fn = std::move(fn)] {
            at = key;
            fn();
        });
    }

    int kind() const { return std::max(loadout->kind(gun), 0); }
    // Of two of a kind, which one: they have the same name.
    std::string nameOf(int g) const {
        const int k = loadout->kind(g);
        const bool two = actions.has && loadout->kind(kOtherGun) == k;
        return std::string(weaponName(k)) + (!two ? "" : g == kOtherGun ? ", ON YOUR BACK" : ", IN HAND");
    }
    bool has(const std::string& part) const { return !actions.has || actions.has(gun, part); }
    const std::vector<GunSlot>& slots() const { return loadout->catalog().slots[static_cast<size_t>(kind())]; }
    bool allowed(GunSlot s) const { return atBench || loadout->catalog().inTheField(s); }

    void close() {
        if (actions.close) actions.close();
    }

    void lookAt(int g) {
        gun = g;
        message.clear();
        const auto& all = slots();
        const auto first = std::find_if(all.begin(), all.end(), [&](GunSlot s) { return allowed(s); }); // one you can change now
        if (!all.empty()) slot = first != all.end() ? *first : all.front();
    }

    // `mod` is what goes on. At the bench it is on the gun already.
    void startSwap(const GunMod* was, const GunMod* mod) {
        swap = {true, !atBench, gun, slot, mod ? mod->id : std::string(), 0.0f, pictures.gun(*loadout, gun, slot), pictures.onGun(kind(), slot, was), pictures.onGun(kind(), slot, mod)};
    }

    void choose(const GunMod* mod) {
        if (swap.on && swap.live) return; // hands full
        const std::string id = mod ? mod->id : std::string();
        const GunMod* was = loadout->fitted(gun, slot);
        std::string why;
        const Sim::FitAnswer answer = actions.fit ? actions.fit(gun, slot, id, &why) : Sim::FitAnswer::Refused;
        refused = answer == Sim::FitAnswer::Refused;
        message = refused ? (was == mod ? std::string() : why) : answer == Sim::FitAnswer::Started ? "Stand still" : fittedName(slot, mod) + " fitted";
        if (!refused) startSwap(was, mod);
        if (refused && was != mod) uiCue("ui_deny");
        if (!refused && answer != Sim::FitAnswer::Started) uiCue(fitSound(slot, kind()));
        rebuild();
    }

    // One card for each part, whatever its tier: the one that is on, or else the best there is.
    // Below it the tiers to choose from.
    void card(UiNode& row, const std::vector<const GunMod*>& tiers, float width) {
        const GunMod* fitted = loadout->fitted(gun, slot);
        const GunMod* mod = tiers.empty() ? nullptr : tiers.back();
        if (std::find(tiers.begin(), tiers.end(), fitted) != tiers.end()) mod = fitted;
        const bool on = fitted == mod, can = allowed(slot);
        UiNode& column = row.add<UiNode>();
        column.setWidth(px(width)).setGap(6.0f);
        UiButton& b = column.add<SignButton>();
        buttonLook(b.style);
        b.focusRing = false;
        b.setWidth(fill()).setPadding(UiEdges(12.0f, 10.0f)).setGap(2.0f).setAlign(UiAlign::Center);
        if (on) markedLook(b.style);
        b.setEnabled(can);
        UiNode& tray = b.add<UiNode>();
        wellLook(tray);
        tray.setWidth(percent(100)).setAlign(UiAlign::Center).setMargin(UiEdges(0.0f, 0.0f, 0.0f, 6.0f)).setBlocksInput(false);
        UiImage& picture = tray.add<UiImage>(pictures.part(kind(), slot, mod));
        picture.setWidth(px(200.0f)).setHeight(px(125.0f));
        picture.uv0 = {0.0f, 0.1875f};
        picture.uv1 = {1.0f, 0.8125f};
        picture.setBlocksInput(false);
        label(b, partName(slot, mod), 22.0f, kCream, true);
        if (mod) {
            label(b, "+ " + mod->gain, 18.0f, kGain);
            if (mod->cost.empty()) label(b, "No downside", 18.0f, kSoft);
            else label(b, "- " + mod->cost, 18.0f, kCost);
        } else {
            label(b, "Nothing special", 18.0f, kSoft);
            label(b, " ", 18.0f, kSoft);
        }
        clickable(b, std::string(slotName(slot)) + "/" + (mod ? mod->id : std::string()), [this, id = mod ? mod->id : std::string()] { choose(loadout->catalog().find(id)); });

        UiNode& line = column.add<UiNode>();
        line.row().setGap(6.0f).setHeight(px(38.0f)).setAlign(UiAlign::Center).setJustify(UiJustify::Center);
        if (!mod) return;
        if (mod->tier == kSpecialTier) {
            label(line, "Special", 18.0f, kCream, true);
            return;
        }
        label(line, "Tier", 18.0f, kSoft);
        for (const GunMod* t : tiers) {
            UiButton& n = line.add<SignButton>();
            buttonLook(n.style);
            n.focusRing = false;
            n.setWidth(px(52.0f)).setHeight(px(36.0f)).setPadding(UiEdges(0.0f)).setAlign(UiAlign::Center).setJustify(UiJustify::Center);
            if (t == mod) ceramicLook(n.style);
            n.setEnabled(can);
            label(n, std::to_string(t->tier), 20.0f, t == mod ? kInk : kCream, true);
            clickable(n, "tier/" + t->id, [this, id = t->id] { choose(loadout->catalog().find(id)); });
        }
    }

    void rebuild() {
        panel->clearChildren(); // gone after this frame, so a button may do this from its own click
        target = nullptr;
        face(*panel, Surface::Glass);
        fitIn(*panel);
        const GunModCatalog& c = loadout->catalog();

        UiNode& head = panel->add<UiNode>();
        head.row().setGap(12.0f).setAlign(UiAlign::Center);
        turned = loadout->turned();
        for (int g = 0; g <= kOtherGun; ++g) {
            if (actions.has ? !actions.has(g, "") : g >= kYardGuns) continue;
            UiButton& tab = button(head, nameOf(g), 24.0f);
            tab.setPadding(UiEdges(26.0f, 10.0f));
            if (g == gun) ceramicLook(tab.style);
            clickable(tab, "gun/" + std::to_string(g), [this, g] {
                lookAt(g);
                rebuild();
            });
            if (g == gun && !target) target = &tab; // unless a button further on is the one
        }
        head.add<UiNode>().setWidth(fill());
        UiButton& done = button(head, "Done", 22.0f);
        done.style.clickSound = nullptr; // hide() is heard
        clickable(done, "close", [this] { close(); });

        view = &panel->add<GunView>();
        view->setWidth(fill()).setHeight(px(430.0f));
        if (!swap.on || swap.gun != gun) view->gun = pictures.gun(*loadout, gun);

        if (c.mods.empty()) label(*panel, "There are no gun parts: gun_mods.json is missing or has a mistake.", 20.0f, kSoft);
        else if (slots().empty()) label(*panel, "There are no parts for this gun yet.", 20.0f, kSoft);
        UiNode& tabs = panel->add<UiNode>();
        tabs.row().setGap(12.0f).setJustify(UiJustify::Center);
        for (const GunSlot s : slots()) {
            UiButton& b = tabs.add<SignButton>();
            buttonLook(b.style);
            b.focusRing = false;
            b.setWidth(px(330.0f)).setPadding(UiEdges(16.0f, 9.0f)).setGap(0.0f).setAlign(UiAlign::Center).setJustify(UiJustify::Center);
            if (!allowed(s)) b.opacity = 0.45f;
            if (s == slot) ceramicLook(b.style);
            UiNode& words = b.add<UiNode>();
            words.row().setGap(12.0f).setAlign(UiAlign::Center).setBlocksInput(false);
            picture(words, sign(signOf(s)), vec2(30.0f), s == slot ? kInk : kSoft);
            label(words, heading(s), 22.0f, s == slot ? kInk : kSoft, true);
            clickable(b, std::string("slot/") + slotName(s), [this, s] {
                slot = s;
                message.clear();
                rebuild();
            });
        }

        UiNode& cards = panel->add<UiNode>();
        cards.row().setGap(12.0f).setJustify(UiJustify::Center);
        std::vector<std::vector<const GunMod*>> parts; // the tiers there are of each
        for (const GunMod& mod : c.mods) {
            if (mod.gun != kind() || mod.slot != slot || (loadout->fitted(gun, slot) != &mod && !has(mod.id))) continue;
            auto same = std::find_if(parts.begin(), parts.end(), [&](const auto& p) { return p.front()->family == mod.family; });
            if (same == parts.end()) same = parts.emplace(same);
            same->insert(std::upper_bound(same->begin(), same->end(), &mod, [](const GunMod* a, const GunMod* b) { return a->tier < b->tier; }), &mod);
        }
        const float width = std::min(330.0f, (kPageWidth - 2.0f * kPagePad - 12.0f * static_cast<float>(parts.size())) / static_cast<float>(parts.size() + 1));
        if (!slots().empty()) card(cards, {}, width);
        for (const auto& tiers : parts) card(cards, tiers, width);

        UiNode& foot = panel->add<UiNode>();
        foot.setAlign(UiAlign::Center).setGap(6.0f);
        std::string text = message;
        char field[64];
        std::snprintf(field, sizeof(field), "Takes %g seconds. Stand still.", static_cast<double>(c.fieldTime));
        if (text.empty()) text = slots().empty() ? " " : !allowed(slot) ? "This part needs a gun bench" : parts.empty() && actions.has ? std::string("No other ") + slotName(slot) + " in your pack" : slot == GunSlot::Magazine ? "The rounds in the gun go back to your pack" : !atBench ? field : " ";
        line = &label(foot, text, 20.0f, message.empty() ? kSoft : refused ? kCost : kCream, !message.empty());
        share = &foot.add<Bar>();
        share->setWidth(px(420.0f)).setHeight(px(12.0f));
        share->opacity = 0.0f;
        ui->setFocus(target);
        animate();
    }

    void animate() {
        const bool shown = swap.on && swap.gun == gun;
        share->opacity = shown && swap.live ? 1.0f : 0.0f;
        share->share = swap.t;
        if (!shown) return;
        const PartSwap s = partSwap(swap.live ? swap.t : 0.10f + 0.80f * swap.t);
        view->gun = swap.body;
        view->part = s.fresh ? swap.after : swap.before;
        view->over = swap.slot == GunSlot::Stock || swap.slot == GunSlot::Sight || (swap.slot == GunSlot::Magazine && gunLike(kind()) == kScupper);
        view->moved = pictures.moved(kind(), swap.slot, s.out + 0.5f * s.away);
        view->seen = 1.0f - s.away;
    }

    void update(const PartChange& change, float part, float dt) {
        if (turned != loadout->turned()) { // the two of a kind changed numbers: go on looking at the same one
            const auto follow = [&](int& g) { g = g == kOtherGun ? loadout->kind(g) : g == loadout->kind(kOtherGun) ? kOtherGun : g; };
            follow(gun);
            if (swap.on) follow(swap.gun);
            if (gun < 0) gun = 0;
            rebuild();
        }
        if (!swap.on) return;
        if (swap.live) {
            const bool going = change.active() && change.gun() == swap.gun && change.slot() == swap.slot && change.id() == swap.to;
            if (going) swap.t = part;
            else {
                const GunMod* on = loadout->fitted(swap.gun, swap.slot);
                const bool fitted = (on ? on->id : std::string()) == swap.to;
                refused = !fitted;
                message = fitted ? fittedName(swap.slot, on) + " fitted" : "Stopped: the old part is still on";
                swap.on = false;
            }
        } else {
            swap.t += dt / kSwapTime;
            swap.on = swap.t < 1.0f;
        }
        if (swap.on) {
            animate();
            return;
        }
        const bool live = swap.live;
        swap = {};
        if (live) rebuild(); // another card is the one that is on
        else view->gun = pictures.gun(*loadout, gun), view->part = nullptr;
    }
};

void GunBench::build(Scene& scene, GunBenchActions actions, std::shared_ptr<const GunArt> art) {
    UiContext& ui = scene.ui();
    m = std::make_shared<Impl>();
    m->ui = &ui;
    m->actions = std::move(actions);
    m->pictures.build(scene.app().renderer(), std::move(art));
    Impl* self = m.get(); // the callbacks live in the tree; a copy of the shared pointer there would never end

    UiPanel& page = ui.root().add<UiPanel>();
    m->page = &page;
    page.layout.absolute = true;
    page.setSize(percent(100), percent(100)).setAlign(UiAlign::Center).setJustify(UiJustify::Center).setPadding(UiEdges(0.0f));
    flat(page, vec4(0.02f, 0.025f, 0.03f, 0.35f), 0.0f);
    page.setModal(true);
    page.onBack([self] {
        self->close();
        return true;
    });

    UiPanel& panel = page.add<UiPanel>();
    m->panel = &panel;
    panel.setWidth(percent(96)).setPadding(UiEdges(kPagePad, 22.0f)).setGap(12.0f);
    panel.layout.maxSize.x = kPageWidth;
    panelLook(panel);
    page.setVisible(false);

    // Over the game, out of the way of the dot.
    UiPanel& bar = ui.root().add<UiPanel>();
    m->bar = &bar;
    bar.anchorTo(anchor::Bottom, vec2(0.0f, -190.0f)).setWidth(px(420.0f)).setPadding(UiEdges(20.0f, 12.0f)).setGap(8.0f);
    stripLook(bar);
    bar.setBlocksInput(false);
    m->barText = &label(bar, "", 20.0f, kCream, true);
    m->barFill = &bar.add<Bar>();
    m->barFill->setHeight(px(12.0f));
    bar.setVisible(false);
}

void GunBench::show(const GunLoadout& loadout, int gun, bool atBench) {
    if (!m) return;
    m->loadout = &loadout;
    m->atBench = atBench;
    m->swap = {};
    m->lookAt(math::clamp(gun, 0, kWeaponCount - 1));
    m->at = std::string("slot/") + slotName(m->slot);
    m->bar->setVisible(false);
    m->rebuild();
    if (m->open) return;
    m->open = true;
    uiCue("ui_click");
    m->page->show(UiTransition::Fade, 0.12f);
}

void GunBench::refresh(const std::string& message, bool mistake) {
    if (!m || !m->open) return;
    m->message = message;
    m->refused = mistake;
    m->swap = {};
    m->rebuild();
}

void GunBench::hide() {
    if (!m || !m->open) return;
    m->open = false;
    uiCue("ui_back");
    m->swap = {};
    m->ui->setFocus(nullptr); // so Space and Enter are the game's again
    m->page->hide(UiTransition::Fade, 0.10f);
}

void GunBench::choose(const GunMod& mod) {
    if (!m || !m->open) return;
    m->lookAt(mod.gun);
    m->slot = mod.slot;
    m->choose(&mod);
}

bool GunBench::visible() const { return m && m->open; }
bool GunBench::atBench() const { return m && m->atBench; }

void GunBench::update(const PartChange& change, float share, float dt) {
    if (!m || !m->open) return;
    m->update(change, share, dt);
    // A click on empty space takes the focus away; the arrows need somewhere to start again.
    if (!m->ui->focused()) m->ui->setFocus(m->target);
}

void GunBench::progress(const PartChange& change, const GunLoadout& loadout, float share) {
    if (!m) return;
    if (change.active()) m->fitting = {change.gun(), change.slot(), change.id()};
    else if (const auto done = std::exchange(m->fitting, {}); done.gun >= 0) {
        const GunMod* on = loadout.fitted(done.gun, done.slot);
        if ((on ? on->id : std::string()) == done.id && done.slot != GunSlot::Magazine) uiCue(fitSound(done.slot, loadout.kind(done.gun))); // a magazine is heard going in already
    }
    const bool shown = change.active() && share < 1.0f && !m->open;
    m->bar->setVisible(shown);
    if (!shown) return;
    setText(*m->barText, "Fitting: " + partName(change.slot(), loadout.catalog().find(change.id())));
    m->barFill->share = share;
}

} // namespace wl
