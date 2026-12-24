#include "TradePage.h"
#include "Fittings.h"
#include "UiSounds.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace wl {

namespace {
constexpr float kSpace = 16.0f, kInset = 18.0f, kTray = 10.0f; // units
constexpr float kLeast = 112.0f, kTall = 122.0f;               // of a tile on a shelf: at least that wide
constexpr float kTable = 384.0f, kOnTable = 104.0f;
constexpr float kLow = 760.0f;                                  // a page lower than that has less of everything
constexpr float kFlight = 0.22f;                                // s, from a shelf to the table

bool under(const UiNode* n, const UiNode* parent) {
    for (; n; n = n->parent())
        if (n == parent) return true;
    return false;
}
} // namespace

struct TradePage::Impl {
    // Theirs is what the trader has or wants for it; Ours is yours.
    enum class Side { Theirs, Ours };

    // A thing on a shelf or on the table.
    struct Tile : SlotBox {
        Impl* m;
        Side side;
        bool table;
        std::string item;
        vec2 from{0.0f};
        bool dragging = false;
        Tile(Impl& owner, Side s, bool onTable) : SlotBox(vec2(kLeast, onTable ? kOnTable : kTall)), m(&owner), side(s), table(onTable) { quiet(); }
        const char* typeName() const override { return table ? "table_slot" : "trade_slot"; }
        void activate(UiContext&) override { m->press(*this); }
        // Up and down never lead to another shelf, but on to whatever is above and below them all.
        bool navigate(UiContext& ctx, int, int dy) override {
            if (dy == 0 || table) return false;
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
    // The price of all of it, as a pile of tokens on the side that pays.
    struct Balance : UiNode {
        i64 chits = 0; // less than 0: you pay
        const char* typeName() const override { return "balance"; }
        float value() const override { return static_cast<float>(chits); }
        void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
            const float s = p.scale;
            list.rect(p.rect.pos, p.rect.size, {0.0f, 0.0f, 0.0f, 0.42f * p.opacity}, 6.0f * s, 1.5f * s, {vec3(kSoft), 0.22f * p.opacity});
            if (chits != 0) drawChits(list, {p.rect.pos.x + 52.0f * s, p.rect.max().y - 12.0f * s}, std::abs(chits), s, p.opacity);
        }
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
    UiNode *top = nullptr, *traderRow = nullptr, *emblem = nullptr, *mat = nullptr;
    Picture* scene = nullptr;
    Title* name = nullptr;
    UiLabel *about = nullptr, *theirHead = nullptr, *total[2]{}, *says = nullptr, *after = nullptr, *amount = nullptr, *amountOf = nullptr, *why = nullptr;
    UiNode *stepper = nullptr, *clear = nullptr;
    Balance* balance = nullptr;
    UiButton* deal = nullptr;
    bool dealOff = false;
    ItemCard card;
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
        const Counter was = on;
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
    void chooseTrader(size_t i) {
        const auto& all = town->data().traders;
        if (i >= all.size() || &all[i] == trader()) return;
        uiCue("ui_click");
        const bool page = under(ui->focused(), body);
        who = all[i].id;
        on = {};
        held = {};
        air->flights.clear();
        waiting.clear();
        item.clear();
        place = 0;
        side = Side::Theirs;
        full = false;
        for (Shelf& s : shelves) s.view->setScroll(0.0f);
        refresh();
        if (page) host.focus(start());
    }

    // --- What it shows ---
    Tile* tile(UiNode* n) const {
        Tile* t = dynamic_cast<Tile*>(n);
        return t && t->m == this && t->visible() ? t : nullptr;
    }
    // What the card is about: the thing under the mouse when that is what is used, or else the one that is chosen.
    Tile* current() const {
        if (!ui->focusVisible())
            if (Tile* t = tile(ui->hovered())) return t;
        return tile(ui->focused());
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
    bool isGun(const std::string& id) const {
        const ItemDef* d = thing(id);
        return d && d->kind == ItemKind::Gun;
    }
    // As many to a row as fit, and the whole row used.
    void widths(Shelf& s, float high) {
        const float room = s.view->rect().size.x - s.view->layout.padding.size().x;
        if (room < kLeast) return;
        const int n = std::max(static_cast<int>((room + kGap) / ((s.table ? 96.0f : kLeast) + kGap)), 1);
        const float wide = std::floor((room - kGap * static_cast<float>(n - 1)) / static_cast<float>(n) - 0.01f);
        const int guns = (n + 1) / 2; // they are longer, and leave no hole in a row of three
        const float longer = std::floor((room - kGap * static_cast<float>(guns - 1)) / static_cast<float>(guns) - 0.01f);
        for (size_t i = 0; i < s.items.size(); ++i) s.tiles[i]->setSize(px(isGun(s.items[i]) ? longer : wide), px(high));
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
                SignButton& b = traderRow->add<SignButton>();
                b.focusRing = false;
                b.setFocusable(false); // X goes round them
                b.onClick([this, i] { chooseTrader(i); });
                traders.push_back(&b);
            }
            UiButton& b = *traders[i];
            b.setVisible(i < data.traders.size());
            if (i >= data.traders.size()) continue;
            setText(b, data.traders[i].name);
            static_cast<SignButton&>(b).setSign(data.traders[i].id);
            &data.traders[i] == t ? ceramicLook(b.style) : darkLook(b.style);
            b.style.fontSize = 20.0f;
            b.style.bold = true;
            b.setPadding(UiEdges(static_cast<SignButton&>(b).icon ? 46.0f : 16.0f, 8.0f, 16.0f, 8.0f));
        }
        setText(*name, t ? t->name : "");
        setText(*about, t ? t->about : "");
        if (const std::string id = t ? t->id : ""; id != pictured) {
            pictured = id;
            scene->image = art("scenes/trader_" + id + ".jpg");
            setRoundel(*emblem, id);
        }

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
        restock(shelves[0], std::move(sells));
        restock(shelves[1], std::move(buys));
        restock(tables[0], std::move(take));
        restock(tables[1], std::move(give));

        const bool low = body->rect().size.y > 0.0f && body->rect().size.y < kLow;
        top->setHeight(px(low ? 96.0f : 128.0f));
        card.setHigh(low ? ItemCard::kLow : ItemCard::kHigh);
        const std::set<std::string> want = asked();
        const i64 purse = town->money() + (on.give.empty() ? 0 : town->quote(trader()->id, on).worth);
        for (Shelf* s : {&shelves[0], &shelves[1], &tables[0], &tables[1]}) {
            widths(*s, s->table ? (low ? 88.0f : kOnTable) : kTall);
            for (size_t i = 0; i < s->items.size(); ++i) {
                const std::string& id = s->items[i];
                const int n = laid(s->side, id), all = there(s->side, id);
                const bool drag = held.count > 0 && held.item == id && held.side == s->side && held.table == s->table;
                Tile& tile = *s->tiles[i];
                tile.show(items, {.item = id, .count = s->table ? n : all}, (s->table ? 0 : n) + (drag ? held.count : 0));
                const i64 cost = s->table ? priceOf(s->side, id, n) : price(s->side, id);
                tile.setPrice(std::to_string(cost), s->side == Side::Theirs && !s->table && cost > purse);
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
        refreshTable(t);
        refreshCard(t);
    }
    std::string pictured;

    void refreshTable(const Trader* t) {
        const Exchange e = t ? town->quote(t->id, on) : Exchange{0, 0, "There is nobody to trade with"};
        setText(*total[0], on.take.empty() ? "" : std::to_string(e.price));
        setText(*total[1], on.give.empty() ? "" : std::to_string(e.worth));
        const i64 b = e.balance();
        balance->chits = b;
        setText(*says, on.empty() ? "Nothing on the table" : b < 0 ? "You pay " + town->coins(-b) : b > 0 ? "You get " + town->coins(b) : "An even swap");
        const i64 left = town->money() + b;
        setText(*after, on.empty() ? "You have " + town->coins(town->money()) : left >= 0 ? "Then you have " + town->coins(left) : "You have only " + town->coins(town->money()));
        after->setColor(left < 0 ? color::hex(0xe59a94, 1.0f) : kSoft);
        const std::string verb = on.give.empty() && !on.take.empty() ? "Buy" : on.take.empty() && !on.give.empty() ? "Sell" : on.empty() ? "Deal" : "Swap";
        setText(*deal, on.empty() || b == 0 ? verb : verb + (verb == "Swap" ? (b < 0 ? " and pay " : " and get ") : " for ") + town->coins(std::abs(b)));
        const bool off = !e;
        if (off != dealOff || !dressed) {
            dealOff = off;
            dressed = true;
            off ? buttonLook(deal->style) : ceramicLook(deal->style);
            deal->style.bold = true;
            deal->style.clickSound = uiSound(off ? "ui_deny" : "ui_click");
        }
        deal->style.fontSize = deal->text().size() > 18 ? 18.0f : 22.0f;
        setText(*why, full ? whyFull : on.empty() ? "" : e.why);
        clear->opacity = on.empty() ? 0.0f : 1.0f;
        stepper->opacity = item.empty() ? 0.0f : 1.0f;
        setText(*amountOf, item.empty() ? "" : side == Side::Theirs ? "Take" : "Give");
        setText(*amount, std::to_string(laid(side, item)));
    }
    bool dressed = false;

    void refreshCard(const Trader* t) {
        const Tile* at = current();
        const std::string id = at ? at->item : item;
        const Side from = at ? at->side : side;
        CardFacts c;
        if (t && !id.empty()) {
            c.thing = {.item = id, .count = 1};
            const ItemDef* d = thing(id);
            const int stack = d ? d->stack : 1;
            if (from == Side::Theirs || town->stock(t->id, id) > 0) c.counts.push_back({"On their shelf", town->stock(t->id, id), 0});
            c.counts.push_back({"In your storage", town->holdings().count(id), stack});
            if (gear.home) {
                c.rivals = rivals(town->items(), gear.home->pack, c.thing);
                std::erase_if(c.rivals, [&](const Stack& s) { return s.item == id && s.mods.empty() && s.level <= 1; }); // the same says nothing
                c.counts.push_back({"With you", gear.home->pack.count(id), stack});
            }
            if (const int ask = town->askPrice(t->id, id); ask > 0) c.worth.push_back("They ask " + town->coins(ask) + (stack > 1 ? " for each" : ""));
            const int stacks = town->holdings().count(id);
            if (const i64 pay = town->quoteSell(t->id, id, 1).money; from == Side::Ours && stacks > 0) {
                c.worth.push_back("They pay " + town->coins(pay) + (stacks > 1 ? " for the first" : ""));
                if (stacks > 1) c.worth.push_back("and " + town->coins(town->quoteSell(t->id, id, stacks).money) + " for all " + std::to_string(stacks));
            }
            const Trader* best = nullptr; // somebody who gives more
            for (const Trader& o : town->data().traders)
                if (&o != t && town->payPrice(o.id, id) > std::max(town->payPrice(t->id, id), best ? town->payPrice(best->id, id) : 0)) best = &o;
            if (best) c.worth.push_back(best->name + (town->payPrice(t->id, id) > 0 ? " pays more: " : " would pay ") + std::to_string(town->payPrice(best->id, id)));
            if (host.wantedFor) c.need = host.wantedFor(id);
        }
        card.show(c);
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
        s.grid->row().setWrap().setGap(kGap);
    }
    UiButton& small(UiNode& parent, const std::string& text, std::function<void()> run, const std::string& id) {
        UiButton& b = button(parent, text, 19.0f);
        b.setFocusable(false); // for the mouse alone; the keys have their own
        b.setPadding(UiEdges(8.0f, 6.0f)).setId(id);
        b.onClick(std::move(run));
        return b;
    }
    void build(UiNode& parent) {
        body = &parent;
        // Who you stand in front of.
        UiPanel& head = parent.add<UiPanel>();
        top = &head;
        flat(head, color::hex(0x1b2226, 1.0f), 6.0f);
        head.row().setAlign(UiAlign::Center).setGap(18.0f).setPadding(UiEdges(24.0f, 10.0f));
        scene = &backdrop(head, "", {0.5f, 0.5f}, 6.0f);
        shade(head, 0.92f, true, 6.0f);
        frame(head);
        emblem = &roundel(head, "", 72.0f);
        UiNode& words = head.add<UiNode>();
        words.setWidth(sd::fill()).setGap(0.0f);
        name = &title(words, "", 36.0f, kCream);
        about = &label(words, "", 19.0f, kCream);
        traderRow = &head.add<UiNode>();
        traderRow->row().setGap(10.0f).setAlign(UiAlign::Center);

        UiNode& row = parent.add<Coupled>();
        row.row().setGap(kSpace).setHeight(sd::fill());
        const auto side = [&](Side s, const char* icon, const char* text, const char* nothing) {
            UiPanel& p = row.add<UiPanel>();
            p.setPadding(UiEdges(kInset, 14.0f)).setGap(10.0f).setWidth(sd::fill());
            panelLook(p);
            section(p, icon, text);
            makeShelf(shelf(s, false), p, s, false, nothing);
        };
        side(Side::Theirs, "goods", "On their shelves", "There is nothing to buy here until after the next raid.");

        // The table, with a mat on it.
        UiPanel& table = row.add<UiPanel>();
        mat = &table;
        table.setPadding(UiEdges(kInset, 14.0f)).setGap(8.0f).setWidth(px(kTable));
        panelLook(table);
        struct Mat : UiNode {
            TextureRef image = art("bench.png"), glow = art("glow.png");
            Mat() {
                layout.absolute = true;
                setSize(percent(100), percent(100)).setBlocksInput(false);
            }
            void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
                const float s = p.scale;
                const UiRect in{p.rect.pos - vec2(4.0f * s), p.rect.size + vec2(8.0f * s)};
                list.pushClip(in.pos, in.size);
                tiled(list, image, in, s, {1.0f, 1.0f, 1.0f, p.opacity}, vec2(0.0f));
                if (glow) list.image(glow.get(), in.pos - 0.2f * in.size, 1.4f * in.size, {0.80f, 0.90f, 0.96f, 0.10f * p.opacity}); // the lamp over it
                list.popClip();
            }
        };
        table.add<Mat>();
        const auto tray = [&](Side s, const char* text, const char* nothing) {
            UiNode& line = table.add<UiNode>();
            line.row().setAlign(UiAlign::Center).setGap(8.0f);
            label(line, text, 20.0f, kCream, true).setWidth(sd::fill());
            picture(line, sign("chits"), vec2(18.0f), kSoft);
            total[static_cast<size_t>(s)] = &label(line, "", 20.0f, kCream, true);
            total[static_cast<size_t>(s)]->wrap = false;
            UiNode& box = table.add<UiNode>();
            box.setPadding(UiEdges(kTray, kTray, 0.0f, kTray)).setHeight(sd::fill());
            wellLook(box);
            box.style.normal.background.a = 0.55f;
            makeShelf(shelf(s, true), box, s, true, nothing);
        };
        tray(Side::Theirs, "You take", "Put here what you want.");
        tray(Side::Ours, "You give", "And here what you give for it.");

        balance = &table.add<Balance>();
        balance->setPadding(UiEdges(104.0f, 9.0f, 12.0f, 9.0f)).setGap(0.0f);
        says = &label(*balance, "", 23.0f, kCream, true);
        after = &label(*balance, "", 16.0f, kSoft);
        for (UiLabel* l : {says, after}) l->wrap = false;

        stepper = &table.add<UiNode>();
        stepper->row().setAlign(UiAlign::Center).setGap(5.0f);
        amountOf = &label(*stepper, "", 17.0f, kSoft);
        amountOf->setWidth(px(42.0f));
        amountOf->wrap = false;
        const auto step = [&](const char* text, int by) { small(*stepper, text, [this, by] { move(this->side, item, by); }, std::string("trade") + text).setPadding(UiEdges(2.0f, 6.0f)).setWidth(px(42.0f)); };
        step("-10", -10);
        step("-1", -1);
        amount = &label(*stepper, "", 23.0f, kCream, true);
        amount->setAlign(TextAlign::Center).setWidth(sd::fill());
        amount->wrap = false;
        step("+1", 1);
        step("+10", 10);
        small(*stepper, "All", [this] { moveAll(this->side, item); }, "trade_all").setPadding(UiEdges(4.0f, 6.0f)).setWidth(px(46.0f));

        UiNode& last = table.add<UiNode>();
        last.row().setGap(8.0f);
        clear = &small(last, "Clear", [this] { wipe(); }, "trade_clear");
        clear->setWidth(px(74.0f));
        deal = &button(last, "", 22.0f);
        deal->setWidth(sd::fill()).setId("home_deal");
        deal->onClick([this] { make(); });
        why = &label(table, "", 17.0f, kSoft);
        why->setHeight(px(22.0f));
        why->wrap = false;

        side(Side::Ours, "chits", "Yours, that they buy", "You own nothing that they buy here.");

        card.build(parent, ItemCard::Shape::Strip, town->items(), gear.tuning);
        card.useParts(&parts, gear.levels);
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
    // With the mouse the keys are for what it is on, which is also what the card shows.
    if (ready && !i.ui->focusVisible() && (in.pressed(SDL_SCANCODE_F) || in.pressed(SDL_SCANCODE_R)))
        if (Impl::Tile* t = i.tile(i.ui->hovered()); t && !t->item.empty()) i.ui->setFocus(t), i.choose(t->side, t->item);
    if (took(SDL_SCANCODE_X, SDL_GAMEPAD_BUTTON_WEST) && i.trader()) {
        const auto& all = i.town->data().traders;
        i.chooseTrader(static_cast<size_t>(i.trader() - all.data() + 1) % all.size());
    }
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
    i.card.update(dt, cardTurn(in, dt));
}

std::string TradePage::hints(bool pad) const {
    const Impl::Tile* t = m->tile(m->ui->focused());
    const std::string next = "     X  next trader";
    if (t && t->table) return (pad ? "A  take one off     Y  all of it     RB  make the deal" : "Enter or click  take one off     F or right click  all of it     E  make the deal") + next;
    return (pad ? "A  put one on the table     Y  all     LB  one back     RB  make the deal" : "Enter or click  put one on the table     F or right click  all     R  one back     E  make the deal") + next;
}

} // namespace wl
