#include "TradePage.h"
#include "Fittings.h"
#include "UiSounds.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <utility>

namespace wl {

namespace {
constexpr float kTall = 78.0f;
constexpr float kFlight = 0.22f;
const vec4 paper = color::hex(0xf5f7f8, 1.0f), muted = color::hex(0xb6c1c9, 1.0f), ink = color::hex(0x111b21, 1.0f);

OneLine& line(UiNode& parent, float size, bool bold = false) {
    OneLine& l = parent.add<OneLine>();
    l.setFontSize(size).setColor(bold ? paper : muted).setWidth(sd::fill());
    l.bold = bold;
    return l;
}

void dress(UiButton& b, float size, bool bright, bool solid = false) {
    b.style.image = {};
    flat(b, solid ? paper : vec4(0.0f), 0.0f);
    b.style.normal.text = solid ? ink : bright ? paper : muted;
    b.style.hover = b.style.normal;
    b.style.hover.background = solid ? color::hex(0xcfe6f1, 1.0f) : kTrack;
    b.style.pressed = b.style.focused = b.style.hover;
    b.style.bold = bright;
    b.style.fontSize = size;
    b.focusRing = false;
}

struct Preview : UiNode {
    ItemTurner turner;
    Stack thing;
    float last = 0.0f;
    Preview() { setBlocksInput(true); }
    void pointerDown(UiContext&, vec2 p) override { last = p.x; }
    void pointerDrag(UiContext& ctx, vec2 p) override {
        turner.turn((last - p.x) * 0.012f / std::max(ctx.scale(), 0.01f));
        last = p.x;
    }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
        if (thing.empty()) return;
        const auto& r = p.rect;
        const float step = std::max(1.0f, 52.0f * p.scale);
        const vec4 rule(1.0f, 1.0f, 1.0f, 0.08f * p.opacity);
        list.pushClip(r.pos, r.size);
        list.rect(r.pos, r.size, {1, 1, 1, 0.045f * p.opacity});
        for (float x = step; x < r.size.x; x += step) list.rect(r.pos + vec2(x, 0), {1, r.size.y}, rule);
        for (float y = step; y < r.size.y; y += step) list.rect(r.pos + vec2(0, y), {r.size.x, 1}, rule);
        if (const auto& pic = turner.picture()) {
            const float w = 0.9f * std::min(r.size.x, r.size.y / std::max(0.1f, turner.high()));
            list.image(pic.get(), r.center() - vec2(w * 0.5f), vec2(w), {1, 1, 1, p.opacity});
        } else drawThing(list, lookOf(thing), {r.pos + r.size * 0.07f, r.size * 0.86f}, p.opacity, p.scale);
        list.popClip();
    }
};

void underline(UiButton& b) {
    UiNode& mark = b.add<UiNode>();
    mark.anchorTo(anchor::BottomLeft).setSize(percent(100), px(3)).setBlocksInput(false);
    flat(mark, paper, 0);
}

bool under(const UiNode* n, const UiNode* parent) {
    for (; n; n = n->parent())
        if (n == parent) return true;
    return false;
}
} // namespace

struct TradePage::Impl {
    // Theirs is what the trader has or wants for it; Ours is yours.
    enum class Side { Theirs, Ours };

    enum class Group { All, Weapons, Ammo, Mods, Plans, Gear, Aid, Supplies, Goods, Scrap, Parts, Power, Cores, Count };
    static constexpr size_t kGroups = static_cast<size_t>(Group::Count);
    static constexpr std::array<const char*, kGroups> groupNames{
        "All", "Weapons", "Ammo", "Mods", "Plans", "Gear", "Aid", "Supplies", "Goods", "Scrap", "Parts", "Power", "Cores"};
    Group groupOf(const std::string& id) const {
        const ItemDef* d = thing(id);
        if (!d) return Group::Supplies;
        switch (d->kind) {
        case ItemKind::Gun: return Group::Weapons;
        case ItemKind::Ammo: return Group::Ammo;
        case ItemKind::Mod: return Group::Mods;
        case ItemKind::Plan:
        case ItemKind::Page: return Group::Plans;
        case ItemKind::Pack:
        case ItemKind::Wear: return Group::Gear;
        case ItemKind::Aid: return Group::Aid;
        case ItemKind::Goods: return Group::Goods;
        case ItemKind::Scrap: return Group::Scrap;
        case ItemKind::Part: return Group::Parts;
        case ItemKind::Power: return Group::Power;
        case ItemKind::Core: return Group::Cores;
        default: return Group::Supplies;
        }
    }

    // A thing on a shelf or on the table.
    struct Tile : UiButton {
        Impl* m;
        Side side;
        bool table;
        std::string item;
        vec2 from{0.0f};
        bool dragging = false;
        OneLine *title, *stock, *cost;
        bool wanted = false, expensive = false;
        Tile(Impl& owner, Side s, bool onTable) : m(&owner), side(s), table(onTable) {
            row().setPadding(UiEdges(table ? 10.0f : 84.0f, 0.0f, 12.0f, 0.0f)).setAlign(UiAlign::Center);
            setSize(percent(100), px(table ? 42.0f : kTall));
            title = &line(*this, table ? 18.0f : 22.0f);
            stock = &line(*this, table ? 17.0f : 21.0f);
            stock->setAlign(TextAlign::Right).setWidth(px(table ? 54.0f : 74.0f));
            cost = &line(*this, table ? 17.0f : 22.0f, true);
            cost->setAlign(TextAlign::Right).setWidth(px(table ? 68.0f : 90.0f));
            focusRing = false;
        }
        void applyTheme(const UiTheme& theme) override {
            UiButton::applyTheme(theme);
            // The full-width highlight already shows focus. An enlarged row clips against the scroll view.
            style.focused.scale = style.pressed.scale = 1.0f;
        }
        void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
            const bool active = !table && m->item == item && m->side == side;
            title->color = active ? ink : paper;
            stock->color = active ? kInkSoft : muted;
            cost->color = expensive ? color::hex(active ? 0x842e23 : 0xfbb19e, 1.0f) : title->color;
            const auto& r = p.rect;
            if (active || hovered()) list.rect(r.pos, r.size, (active ? paper : kTrack) * vec4(1, 1, 1, p.opacity));
            list.rect(r.pos, {r.size.x, 1}, {1, 1, 1, 0.19f * p.opacity});
            if (wanted) list.rect(r.pos, {3 * p.scale, r.size.y}, {vec3(kPlayer), p.opacity});
            if (!table) {
                const vec2 size(66.0f * p.scale, r.size.y * 0.8f);
                drawThing(list, lookOf({.item = item, .count = 1}), {r.pos + vec2(9 * p.scale, r.size.y * 0.1f), size}, p.opacity, p.scale);
            }
        }
        const char* typeName() const override { return table ? "table_slot" : "trade_slot"; }
        void activate(UiContext&) override { m->press(*this); }
        // Up and down never lead to another shelf, but on to whatever is above and below them all.
        bool navigate(UiContext& ctx, int dx, int dy) override {
            if (dx != 0 && !table) {
                m->browse(dx < 0 ? Side::Theirs : Side::Ours);
                return true;
            }
            if (dy == 0 || table) return false;
            if (dy < 0 && m->shelf(side, false).near(0) == this && m->host.goOut) {
                m->host.goOut();
                return true;
            }
            ctx.navigate(0, dy);
            if (const Tile* t = m->tile(ctx.focused()); t && (t->side != side || t->table)) ctx.setFocus(this);
            return true;
        }
        void pointerDown(UiContext&, vec2 pixel) override {
            from = pixel;
            dragging = false;
        }
        void pointerDrag(UiContext& ctx, vec2 pixel) override {
            if (dragging || glm::length(pixel - from) < kDragStart * ctx.scale()) return;
            dragging = true;
            m->pickUp(*this);
        }
        void pointerUp(UiContext& ctx, vec2 pixel, bool inside) override {
            if (std::exchange(dragging, false)) m->letGo(ctx.hitTest(pixel));
            else if (inside) m->press(*this);
        }
    };
    // A place full of tiles. They stay and only show something else, so nothing is deleted while a click runs in it.
    struct Shelf {
        Group filter = Group::All;
        std::array<bool, kGroups> available{};
        UiScrollView* view = nullptr;
        UiNode* grid = nullptr;
        UiLabel* nothing = nullptr;
        std::vector<Tile*> tiles;
        std::vector<std::string> items;
        Side side = Side::Theirs;
        bool table = false;
        Tile* of(const std::string& item) const {
            const auto it = std::find(items.begin(), items.end(), item);
            return it == items.end() ? nullptr : tiles[static_cast<size_t>(it - items.begin())];
        }
        Tile* near(size_t i) const { return items.empty() ? nullptr : tiles[std::min(i, items.size() - 1)]; }
    };
    // Things on their way between the shelves and the table.
    struct Air : UiNode {
        struct Flight {
            Stack thing;
            UiRect from; // pixels
            Tile* to = nullptr;
            UiRect last;
            float t = 0.0f;
        };
        std::vector<Flight> flights;
        Air() {
            layout.absolute = true;
            setSize(percent(100), percent(100)).setBlocksInput(false);
        }
        const char* typeName() const override { return "air"; }
        void update(UiContext& ctx, float dt) override {
            UiNode::update(ctx, dt);
            for (Flight& f : flights) f.t += dt / kFlight;
            std::erase_if(flights, [](const Flight& f) { return f.t >= 1.0f; });
        }
        void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
            for (Flight& f : flights) {
                if (f.to && f.to->visible() && f.to->screenRect().size.x > 1.0f) f.last = f.to->screenRect();
                if (f.last.size.x <= 1.0f) continue;
                const float k = 1.0f - (1.0f - f.t) * (1.0f - f.t);
                UiRect at{glm::mix(f.from.pos, f.last.pos, k), glm::mix(f.from.size, f.last.size, k)};
                at.pos.y -= std::sin(k * 3.14159f) * 26.0f * p.scale; // lifted over the edge
                drawThing(list, lookOf(f.thing), {at.pos + 0.1f * at.size, 0.8f * at.size}, p.opacity * math::saturate(4.0f * (1.0f - f.t)), p.scale, f.thing.count);
            }
        }
    };

    UiContext* ui = nullptr;
    Town* town = nullptr;
    TradeGear gear;
    Host host;
    GunModCatalog parts;
    std::string who;  // the trader, by id, as the file's order may change
    Counter on;
    std::string item; // the one the keys and the buttons under the table are for,
    Side side = Side::Theirs;
    size_t place = 0; // and where it stood, for when it goes
    std::string seen; // what the card shows
    bool shown = false;
    bool full = false; // you wanted more than there can be, so the line under the table says why
    std::string whyFull;
    struct Hand {
        std::string item;
        Side side = Side::Theirs;
        bool table = false;
        int count = 0;
    } held;

    UiNode* body = nullptr;
    Shelf shelves[2], tables[2];
    std::vector<UiButton*> traders;
    UiNode *traderRow = nullptr, *mat = nullptr, *basket = nullptr, *trays[2]{};
    UiLabel *name = nullptr, *balance = nullptr, *about = nullptr, *amount = nullptr, *details = nullptr, *stockHead = nullptr;
    OneLine *after = nullptr, *itemName = nullptr, *kind = nullptr, *inStore = nullptr;
    UiButton *deal = nullptr, *inspect = nullptr, *modes[2]{};
    UiNode* filters = nullptr;
    std::array<UiButton*, kGroups> categories{};
    Preview* preview = nullptr;
    UiScrollView* factsView = nullptr;
    bool inspecting = false;
    Air* air = nullptr;
    InHand* hand = nullptr;

    Shelf& shelf(Side s, bool table) { return (table ? tables : shelves)[static_cast<size_t>(s)]; }
    const Trader* trader() const {
        const auto& all = town->data().traders;
        const Trader* t = town->data().trader(who);
        return t || all.empty() ? t : &all.front();
    }
    const ItemDef* thing(const std::string& id) const { return town->items().find(id); }
    std::string nameOf(const std::string& id) const { return wl::nameOf(town->items(), {.item = id, .count = 1}); }

    // --- What is on the table ---
    std::map<std::string, int>& laid(Side s) { return s == Side::Theirs ? on.take : on.give; }
    int laid(Side s, const std::string& id) const {
        const auto& all = s == Side::Theirs ? on.take : on.give;
        const auto it = all.find(id);
        return it == all.end() ? 0 : it->second;
    }
    int there(Side s, const std::string& id) const { return !trader() ? 0 : s == Side::Theirs ? town->stock(trader()->id, id) : town->holdings().count(id); }
    // Of one more, or of the last one when all are on the table already.
    i64 price(Side s, const std::string& id) const {
        if (s == Side::Theirs) return town->askPrice(trader()->id, id);
        const int n = std::min(laid(s, id) + 1, there(s, id));
        if (n <= 0) return 0;
        return town->quoteSell(trader()->id, id, n).money - (n > 1 ? town->quoteSell(trader()->id, id, n - 1).money : 0);
    }
    i64 priceOf(Side s, const std::string& id, int n) const {
        if (s == Side::Theirs) return static_cast<i64>(town->askPrice(trader()->id, id)) * n;
        return n > 0 ? town->quoteSell(trader()->id, id, n).money : 0;
    }
    void set(Side s, const std::string& id, int n) {
        if (n > 0) laid(s)[id] = n;
        else laid(s).erase(id);
    }
    // The most of it that can lie there so that the deal still works, but not less than what does.
    int most(Side s, const std::string& id) const {
        const int now = laid(s, id), all = there(s, id);
        if (s == Side::Ours) return all;
        Counter c = on;
        const auto works = [&](int n) {
            c.take[id] = n;
            return static_cast<bool>(town->quote(trader()->id, c));
        };
        if (works(all)) return all;
        int yes = now, no = all;
        while (no - yes > 1) {
            const int middle = yes + (no - yes) / 2;
            (works(middle) ? yes : no) = middle;
        }
        return yes;
    }
    std::string noMore(Side s, const std::string& id) const {
        const int all = there(s, id);
        return all <= 0 || laid(s, id) >= all ? (s == Side::Theirs ? "There are no more of them" : "You have no more of them") : "";
    }
    // `by` more of it on the table, or less. False: it stays as it is.
    bool move(Side s, const std::string& id, int by) {
        if (!trader() || id.empty()) return false;
        const int now = laid(s, id), want = std::clamp(now + by, 0, there(s, id));
        full = false;
        if (want == now) {
            if (by > 0) full = true, whyFull = noMore(s, id);
            uiCue("ui_deny");
            return false;
        }
        const Side other = s == Side::Theirs ? Side::Ours : Side::Theirs;
        fly(s, id, std::abs(want - now), want > now);
        set(other, id, 0); // the same thing never goes both ways
        set(s, id, want);
        uiMoved(town->items(), id);
        return true;
    }
    void moveAll(Side s, const std::string& id) {
        if (!trader() || id.empty()) return;
        const int by = most(s, id) - laid(s, id);
        if (by > 0) return void(move(s, id, by));
        full = true;
        whyFull = noMore(s, id);
        if (whyFull.empty()) {
            Counter c = on;
            c.take[id] = laid(s, id) + 1;
            whyFull = town->quote(trader()->id, c).why;
        }
        uiCue("ui_deny");
    }
    void fly(Side s, const std::string& id, int count, bool toTable) {
        const Tile *from = shelf(s, !toTable).of(id), *also = shelf(s, toTable).of(id);
        const Tile* at = from ? from : also;
        if (!at || at->screenRect().size.x <= 1.0f) return;
        air->flights.push_back({{.item = id, .count = std::min(count, 4)}, at->screenRect(), nullptr, {}, 0.0f});
        waiting.push_back({s, id, toTable});
    }
    struct Waiting { // for the tile they fly to, which is only there after the next look at the table
        Side side;
        std::string item;
        bool table;
    };
    std::vector<Waiting> waiting;

    void choose(Side s, const std::string& id) {
        if (item == id && side == s) return;
        item = id;
        side = s;
        full = false;
    }
    void press(Tile& t) {
        if (!shown || t.item.empty()) return;
        choose(t.side, t.item);
        move(t.side, t.item, t.table ? -1 : 1);
    }
    void pickUp(const Tile& t) {
        if (t.item.empty()) return;
        const int n = t.table ? laid(t.side, t.item) : std::max(most(t.side, t.item) - laid(t.side, t.item), std::min(1, there(t.side, t.item) - laid(t.side, t.item)));
        if (n <= 0) return uiCue("ui_deny");
        choose(t.side, t.item);
        held = {t.item, t.side, t.table, n};
        uiCue("ui_click");
    }
    void letGo(const UiNode* at) {
        const Hand h = std::exchange(held, {});
        if (h.count <= 0) return;
        if (!h.table && under(at, mat)) move(h.side, h.item, h.count);
        // Anywhere away from the table is off it.
        else if (h.table && !under(at, mat)) move(h.side, h.item, -h.count);
    }
    void wipe() {
        if (on.empty()) return;
        for (const Side s : {Side::Theirs, Side::Ours})
            for (const auto& [id, n] : laid(s)) fly(s, id, n, false);
        on = {};
        full = false;
        uiCue("ui_back");
    }
    // What is no longer there leaves the table.
    void trim() {
        if (!trader()) on = {};
        for (const Side s : {Side::Theirs, Side::Ours})
            for (auto it = laid(s).begin(); it != laid(s).end();) {
                it->second = std::min(it->second, there(s, it->first));
                it = it->second > 0 ? std::next(it) : laid(s).erase(it);
            }
    }
    void make() {
        if (!trader()) return;
        const Counter was = offer();
        const Exchange e = town->exchange(trader()->id, was);
        if (!e) {
            uiCue("ui_deny");
            return host.say(e.why);
        }
        uiCue("coins");
        const auto list = [&](const std::map<std::string, int>& things) {
            std::string all;
            size_t n = 0;
            for (const auto& [id, count] : things) {
                if (n++ == 2 && things.size() > 3) return all + " and " + std::to_string(things.size() - 2) + " more";
                all += (all.empty() ? "" : n == things.size() ? " and " : ", ") + wl::nameOf(town->items(), {.item = id, .count = count});
            }
            return all;
        };
        const i64 b = e.balance();
        std::string text;
        if (was.give.empty()) text = "Bought " + list(was.take) + " for " + town->coins(-b);
        else if (was.take.empty()) text = "Sold " + list(was.give) + " for " + town->coins(b);
        else text = "Got " + list(was.take) + " for " + list(was.give) + (b == 0 ? "" : b < 0 ? " and " + town->coins(-b) : ", and " + town->coins(b));
        // Over to whoever has them now.
        for (const Side s : {Side::Theirs, Side::Ours})
            for (const auto& [id, n] : s == Side::Theirs ? was.take : was.give) {
                const Tile* at = shelf(s, true).of(id);
                if (!at) continue;
                air->flights.push_back({{.item = id, .count = std::min(n, 4)}, at->screenRect(), nullptr, {}, 0.0f});
                waiting.push_back({s == Side::Theirs ? Side::Ours : Side::Theirs, id, false});
            }
        on = {};
        full = false;
        host.say(text);
        host.acted();
    }
    // Filter the two stock lists independently. Never filter the contents of the order.
    void filterShelf(Shelf& s, std::vector<std::string>& stock) {
        s.available.fill(false);
        s.available[0] = !stock.empty();
        for (const auto& id : stock) s.available[static_cast<size_t>(groupOf(id))] = true;
        if (!s.available[static_cast<size_t>(s.filter)]) {
            s.filter = Group::All;
            s.view->setScroll(0.0f);
        }
        if (s.filter != Group::All)
            std::erase_if(stock, [&](const std::string& id) { return groupOf(id) != s.filter; });
    }
    void selectGroup(size_t index) {
        auto& s = shelf(side, false);
        if (held.count > 0 || !s.available[index] || index == static_cast<size_t>(s.filter)) return;
        s.filter = static_cast<Group>(index);
        s.view->setScroll(0.0f);
        ui->setFocus(nullptr);
        item.clear();
        place = 0;
        refresh();
        host.focus(start());
    }
    void nextGroup() {
        const auto& s = shelf(side, false);
        for (size_t offset = 1; offset < kGroups; ++offset) {
            const size_t i = (static_cast<size_t>(s.filter) + offset) % kGroups;
            if (s.available[i]) return selectGroup(i);
        }
    }
    void browse(Side s) {
        if (side == s || held.count > 0) return;
        auto& target = shelf(s, false);
        if (target.items.empty()) return host.say(s == Side::Ours ? "You own nothing that they buy here." : "Nothing to buy until after the next raid.");
        place = 0;
        choose(s, target.items.front());
        target.view->setScroll(0.0f);
        showSide();
        ui->setFocus(target.tiles.front());
        host.focus(target.tiles.front());
    }
    void showSide() {
        for (size_t i = 0; i < 2; ++i) {
            const bool active = shelves[i].side == side;
            const bool empty = shelves[0].items.empty() && shelves[1].items.empty();
            shelves[i].view->parent()->setVisible(active || empty);
            dress(*modes[i], 25.0f, active);
            modes[i]->children().front()->setVisible(active);
        }
        setText(*stockHead, side == Side::Theirs ? "Stock" : "Owned");
        const auto& stock = shelf(side, false);
        filters->setVisible(!stock.items.empty());
        for (size_t i = 0; i < kGroups; ++i) {
            auto& b = *categories[i];
            b.setVisible(stock.available[i]);
            if (!stock.available[i]) continue;
            const bool selected = i == static_cast<size_t>(stock.filter);
            dress(b, 17, selected, selected);
            if (!selected) b.style.normal.background = vec4(1, 1, 1, 0.06f);
        }
    }
    Counter offer() const {
        if (!on.empty() || item.empty()) return on;
        Counter c;
        (side == Side::Theirs ? c.take : c.give)[item] = 1;
        return c;
    }
    void chooseTrader(size_t i) {
        const auto& all = town->data().traders;
        if (i >= all.size() || &all[i] == trader()) return;
        uiCue("ui_click");
        const bool page = under(ui->focused(), body);
        if (page) ui->setFocus(nullptr); // the old trader's row index has no meaning on the new shelf
        inspecting = false;
        who = all[i].id;
        on = {};
        held = {};
        air->flights.clear();
        waiting.clear();
        item.clear();
        place = 0;
        side = Side::Theirs;
        full = false;
        for (Shelf& s : shelves) {
            s.filter = Group::All;
            s.view->setScroll(0.0f);
        }
        refresh();
        if (page) host.focus(start());
    }

    // --- What it shows ---
    Tile* tile(UiNode* n) const {
        Tile* t = dynamic_cast<Tile*>(n);
        return t && t->m == this && t->visible() ? t : nullptr;
    }
    UiNode* start() {
        for (const Side s : {side, side == Side::Theirs ? Side::Ours : Side::Theirs}) {
            if (Tile* t = shelf(s, false).of(item)) return t;
            if (Tile* t = shelf(s, false).near(place)) return t;
        }
        return nullptr;
    }
    // Things of a kind stand together, in the order of the file.
    void restock(Shelf& s, std::vector<std::string> now) {
        Tile* f = tile(ui->focused());
        const bool here = f && f->side == s.side && f->table == s.table;
        const std::string had = here ? f->item : "";
        const auto at = static_cast<size_t>(std::find(s.items.begin(), s.items.end(), had) - s.items.begin());
        const bool same = now == s.items;
        s.items = std::move(now);
        while (s.tiles.size() < s.items.size()) s.tiles.push_back(&s.grid->add<Tile>(*this, s.side, s.table));
        for (size_t i = 0; i < s.tiles.size(); ++i) {
            s.tiles[i]->setVisible(i < s.items.size());
            s.tiles[i]->item = i < s.items.size() ? s.items[i] : "";
        }
        if (s.nothing) s.nothing->setVisible(s.items.empty());
        if (same || !here) return;
        UiNode* next = s.of(had);
        if (!next) next = s.near(at);
        if (!next && s.table) next = shelf(s.side, false).of(had);
        if (!next) next = shelf(s.side == Side::Theirs ? Side::Ours : Side::Theirs, s.table).near(0);
        if (next) host.focus(next);
    }
    // Rows out of sight are not there for the arrow keys, except the next one from inside the list.
    void reach(Shelf& s) {
        const UiRect view = s.view->rect();
        const float more = under(ui->focused(), s.view) ? kTall + kGap : 0.0f;
        for (size_t i = 0; i < s.items.size(); ++i) {
            const UiRect& r = s.tiles[i]->rect();
            s.tiles[i]->setFocusable((r.max().y > view.pos.y - more && r.pos.y < view.max().y + more) || s.tiles[i] == ui->focused());
        }
    }
    std::set<std::string> asked() const { // by the contracts that are up and the next levels
        std::set<std::string> all;
        const auto add = [&](const Bill& bill) {
            for (const Amount& a : bill)
                if (town->holdings().count(a.item) < a.count) all.insert(a.item);
        };
        for (const std::string& id : town->contracts())
            if (const Contract* c = town->data().contract(id)) add(c->wants);
        for (const Workshop& w : town->data().workshops)
            if (const WorkshopLevel* l = town->next(w.id)) add(l->cost);
        return all;
    }
    void refresh() {
        const TownData& data = town->data();
        const LootData& items = town->items();
        trim();
        const Trader* t = trader();
        for (size_t i = 0; i < std::max(data.traders.size(), traders.size()); ++i) {
            if (i >= traders.size()) {
                UiButton& b = traderRow->add<UiButton>();
                b.setFocusable(false).setPadding(UiEdges(0, 10));
                underline(b);
                b.onClick([this, i] { chooseTrader(i); });
                traders.push_back(&b);
            }
            UiButton& b = *traders[i];
            b.setVisible(i < data.traders.size());
            if (i >= data.traders.size()) continue;
            setText(b, data.traders[i].name);
            const bool active = &data.traders[i] == t;
            dress(b, 22.0f, active);
            b.children().front()->setVisible(active);
        }
        setText(*name, t ? t->name : "");
        const bool showAbout = !host.showsTrader || !host.showsTrader();
        setText(*about, showAbout && t ? t->about : "");
        setText(*balance, town->coins(town->money()));

        std::vector<std::string> sells, buys, take, give;
        if (t) {
            for (const Offer& o : t->sells)
                if (town->stock(t->id, o.item) > 0) sells.push_back(o.item);
            // What is never worth a coin would only be in the way.
            for (const ItemDef& d : items.items)
                if (data.buys(*t, d) && data.worthOf(d.id) * static_cast<double>(data.rules.pay) > 0.999 && town->holdings().count(d.id) > 0) buys.push_back(d.id);
        }
        for (const auto& [id, n] : on.take) take.push_back(id);
        for (const auto& [id, n] : on.give) give.push_back(id);
        filterShelf(shelves[0], sells);
        filterShelf(shelves[1], buys);
        restock(shelves[0], std::move(sells));
        restock(shelves[1], std::move(buys));
        restock(tables[0], std::move(take));
        restock(tables[1], std::move(give));

        const std::set<std::string> want = asked();
        const i64 purse = town->money() + (on.give.empty() ? 0 : town->quote(trader()->id, on).worth);
        for (Shelf* s : {&shelves[0], &shelves[1], &tables[0], &tables[1]}) {
            for (size_t i = 0; i < s->items.size(); ++i) {
                const std::string& id = s->items[i];
                const int n = laid(s->side, id), all = there(s->side, id);
                const bool drag = held.count > 0 && held.item == id && held.side == s->side && held.table == s->table;
                Tile& tile = *s->tiles[i];
                const std::string title = nameOf(id);
                const int available = (s->table ? n : all - n) - (drag ? held.count : 0);
                const std::string count = (s->table ? "x" : "") + std::to_string(available);
                const i64 cost = s->table ? priceOf(s->side, id, n) : price(s->side, id);
                tile.title->say(title, title);
                tile.stock->say(count, count);
                tile.cost->say(std::to_string(cost), std::to_string(cost));
                tile.expensive = s->side == Side::Theirs && !s->table && cost > purse;
                tile.wanted = !s->table && want.count(id) > 0;
            }
            reach(*s);
        }
        for (const Waiting& w : waiting)
            for (Air::Flight& f : air->flights)
                if (!f.to && f.thing.item == w.item) {
                    f.to = shelf(w.side, w.table).of(w.item);
                    if (!f.to) f.to = shelf(w.side, !w.table).of(w.item);
                    break;
                }
        waiting.clear();

        // The keys and the buttons are for the thing with the focus, or the last one that had it.
        if (const Tile* f = tile(ui->focused())) {
            choose(f->side, f->item);
            const auto& at = shelf(side, false).items;
            place = std::min(static_cast<size_t>(std::find(at.begin(), at.end(), item) - at.begin()), at.empty() ? 0 : at.size() - 1);
        } else if (!shelf(side, false).of(item)) {
            const Tile* n = dynamic_cast<Tile*>(start());
            n ? choose(n->side, n->item) : choose(Side::Theirs, "");
        }
        showSide();
        refreshTable(t);
        refreshCard(t);
    }

    void refreshTable(const Trader* t) {
        const Counter order = offer();
        const Exchange e = t ? town->quote(t->id, order) : Exchange{0, 0, "There is nobody to trade with"};
        const i64 b = e.balance(), left = town->money() + b;
        const std::string verb = order.empty() ? "Deal" : order.give.empty() ? "Buy" : order.take.empty() ? "Sell" : "Swap";
        setText(*deal, order.empty() || b == 0 ? verb : verb + (verb == "Swap" ? (b < 0 ? " and pay " : " and get ") : " for ") + town->coins(std::abs(b)));
        dress(*deal, deal->text().size() > 18 ? 18.0f : 23.0f, true, static_cast<bool>(e));
        if (!e) deal->style.normal.background = kTrack;
        deal->style.clickSound = uiSound(!e ? "ui_deny" : "ui_click");
        const std::string note = full ? whyFull : !e ? e.why : (verb == "Buy" ? "After purchase   " : verb == "Sell" ? "After sale   " : "After trade   ") + town->coins(left);
        after->say(note, note);
        after->color = !e || full ? color::hex(0xfbb19e, 1.0f) : muted;
        setText(*amount, std::to_string(!item.empty() && on.empty() ? 1 : laid(side, item)));
        basket->setVisible(!on.empty() && !inspecting);
        trays[0]->setVisible(!on.take.empty());
        trays[1]->setVisible(!on.give.empty());
        preview->setVisible(on.empty() && !inspecting);
        factsView->setVisible(inspecting);
        setText(*inspect, inspecting ? "Back" : "Details");
    }

    void refreshCard(const Trader* t) {
        const std::string& id = item;
        const auto* d = thing(id);
        const Stack thingOnShow{.item = id, .count = d ? 1 : 0};
        preview->thing = thingOnShow;
        preview->turner.show(shots(), id, {});
        const std::string info = d ? std::string(kindName(d->kind)) + "   \u00b7   " + kilos(d->kg) : "";
        kind->say(info, info);
        itemName->say(d ? d->name : "", d ? d->name : "");
        const std::string stored = d ? std::to_string(town->holdings().count(id)) : "";
        inStore->say(stored, stored);
        if (!inspecting || !d || !t) return;
        if (seen != id) factsView->setScroll(0.0f);
        seen = id;
        std::string text = whatItDoes(town->items(), thingOnShow);
        const auto append = [&](const std::string& value) {
            if (!value.empty()) text += (text.empty() ? "" : "\n") + value;
        };
        if (host.wantedFor) append(host.wantedFor(id));
        if (gear.tuning) {
            const auto stats = facts(town->items(), *gear.tuning, thingOnShow, gear.levels, &parts);
            auto other = gear.home ? rivals(town->items(), gear.home->pack, thingOnShow) : std::vector<Stack>{};
            std::erase_if(other, [&](const Stack& s) { return s.item == id && s.mods.empty() && s.level <= 1; });
            if (!other.empty()) append("Compared with " + fullName(town->items(), other.front()));
            for (const auto& f : compare(stats, other.empty() ? std::vector<Fact>{} : facts(town->items(), *gear.tuning, other.front(), gear.levels, &parts)))
                append(f.name + "    " + f.text + (f.other.empty() ? "" : "  /  " + f.other));
        }
        append(aboutItem(town->items(), thingOnShow));
        if (gear.home) append("With you   " + std::to_string(gear.home->pack.count(id)));
        if (const int ask = town->askPrice(t->id, id); ask > 0) append("They ask " + town->coins(ask));
        const int stacks = town->holdings().count(id);
        if (side == Side::Ours && stacks > 0) {
            append("They pay " + town->coins(town->quoteSell(t->id, id, 1).money) + (stacks > 1 ? " for the first" : ""));
            if (stacks > 1) append("and " + town->coins(town->quoteSell(t->id, id, stacks).money) + " for all " + std::to_string(stacks));
        }
        const Trader* best = nullptr;
        for (const Trader& o : town->data().traders)
            if (&o != t && town->payPrice(o.id, id) > std::max(town->payPrice(t->id, id), best ? town->payPrice(best->id, id) : 0)) best = &o;
        if (best) append(best->name + " pays " + std::to_string(town->payPrice(best->id, id)));
        setText(*details, text);
    }

    // --- Building it ---
    void makeShelf(Shelf& s, UiNode& parent, Side sd, bool table, const std::string& nothing) {
        s = {};
        s.side = sd;
        s.table = table;
        s.nothing = &label(parent, nothing, table ? 17.0f : 19.0f, kSoft);
        s.nothing->setVisible(false);
        s.view = &parent.add<UiScrollView>();
        flat(*s.view, vec4(0.0f), 0.0f);
        s.view->style.normal.accent = vec4(vec3(kCream), 0.45f);
        s.view->style.hover = s.view->style.pressed = s.view->style.focused = s.view->style.disabled = s.view->style.normal;
        s.view->setPadding(UiEdges(0.0f, 0.0f, 14.0f, 0.0f)).setHeight(sd::fill());
        s.view->wheelSpeed = kTall + kGap;
        s.grid = &s.view->add<UiNode>();
        s.grid->column().setGap(0);
    }
    UiButton& small(UiNode& parent, const std::string& text, std::function<void()> run, const std::string& id) {
        UiButton& b = button(parent, text, 19.0f);
        dress(b, 18, false);
        b.setFocusable(false); // for the mouse alone; the keys have their own
        b.setPadding(UiEdges(8.0f, 6.0f)).setId(id);
        b.onClick(std::move(run));
        return b;
    }
    void build(UiNode& parent) {
        body = &parent;
        parent.setGap(0);
        const auto strip = [](UiNode& p, float high) -> UiNode& {
            return p.add<UiNode>().row().setHeight(px(high)).setAlign(UiAlign::Center);
        };
        const auto rule = [](UiNode& p) {
            flat(p.add<UiNode>().setHeight(px(1)), kTrack, 0);
        };
        UiNode& head = strip(parent, 78);
        head.setGap(16.0f);
        name = &label(head, "", 55, paper, true);
        name->setWidth(sd::fill());
        name->wrap = false;
        label(head, "Balance", 20, muted);
        balance = &label(head, "", 26, paper, true);
        balance->wrap = false;
        traderRow = &strip(parent, 52);
        traderRow->setGap(34);
        rule(parent);
        about = &label(parent, "", 18, muted);
        about->setHeight(px(42));
        about->wrap = false;

        UiNode& row = parent.add<UiNode>();
        row.row().setGap(52).setHeight(sd::fill());
        UiNode& left = row.add<UiNode>();
        left.setWidth(sd::fill(54));
        UiNode& tabs = strip(left, 52);
        tabs.setGap(28);
        for (size_t i = 0; i < 2; ++i) {
            modes[i] = &small(tabs, i ? "Sell" : "Buy", [this, i] { browse(static_cast<Side>(i)); }, i ? "trade_sell" : "trade_buy");
            modes[i]->setPadding(UiEdges(0, 8));
            underline(*modes[i]);
        }
        filters = &left.add<UiNode>();
        filters->row().setWrap().setGap(5.0f).setPadding(UiEdges(0.0f, 3.0f));
        for (size_t i = 0; i < kGroups; ++i) {
            auto& b = small(*filters, groupNames[i], [this, i] { selectGroup(i); }, std::string("trade_filter_") + groupNames[i]);
            b.setPadding(UiEdges(7, 5));
            categories[i] = &b;
        }
        UiNode& columns = strip(left, 42);
        columns.setPadding(UiEdges(12, 0, 26, 0));
        label(columns, "Item", 18, muted).setWidth(sd::fill());
        stockHead = &label(columns, "Stock", 18, muted);
        stockHead->setAlign(TextAlign::Right).setWidth(px(74));
        label(columns, "Chits", 18, muted).setAlign(TextAlign::Right).setWidth(px(90));
        for (const Side s : {Side::Theirs, Side::Ours}) {
            UiNode& list = left.add<UiNode>();
            list.setHeight(sd::fill());
            makeShelf(shelf(s, false), list, s, false, s == Side::Theirs ? "There is nothing to buy here until after the next raid." : "You own nothing that they buy here.");
        }

        UiNode& table = row.add<UiNode>();
        mat = &table;
        table.setWidth(sd::fill(41)).setGap(9).setBlocksInput(true);
        preview = &table.add<Preview>();
        preview->setHeight(sd::fill());
        basket = &table.add<UiNode>();
        basket->setHeight(sd::fill()).setGap(4);
        UiNode& summary = strip(*basket, 36);
        label(summary, "Order", 21, paper, true).setWidth(sd::fill());
        small(summary, "Clear", [this] { wipe(); }, "trade_clear");
        for (size_t i = 0; i < 2; ++i) {
            UiNode& tray = basket->add<UiNode>();
            trays[i] = &tray;
            tray.setHeight(sd::fill());
            label(tray, i == 0 ? "Buy" : "Sell", 17, muted);
            makeShelf(tables[i], tray, static_cast<Side>(i), true, "");
        }
        factsView = &table.add<UiScrollView>();
        flat(*factsView, vec4(0), 0);
        factsView->setHeight(sd::fill()).setPadding(UiEdges(0, 0, 16, 0));
        details = &label(*factsView, "", 18, paper);
        UiNode& titleRow = strip(table, 48);
        itemName = &line(titleRow, 32, true);
        inspect = &small(titleRow, "Details", [this] { inspecting = !inspecting; }, "trade_details");
        kind = &line(table, 20);
        kind->setSize(percent(100), px(30));
        rule(table);
        UiNode& store = strip(table, 36);
        label(store, "In storage", 20, muted);
        inStore = &line(store, 21, true);
        inStore->setAlign(TextAlign::Right);
        UiNode& stepper = strip(table, 46);
        label(stepper, "Qty", 19, muted).setWidth(sd::fill());
        const auto step = [&](const char* text, int by) {
            small(stepper, text, [this, by] { move(side, item, by + (by > 0 && on.empty() ? 1 : 0)); }, std::string("trade") + text)
                .setPadding(UiEdges(1, 6)).setWidth(px(42));
        };
        step("-10", -10);
        step("-1", -1);
        amount = &label(stepper, "", 21, paper, true);
        amount->setAlign(TextAlign::Center).setWidth(px(53));
        amount->wrap = false;
        step("+1", 1);
        step("+10", 10);
        small(stepper, "Max", [this] { moveAll(side, item); }, "trade_all").setPadding(UiEdges(3, 6)).setWidth(px(48));

        deal = &button(table, "", 23);
        deal->setHeight(px(64)).setId("home_deal").setFocusable(false); // E/RB always acts on the selected row
        deal->onClick([this] { make(); });
        after = &line(table, 19);
        after->setAlign(TextAlign::Right).setSize(percent(100), px(32));
        air = &parent.add<Air>();
        hand = &parent.add<InHand>();
        hand->setVisible(false);
    }
    void showHand(vec2 mouse) {
        hand->setVisible(held.count > 0);
        for (Shelf* s : {&tables[0], &tables[1]}) // where it can go
            s->view->parent()->style.normal.borderWidth = held.count > 0 && !held.table && s->side == held.side ? 2.0f : 0.0f;
        if (held.count <= 0) return;
        hand->show(town->items(), {.item = held.item, .count = held.count});
        const vec2 at = body->rect().pos + (mouse - body->screenRect().pos) / std::max(body->screenScale(), 1e-3f) - body->rect().pos;
        hand->anchorTo(anchor::TopLeft, at - vec2(50.0f, 50.0f));
    }
};

void TradePage::build(UiContext& ui, UiNode& body, Town& town, const TradeGear& gear, Host host) {
    m = std::make_shared<Impl>();
    m->ui = &ui;
    m->town = &town;
    m->gear = gear;
    m->host = std::move(host);
    parseGunMods(m->parts, assets::readText("data/gun_mods.json").value_or(std::string()));
    m->build(body);
}
void TradePage::show(bool shown) {
    if (!m) return;
    m->shown = shown;
    m->inspecting = false;
    m->on = {};
    m->held = {};
    m->full = false;
    m->air->flights.clear();
    m->waiting.clear();
}
void TradePage::refresh() { m->refresh(); }
UiNode* TradePage::start() { return m->start(); }
std::string TradePage::trader() const { return m && m->trader() ? m->trader()->id : std::string(); }
const Counter& TradePage::counter() const { return m->on; }
std::string TradePage::ours() const { return m && m->side == Impl::Side::Ours ? m->item : std::string(); }
void TradePage::turnTo(const std::string& trader) {
    const auto& all = m->town->data().traders;
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].id == trader) m->chooseTrader(i);
}

void TradePage::update(Input& in, float dt, bool ready) {
    Impl& i = *m;
    const auto took = [&](Key k, GamepadButton b) {
        const bool now = in.pressed(k) || in.pressed(b);
        in.consumePress(k);
        in.consumePress(b);
        if (now && ready) i.ui->setFocusVisible(true);
        return now && ready;
    };
    // Keep the preview and the quick trade on the last shelf row the mouse visited.
    if (ready && !i.ui->focusVisible() && !i.ui->captured() && in.mouseDelta() != vec2(0.0f))
        if (Impl::Tile* t = i.tile(i.ui->hovered()); t && !t->table) i.ui->setFocus(t);
    // With the mouse the keys are for what it is on, which is also what the card shows.
    if (ready && !i.ui->focusVisible() && (in.pressed(SDL_SCANCODE_F) || in.pressed(SDL_SCANCODE_R)))
        if (Impl::Tile* t = i.tile(i.ui->hovered()); t && !t->item.empty()) i.ui->setFocus(t), i.choose(t->side, t->item);
    if (took(SDL_SCANCODE_X, SDL_GAMEPAD_BUTTON_WEST) && i.trader()) {
        const auto& all = i.town->data().traders;
        i.chooseTrader(static_cast<size_t>(i.trader() - all.data() + 1) % all.size());
    }
    if (took(SDL_SCANCODE_C, SDL_GAMEPAD_BUTTON_LEFT_STICK)) i.nextGroup();
    if (took(SDL_SCANCODE_F, SDL_GAMEPAD_BUTTON_NORTH)) {
        const Impl::Tile* t = i.tile(i.ui->focused());
        if (t && t->table) i.move(i.side, i.item, -i.laid(i.side, i.item));
        else i.moveAll(i.side, i.item);
    }
    if (took(SDL_SCANCODE_R, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) i.move(i.side, i.item, -1);
    if (took(SDL_SCANCODE_E, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) i.make();
    if (ready && in.rawPressed(MouseButton::Right))
        if (const Impl::Tile* t = i.tile(i.ui->hovered()); t && !t->item.empty()) {
            const std::string item = t->item; // its tile may show another one after this
            const auto side = t->side;
            i.choose(side, item);
            if (t->table) i.move(side, item, -i.laid(side, item));
            else i.moveAll(side, item);
        }
    if (i.held.count > 0 && !i.ui->captured()) i.held = {}; // the window lost the mouse
    i.showHand(in.mousePosition());
    if (took(SDL_SCANCODE_D, SDL_GAMEPAD_BUTTON_RIGHT_STICK)) i.inspecting = !i.inspecting;
    if (i.preview->visible()) {
        i.preview->turner.turn(cardTurn(in, dt));
        i.preview->turner.update(dt);
    }
}

std::string TradePage::hints(bool pad) const {
    return pad ? "Left/right  buy/sell    LS  filter    A  add    Y  all    LB  remove    RB  trade    X  trader    RS  details"
               : "Left/right  buy/sell    C  filter    Enter  add    F  all    R  remove    E  trade    X  trader    D  details";
}

} // namespace wl
