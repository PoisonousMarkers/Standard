#include "GunSheet.h"
#include "Fittings.h"
#include "ItemUi.h"
#include "PackCues.h"
#include "UiSounds.h"
#include <algorithm>
#include <cstdio>
#include <utility>

namespace wl {

namespace {

const vec4 kGain = color::hex(0x9fd3a0, 1.0f), kCost = color::hex(0xe0a597, 1.0f);
constexpr float kInset = 20.0f, kSwapTime = 1.1f; // units; seconds in the picture, where it takes no time in the game
constexpr float kMessageTime = 4.0f;              // s
const vec2 kPart(116.0f, 100.0f);
constexpr float kRest = 548.0f;   // units: all of the sheet but the picture, with two rows of parts
constexpr float kBarRoom = 14.0f; // for the scroll bar

std::string partName(GunSlot slot, const GunMod* mod) { return mod ? mod->name : std::string("Standard ") + slotName(slot); }
bool under(const UiNode* n, const UiNode* parent) {
    for (; n; n = n->parent())
        if (n == parent) return true;
    return false;
}
std::string seconds(float s) {
    char b[48];
    std::snprintf(b, sizeof(b), "Takes %g seconds of standing still", static_cast<double>(s));
    return b;
}

// The gun, on top of it or behind it the one part that is on its way, and a line from each part to its place below.
struct GunView : UiNode {
    TextureRef gun, part, well = art("well.png"), chart = art("chart.png"), light = art("glow.png");
    bool over = false; // the part is in front of the gun
    vec2 moved{0.0f};  // of the part, in shares of the whole picture
    float seen = 1.0f; // of the part
    struct Lead {
        vec2 at{0.0f};               // in shares of the picture, from its middle
        const UiNode* to = nullptr;  // the tile
        bool chosen = false;
    };
    std::vector<Lead> leads;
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
        if (gun) lines(list, p, whole);
    }

private:
    void lines(UiDrawList& list, const UiPaint& p, float whole) const {
        for (const bool chosen : {false, true}) // the chosen one on top
            for (const Lead& l : leads) {
                if (l.chosen != chosen || !l.to) continue;
                const UiRect& tile = l.to->screenRect();
                const vec2 from = p.rect.center() + l.at * whole, to(tile.center().x, p.rect.max().y);
                const vec4 colour(vec3(kCream), (chosen ? 0.95f : 0.38f) * p.opacity), dark(vec3(kInk), 0.55f * p.opacity);
                const float w = std::max(1.0f, (chosen ? 2.0f : 1.25f) * p.scale), r = (chosen ? 5.0f : 3.5f) * p.scale;
                // Down from the part at a slant, then straight into its tile.
                const float drop = to.y - from.y;
                const vec2 knee(to.x, std::min(from.y + std::min(std::abs(to.x - from.x) * 0.55f, 0.72f * drop), to.y));
                for (const bool back : {true, false}) {
                    const vec4& c = back ? dark : colour;
                    const float wide = back ? w + 2.0f * p.scale : w;
                    list.line(from, knee, c, wide);
                    list.line(knee, to, c, wide);
                }
                list.rect(from - vec2(r + p.scale), vec2(2.0f * (r + p.scale)), dark, r + p.scale);
                list.rect(from - vec2(r), vec2(2.0f * r), colour, r);
            }
    }
    // The cutting mat of a bench under it, with a lamp above.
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

struct GunSheet::Impl {
    // A place on the gun, or a part you have.
    struct Tile : SlotBox {
        Impl* m;
        GunSlot slot = GunSlot::Barrel;
        std::string part; // "": the standard one, or, for a place, whatever is on
        bool place;
        Tile(Impl& owner, bool isPlace) : SlotBox(kPart), m(&owner), place(isPlace) {}
        const char* typeName() const override { return place ? "gun_place" : "gun_part"; }
        void activate(UiContext&) override { m->press(*this); }
        void pointerUp(UiContext&, vec2, bool inside) override {
            if (inside) m->press(*this);
        }
    };

    UiContext* ui = nullptr;
    const LootData* data = nullptr;
    GunSheetActions actions;
    std::shared_ptr<GunArt> art;
    GunPictures pictures;
    Tuning tuning;                  // only so that there can be a loadout
    GunLoadout loadout{tuning};     // the shown gun, for its picture
    bool open = false;
    int key = -1;
    SheetGun now;
    std::vector<SheetGun> guns;
    GunSlot slot = GunSlot::Barrel; // the one looked at
    std::string held;               // in the hand
    std::string message;
    bool mistake = false;
    float messageLeft = 0.0f;
    bool drawn = false;             // the picture is of `now`

    UiNode *panel = nullptr, *tabs = nullptr, *places = nullptr, *parts = nullptr;
    UiScrollView* list = nullptr;
    UiLabel *name = nullptr, *what = nullptr, *gain = nullptr, *cost = nullptr, *line = nullptr;
    Bar* bar = nullptr;
    GunView* view = nullptr;
    std::array<Tile*, kSlotCount> placeTiles{};
    std::vector<Tile*> partTiles;
    std::vector<UiButton*> gunTabs;
    std::vector<int> tabKeys;
    int tabShown = -2;

    struct Swap {
        bool on = false, live = false; // live: as far as the change in the game is
        GunSlot slot = GunSlot::Barrel;
        std::string to;
        float t = 0.0f;
        TextureRef body, before, after;
    } swap;

    const GunModCatalog& catalog() const { return loadout.catalog(); }
    const GunMod* on(GunSlot s) const { return loadout.fitted(now.gun, s); }
    std::string onId(GunSlot s) const {
        const GunMod* mod = on(s);
        return mod ? mod->id : std::string();
    }

    void say(const std::string& text, bool bad) {
        message = text;
        mistake = bad;
        messageLeft = kMessageTime;
    }

    // What the owner says is on the gun. True: it is another gun, or something on it changed.
    bool read() {
        guns = actions.guns ? actions.guns() : std::vector<SheetGun>{};
        const auto it = std::find_if(guns.begin(), guns.end(), [&](const SheetGun& g) { return g.key == key; });
        if (it == guns.end()) return false;
        if (*it == now) return true;
        const bool other = it->gun != now.gun;
        now = *it;
        loadout.setLevel(now.gun, now.level);
        for (size_t s = 0; s < kSlotCount; ++s) {
            const GunSlot at = static_cast<GunSlot>(s);
            std::string id;
            for (const std::string& m : now.mods)
                if (const GunMod* mod = catalog().find(m); mod && mod->slot == at && mod->isFor(now.gun)) id = m;
            if (catalog().has(now.gun, at)) loadout.fit(now.gun, at, id);
        }
        if (other || !catalog().has(now.gun, slot)) firstSlot();
        drawn = false;
        return true;
    }
    void firstSlot() {
        const auto& all = catalog().slots[static_cast<size_t>(now.gun)];
        if (!all.empty() && std::find(all.begin(), all.end(), slot) == all.end()) slot = all.front();
    }

    // Opened: at the first place where there is something to choose.
    void bestSlot() {
        firstSlot();
        for (const GunSlot s : catalog().slots[static_cast<size_t>(now.gun)])
            for (const GunMod& mod : catalog().mods)
                if (mod.isFor(now.gun) && mod.slot == s && actions.count && actions.count(mod.id) > 0) return void(slot = s);
    }

    void turnTo(int k) {
        if (key == k) return;
        key = k;
        swap = {};
        messageLeft = 0.0f;
        list->setScroll(0.0f);
        read();
        bestSlot();
        refresh();
    }

    void press(const Tile& t) {
        if (!open) return;
        if (!held.empty()) return give(); // it goes where it goes, wherever on the sheet it is let go
        if (!t.place) return put(t.part);
        uiCue("ui_click");
        if (slot != t.slot) list->setScroll(0.0f);
        slot = t.slot;
        messageLeft = 0.0f;
    }
    void give() {
        const std::string part = held;
        if (catalog().find(part)) put(part);
        else uiCue("ui_deny"), say("That is not a part of a gun", true);
        if (actions.given) actions.given();
    }

    void put(const std::string& id) {
        const GunMod* mod = catalog().find(id);
        if (mod && !mod->isFor(now.gun)) {
            uiCue("ui_deny");
            return say(std::string("That does not go on the ") + weaponName(now.gun), true);
        }
        if (mod) slot = mod->slot;
        if (onId(slot) == id) return;
        if (swap.on && swap.live) return; // hands full
        std::string why = now.fixed;
        const GunMod* was = on(slot);
        const bool shows = pictures.ready() && art->soon(now.gun);
        Swap next{true, false, slot, id, 0.0f, nullptr, nullptr, nullptr};
        if (shows && why.empty()) next.body = pictures.gun(loadout, now.gun, slot), next.before = pictures.onGun(now.gun, slot, was), next.after = pictures.onGun(now.gun, slot, mod);
        const FitAnswer answer = why.empty() && actions.fit ? actions.fit(key, slot, id, &why) : FitAnswer::Refused;
        if (answer == FitAnswer::Refused) {
            uiCue("ui_deny");
            return say(why, true);
        }
        next.live = answer == FitAnswer::Started;
        swap = std::move(next);
        if (swap.live) messageLeft = 0.0f;
        else {
            say(mod ? mod->title() + " fitted" : partName(slot, nullptr) + " back on", false);
            uiCue(fitSound(slot, now.gun));
        }
    }

    // --- What it shows ---
    Tile* current() const {
        Tile* focus = dynamic_cast<Tile*>(ui->focused());
        Tile* mouse = dynamic_cast<Tile*>(ui->hovered());
        Tile* t = ui->focusVisible() ? focus : mouse;
        return t && t->m == this ? t : nullptr;
    }

    void showTabs() {
        std::vector<int> keys;
        for (const SheetGun& g : guns) keys.push_back(g.key);
        if (keys == tabKeys && tabShown == key) return;
        while (gunTabs.size() < guns.size()) {
            const size_t i = gunTabs.size();
            UiButton& b = button(*tabs, "", 21.0f);
            b.setPadding(UiEdges(16.0f, 7.0f)).setId("sheet/gun/" + std::to_string(i));
            b.onClick([this, i] {
                if (i < tabKeys.size()) turnTo(tabKeys[i]);
            });
            gunTabs.push_back(&b);
        }
        for (size_t i = 0; i < gunTabs.size(); ++i) {
            gunTabs[i]->setVisible(i < guns.size());
            if (i >= guns.size()) continue;
            const SheetGun& g = guns[i];
            gunTabs[i]->setText(std::string(weaponName(g.gun)) + (g.level > 1 ? std::string("  ") + levelName(g.level) : ""));
            if (g.key == key) ceramicLook(gunTabs[i]->style);
            else buttonLook(gunTabs[i]->style);
            gunTabs[i]->style.fontSize = 21.0f;
            gunTabs[i]->style.bold = true;
        }
        tabKeys = std::move(keys);
        tabShown = key;
    }

    TextureRef standard(GunSlot s) { return pictures.ready() && art->soon(now.gun) ? pictures.part(now.gun, s, nullptr) : nullptr; }

    void showPlaces() {
        const auto& all = catalog().slots[static_cast<size_t>(now.gun)];
        view->leads.clear();
        // In the order they have on the gun, so that no two lines cross.
        std::vector<std::pair<float, GunSlot>> order;
        const bool there = pictures.ready() && art->soon(now.gun);
        for (const GunSlot s : all) order.emplace_back(there ? pictures.where(now.gun, s, on(s)).x : static_cast<float>(order.size()), s);
        std::sort(order.begin(), order.end());
        for (size_t i = 0; i < placeTiles.size(); ++i) {
            Tile& t = *placeTiles[i];
            t.setVisible(i < order.size());
            if (i >= order.size()) continue;
            t.slot = order[i].second;
            t.setId(std::string("sheet/place/") + slotName(t.slot));
            const GunMod* mod = on(t.slot);
            if (mod && data->find(mod->id)) t.show(*data, {mod->id, 1});
            else t.showPlain(standard(t.slot), partName(t.slot, mod));
            const bool chosen = t.slot == slot;
            if (chosen) markedLook(t.style);
            else t.applyTheme(ui->theme());
            const GunMod* hand = catalog().find(held);
            t.lit = hand && hand->isFor(now.gun) && hand->slot == t.slot && now.fixed.empty();
            if (there) view->leads.push_back({pictures.where(now.gun, t.slot, mod), &t, chosen});
        }
    }

    void showParts() {
        std::vector<const GunMod*> have;
        const std::string fitted = onId(slot);
        for (const GunMod& mod : catalog().mods)
            if (mod.isFor(now.gun) && mod.slot == slot && (mod.id == fitted || !actions.count || actions.count(mod.id) != 0)) have.push_back(&mod);
        // One kind beside the other, each from its best.
        std::stable_sort(have.begin(), have.end(), [](const GunMod* a, const GunMod* b) { return a->family != b->family ? a->family < b->family : a->tier > b->tier; });
        const bool some = !catalog().slots[static_cast<size_t>(now.gun)].empty();
        const size_t want = some ? have.size() + 1 : 0;
        while (partTiles.size() < want) partTiles.push_back(&parts->add<Tile>(*this, false));
        for (size_t i = 0; i < partTiles.size(); ++i) {
            Tile& t = *partTiles[i];
            t.setVisible(i < want);
            if (i >= want) continue;
            const GunMod* mod = i > 0 ? have[i - 1] : nullptr;
            t.slot = slot;
            t.part = mod ? mod->id : std::string();
            t.setId("sheet/part/" + (mod ? mod->id : std::string("standard")));
            t.on = t.part == fitted;
            if (mod) {
                const int n = actions.count ? actions.count(mod->id) : -1;
                t.show(*data, {mod->id, std::max(n, 1)});
                if (open && art) art->soon(now.gun, *mod);
            } else t.showPlain(standard(slot), "Standard");
            t.setEnabled(now.fixed.empty() || t.on);
        }
        // The line below says what the part you look at is good and bad for.
        const bool going = swap.on && swap.live; // then it is the one going on
        const Tile* t = going ? nullptr : current();
        const GunMod* mod = going ? catalog().find(swap.to) : t && !t->place ? catalog().find(t->part) : on(t ? t->slot : slot);
        const GunSlot of = going ? swap.slot : t ? t->slot : slot;
        setText(*name, partName(of, mod));
        const std::string tier = !mod ? "" : mod->tier == kSpecialTier ? "Special, only for this gun" : "Tier " + std::to_string(mod->tier);
        const std::string state = going ? "going on" : (mod ? mod->id : std::string()) == onId(of) ? "on the gun" : "";
        setText(*what, tier.empty() && !state.empty() ? (going ? "Going on" : "On the gun") : tier + (state.empty() ? "" : ", " + state));
        setText(*gain, mod ? "+ " + mod->gain : "Nothing special");
        gain->setColor(mod ? kGain : kSoft);
        setText(*cost, !mod ? "" : mod->cost.empty() ? "No downside" : "\u2212 " + mod->cost);
        cost->setColor(mod && !mod->cost.empty() ? kCost : kSoft);

        const bool told = messageLeft > 0.0f;
        std::string text;
        if (told) text = message;
        else if (swap.on && swap.live) text = "Stand still";
        else if (!now.fixed.empty()) text = now.fixed;
        else if (!some) text = "There are no parts for this gun";
        else if (have.empty() || (have.size() == 1 && !fitted.empty())) text = std::string("No other ") + slotName(slot) + " " + actions.where;
        else if (actions.takesTime) text = seconds(catalog().secondsFor(slot));
        setText(*line, text);
        line->setColor(told ? (mistake ? kCost : kCream) : kSoft);
    }

    void refresh() {
        showTabs();
        showPlaces();
        showParts();
        if (!drawn && !swap.on) {
            view->part = nullptr;
            view->gun = nullptr;
            if (pictures.ready() && art->soon(now.gun)) view->gun = pictures.gun(loadout, now.gun), drawn = true;
        }
        // The picture gets what two whole rows of parts and the rest leave.
        const float high = panel->rect().size.y, width = panel->rect().size.x - 2.0f * kInset;
        if (high > 0.0f) view->setHeight(px(math::clamp(high - kRest, 130.0f, std::max(GunPictures::kBand * width, 130.0f))));
        const float across = list->rect().size.x - kBarRoom;
        const float five = across > 0.0f ? std::floor((across - 4.0f * kGap) / 5.0f) : kPart.x;
        for (Tile* t : partTiles) t->setWidth(px(math::clamp(five, 96.0f, 140.0f)));
        const bool one = places->rect().size.x > 0.0f;
        const float tile = one ? std::min((places->rect().size.x - 3.0f * kGap) / 4.0f, 168.0f) : kPart.x;
        for (Tile* t : placeTiles) t->setWidth(px(std::floor(tile)));
    }

    void animate() {
        bar->opacity = swap.on && swap.live ? 1.0f : 0.0f;
        bar->share = swap.t;
        if (!swap.on || !swap.body) return;
        const PartSwap s = partSwap(swap.live ? swap.t : 0.10f + 0.80f * swap.t);
        view->gun = swap.body;
        view->part = s.fresh ? swap.after : swap.before;
        view->over = swap.slot == GunSlot::Stock || swap.slot == GunSlot::Sight || (swap.slot == GunSlot::Magazine && gunLike(now.gun) == kScupper);
        view->moved = pictures.moved(now.gun, swap.slot, s.out + 0.5f * s.away);
        view->seen = 1.0f - s.away;
    }

    void update(const PartChange& change, float share, float dt) {
        messageLeft -= dt;
        read();
        if (std::none_of(guns.begin(), guns.end(), [&](const SheetGun& g) { return g.key == key; })) { // it was put away
            if (actions.close) actions.close();
            return;
        }
        if (swap.on && swap.live) {
            if (change.active() && change.gun() == now.gun && change.slot() == swap.slot && change.id() == swap.to) swap.t = share;
            else {
                const bool fitted = onId(swap.slot) == swap.to;
                if (fitted) say(partName(swap.slot, on(swap.slot)) + (swap.to.empty() ? " back on" : " fitted"), false);
                else say("Stopped: the old part is still on", true);
                swap = {};
                drawn = false;
            }
        } else if (swap.on && (swap.t += dt / kSwapTime) >= 1.0f) {
            swap = {};
            drawn = false;
        }
        refresh();
        animate();
    }
};

void GunSheet::build(UiNode& parent, const LootData& data, Renderer* renderer, std::shared_ptr<GunArt> art, GunSheetActions actions) {
    m = std::make_shared<Impl>();
    Impl* self = m.get(); // the callbacks live in the tree; a copy of the shared pointer there would never end
    m->ui = parent.context();
    m->data = &data;
    m->art = std::move(art);
    if (renderer && m->art) m->pictures.build(*renderer, m->art);
    m->actions = std::move(actions);

    UiPanel& p = parent.add<UiPanel>();
    m->panel = &p;
    p.setPadding(UiEdges(kInset, 16.0f)).setGap(10.0f);
    panelLook(p);
    p.setBlocksInput(true);

    UiNode& head = p.add<UiNode>();
    head.row().setGap(8.0f).setAlign(UiAlign::Center);
    m->tabs = &head.add<UiNode>();
    m->tabs->row().setGap(8.0f).setWidth(fill());
    UiButton& done = button(head, "Done", 19.0f);
    done.setId("sheet/done");
    done.style.clickSound = nullptr; // hide() is heard
    done.onClick([self] {
        if (self->actions.close) self->actions.close();
    });

    m->view = &p.add<GunView>();
    m->view->setWidth(percent(100)).setHeight(px(200.0f));
    m->places = &p.add<UiNode>();
    m->places->row().setGap(kGap).setJustify(UiJustify::Center).setWidth(percent(100));
    for (Impl::Tile*& t : m->placeTiles) t = &m->places->add<Impl::Tile>(*m, true);

    m->list = &p.add<UiScrollView>();
    flat(*m->list, vec4(0.0f), 0.0f);
    m->list->setPadding(UiEdges(0.0f, 4.0f, kBarRoom, 0.0f)).setHeight(fill());
    m->list->wheelSpeed = kPart.y + kGap;
    m->parts = &m->list->add<UiNode>();
    m->parts->row().setWrap().setGap(kGap);

    // These keep their height, so nothing jumps from part to part.
    UiNode& about = p.add<UiPanel>();
    stripLook(about);
    about.setPadding(UiEdges(14.0f, 8.0f)).setGap(1.0f);
    UiNode& top = about.add<UiNode>();
    top.row().setGap(12.0f).setAlign(UiAlign::Center);
    m->name = &label(top, "", 21.0f, kCream, true);
    m->name->wrap = false;
    m->what = &label(top, "", 17.0f, kSoft);
    m->what->wrap = false;
    m->gain = &label(about, "", 18.5f, kGain);
    m->cost = &label(about, "", 18.5f, kCost);
    for (UiLabel* l : {m->gain, m->cost}) l->wrap = false, l->setHeight(px(23.0f));
    UiNode& foot = p.add<UiNode>();
    foot.row().setGap(16.0f).setAlign(UiAlign::Center);
    m->line = &label(foot, "", 18.5f, kSoft, true);
    m->line->setHeight(px(24.0f)).setWidth(fill());
    m->line->wrap = false;
    m->bar = &foot.add<Bar>();
    m->bar->setWidth(px(220.0f)).setHeight(px(12.0f));
    m->bar->opacity = 0.0f;
    p.setVisible(false);

    GunModCatalog c;
    std::string error;
    if (parseGunMods(c, assets::readText("data/gun_mods.json").value_or(std::string()), &error)) setCatalog(std::move(c));
}

void GunSheet::setCatalog(GunModCatalog catalog) {
    if (!m) return;
    m->loadout.setCatalog(std::move(catalog));
    // Room before each gun for the longest barrel it can have.
    for (int g = 0; g < kWeaponCount; ++g) {
        float ahead = 0.0f;
        for (const GunMod& mod : m->catalog().mods)
            if (mod.slot == GunSlot::Barrel && mod.isFor(g)) ahead = std::max(ahead, mod.muzzle[static_cast<size_t>(g)]);
        m->pictures.leaveRoom(g, ahead);
    }
    m->now = {}; // looked at again
    m->now.key = -1;
}

UiNode& GunSheet::panel() const { return *m->panel; }

void GunSheet::show(int key) {
    if (!m) return;
    const bool was = std::exchange(m->open, true);
    m->swap = {};
    m->messageLeft = 0.0f;
    m->key = key;
    m->drawn = false;
    m->read();
    m->bestSlot();
    m->list->setScroll(0.0f);
    m->refresh();
    if (was) return;
    uiCue("ui_click");
    m->panel->show(UiTransition::Fade, 0.10f);
}

void GunSheet::hide() {
    if (!m || !m->open) return;
    m->open = false;
    uiCue("ui_back");
    m->held.clear();
    m->swap = {};
    if (owns(m->ui->focused())) m->ui->setFocus(nullptr);
    m->panel->hide(UiTransition::None);
}

bool GunSheet::visible() const { return m && m->open; }
int GunSheet::key() const { return visible() ? m->key : -1; }
void GunSheet::look(GunSlot slot) {
    if (m && m->catalog().has(m->now.gun, slot)) m->slot = slot, m->list->setScroll(0.0f);
}
void GunSheet::choose(const std::string& part) {
    if (visible()) m->put(part);
}
void GunSheet::hold(const std::string& part) {
    if (m) m->held = part;
}
bool GunSheet::takes(const std::string& part) const {
    const GunMod* mod = visible() ? m->catalog().find(part) : nullptr;
    return mod && mod->isFor(m->now.gun);
}
bool GunSheet::owns(const UiNode* node) const { return m && under(node, m->panel); }
bool GunSheet::offRight(const UiNode* node) {
    const auto* t = visible() ? dynamic_cast<const Impl::Tile*>(node) : nullptr;
    if (!t || t->m != m.get()) return false;
    if (t->place) m->slot = t->slot;
    if (t->place || t->on) m->put("");
    return true;
}
bool GunSheet::offFocused() { return visible() && offRight(m->current()); }
void GunSheet::say(const std::string& text, bool mistake) {
    if (m) m->say(text, mistake);
}
void GunSheet::update(const PartChange& change, float share, float dt) {
    if (visible()) m->update(change, share, dt);
}

// --- In the yard ------------------------------------------------------------------------------

void PartsPage::build(Scene& scene, std::shared_ptr<GunArt> art, GunSheetActions actions) {
    static LootData data; // for the names on the tiles; nothing else is asked of it
    if (data.items.empty()) data.load();
    m_ui = &scene.ui();
    UiPanel& page = scene.ui().root().add<UiPanel>();
    m_page = &page;
    page.layout.absolute = true;
    page.setSize(percent(100), percent(100)).setAlign(UiAlign::Center).setJustify(UiJustify::Center).setPadding(UiEdges(0.0f));
    flat(page, vec4(0.02f, 0.025f, 0.03f, 0.35f), 0.0f);
    page.setModal(true);
    page.onBack([close = actions.close] {
        close();
        return true;
    });
    m_sheet.build(page, data, &scene.app().renderer(), std::move(art), std::move(actions));
    m_sheet.panel().setWidth(px(760.0f)).setHeight(px(800.0f));
    m_sheet.panel().layout.maxSize = vec2(1.0e6f, 1.0e6f);
    page.setVisible(false);
}

void PartsPage::show(int gun) {
    m_page->show(UiTransition::Fade, 0.12f);
    m_sheet.show(gun);
    m_ui->focusFirst();
}

void PartsPage::hide() {
    if (!visible()) return;
    m_sheet.hide();
    m_ui->setFocus(nullptr); // so Space and Enter are the game's again
    m_page->hide(UiTransition::Fade, 0.10f);
}

void PartsPage::update(const PartChange& change, float share, float dt) {
    if (!visible()) return;
    m_sheet.panel().setHeight(px(std::min(m_ui->size().y - 48.0f, 800.0f)));
    m_sheet.update(change, share, dt);
    if (visible() && !m_ui->focused()) m_ui->focusFirst(); // a click on empty space takes the focus away
}

// --- Over the game ----------------------------------------------------------------------------

void PartBar::build(UiContext& ui) {
    UiPanel& box = ui.root().add<UiPanel>(); // out of the way of the dot
    m_box = &box;
    box.anchorTo(anchor::Bottom, vec2(0.0f, -190.0f)).setWidth(px(420.0f)).setPadding(UiEdges(20.0f, 12.0f)).setGap(8.0f);
    stripLook(box);
    box.setBlocksInput(false);
    m_text = &label(box, "", 20.0f, kCream, true);
    m_fill = &box.add<Bar>();
    m_fill->setHeight(px(12.0f));
    box.setVisible(false);
}

void PartBar::update(const PartChange& change, const GunLoadout& loadout, float share, bool hidden) {
    if (!m_box) return;
    if (change.active()) m_was = {change.gun(), change.slot(), change.id()};
    else if (const auto done = std::exchange(m_was, {}); done.gun >= 0) {
        const GunMod* on = loadout.fitted(done.gun, done.slot);
        if ((on ? on->id : std::string()) == done.id && done.slot != GunSlot::Magazine) uiCue(fitSound(done.slot, done.gun)); // a magazine is heard going in already
    }
    const bool shown = change.active() && share < 1.0f && !hidden;
    m_box->setVisible(shown);
    if (!shown) return;
    setText(*m_text, "Fitting: " + partName(change.slot(), loadout.catalog().find(change.id())));
    m_fill->share = share;
}

} // namespace wl
