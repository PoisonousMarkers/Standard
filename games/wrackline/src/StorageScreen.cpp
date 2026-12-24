#include "StorageScreen.h"
#include "Fittings.h"
#include "UiSounds.h"
#include <algorithm>
#include <array>
#include <utility>

namespace wl {

namespace {
constexpr float kSide = 36.0f, kEdge = 24.0f, kInset = 20.0f, kBetween = 12.0f; // units
// A little narrower than in the pack, so that five columns of storage fit beside the rest on every screen.
const vec2 kPlace(112.0f, 100.0f);
// Inside another screen there is less height. Where there is width instead, what you know of a thing goes beside
// the kit; else the kit's slots are lower.
constexpr float kLow = 860.0f, kWide = 2000.0f, kLowSlot = 88.0f;
constexpr int kPackColumns = 5, kPackRows = 5, kKitColumns = 3; // a pack with more rows than that scrolls
constexpr float kMessageTime = 4.0f; // s
constexpr size_t kFacts = 10, kRivals = 2;
constexpr int kNew = -1; // the free slot at the end of the list

float wide(int columns) { return static_cast<float>(columns) * (kPlace.x + kGap) - kGap; }
float high(int rows) { return static_cast<float>(rows) * (kPlace.y + kGap) - kGap; }
bool under(const UiNode* n, const UiNode* parent) {
    for (; n; n = n->parent())
        if (n == parent) return true;
    return false;
}
// "Halyard" for the Halyard rifle, "Open sight" for the Open sight, Halyard.
std::string nameOnly(const LootData& data, const Stack& s) { // of a part: without its gun
    const auto* d = data.find(s.item);
    return d ? d->name.substr(0, d->name.find(',')) : s.item;
}
// "Halyard, Gaff and Keelson"
std::string gunsOf(const LootData& data, const ItemDef& part) {
    std::string all;
    for (size_t i = 0; i < part.guns.size(); ++i) {
        const auto* gun = data.find(part.guns[i]);
        all += (i == 0 ? "" : i + 1 == part.guns.size() ? " and " : ", ") + (gun ? gun->name.substr(0, gun->name.find(' ')) : part.guns[i]);
    }
    return all;
}
std::string shortName(const LootData& data, const Stack& s) {
    const auto* d = data.find(s.item);
    if (!d) return s.item;
    const std::string name = d->name.substr(0, d->name.find(','));
    if (d->kind != ItemKind::Gun && name.size() <= 11) return name;
    return name.substr(0, name.find(' ')) + (d->family.empty() ? "" : " " + std::to_string(d->tier)) // "Long 2"
           + (s.level > 1 ? std::string(" ") + levelName(s.level) : "");
}
} // namespace

struct StorageScreen::Impl {
    // One slot. It passes what the mouse and the keys do to it on.
    struct SlotNode : SlotBox {
        Impl* m;
        Slot slot;
        vec2 from{0.0f};
        bool dragging = false;

        SlotNode(Impl& owner, Slot s) : SlotBox(kPlace), m(&owner), slot(s) {}
        const char* typeName() const override { return "storage_slot"; }
        void activate(UiContext&) override { m->press(slot); }
        // Up and down stay in their own panel: the next thing below the pouch would be a row of the storage.
        bool navigate(UiContext& ctx, int, int dy) override {
            if (dy == 0) return false;
            ctx.navigate(0, dy);
            if (m->panelOf(ctx.focused()) != m->panelOf(this)) ctx.setFocus(this);
            return true;
        }
        void pointerDown(UiContext&, vec2 pixel) override {
            from = pixel;
            dragging = false;
        }
        void pointerDrag(UiContext& ctx, vec2 pixel) override {
            if (dragging || m->held.count > 0 || glm::length(pixel - from) < kDragStart * ctx.scale()) return;
            dragging = true;
            m->pick(slot, false);
        }
        void pointerUp(UiContext& ctx, vec2 pixel, bool inside) override {
            if (!m->open) return;
            if (!std::exchange(dragging, false)) {
                if (inside) m->press(slot);
                return;
            }
            if (m->held.count > 0 && !m->isLeft()) m->letGo(ctx.hitTest(pixel));
            m->held = {}; // what did not fit stays where it was
        }
    };
    // The storage. Anywhere between its slots is the storage too.
    struct List : UiScrollView {
        Impl* m;
        explicit List(Impl& owner) : m(&owner) {}
        void pointerUp(UiContext&, vec2, bool inside) override {
            if (inside && m->open && m->held.count > 0) m->put({Where::Storage, kNew});
        }
    };
    // All of the screen. A click beside the panels puts back what you hold.
    struct Page : UiNode {
        Impl* m;
        explicit Page(Impl& owner) : m(&owner) {}
        const char* typeName() const override { return "storage_page"; }
        void pointerUp(UiContext&, vec2, bool) override { m->held = {}; }
    };
    struct Held { // still in its slot until it is put somewhere
        Slot from;
        std::string item;
        int count = 0;
        friend bool operator==(const Held&, const Held&) = default;
    };

    StorageScreen* screen = nullptr;
    UiContext* ui = nullptr;
    Home* home = nullptr;
    const Tuning* tuning = nullptr;
    const GunLevels* levels = nullptr;
    Purposes purposes;
    GunModCatalog parts; // what they do, for the numbers of a gun
    bool open = false;
    bool wait = false; // for the key that opened the screen to come up
    bool tabWas = false;
    bool pad = false;
    Held held;
    Shelf shelf = Shelf::All;
    Order order = Order::Kind;
    std::string message;
    float messageLeft = 0.0f;

    Page* page = nullptr;
    vec2 edge{0.0f};
    UiNode *main = nullptr, *middleRow = nullptr, *kitColumn = nullptr;
    UiScrollView* details = nullptr;
    UiNode *leftPanel = nullptr, *middlePanel = nullptr, *rightPanel = nullptr;
    List* list = nullptr;
    UiScrollView* packView = nullptr;
    UiNode *listGrid = nullptr, *kitGrid = nullptr, *packGrid = nullptr, *pouchGrid = nullptr, *table = nullptr;
    std::vector<SlotNode*> listSlots, kitSlots, packSlots, pouchSlots;
    std::vector<UiButton*> tabs;
    std::array<bool, static_cast<size_t>(Shelf::End)> shelfOn{};
    UiButton *orderButton = nullptr, *againButton = nullptr;
    UiNode* corner = nullptr;
    UiLabel* pouchLine = nullptr;
    GunSheet sheet;      // the parts of a gun
    Slot sheetGun;       // of this one,
    std::string sheetItem; // and what it was when it was opened
    UiLabel *stored = nullptr, *kitKg = nullptr, *packKg = nullptr, *loadLine = nullptr;
    ItemPlate plate;
    UiLabel *itemLine = nullptr, *whatLine = nullptr, *haveLine = nullptr, *useText = nullptr, *nowLine = nullptr;
    UiLabel *messageLine = nullptr;
    UiNode *hints = nullptr, *figure = nullptr; // you, in the room that is left under the pack
    struct Row {
        UiNode* line;
        UiLabel* cells[2 + kRivals];
    };
    std::vector<Row> rows; // the first is the head
    Bar* bar = nullptr;
    UiNode* hand = nullptr;
    UiLabel* handText = nullptr;

    // What the list was made from. With hundreds of stacks it is only made again when one of them changed.
    std::vector<Stack> seen;
    Held seenHeld;
    size_t shownSlots = 0;
    Slot shownFrom; // what the details are of
    std::string shownItem;
    bool stale = true;

    bool isLeft() const { return screen->left && screen->left(); }
    const UiNode* panelOf(const UiNode* n) const {
        for (const UiNode* p : {leftPanel, middlePanel, rightPanel, sheet.visible() ? &sheet.panel() : nullptr})
            if (under(n, p)) return p;
        return nullptr;
    }

    // --- What can be done ---
    void say(const std::string& text) {
        message = text;
        messageLeft = kMessageTime;
    }
    void refuse(const std::string& why) {
        uiCue("ui_deny");
        say(why);
    }
    // Home says in `notice` what there is to say; update() shows it. `item`: what is moved, for its sound; empty: several.
    template <typename F> void act(F&& f, const std::string& item = {}) {
        const std::vector<Stack> before = home->storage.slots;
        const Things with = home->pack.all();
        const auto loose = [&] { return home->storage.count(item) + home->pack.count(item); }; // a part that is fitted is not
        const int had = loose();
        f();
        const bool moved = before != home->storage.slots || with != home->pack.all();
        if (moved) uiMoved(home->data(), item, loose() < had);
        else if (!home->notice.empty()) uiCue("ui_deny");
        if (screen->changed && moved) {
            const auto changed = screen->changed;
            changed();
        }
    }
    void pick(const Slot& s, bool half) {
        const Stack stack = home->at(s);
        held = {};
        if (!stack.empty()) held = {s, stack.item, half ? (stack.count + 1) / 2 : stack.count};
    }
    void put(const Slot& to) {
        if (to == held.from) {
            held = {};
            return;
        }
        int n = 0;
        act([&] { n = home->move(held.from, to, held.count); }, held.item);
        // All of the storage is one place. Only a part put on a gun does something there.
        if (n == 0 && to.where == Where::Storage && held.from.where == Where::Storage) held = {};
        if (n > 0 && to.where == Where::Storage) hidden(held.item);
        if (n > 0) held.count -= n; // the rest stays in the hand
        if (held.count <= 0) held = {};
    }
    // Somewhere in a panel is good enough.
    void letGo(UiNode* at) {
        if (sheet.visible() && sheet.owns(at)) sheetTakes();
        else if (const auto* to = dynamic_cast<SlotNode*>(at)) put(to->slot);
        else if (under(at, leftPanel)) put({Where::Storage, kNew});
        else if (under(at, middlePanel) && held.from.where != Where::Kit) act([&] { home->moveAny(held.from, Where::Kit, held.count); }, held.item);
        else if (under(at, rightPanel) && held.from.where != Where::Pack) act([&] { home->moveAny(held.from, Where::Pack, held.count); }, held.item);
    }
    // It went where the list does not show it.
    void hidden(const std::string& item) {
        const auto* d = home->data().find(item);
        if (d && home->notice.empty() && !onShelf(shelf, d->kind)) say("In the storage: " + d->name);
    }
    void press(const Slot& s) {
        if (!open) return;
        if (held.count > 0) return put(s);
        pick(s, false);
        if (held.count > 0) uiCue("ui_click"); // in the hand
    }
    // --- The parts of a gun ---
    static int keyOf(const Slot& s) { return static_cast<int>(s.where) * 100000 + s.index; }
    const ItemDef* gunAt(const Slot& s) const {
        const auto* d = home->data().find(home->at(s).item);
        return d && d->kind == ItemKind::Gun && weaponOf(d->id) >= 0 ? d : nullptr;
    }
    // The two you take along, and the one that was asked for if it lies somewhere else.
    std::vector<SheetGun> sheetGuns() {
        std::vector<SheetGun> out;
        const auto add = [&](const Slot& s) {
            const ItemDef* d = gunAt(s);
            if (!d) return;
            const Stack g = home->at(s);
            out.push_back({keyOf(s), weaponOf(d->id), std::max(g.level, 1), g.mods, g.free > 0 ? "The free kit's gun keeps its own parts" : ""});
        };
        for (int i = Pack::kGuns; i < Pack::kTool; ++i) add({Where::Kit, i});
        if (sheetGun.where != Where::Kit && home->at(sheetGun).item == sheetItem) add(sheetGun);
        return out;
    }
    void openParts(const Slot& s) {
        const ItemDef* d = gunAt(s);
        if (!d) return;
        held = {};
        sheetGun = s;
        sheetItem = d->id;
        rightPanel->setVisible(false);
        sheet.show(keyOf(s));
        if (UiNode* first = sheet.panel().find(std::string("sheet/place/barrel"))) ui->setFocus(first);
    }
    void closeParts() {
        if (!sheet.visible()) return;
        const int key = sheet.key();
        sheet.hide();
        rightPanel->setVisible(true);
        for (const auto* slots : {&kitSlots, &listSlots, &packSlots})
            for (SlotNode* n : *slots)
                if (n->visible() && keyOf(n->slot) == key) return ui->setFocus(n);
    }
    void sheetTakes() {
        const std::string part = std::exchange(held, {}).item;
        const auto* d = home->data().find(part);
        if (d && d->kind == ItemKind::Mod) sheet.choose(part);
        else refuse("That is not a part of a gun");
    }
    FitAnswer fitOn(int key, GunSlot place, const std::string& part, std::string* why) {
        const Slot gun{static_cast<Where>(key / 100000), key % 100000};
        if (!home->fitOn(gun, slotName(place), part, why)) return FitAnswer::Refused;
        stale = true;
        if (screen->changed) {
            const auto changed = screen->changed;
            changed();
        }
        return FitAnswer::Done;
    }
    void half(const Slot& s) {
        if (held.count == 0 && gunAt(s)) return openParts(s);
        if (held.count > 0) held.count = (held.count + 1) / 2;
        else pick(s, true);
    }
    void send() {
        const Held h = std::exchange(held, {});
        int n = 0;
        act([&] { n = home->send(h.from, h.count); }, h.item);
        if (n > 0 && h.from.where != Where::Storage) hidden(h.item);
    }
    void strip(const Slot& s) {
        const Stack gun = home->at(s);
        const auto* d = home->data().find(gun.item);
        if (!d || d->kind != ItemKind::Gun) return refuse("Only guns have parts to take off");
        if (gun.mods.empty() && gun.rounds == 0) return refuse("It has only its standard parts");
        held = {};
        act([&] { home->strip(s); });
    }
    void choose(Shelf s) {
        if (std::exchange(shelf, s) == s) return;
        uiCue("ui_click");
        stale = true;
        list->setScroll(0.0f);
        const bool inList = under(ui->focused(), list);
        refreshList();
        if (inList) ui->setFocus(listSlots.front());
    }
    void nextOrder() {
        order = static_cast<Order>((static_cast<int>(order) + 1) % static_cast<int>(Order::End));
        stale = true;
        list->setScroll(0.0f);
    }
    // Whatever was in the hand may be somewhere else after these.
    template <typename F> void all(F&& f) {
        held = {};
        act(f);
    }
    bool back() {
        if (held.count > 0) {
            held = {};
            return true;
        }
        if (sheet.visible()) {
            closeParts();
            return true;
        }
        return leave();
    }
    bool leave() {
        if (!screen->closed) return false; // whoever holds this screen decides
        const auto closed = screen->closed;
        shut();
        closed();
        return true;
    }
    void shut() {
        held = {};
        closeParts();
        open = false;
        if (under(ui->focused(), page)) ui->setFocus(nullptr); // so Enter and the pad are the game's again
        page->hide(UiTransition::None);
        hand->setVisible(false);
    }

    // The slot the keys work on: the one with the focus, or under the mouse when that is what is used.
    SlotNode* current() const {
        SlotNode* focus = dynamic_cast<SlotNode*>(ui->focused());
        if (focus && focus->m != this) focus = nullptr;
        if (ui->focusVisible()) return focus;
        SlotNode* mouse = dynamic_cast<SlotNode*>(ui->hovered());
        return mouse && mouse->m == this ? mouse : focus;
    }

    // --- What it shows ---
    void fit(UiNode& grid, std::vector<SlotNode*>& slots, Where w, size_t want) {
        while (slots.size() < want) slots.push_back(&grid.add<SlotNode>(*this, Slot{w, static_cast<int>(slots.size())}));
        for (size_t i = 0; i < slots.size(); ++i) slots[i]->setVisible(i < want);
    }
    void refreshList() {
        const Store& s = home->storage;
        const bool changed = stale || s.slots != seen;
        if (!changed && held == seenHeld) return;
        const LootData& data = home->data();
        if (changed) {
            const std::vector<int> at = listed(data, s, shelf, order);
            shownSlots = at.size() + 1;
            fit(*listGrid, listSlots, Where::Storage, shownSlots);
            for (size_t i = 0; i < at.size(); ++i) listSlots[i]->slot.index = at[i];
            listSlots[at.size()]->slot.index = kNew;
            // The focus was on one that is gone now.
            if (auto* f = dynamic_cast<SlotNode*>(ui->focused()); f && f->m == this && !f->visible()) ui->setFocus(listSlots[shownSlots - 1]);
            const auto stacks = std::count_if(s.slots.begin(), s.slots.end(), [](const Stack& x) { return !x.empty(); });
            setText(*stored, std::to_string(stacks) + (stacks == 1 ? " stack" : " stacks"));
            seen = s.slots;
            stale = false;
        }
        seenHeld = held;
        for (size_t i = 0; i < shownSlots; ++i) show(*listSlots[i], shownSlots == 1 ? "Nothing here" : "");
    }
    SlotNode* firstSeen() const {
        for (size_t i = 0; i < shownSlots; ++i)
            if (listSlots[i]->rect().pos.y >= list->rect().pos.y - 1.0f) return listSlots[i];
        return listSlots.front();
    }
    // Rows out of sight are not there for the arrow keys, except the next one from inside the list.
    void reach() {
        const UiRect view = list->rect();
        const bool inside = under(ui->focused(), list);
        const float more = inside ? kPlace.y + kGap : 0.0f;
        for (size_t i = 0; i < shownSlots; ++i) {
            const UiRect& r = listSlots[i]->rect();
            const bool near = r.max().y > view.pos.y - more && r.pos.y < view.max().y + more;
            listSlots[i]->setFocusable(near || listSlots[i] == ui->focused());
        }
    }
    void show(SlotNode& n, const std::string& use) {
        const Stack s = home->at(n.slot);
        n.wanted = purposes.goal && purposes.goal(s.item);
        n.show(home->data(), s, held.count > 0 && held.from == n.slot ? held.count : 0, use);
        const auto* part = held.count > 0 ? home->data().find(held.item) : nullptr;
        n.lit = part && part->kind == ItemKind::Mod && s.free == 0 && part->isFor(s.item);
    }

    void showItem() {
        const LootData& data = home->data();
        const SlotNode* at = current();
        const Slot from = held.count > 0 ? held.from : at ? at->slot : Slot{Where::Storage, kNew};
        Stack s = home->at(from);
        if (held.count > 0) s = s.split(held.count);
        const auto* d = s.empty() ? nullptr : data.find(s.item);
        if (from != shownFrom || s.item != shownItem) details->setScroll(0.0f);
        shownFrom = from;
        shownItem = s.item;
        plate.box->setVisible(d != nullptr);
        plate.show(d, d ? fullName(data, s) : "", d ? kindName(d->kind) : "");
        setText(*itemLine, d ? aboutItem(data, s) : "Go to a thing to see what it does and how it compares with what you take along.");
        std::string what = whatItDoes(data, s);
        if (d && d->kind == ItemKind::Mod)
            what = "For the " + gunsOf(data, *d) + ". " + what;
        setText(*whatLine, what);
        whatLine->setVisible(!what.empty() || !d); // no gap where a thing has no such words
        setText(*haveLine, d ? std::to_string(home->storage.count(s.item)) + " in the storage, " + std::to_string(home->pack.count(s.item)) + " with you" : "");
        const UseLine use = d && purposes.line ? purposes.line(s.item) : UseLine{};
        setText(*useText, use.text.empty() ? "" : use.text + ".");
        useText->setVisible(!use.text.empty());
        useText->setColor(use.wanted ? kCream : kSoft);

        std::vector<Stack> others = d ? rivals(data, home->pack, s) : std::vector<Stack>{};
        // Not against itself.
        if (from.where == Where::Kit)
            if (const auto same = std::find(others.begin(), others.end(), home->at(from)); same != others.end()) others.erase(same);
        others.resize(std::min(others.size(), kRivals));
        const bool part = d && d->kind == ItemKind::Mod;
        nowLine->setVisible(part && !others.empty());
        if (part && !others.empty()) setText(*nowLine, "On your gun now: " + nameOnly(data, others[0]) + ". " + whatItDoes(data, others[0]));

        const bool numbers = d && (d->kind == ItemKind::Gun || d->kind == ItemKind::Pack || !others.empty());
        table->setVisible(numbers);
        if (!numbers) return;
        const std::vector<Fact> mine = facts(data, *tuning, s, levels, &parts);
        std::vector<std::vector<Compared>> against;
        for (const Stack& o : others) against.push_back(compare(mine, facts(data, *tuning, o, levels, &parts)));
        setText(*rows[0].cells[0], others.empty() ? "" : "+ better  \u2212 worse");
        setText(*rows[0].cells[1], shortName(data, s));
        for (size_t c = 0; c < kRivals; ++c) setText(*rows[0].cells[2 + c], c < others.size() ? shortName(data, others[c]) : "");
        size_t row = 1;
        for (size_t f = 0; f < mine.size() && row < rows.size(); ++f) {
            if (mine[f].better == 0 && mine[f].value == 0.0f && mine[f].text != "0") continue; // words: they are above
            Row& r = rows[row++];
            r.line->setVisible(true);
            setText(*r.cells[0], mine[f].name);
            setText(*r.cells[1], mine[f].text);
            for (size_t c = 0; c < kRivals; ++c) {
                // The mark belongs to the number before it: is that one better than what you look at?
                const Compared* k = c < against.size() ? &against[c][f] : nullptr;
                setText(*r.cells[2 + c], !k || k->other.empty() ? "" : k->other + (k->verdict < 0 ? "  +" : k->verdict > 0 ? "  \u2212" : ""));
            }
        }
        for (; row < rows.size(); ++row) rows[row].line->setVisible(false);
    }
    // By what the last frame laid out, so a change of size takes one frame to follow.
    void arrange(int packRows) {
        const vec2 room = main->rect().size;
        const bool low = room.y > 0.0f && room.y < kLow, beside = low && room.x >= kWide;
        const float kit = wide(kKitColumns);
        if (beside) middleRow->row();
        else middleRow->column();
        kitColumn->setWidth(px(kit));
        details->setWidth(px(kit)).setHeight(beside ? percent(100) : fill());
        middlePanel->setWidth(px((beside ? 2.0f * kit + kInset : kit) + 2.0f * kInset));
        // The numbers below the plate have to be seen without scrolling.
        plate.setPicture(low ? 52.0f : 78.0f);
        plate.box->setPadding(low ? UiEdges(10.0f, 5.0f) : UiEdges(12.0f, 9.0f));
        for (SlotNode* n : kitSlots) n->setHigh(low && !beside ? kLowSlot : kPlace.y);
        // The pack scrolls when the pouch and what is under it need the room.
        float most = high(kPackRows);
        if (low) {
            float rest = 2.0f * 16.0f;
            for (const auto& c : rightPanel->children())
                if (c.get() != packView && c.get() != figure && !c->layout.absolute && c->visible()) rest += c->rect().size.y + 10.0f + c->layout.margin.top + c->layout.margin.bottom;
            most = std::max(std::min(most, room.y - rest), high(1));
        }
        packView->setHeight(px(std::min(high(std::max(packRows, 1)), most)));
        figure->opacity = figure->rect().size.y > 170.0f ? 1.0f : 0.0f;
    }
    void refresh() {
        refreshList();
        const LootData& data = home->data();
        const Pack& pack = home->pack;
        fit(*kitGrid, kitSlots, Where::Kit, pack.kit.slots.size());
        fit(*packGrid, packSlots, Where::Pack, pack.bag.slots.size());
        fit(*pouchGrid, pouchSlots, Where::Pouch, pack.pouch.slots.size());
        const int packRows = (static_cast<int>(pack.bag.slots.size()) + kPackColumns - 1) / kPackColumns;
        arrange(packRows);
        for (SlotNode* n : kitSlots) show(*n, takesName(pack.kit.use(n->slot.index)));
        for (const auto* slots : {&packSlots, &pouchSlots})
            for (SlotNode* n : *slots)
                if (n->visible()) show(*n, "");

        for (size_t i = 0; i < tabs.size(); ++i) {
            const bool on = i == static_cast<size_t>(shelf);
            if (on == shelfOn[i]) continue;
            shelfOn[i] = on;
            UiStyle& s = tabs[i]->style;
            if (on) ceramicLook(s);
            else buttonLook(s);
            s.fontSize = 18.0f;
            s.bold = true;
        }
        const std::string sorted = std::string("Sorted by ") + (order == Order::Kind ? "kind" : order == Order::Name ? "name" : order == Order::Weight ? "weight" : "count");
        if (orderButton->text() != sorted) orderButton->setText(sorted);
        againButton->setEnabled(home->canSameAgain());

        setText(*pouchLine, "Small things, up to " + number("%.0f kg", data.rules.pouchSlotKg) + " in a slot. It stays yours if you go down.");
        pouchGrid->setWidth(px(wide(std::max(static_cast<int>(pack.pouch.slots.size()), 1))));
        setText(*kitKg, kilos(pack.kit.weight(data)));
        const float kg = pack.bag.weight(data);
        setText(*packKg, number("%.1f", kg) + number(" of %.0f kg", pack.carries));
        bar->share = pack.carries > 0.0f ? kg / pack.carries : 0.0f;
        // The steps of the movement page of the design.
        const float load = pack.load(data);
        setText(*loadLine, kilos(load) + " in all. " + (load > 45.0f ? "You can only walk." : load > 30.0f ? "Slower, and no slide." : load > 15.0f ? "A little slower." : "It does not slow you."));
        showItem();
        setText(*messageLine, messageLeft > 0.0f ? message : "");
        const std::string more = details->maxScroll() < 1.0f ? "" : pad ? "Right stick  more     " : "PgDn  more     ";
        // Without `closed` Esc is the surrounding screen's, which says so itself.
        const std::string end = !screen->closed ? "" : pad ? "     B  close" : "     Esc  close";
        const SlotNode* over = current();
        const bool gun = over && gunAt(over->slot);
        const std::string half = pad ? (gun ? "X  its parts" : "X  half") : gun ? "F or right click  its parts" : "F or right click  half";
        if (sheet.visible() && held.count == 0 && (!over || sheet.owns(ui->focused()) || sheet.owns(ui->hovered())))
            setText(*hints, pad ? "A  put on     X  take off     B  back to the pack" : "Enter or click  put on     F or right click  take off     Esc  back to the pack");
        else if (held.count > 0)
            setText(*hints, pad ? "A  put here     X  half     RB  to its place     B  put back"
                                : "Enter or click  put here     F or right click  half     E  to its place     Esc  put back");
        else
            setText(*hints, more + (pad ? "A  take     " + half + "     RB  to its place or back     Y  parts off     LB  next shelf"
                                        : "Enter or click  take     " + half + "     E  to its place or back     R  parts off     1 to 6  shelves") + end);
    }
    void showHand(vec2 mouse) {
        hand->setVisible(held.count > 0);
        if (held.count <= 0) return;
        setText(*handText, nameOf(home->data(), {held.item, held.count}));
        const vec2 origin = page->rect().pos + edge;
        vec2 at = mouse / ui->scale() + vec2(18.0f, 14.0f);
        if (ui->focusVisible() && ui->focused()) {
            const UiRect& r = ui->focused()->rect();
            at = r.pos + vec2(12.0f, r.size.y - 14.0f);
        }
        const vec2 room = ui->size() - vec2(320.0f, 60.0f); // its size is only known after the layout
        // Absolute nodes are placed inside the padding.
        hand->anchorTo(anchor::TopLeft, glm::clamp(at, vec2(8.0f), glm::max(room, vec2(8.0f))) - origin);
    }

    void make(UiNode& parent, bool alone, Renderer* renderer) {
        edge = alone ? vec2(kSide, kEdge) : vec2(0.0f); // another screen has its own margin
        page = &parent.add<Page>(*this);
        page->layout.absolute = true;
        page->setSize(percent(100), percent(100)).setPadding(UiEdges(edge.x, edge.y)).setGap(kBetween).setModal(alone).setBlocksInput(true);
        page->onBack([this] { return back(); });
        main = &page->add<Coupled>();
        main->row().setGap(kBetween).setHeight(fill());
        const auto panel = [&](UiSize width) -> UiNode& {
            UiNode& p = main->add<UiPanel>();
            p.setPadding(UiEdges(kInset, 16.0f)).setGap(10.0f).setWidth(width);
            panelLook(p);
            return p;
        };
        const auto head = [&](UiNode& p, const char* title, const char* icon, UiLabel*& value) {
            UiNode& row = p.add<UiNode>();
            plateLook(row, false);
            row.row().setAlign(UiAlign::Center).setGap(12.0f).setPadding(UiEdges(14.0f, 5.0f));
            picture(row, sign(icon), vec2(28.0f), kInk);
            label(row, title, 25.0f, kInk, true).setWidth(fill());
            value = &label(row, "", 20.0f, kInk);
            value->wrap = false;
        };
        const auto grid = [](UiNode& p) -> UiNode* {
            UiNode& g = p.add<UiNode>();
            g.row().setWrap().setGap(kGap);
            return &g;
        };
        const auto press = [this](UiNode& p, const char* text, const char* id, auto f, const char* icon = "") -> UiButton* {
            SignButton& b = p.add<SignButton>(text);
            buttonLook(b.style);
            b.focusRing = false;
            b.style.fontSize = 18.0f;
            b.style.bold = true;
            b.setSign(icon);
            b.setPadding(UiEdges(b.icon ? 40.0f : 10.0f, 7.0f, 10.0f, 7.0f)).setId(id);
            b.onClick([this, f] {
                if (open) f();
            });
            return &b;
        };

        leftPanel = &panel(fill());
        head(*leftPanel, "Storage", "storage", stored);
        UiNode& bars = *grid(*leftPanel);
        for (int i = 0; i < static_cast<int>(Shelf::End); ++i) {
            const Shelf s = static_cast<Shelf>(i);
            static constexpr const char* kSigns[] = {"all", "guns", "gear", "salvage", "goods", "papers"};
            tabs.push_back(press(bars, shelfName(s), "", [this, s] { choose(s); }, kSigns[i]));
            tabs.back()->setId(std::string("storage_shelf_") + std::to_string(i));
        }
        UiNode& sorting = *grid(*leftPanel);
        orderButton = press(sorting, "", "storage_order", [this] { nextOrder(); });
        press(sorting, "Tidy up", "storage_tidy", [this] { all([this] { home->tidyStorage(order); }); });
        list = &leftPanel->add<List>(*this);
        flat(*list, vec4(0.0f), 0.0f);
        list->style.normal.accent = vec4(vec3(kCream), 0.5f);
        list->style.hover = list->style.pressed = list->style.focused = list->style.normal;
        list->setPadding(UiEdges(0.0f, 0.0f, 18.0f, 0.0f)).setHeight(fill());
        list->wheelSpeed = kPlace.y + kGap;
        listGrid = grid(*list);

        middlePanel = &panel(px(wide(kKitColumns) + 2.0f * kInset));
        head(*middlePanel, "On you", "kit", kitKg);
        middleRow = &middlePanel->add<UiNode>();
        middleRow->setGap(10.0f).setHeight(fill());
        kitColumn = &middleRow->add<UiNode>();
        kitColumn->setGap(10.0f);
        kitGrid = grid(*kitColumn);
        UiNode& ready = *grid(*kitColumn);
        press(ready, "Free kit", "storage_free_kit", [this] { all([this] { home->freeKit(); }); });
        againButton = press(ready, "Same again", "storage_same_again", [this] { all([this] { home->sameAgain(); }); });
        press(ready, "Put all away", "storage_put_away", [this] { all([this] { home->putAway(); }); });
        details = &middleRow->add<UiScrollView>();
        flat(*details, vec4(0.0f), 0.0f);
        details->setPadding(UiEdges(3.0f, 0.0f, 12.0f, 0.0f)).setGap(6.0f); // so that the edge cuts no letter
        plate.build(*details, 78.0f, 22.0f, 18.0f);
        plate.box->setGap(12.0f).setPadding(UiEdges(12.0f, 12.0f));
        UiNode& item = details->add<UiNode>();
        item.setGap(2.0f);
        itemLine = &label(item, "", 17.0f, kSoft);
        whatLine = &label(item, "", 17.0f, kCream);
        haveLine = &label(item, "", 17.0f, kSoft);
        useText = &label(item, "", 17.0f, kSoft);
        nowLine = &label(item, "", 17.0f, kSoft);
        table = &details->add<UiNode>();
        table->setGap(0.0f);
        for (size_t i = 0; i <= kFacts; ++i) {
            Row r{&table->add<UiNode>(), {}};
            r.line->row().setGap(6.0f);
            for (size_t c = 0; c < std::size(r.cells); ++c) {
                r.cells[c] = &label(*r.line, "", i == 0 ? 14.0f : 17.0f, c == 1 ? kCream : kSoft, i > 0 && c == 1);
                r.cells[c]->wrap = false;
                r.cells[c]->setWidth(px(c == 0 ? 134.0f : 76.0f));
            }
            rows.push_back(r);
        }

        rightPanel = &panel(px(wide(kPackColumns) + 2.0f * kInset));
        head(*rightPanel, "Pack", "pack", packKg);
        bar = &rightPanel->add<Bar>();
        bar->setHeight(px(12.0f));
        packView = &rightPanel->add<UiScrollView>();
        flat(*packView, vec4(0.0f), 0.0f);
        packView->setPadding(UiEdges(0.0f));
        packGrid = grid(*packView);
        UiNode& pouch = rightPanel->add<UiNode>();
        pouch.row().setGap(18.0f).setAlign(UiAlign::Center).setMargin(UiEdges(0.0f, 6.0f, 0.0f, 0.0f));
        pouchGrid = grid(pouch);
        pouchGrid->setWidth(px(wide(std::max(static_cast<int>(home->pack.pouch.slots.size()), 1))));
        UiNode& about = pouch.add<UiNode>();
        about.setWidth(fill()).setGap(3.0f);
        label(about, "Dry pouch", 23.0f, kCream, true);
        pouchLine = &label(about, "", 18.5f, kSoft);
        loadLine = &label(*rightPanel, "", 20.0f, kCream);
        corner = &rightPanel->add<UiNode>();
        corner->setGap(10.0f).setMargin(UiEdges(0.0f, 14.0f, 0.0f, 0.0f));
        figure = &rightPanel->add<UiNode>();
        figure->setHeight(fill());
        backdrop(*figure, "scenes/figure.png", {0.5f, 0.12f});
        shade(*figure, 0.95f);

        // The parts of a gun take the place of the pack: what you own stays beside them.
        sheet.build(*main, home->data(), renderer, renderer ? emptyGunArt(*renderer) : nullptr,
                    {.guns = [this] { return sheetGuns(); },
                     .count = [this](const std::string& part) { return home->storage.count(part) + home->pack.bag.count(part) + home->pack.pouch.count(part); },
                     .fit = [this](int key, GunSlot place, const std::string& part, std::string* why) { return fitOn(key, place, part, why); },
                     .close = [this] { closeParts(); },
                     .given = [this] { held = {}; },
                     .where = "here"});
        sheet.panel().setWidth(px(wide(kPackColumns) + 2.0f * kInset));

        UiNode& foot = page->add<UiPanel>();
        foot.row().setPadding(UiEdges(kInset, 8.0f)).setGap(24.0f).setAlign(UiAlign::Center).setHeight(px(40.0f));
        stripLook(foot);
        messageLine = &label(foot, "", 19.0f, kCream, true);
        messageLine->setWidth(fill());
        messageLine->wrap = false;
        hints = &foot.add<KeyHints>();

        hand = &page->add<UiNode>();
        hand->setPadding(UiEdges(10.0f, 5.0f));
        hand->anchorTo(anchor::TopLeft);
        plateLook(*hand, false);
        handText = &label(*hand, "", 19.0f, kInk, true);
        handText->wrap = false;
        hand->setVisible(false);
    }
};

void StorageScreen::build(Scene& scene, Home& home, const Tuning& tuning, UiNode* parent, Renderer* renderer) {
    m = std::make_shared<Impl>(); // the nodes live in the scene's tree, as in Menu
    m->screen = this;
    m->ui = &scene.ui();
    m->home = &home;
    m->tuning = &tuning;
    parseGunMods(m->parts, assets::readText("data/gun_mods.json").value_or(std::string()));
    m->make(parent ? *parent : scene.ui().root(), parent == nullptr, renderer);
    m->refresh();
    m->page->setVisible(false);
}

void StorageScreen::open() {
    if (!m) return;
    m->screen = this;
    m->held = {};
    m->message.clear();
    m->messageLeft = 0.0f;
    m->open = m->wait = m->stale = true;
    m->refresh();
    m->page->show(UiTransition::Fade, 0.10f);
    m->ui->setFocusVisible(true); // until the mouse moves
    m->ui->setFocus(m->listSlots.front());
}

bool StorageScreen::ownBack() const { return visible() && (m->held.count > 0 || m->sheet.visible()); }
void StorageScreen::openParts(const Slot& gun) {
    if (visible()) m->openParts(gun);
}

void StorageScreen::close() {
    if (visible()) m->shut();
}

bool StorageScreen::visible() const { return m && m->open; }
void StorageScreen::dataChanged() {
    if (m) m->stale = true;
}
void StorageScreen::usePurposes(Purposes purposes) {
    m->purposes = std::move(purposes);
    m->stale = true;
}
void StorageScreen::useLevels(const GunLevels& levels) { m->levels = &levels; }
UiNode& StorageScreen::corner() { return *m->corner; }

void StorageScreen::update(Input& in, float dt) {
    if (!visible()) return;
    m->screen = this;
    m->pad = in.lastDevice() == InputDevice::Gamepad;
    m->messageLeft -= dt;
    // The hand can't hold more than its slot still has.
    if (m->held.count > 0) {
        const Stack s = m->home->at(m->held.from);
        if (s.empty() || s.item != m->held.item) m->held = {};
        else m->held.count = std::min(m->held.count, s.count);
    }

    struct Act {
        Key key;
        GamepadButton button;
        void (*run)(Impl&, const Slot&);
    };
    static constexpr Act kActs[] = {
        {SDL_SCANCODE_F, SDL_GAMEPAD_BUTTON_WEST, [](Impl& i, const Slot& s) { i.half(s); }},
        {SDL_SCANCODE_R, SDL_GAMEPAD_BUTTON_NORTH, [](Impl& i, const Slot& s) { i.strip(s); }},
        {SDL_SCANCODE_E, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
         [](Impl& i, const Slot& s) {
             if (i.held.count <= 0) i.pick(s, false);
             if (i.held.count > 0) i.send();
         }},
    };
    // The UI takes the press of Tab for its focus, so the change is found here.
    const bool tab = in.held(SDL_SCANCODE_TAB), close = tab && !m->tabWas;
    m->tabWas = tab;
    if (m->wait) {
        m->wait = tab || in.held(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) || std::any_of(std::begin(kActs), std::end(kActs), [&](const Act& a) { return in.held(a.key) || in.held(a.button); });
        for (int i = 0; i < static_cast<int>(Shelf::End); ++i) m->wait |= in.held(static_cast<Key>(SDL_SCANCODE_1 + i));
    }
    const bool ready = !m->wait;
    if (close && ready) {
        m->leave(); // with something in the hand too: it stays where it was
        if (!visible()) return;
    }
    const Impl::SlotNode* at = m->current();
    if (m->sheet.visible() && ready && (in.pressed(SDL_SCANCODE_F) || in.pressed(SDL_GAMEPAD_BUTTON_WEST)) && m->sheet.offFocused()) at = nullptr;
    for (const Act& a : kActs) {
        const bool now = in.pressed(a.key) || in.pressed(a.button);
        in.consumePress(a.key);
        in.consumePress(a.button);
        if (now && ready && at) a.run(*m, at->slot);
    }
    for (int i = 0; i < static_cast<int>(Shelf::End); ++i) {
        const Key k = static_cast<Key>(SDL_SCANCODE_1 + i);
        if (in.pressed(k) && ready) m->choose(static_cast<Shelf>(i));
        in.consumePress(k);
    }
    if (in.pressed(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) && ready) m->choose(static_cast<Shelf>((static_cast<int>(m->shelf) + 1) % static_cast<int>(Shelf::End)));
    in.consumePress(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    if (in.rawPressed(MouseButton::Right) && !m->sheet.offRight(m->ui->hovered()))
        if (const auto* under = dynamic_cast<Impl::SlotNode*>(m->ui->hovered()); under && under->m == m.get()) m->half(under->slot);
    if (!visible()) return; // `changed` may close it
    // The details are nothing to select, so they have keys of their own.
    const float page = 0.8f * m->details->rect().size.y;
    float by = in.rightStick().y * 900.0f * dt;
    if (in.pressed(SDL_SCANCODE_PAGEDOWN)) by += page;
    if (in.pressed(SDL_SCANCODE_PAGEUP)) by -= page;
    if (by != 0.0f) m->details->setScroll(m->details->scroll() + by);

    m->sheet.hold(m->held.count > 0 ? m->held.item : std::string());
    m->sheet.update({}, 1.0f, dt);
    if (!m->home->notice.empty()) m->say(std::exchange(m->home->notice, {}));
    m->refresh();
    if (!m->ui->focused()) m->ui->setFocus(m->firstSeen());
    m->reach();
    m->showHand(in.mousePosition());
}

} // namespace wl
