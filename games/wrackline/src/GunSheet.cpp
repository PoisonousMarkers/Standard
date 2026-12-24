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
constexpr float kInset = 20.0f, kSwapTime = 0.75f; // units; seconds in the picture, where it takes no time in the game
// How far the long magazines reach below the place they sit in (m), as modelled.
constexpr std::pair<const char*, float> kDeep[] = {{"halyard_magazine_long", 0.185f}, {"scupper_magazine_large", 0.167f}, {"bodkin_magazine_long", 0.088f},
                                                   {"windlass_magazine_large", 0.221f}, {"donkey_magazine_large", 0.193f}, {"sprat_magazine_long", 0.226f}};
constexpr float kMessageTime = 4.0f;              // s
const vec2 kPart(116.0f, 100.0f);
constexpr float kLow = 62.0f;     // units: a part in the list, whose name is above its column
constexpr float kRest = 566.0f;   // all of the sheet but the picture, with three parts one above the other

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

// Off and on again without the pause in which the hands in the game reach into the pack.
PartSwap quickSwap(float t) {
    const float from = std::abs(2.0f * t - 1.0f); // 1 at both ends, 0 in the middle
    PartSwap s;
    s.fresh = t >= 0.5f;
    s.out = 1.0f - glm::smoothstep(0.1f, 1.0f, from);
    s.away = 1.0f - glm::smoothstep(0.0f, 0.55f, from);
    return s;
}

// The gun, on top of it or behind it the one part that is on its way, and a line from each part to its place below.
struct GunView : UiNode {
    TextureRef gun, part, ghost, well = art("well.png"), chart = art("chart.png"), light = art("glow.png");
    bool over = false; // the part is in front of the gun
    vec2 moved{0.0f};  // of the part, in shares of the whole picture
    float seen = 1.0f; // of the part
    float ghostSeen = 0.0f; // of the one that is still to come, in its place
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
        list.pushClip(p.rect.pos, p.rect.size); // a part on its way out goes past the edge
        const auto put = [&](const TextureRef& t, const vec2& by, float alpha) {
            if (t && alpha > 0.0f) list.image(t.get(), at + by * whole, vec2(whole), {1.0f, 1.0f, 1.0f, alpha * p.opacity});
        };
        if (gun) lead(list, p, whole); // it goes behind the gun
        if (!over) put(ghost, vec2(0.0f), ghostSeen), put(part, moved, seen);
        put(gun, vec2(0.0f), 1.0f);
        if (over) put(ghost, vec2(0.0f), ghostSeen), put(part, moved, seen);
        list.popClip();
        if (well) drawSlice(list, "frame.png", 40.0f, 0.62f * p.scale, p.rect, {1.0f, 1.0f, 1.0f, p.opacity}, vec4(0.0f));
        if (gun) dots(list, p, whole);
    }

private:
    // From the chosen part down to its place below.
    void lead(UiDrawList& list, const UiPaint& p, float whole) const {
        for (const Lead& l : leads) {
            if (!l.chosen || !l.to) continue;
            const vec2 from = p.rect.center() + l.at * whole, to(l.to->screenRect().center().x, p.rect.max().y);
            // At a slant, then straight into its tile.
            const vec2 knee(to.x, from.y + std::min(std::abs(to.x - from.x) * 0.55f, 0.72f * (to.y - from.y)));
            for (const bool back : {true, false}) {
                const vec4 c = back ? vec4(vec3(kInk), 0.55f * p.opacity) : vec4(vec3(kCream), 0.95f * p.opacity);
                const float wide = std::max(1.0f, 2.0f * p.scale) + (back ? 2.0f * p.scale : 0.0f);
                list.line(from, knee, c, wide);
                list.line(knee, to, c, wide);
            }
        }
    }
    void dots(UiDrawList& list, const UiPaint& p, float whole) const {
        for (const Lead& l : leads) {
            const vec2 at = p.rect.center() + l.at * whole;
            const float r = (l.chosen ? 5.5f : 3.5f) * p.scale;
            list.rect(at - vec2(r + 1.5f * p.scale), vec2(2.0f * (r + 1.5f * p.scale)), {vec3(kInk), 0.7f * p.opacity}, r + 1.5f * p.scale);
            list.rect(at - vec2(r), vec2(2.0f * r), {vec3(kCream), (l.chosen ? 1.0f : 0.7f) * p.opacity}, r);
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
        bool place, chosen = false;
        float share = 0.0f; // of the way on
        Tile(Impl& owner, bool isPlace) : SlotBox(isPlace ? kPart : vec2(kPart.x, kLow)), m(&owner), place(isPlace) { bare = !isPlace; }
        const char* typeName() const override { return place ? "gun_place" : "gun_part"; }
        void activate(UiContext&) override { m->press(*this); }
        void pointerUp(UiContext&, vec2, bool inside) override {
            if (inside) m->press(*this);
        }
        void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
            SlotBox::draw(ctx, list, p);
            const float s = p.scale, bar = 6.0f * s, wide = p.rect.size.x - 6.0f * s;
            const vec2 at(p.rect.pos.x + 3.0f * s, p.rect.max().y - bar - 2.0f * s);
            // The open place stands on a thick line; the frame says only where the cursor is.
            if (share > 0.0f) list.rect(at, {wide, bar}, {vec3(kInk), 0.9f * p.opacity}), list.rect(at, {wide * share, bar}, {vec3(kCream), p.opacity});
            else if (chosen) list.rect(at, {wide, bar}, {vec3(kCream), p.opacity});
        }
    };
    // The parts of one kind, the best on top.
    struct Column {
        UiNode* node = nullptr;
        UiLabel* name = nullptr;
        std::vector<Tile*> tiles;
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
    std::vector<Column> columns;
    int toPhotograph = 0; // pictures that may still be taken in this frame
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

    // Of the part by itself, seen from where the gun is seen from. Not many in one frame.
    TextureRef picture(GunSlot s, const GunMod* mod) {
        if (!pictures.ready() || !art->soon(now.gun) || (mod && !art->soon(now.gun, *mod))) return nullptr;
        if (!pictures.has(now.gun, s, mod) && toPhotograph-- <= 0) return nullptr;
        return pictures.part(now.gun, s, mod);
    }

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
            const bool going = swap.on && swap.live && swap.slot == t.slot;
            const GunMod* mod = on(t.slot);
            const GunMod* shown = going ? catalog().find(swap.to) : mod;
            t.showPlain(picture(t.slot, shown), partName(t.slot, shown), shown && shown->tier < kSpecialTier ? shown->tier : 0);
            t.chosen = t.slot == slot;
            t.share = going ? std::max(swap.t, 0.01f) : 0.0f;
            const GunMod* hand = catalog().find(held);
            t.lit = hand && hand->isFor(now.gun) && hand->slot == t.slot && now.fixed.empty();
            if (there) view->leads.push_back({pictures.where(now.gun, t.slot, shown), &t, t.chosen});
        }
    }

    // Of the longest column this gun has in any of its places, so the picture keeps its size from place to place.
    int mostRows() const {
        int most = 1;
        for (const GunMod& mod : catalog().mods) {
            if (!mod.isFor(now.gun) || mod.family.empty()) continue;
            most = std::max(most, static_cast<int>(std::count_if(catalog().mods.begin(), catalog().mods.end(), [&](const GunMod& m) {
                return m.isFor(now.gun) && m.family == mod.family && (!actions.count || actions.count(m.id) != 0 || onId(m.slot) == m.id);
            })));
        }
        return std::min(most, 3);
    }

    void showParts() {
        std::vector<const GunMod*> have;
        const std::string fitted = onId(slot);
        for (const GunMod& mod : catalog().mods)
            if (mod.isFor(now.gun) && mod.slot == slot && (mod.id == fitted || !actions.count || actions.count(mod.id) != 0)) have.push_back(&mod);
        // A column for each kind, in the order of the file, and in it the best on top.
        const bool some = !catalog().slots[static_cast<size_t>(now.gun)].empty();
        std::vector<std::vector<const GunMod*>> kinds;
        if (some) kinds.push_back({nullptr});
        for (const GunMod* mod : have) {
            const auto same = std::find_if(kinds.begin(), kinds.end(), [&](const auto& k) { return k[0] && !mod->family.empty() && k[0]->family == mod->family; });
            if (same == kinds.end()) kinds.push_back({mod});
            else same->push_back(mod);
        }
        for (auto& k : kinds) std::stable_sort(k.begin(), k.end(), [](const GunMod* a, const GunMod* b) { return a && b && a->tier > b->tier; });
        while (columns.size() < kinds.size()) {
            Column c;
            c.node = &parts->add<UiNode>();
            c.node->setGap(6.0f);
            c.name = &label(*c.node, "", 18.0f, kCream, true);
            c.name->setAlign(TextAlign::Center).setHeight(px(23.0f)).setWidth(percent(100));
            c.name->wrap = false;
            columns.push_back(std::move(c));
        }
        for (size_t i = 0; i < columns.size(); ++i) {
            Column& c = columns[i];
            c.node->setVisible(i < kinds.size());
            if (i >= kinds.size()) continue;
            std::string kind = kinds[i][0] ? kinds[i][0]->name : "Standard";
            if (const std::string last = std::string(" ") + slotName(slot); kind.ends_with(last)) kind.resize(kind.size() - last.size()); // "Long"
            setText(*c.name, kind);
            while (c.tiles.size() < kinds[i].size()) c.tiles.push_back(&c.node->add<Tile>(*this, false)), c.tiles.back()->setWidth(percent(100));
            for (size_t j = 0; j < c.tiles.size(); ++j) {
                Tile& t = *c.tiles[j];
                t.setVisible(j < kinds[i].size());
                if (j >= kinds[i].size()) continue;
                const GunMod* mod = kinds[i][j];
                t.slot = slot;
                t.part = mod ? mod->id : std::string();
                t.setId("sheet/part/" + (mod ? mod->id : std::string("standard")));
                t.on = t.part == fitted;
                t.showPlain(picture(slot, mod), "", mod && mod->tier < kSpecialTier ? mod->tier : 0, mod && actions.count ? actions.count(mod->id) : 1);
                t.share = swap.on && swap.live && swap.slot == slot && swap.to == t.part ? std::max(swap.t, 0.01f) : 0.0f;
                t.setEnabled(now.fixed.empty() || t.on);
            }
        }
        // The line below says what the part you look at is good and bad for.
        const bool going = swap.on && swap.live; // then it is the one going on
        const Tile* t = going ? nullptr : current();
        const GunMod* mod = going ? catalog().find(swap.to) : t && !t->place ? catalog().find(t->part) : on(t ? t->slot : slot);
        const GunSlot of = going ? swap.slot : t ? t->slot : slot;
        setText(*name, partName(of, mod));
        const std::string tier = !mod ? "" : mod->tier == kSpecialTier ? "Special, only for this gun" : "Tier " + std::to_string(mod->tier);
        const std::string state = going ? "going on" : (mod ? mod->id : std::string()) == onId(of) ? "on the gun" : "";
        const ItemDef* item = mod ? data->find(mod->id) : nullptr;
        char kg[24] = "";
        if (item) std::snprintf(kg, sizeof(kg), ", %.1f kg", static_cast<double>(item->kg));
        setText(*what, !mod ? (going ? "Going on" : state.empty() ? "" : "On the gun") : tier + kg + (state.empty() ? "" : ", " + state));
        setText(*gain, mod ? "+ " + mod->gain : "The one this gun comes with");
        gain->setColor(mod ? kGain : kSoft);
        setText(*cost, !mod ? "" : mod->cost.empty() ? "No downside" : "\u2212 " + mod->cost);
        cost->setColor(mod && !mod->cost.empty() ? kCost : kSoft);

        const bool told = messageLeft > 0.0f;
        std::string text;
        if (told) text = message;
        else if (swap.on && swap.live) {
            char left[64];
            std::snprintf(left, sizeof(left), "Stand still, %d s. Moving stops it.", std::max(1, static_cast<int>(std::ceil((1.0f - swap.t) * catalog().secondsFor(swap.slot)))));
            text = left;
        }
        else if (!now.fixed.empty()) text = now.fixed;
        else if (!some) text = "There are no parts for this gun";
        else if (have.empty() || (have.size() == 1 && !fitted.empty())) text = std::string("No other ") + slotName(slot) + " " + actions.where;
        else if (actions.takesTime) text = seconds(catalog().secondsFor(slot));
        setText(*line, text);
        line->setColor(told ? (mistake ? kCost : kCream) : kSoft);
    }

    void refresh() {
        toPhotograph = 3;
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
        if (high > 0.0f) view->setHeight(px(math::clamp(high - kRest + static_cast<float>(3 - mostRows()) * (kLow + 6.0f), 130.0f, std::max(GunPictures::kBand * width, 130.0f))));
        // Both rows end where the picture does.
        const float across = list->rect().size.x;
        if (across <= 0.0f) return;
        const auto part = [&](float n) { return px(std::floor((across - (n - 1.0f) * kGap) / n)); };
        const auto kinds = std::count_if(columns.begin(), columns.end(), [](const Column& c) { return c.node->visible(); });
        for (const Column& c : columns) c.node->setWidth(part(static_cast<float>(std::max<std::ptrdiff_t>(kinds, 4)))); // only the Longshore's barrels come in five kinds
        const size_t n = std::max<size_t>(catalog().slots[static_cast<size_t>(now.gun)].size(), 2);
        for (Tile* t : placeTiles) t->setWidth(part(static_cast<float>(n)));
    }

    void animate() {
        view->ghost = nullptr;
        bar->opacity = swap.on && swap.live ? 1.0f : 0.0f;
        bar->share = swap.t;
        if (!swap.on || !swap.body) return;
        const PartSwap s = swap.live ? partSwap(swap.t) : quickSwap(swap.t);
        view->gun = swap.body;
        view->part = s.fresh ? swap.after : swap.before;
        view->over = swap.slot == GunSlot::Stock || swap.slot == GunSlot::Sight || (swap.slot == GunSlot::Magazine && gunLike(now.gun) == kScupper);
        view->moved = pictures.moved(now.gun, swap.slot, (swap.slot == GunSlot::Sight ? 0.45f : 0.75f) * (s.out + 0.4f * s.away)); // it stays in the picture
        view->seen = 1.0f - s.away;
        if (swap.live) view->ghost = swap.after, view->ghostSeen = 0.38f * s.away; // what it will be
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
    m->list->setPadding(UiEdges(0.0f)).setHeight(fill());
    m->list->wheelSpeed = kLow + kGap;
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
    // Room for the longest barrel and the longest magazine it can have, so that no change moves the gun.
    for (int g = 0; g < kWeaponCount; ++g) {
        float ahead = 0.0f, below = 0.0f;
        for (const GunMod& mod : m->catalog().mods) {
            if (!mod.isFor(g)) continue;
            if (mod.slot == GunSlot::Barrel) ahead = std::max(ahead, mod.muzzle[static_cast<size_t>(g)]);
            for (const auto& [family, deep] : kDeep)
                if (mod.family == family) below = std::max(below, deep);
        }
        m->pictures.leaveRoom(g, ahead, below);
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
