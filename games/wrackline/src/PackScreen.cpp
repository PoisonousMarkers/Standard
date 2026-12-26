#include "PackScreen.h"
#include "ItemCard.h"
#include "Fittings.h"
#include "UiSounds.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace wl {

namespace {
const vec4 kBox = vec4(0.035f, 0.045f, 0.05f, 0.62f);
constexpr float kMargin = 36.0f, kInset = 20.0f; // units
constexpr int kPackColumns = 5, kCaseColumns = 2, kBagColumns = 4; // a case has 8 slots, a lost pack up to 20
constexpr float kBeside = 12.0f, kSheetLeast = 600.0f, kSheetMost = 760.0f, kSheetHigh = 766.0f, kSheetTop = 200.0f; // of the parts of a gun: between the clock of a raid and what stands along the lower edge
constexpr float kMessageTime = 4.0f; // s
constexpr float kShowTime = 0.35f; // s: a thing that was found comes up

using Where = Loot::Where;
} // namespace

// --- The pack ---------------------------------------------------------------------------------

struct PackScreen::Impl {
    // One slot. It passes what the mouse and the keys do to it on.
    struct SlotNode : SlotBox {
        Impl* m;
        Loot::Slot slot;
        vec2 from{0.0f};
        bool dragging = false;
        bool hidden = false;    // in a case, and not found yet
        float looking = 0.0f;   // 0..1 until it is
        float age = kShowTime;  // s since it was
        vec3 colour{1.0f};      // of the light it comes with

        SlotNode(Impl& owner, Loot::Slot s) : m(&owner), slot(s) {
            const bool rack = s.where == Where::Kit && s.index < Pack::kTool; // a gun lies in it at its full length
            quiet(rack);
            if (rack) setWidth(px(3.0f * (kSlot.x + kGap) - kGap));
        }
        const char* typeName() const override { return "pack_slot"; }
        void activate(UiContext&) override { m->press(slot); }
        void update(UiContext& ctx, float dt) override {
            SlotBox::update(ctx, dt);
            age = std::min(age + dt, kShowTime);
        }
        void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
            const float s = p.scale;
            const vec2 at = p.rect.pos, size = p.rect.size;
            if (hidden) {
                SlotBox::draw(ctx, list, p);
                // Something under a cover: strips, and a line that fills on the one that is being looked for.
                const float inset = 12.0f * s, high = std::round(5.0f * s), step = std::round(15.0f * s);
                for (float y = at.y + 0.24f * size.y; y < at.y + 0.72f * size.y; y += step) list.rect({at.x + inset, y}, {size.x - 2.0f * inset, high}, {vec3(kSoft), (looking > 0.0f ? 0.34f : 0.16f) * p.opacity}, 2.0f * s);
                if (looking > 0.0f) list.rect({at.x + inset, at.y + size.y - 14.0f * s}, {(size.x - 2.0f * inset) * looking, std::round(4.0f * s)}, {vec3(kCream), p.opacity});
                return;
            }
            const float t = age / kShowTime;
            if (t >= 1.0f) return SlotBox::draw(ctx, list, p);
            UiPaint q = p; // it comes forward out of the dark, with a flash
            const float grow = 1.0f - 0.22f * (1.0f - t) * (1.0f - t);
            q.rect.size = size * grow;
            q.rect.pos = at + (size - q.rect.size) * 0.5f;
            q.opacity *= math::saturate(t * 2.5f);
            SlotBox::draw(ctx, list, q);
            list.rect(q.rect.pos, q.rect.size, {colour, 0.55f * (1.0f - t) * (1.0f - t) * p.opacity}, 5.0f * s);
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
            if (m->held.count <= 0) return; // put back halfway
            if (m->left && m->left()) {
                m->held = {};
                return;
            }
            UiNode* under = ctx.hitTest(pixel);
            if (under == m->page) m->drop();
            else if (auto* to = dynamic_cast<SlotNode*>(under)) m->put(to->slot);
            else if (m->sheet.visible() && m->sheet.owns(under)) m->onto(m->sheet.key());
            m->held = {}; // what did not fit stays where it was
        }
    };
    // All of the screen. It keeps clicks from the game, and one outside the panels drops what you hold.
    struct Page : UiNode {
        Impl* m;
        explicit Page(Impl& owner) : m(&owner) {
            layout.absolute = true;
            setSize(percent(100), percent(100)).setModal(true).setBlocksInput(true);
        }
        const char* typeName() const override { return "pack_page"; }
        void pointerUp(UiContext& ctx, vec2 pixel, bool) override {
            if (m->open && m->held.count > 0 && ctx.hitTest(pixel) == this && !(m->left && m->left())) m->drop();
        }
    };
    struct Held { // still in its slot until it is put somewhere
        Loot::Slot from;
        std::string item;
        int count = 0;
    };

    UiContext* ui = nullptr;
    Loot* loot = nullptr;
    std::function<void()> closed;
    std::function<bool()> left;
    bool open = false;
    bool wait = false; // for the key that opened the screen to come up
    bool pad = false;
    int index = -1; // of the case
    bool asPack = false; // opened without a case, which has a sound of its own
    Held held;
    bool takingAll = false; // what turns up goes straight into the pack
    int taken = 0;          // so far in the search
    std::string message;
    float messageLeft = 0.0f;

    Page* page = nullptr;
    UiNode *casePanel = nullptr, *caseGrid = nullptr, *kitPanel = nullptr, *kitGrid = nullptr, *packGrid = nullptr, *pouchGrid = nullptr, *packPanel = nullptr;
    std::vector<SlotNode*> caseSlots, kitSlots, packSlots, pouchSlots;
    UiLabel *caseName = nullptr, *caseKg = nullptr, *kitKg = nullptr, *packKg = nullptr, *loadLine = nullptr;
    Parts parts;
    std::function<VestRepair(bool)> repair;
    UiNode* vest = nullptr;
    UiLabel *condition = nullptr, *cost = nullptr;
    UiButton *mend = nullptr, *allButton = nullptr;
    GunSheet sheet;
    bool sheetOnly = false; // the page was opened for it, so they close together
    ItemCard card; // what you look at
    UiLabel *messageLine = nullptr;
    KeyHints* hints = nullptr;
    Bar* bar = nullptr;
    InHand* hand = nullptr;

    // --- What can be done ---
    // Loot says in `notice` why something was refused. It stays there for the scene; here is a copy.
    // `item`: what is moved, for its sound; empty: several.
    template <typename F> int act(F&& f, const std::string& item = {}) {
        const std::string before = std::exchange(loot->notice, {});
        const int n = f();
        if (n > 0) uiMoved(loot->data(), item);
        else if (!loot->notice.empty()) uiCue("ui_deny");
        if (loot->notice.empty()) loot->notice = before;
        else say(loot->notice);
        return n;
    }
    void say(const std::string& text) {
        message = text;
        messageLeft = kMessageTime;
    }
    void repairVest() {
        if (!open || !showsKit() || !repair || !mend->shown() || !mend->enabled() || sheet.visible() || held.count || (left && left())) return;
        const VestRepair result = repair(true);
        if (result.restored > 0.0f) {
            uiCue("craft_done");
            say(number("Vest +%.0f", std::ceil(result.restored)) + "   1 Shell plate used");
        } else {
            uiCue("ui_deny");
            say(result.plates <= 0 ? "Need 1 Shell plate" : "Cannot repair this vest");
        }
    }
    void pick(const Loot::Slot& s, bool half) {
        const Stack stack = loot->at(s, index);
        held = {};
        if (!stack.empty()) held = {s, stack.item, half ? (stack.count + 1) / 2 : stack.count};
    }
    // --- The parts of a gun ---
    const ItemDef* gunAt(const Loot::Slot& s) const {
        const ItemDef* d = loot->data().find(loot->at(s, index).item);
        return d && d->kind == ItemKind::Gun && weaponOf(d->id) >= 0 ? d : nullptr;
    }
    bool isPart(const std::string& item) const {
        const ItemDef* d = loot->data().find(item);
        return d && d->kind == ItemKind::Mod;
    }
    static bool gunPlace(const Loot::Slot& s) { return s.where == Where::Kit && s.index >= Pack::kGuns && s.index < Pack::kTool; }
    std::vector<SheetGun> sheetGuns() const {
        std::vector<SheetGun> out;
        for (int i = Pack::kGuns; i < Pack::kTool; ++i) {
            const ItemDef* d = gunAt({Where::Kit, i});
            if (!d) continue;
            const Stack g = loot->at({Where::Kit, i}, index);
            SheetGun gun{i, weaponOf(d->id), std::max(g.level, 1), g.mods, g.free > 0 ? "The free kit's gun keeps its own parts" : ""};
            if (!out.empty() && out.front().gun == gun.gun) gun.fixed = "You carry two of these. Only the first one can be changed";
            out.push_back(std::move(gun));
        }
        return out;
    }
    void openSheet(const Loot::Slot& s) {
        const ItemDef* d = gunAt(s);
        if (!d || !parts.fit) return;
        if (!gunPlace(s)) {
            uiCue("ui_deny");
            return say("Put it in one of your two gun places first, then its parts can be changed");
        }
        held = {};
        sheet.show(s.index);
        place();
        if (UiNode* first = sheet.panel().find("sheet/place/barrel")) ui->setFocus(first);
    }
    void closeSheet() {
        if (!sheet.visible()) return;
        const int key = sheet.key();
        sheet.hide();
        for (SlotNode* n : kitSlots)
            if (n->visible() && n->slot.index == key) ui->setFocus(n);
    }
    // The part in the hand goes on that gun.
    void onto(int gunSlot) {
        const Held h = std::exchange(held, {});
        if (!isPart(h.item)) {
            uiCue("ui_deny");
            return say("That is not a part of a gun");
        }
        // Out of a case it is yours first.
        if (h.from.where == Where::Case && act([&] { return loot->moveAny(h.from, Where::Pack, 1, index); }, h.item) == 0) return;
        if (sheet.key() != gunSlot) openSheet({Where::Kit, gunSlot});
        if (sheet.visible()) sheet.choose(h.item);
    }
    // Between the two panels, or in the place of the left one where there is no room.
    void place() {
        const auto wide = [](int columns) { return static_cast<float>(columns) * (kSlot.x + kGap) - kGap + 2.0f * kInset; };
        const Store* store = loot->store(Where::Case, index);
        const float left = kMargin + (store ? wide(store->slots.size() > 8 ? kBagColumns : kCaseColumns) : wide(3));
        const float right = ui->size().x + packPanel->layout.offset.x - wide(kPackColumns);
        const bool between = right - left - 2.0f * kBeside >= kSheetLeast;
        const float from = between ? left : kMargin - kBeside, room = right - from - 2.0f * kBeside, width = std::min(room, kSheetMost);
        sheet.panel().anchorTo(anchor::TopLeft, {from + kBeside + 0.5f * (room - width), kSheetTop}).setWidth(px(width)).setHeight(px(std::min(ui->size().y - kSheetTop - kMargin, kSheetHigh)));
        if (!between) kitPanel->setVisible(false), casePanel->setVisible(false);
    }
    void put(const Loot::Slot& to) {
        if (parts.fit && isPart(held.item) && gunPlace(to) && gunAt(to)) return onto(to.index);
        if (to == held.from) {
            held = {};
            return;
        }
        const int n = act([&] { return loot->move(held.from, to, held.count, index); }, held.item);
        if (n > 0) held.count -= n; // the rest stays in the hand
        if (held.count <= 0) held = {};
    }
    void press(const Loot::Slot& s) {
        if (!open) return;
        if (held.count > 0) return put(s);
        pick(s, false);
        if (held.count > 0) uiCue("ui_click"); // in the hand
    }
    void half(const Loot::Slot& s) {
        if (held.count <= 0 && parts.fit && gunAt(s)) return openSheet(s);
        if (held.count > 0) held.count = (held.count + 1) / 2;
        else pick(s, true);
    }
    void drop() {
        if (loot->drop(held.from, held.count, index) > 0) uiCue("item_drop");
        held = {};
    }
    bool showsKit() const { return index < 0 && loot->pack.worn; }
    Where opposite(const Loot::Slot& s) const {
        if (s.where == Where::Case) return Where::Pack;
        if (index >= 0) return Where::Case;
        if (s.where != Where::Pack) return Where::Pack;
        // What has a place in the kit goes there while there is one, the rest into the pouch.
        const Stack stack = loot->at(s, index);
        return showsKit() && loot->pack.kit.room(loot->data(), stack.item, 1) > 0 ? Where::Kit : Where::Pouch;
    }
    const char* destination(Where to) const {
        if (to == Where::Pack) return "to pack";
        if (to == Where::Kit) return "to kit";
        if (to == Where::Pouch) return "to dry pouch";
        if (to != Where::Case || index < 0) return "";
        const Loot::Case& c = loot->cases()[static_cast<size_t>(index)];
        return c.bag ? "to lost bag" : c.machine.empty() ? "to case" : "to wreck";
    }
    bool looting() const { return index >= 0 && !sheet.visible(); }
    std::string quickHint(const Loot::Slot& from) const {
        const Where to = opposite(from);
        if (to == Where::Case && loot->searching(loot->cases()[static_cast<size_t>(index)])) return {};
        const Store* target = loot->store(to, index);
        if (!target) return {};
        const Stack stack = loot->at(from, index);
        if (stack.plain() && target->room(loot->data(), stack.item, 1) == 0) return {};
        return std::string(pad ? "RB  " : looting() ? "R  " : "E  ") + destination(to) + "     ";
    }
    void send() {
        act([&] { return loot->moveAny(held.from, opposite(held.from), held.count, index); }, held.item);
        held = {};
    }
    void takeAll() {
        held = {};
        const Store* from = loot->store(Where::Case, index);
        if (!from) return;
        if (from->empty()) return say("There is nothing left in it");
        const Loot::Case& c = loot->cases()[static_cast<size_t>(index)];
        takingAll = loot->searching(c);
        taken = c.searched;
        bool left = false;
        std::string firstMoved; // One sound per transfer, even when collecting a whole case.
        act([&] {
            int n = 0;
            for (int i = 0; i < static_cast<int>(from->slots.size()); ++i) {
                if (n == 0) firstMoved = loot->at({Where::Case, i}, index).item;
                n += loot->moveAny({Where::Case, i}, Where::Pack, 1 << 20, index);
                left |= !loot->at({Where::Case, i}, index).empty();
            }
            return n;
        }, firstMoved);
        if (left) say(takingAll ? "Not all of it fits in the pack" : "The rest does not fit in the pack");
    }
    void leave() {
        shut();
        if (closed) {
            const auto f = closed;
            f();
        }
    }
    void shut() {
        uiCue(asPack ? "pack_close" : "ui_back");
        held = {};
        sheet.hide();
        sheetOnly = false;
        takingAll = false;
        index = -1;
        open = false;
        ui->setFocus(nullptr); // so Enter and the pad are the game's again
        page->hide(UiTransition::None);
        hand->setVisible(false);
    }

    // The slot the keys work on: the one with the focus, or under the mouse when that is what is used.
    SlotNode* current() const {
        SlotNode* focus = dynamic_cast<SlotNode*>(ui->focused());
        if (ui->focusVisible()) return focus;
        if (mend && ui->hovered() == mend) return nullptr;
        SlotNode* mouse = dynamic_cast<SlotNode*>(ui->hovered());
        return mouse ? mouse : focus;
    }
    void setStart() {
        SlotNode* first = packSlots.empty() ? nullptr : packSlots.front();
        if (index >= 0 && !caseSlots.empty()) {
            first = caseSlots.front();
            for (SlotNode* s : caseSlots)
                if (!loot->at(s->slot, index).empty()) {
                    first = s;
                    break;
                }
        }
        ui->setFocus(first);
    }

    // --- What it shows ---
    void fit(UiNode& grid, std::vector<SlotNode*>& slots, Where w, int columns) {
        const Store* store = loot->store(w, index);
        const size_t want = store ? store->slots.size() : 0;
        while (slots.size() < want) slots.push_back(&grid.add<SlotNode>(*this, Loot::Slot{w, static_cast<int>(slots.size())}));
        for (size_t i = 0; i < slots.size(); ++i) slots[i]->setVisible(i < want && (w != Where::Kit || i != Pack::kTool || hasTools(loot->data())));
        grid.setWidth(px(static_cast<float>(columns) * (kSlot.x + kGap) - kGap));
    }
    void showCase() {
        const Store* store = loot->store(Where::Case, index);
        if (!store) index = -1;
        casePanel->setVisible(store != nullptr);
        if (!store) return;
        fit(*caseGrid, caseSlots, Where::Case, store->slots.size() > 8 ? kBagColumns : kCaseColumns);
        const Loot::Case& c = loot->cases()[static_cast<size_t>(index)];
        setText(*caseName, c.name);
        setText(*allButton, pad || !looting() ? "Take all" : "E  Take all");
        float kg = 0.0f; // of what you have seen
        for (size_t i = 0; i < store->slots.size(); ++i) kg += kgOf(loot->data(), loot->at({Where::Case, static_cast<int>(i)}, index));
        setText(*caseKg, loot->searching(c) ? "Searching" : store->empty() ? "Empty" : kilos(kg));
    }
    void showKit() {
        kitPanel->setVisible(showsKit());
        fit(*kitGrid, kitSlots, Where::Kit, 3);
        setText(*kitKg, kilos(loot->pack.kit.weight(loot->data())));
        if (!vest) return;
        const VestRepair v = open && showsKit() && repair && !sheet.visible() ? repair(false) : VestRepair{};
        const bool damaged = v.current < v.maximum;
        vest->setVisible(v.maximum > 0.0f);
        mend->setVisible(damaged).setEnabled(damaged && v.restored > 0.0f && !held.count);
        if (ui->focused() == mend && !mend->enabled() && showsKit() && !sheet.visible()) ui->setFocus(kitSlots[Pack::kVest]);
        if (v.maximum <= 0.0f) return;
        setText(*condition, number("Vest  %.0f", std::floor(v.current)) + number(" / %.0f", v.maximum));
        setText(*cost, !damaged ? "" : v.plates <= 0 ? "Need 1 Shell plate" : "1 Shell plate");
        setText(*mend, v.restored > 0.0f ? number("Repair +%.0f", std::ceil(v.restored)) : "Repair");
    }
    void show(SlotNode& n) {
        const bool was = std::exchange(n.hidden, loot->hidden(n.slot, index));
        const ItemDef* part = held.count > 0 && parts.fit ? loot->data().find(held.item) : nullptr;
        const bool source = held.count > 0 && held.from == n.slot;
        n.lit = source || (part && part->kind == ItemKind::Mod && gunPlace(n.slot) && part->isFor(loot->at(n.slot, index).item) && loot->at(n.slot, index).free == 0);
        if (n.slot.where == Where::Case) {
            const Loot::Case* c = index >= 0 ? &loot->cases()[static_cast<size_t>(index)] : nullptr;
            n.looking = c && n.hidden && n.slot.index == c->searched ? std::max(loot->searchProgress(*c), 0.02f) : 0.0f;
            if (was && !n.hidden && c) {
                const ItemDef* d = loot->data().find(loot->at(n.slot, index).item);
                n.colour = d && d->kind == ItemKind::Core ? vec3(kCore) : vec3(kCream);
                n.age = 0.0f;
            }
        }
        n.show(loot->data(), loot->at(n.slot, index), source ? held.count : 0,
               n.slot.where == Where::Kit ? takesName(loot->pack.kit.use(n.slot.index)) : "");
    }
    void refresh(const Load& load) {
        showCase();
        showKit();
        fit(*packGrid, packSlots, Where::Pack, kPackColumns);
        fit(*pouchGrid, pouchSlots, Where::Pouch, std::max(static_cast<int>(loot->pack.pouch.slots.size()), 1));
        for (const auto* slots : {&caseSlots, &kitSlots, &packSlots, &pouchSlots})
            for (SlotNode* s : *slots) show(*s);

        if (sheet.visible()) place();

        const LootData& data = loot->data();
        const float kg = loot->pack.bag.weight(data), most = loot->pack.carries;
        setText(*packKg, number("%.1f", kg) + number(" of %.0f kg", most));
        bar->share = most > 0.0f ? kg / most : 0.0f;
        // The steps of the movement page of the design; PlayerMotor holds to them.
        std::string line = kilos(load.total) + " with your guns. ";
        const std::string speed = number("Speed %.0f%%", 100.0 * load.speed);
        if (load.total > 45.0f) line += "Walking only.";
        else if (load.total > 30.0f) line += speed + ", no slide, slower sprint.";
        else if (load.total > 15.0f) line += speed + ".";
        else line += "It does not slow you.";
        setText(*loadLine, line);

        const SlotNode* at = current();
        Stack s = held.count > 0 ? loot->at(held.from, index) : at ? loot->at(at->slot, index) : Stack{};
        if (held.count > 0) s = s.split(held.count);
        const ItemDef* d = s.empty() ? nullptr : data.find(s.item);
        if (d) card.show({.thing = s});
        card.box().opacity = d ? 1.0f : 0.0f; // it keeps its place, so nothing jumps
        setText(*messageLine, messageLeft > 0.0f ? message : "");

        if (sheet.visible() && held.count == 0 && (!at || sheet.owns(ui->focused()) || sheet.owns(ui->hovered()))) {
            setText(*hints, pad ? "A  put on     X  take off\nB  close" : "Enter or click  put on     F or right click  take off\nG or Esc  close the parts     Tab  close all");
        } else if (held.count > 0) {
            const char* placeAt = !at ? "put here" : at->slot == held.from ? "put back"
                : parts.fit && isPart(held.item) && gunPlace(at->slot) && gunAt(at->slot) ? "fit part" : destination(at->slot.where);
            std::string first = std::string(pad ? "A  " : "Enter or click  ") + placeAt;
            if (held.count > 1) first += pad ? "     X  half" : "     F or right click  half";
            if (!sheet.visible()) first += pad ? "     Y  drop" : "     G  drop";
            setText(*hints, first + "\n" + (at ? quickHint(held.from) : "") + (pad ? "B  put back" : "Esc  put back"));
        } else if (mend && mend->enabled() && (ui->focusVisible() ? ui->focused() : ui->hovered()) == mend) {
            setText(*hints, pad ? "A  repair vest     B  close" : "Enter or click  repair vest     Tab or Esc  close");
        } else if (at && !s.empty()) {
            std::string first = pad ? "A  take" : "Enter or click  take";
            if (parts.fit && gunAt(at->slot)) first += pad ? "     X  parts" : "     F or right click  parts";
            else if (s.count > 1) first += pad ? "     X  take half" : "     F or right click  half";
            if (!sheet.visible()) first += pad ? "     Y  drop" : "     G  drop";
            else if (!pad) first += "     G  close the parts";
            setText(*hints, first + "\n" + quickHint(at->slot) + (pad ? "B  close" : "Tab or Esc  close"));
        } else {
            setText(*hints, pad ? "B  close" : "Tab or Esc  close");
        }
    }
    void showHand(vec2 mouse) {
        hand->setVisible(held.count > 0);
        if (held.count <= 0) return;
        hand->show(loot->data(), {.item = held.item, .count = held.count});
        vec2 at = mouse / ui->scale() - vec2(50.0f, 46.0f); // under the cursor
        if (ui->focusVisible() && ui->focused()) {
            const UiRect& r = ui->focused()->rect();
            at = r.pos + vec2(16.0f, -14.0f); // lifted a little out of it
        }
        const vec2 room = ui->size() - vec2(120.0f, 100.0f);
        hand->anchorTo(anchor::TopLeft, glm::clamp(at, vec2(8.0f), glm::max(room, vec2(8.0f))));
    }
};

void PackScreen::build(Scene& scene, Loot& loot, std::function<void()> closed) {
    m = std::make_shared<Impl>();
    Impl* self = m.get(); // the nodes live in the scene's tree, as in Menu
    m->ui = &scene.ui();
    m->loot = &loot;
    m->closed = std::move(closed);

    m->page = &scene.ui().root().add<Impl::Page>(*m);
    m->page->onBack([self] {
        if (self->held.count > 0) self->held = {};
        else if (self->sheet.visible() && !self->sheetOnly) self->closeSheet();
        else self->leave();
        return true;
    });
    const auto panel = [&](vec2 at, vec2 offset) -> UiPanel& {
        UiPanel& p = m->page->add<UiPanel>();
        p.anchorTo(at, offset).setPadding(UiEdges(kInset, 16.0f)).setGap(10.0f);
        panelLook(p);
        return p;
    };
    const auto head = [&](UiNode& parent, const char* title, const char* icon, UiLabel*& name, UiLabel*& value) {
        UiNode& row = parent.add<UiNode>();
        plateLook(row, false);
        row.row().setAlign(UiAlign::Center).setGap(12.0f).setPadding(UiEdges(14.0f, 5.0f));
        picture(row, sign(icon), vec2(28.0f), kInk);
        name = &label(row, title, 26.0f, kInk, true);
        name->setWidth(fill());
        value = &label(row, "", 21.0f, kInk);
        value->wrap = false;
    };

    // The case on the left, what you carry on the right: the middle stays free, the machines don't wait.
    UiPanel& left = panel(anchor::Left, {kMargin, 0.0f});
    m->casePanel = &left;
    UiLabel* packName = nullptr;
    head(left, "", "case", m->caseName, m->caseKg);
    m->caseGrid = &left.add<UiNode>();
    m->caseGrid->row().setWrap().setGap(kGap);
    UiButton& all = button(left, "Take all");
    m->allButton = &all;
    ceramicLook(all.style);
    all.setId("pack_take_all");
    all.onClick([self] { self->takeAll(); });

    // Without a case, what you wear and hold is in its place.
    UiPanel& worn = panel(anchor::Left, {kMargin, 0.0f});
    m->kitPanel = &worn;
    UiLabel* kitName = nullptr;
    head(worn, "On you", "kit", kitName, m->kitKg);
    m->kitGrid = &worn.add<UiNode>();
    m->kitGrid->row().setWrap().setGap(kGap);

    // From the top, so it ends above the gun's block of the HUD.
    UiPanel& right = panel(anchor::TopRight, {-kMargin, kMargin});
    m->packPanel = &right;
    head(right, "Pack", "pack", packName, m->packKg);
    m->bar = &right.add<Bar>();
    m->bar->setHeight(px(12.0f));
    m->packGrid = &right.add<UiNode>();
    m->packGrid->row().setWrap().setGap(kGap);
    UiNode& pouch = right.add<UiNode>();
    pouch.row().setGap(18.0f).setAlign(UiAlign::Center).setMargin(UiEdges(0.0f, 6.0f, 0.0f, 0.0f));
    m->pouchGrid = &pouch.add<UiNode>();
    m->pouchGrid->row().setWrap().setGap(kGap);
    UiNode& about = pouch.add<UiNode>();
    about.setWidth(px(3.0f * (kSlot.x + kGap) - 18.0f)).setGap(3.0f); // no wider than the slots above
    label(about, "Dry pouch", 23.0f, kCream, true);
    label(about, "Small things, up to " + number("%.0f kg", loot.data().rules.pouchSlotKg) + " in a slot. It stays yours if you go down.", 18.5f, kSoft);
    // These keep their height, so nothing jumps when a line comes or goes.
    m->loadLine = &label(right, "", 20.0f, kCream);
    m->loadLine->setHeight(px(24.0f));
    m->card.build(right, ItemCard::Shape::Small, loot.data(), nullptr);
    m->card.setHigh(118.0f);
    m->messageLine = &label(right, "", 19.0f, kCream, true);
    m->messageLine->setHeight(px(24.0f));
    m->hints = &right.add<KeyHints>();
    m->hints->size = 16.0f;
    m->hints->setHeight(px(52.0f));

    m->hand = &m->page->add<InHand>();
    m->hand->setVisible(false);

    m->refresh({});
    m->page->setVisible(false);
}

void PackScreen::useParts(Parts parts) {
    if (!m) return;
    Impl* self = m.get();
    m->parts = std::move(parts);
    m->sheet.build(*m->page, m->loot->data(), m->parts.renderer, m->parts.art,
                   {.guns = [self] { return self->sheetGuns(); },
                    .count = [self](const std::string& id) { const Pack& p = self->loot->pack; return p.bag.count(id) + p.pouch.count(id) + p.kit.count(id); },
                    .fit = [self](int key, GunSlot slot, const std::string& id, std::string* why) {
                        const ItemDef* d = self->gunAt({Where::Kit, key});
                        return d ? self->parts.fit(weaponOf(d->id), slot, id, why) : FitAnswer::Refused;
                    },
                    .close = [self] { self->sheetOnly ? self->leave() : self->closeSheet(); },
                    .given = [self] { self->held = {}; },
                    .takesTime = true});
    m->sheet.panel().layout.absolute = true;
    m->hand->setIndexInParent(m->page->children().size()); // over it
}

void PackScreen::useRepair(std::function<VestRepair(bool)> repair) {
    if (!m) return;
    m->repair = std::move(repair);
    if (!m->vest) {
        // Keep repair directly under the vest, using the full row when boots finish the row above.
        m->vest = &m->kitGrid->add<UiNode>();
        const float columns = hasTools(m->loot->data()) ? 2.0f : 3.0f;
        m->vest->setSize(px(columns * (kSlot.x + kGap) - kGap), px(kSlot.y)).setGap(3.0f);
        m->condition = &label(*m->vest, "", 20.0f, kCream, true);
        m->cost = &label(*m->vest, "", 18.0f, kSoft);
        m->mend = &button(*m->vest, "Repair", 19.0f);
        m->mend->setId("pack_repair").setHeight(px(42.0f));
        m->mend->onClick([self = m.get()] { self->repairVest(); });
    }
    m->showKit();
}

bool PackScreen::hasParts() const { return m && m->parts.fit; }
GunSheet* PackScreen::parts() { return hasParts() ? &m->sheet : nullptr; }

void PackScreen::openParts(int gun) {
    if (!hasParts()) return;
    open(-1);
    for (const SheetGun& g : m->sheetGuns())
        if (g.gun == gun) {
            m->openSheet({Where::Kit, g.key});
            m->sheetOnly = true;
            return;
        }
}

void PackScreen::setLeft(std::function<bool()> left) {
    if (m) m->left = std::move(left);
}

void PackScreen::open(int caseIndex) {
    if (!m) return;
    m->held = {};
    m->message.clear();
    m->messageLeft = 0.0f;
    m->index = m->loot->store(Where::Case, caseIndex) ? caseIndex : -1;
    for (Impl::SlotNode* s : m->caseSlots) s->hidden = false, s->age = kShowTime; // of the case before
    m->open = m->wait = true;
    if ((m->asPack = m->index < 0)) uiCue("pack_open");
    m->refresh({m->loot->carried(), 1.0f});
    m->page->show(UiTransition::Fade, 0.10f);
    m->ui->setFocusVisible(true); // until the mouse moves
    m->setStart();
}

void PackScreen::close() {
    if (visible()) m->shut();
}

bool PackScreen::visible() const { return m && m->open; }
int PackScreen::openCase() const { return visible() ? m->index : -1; }

void PackScreen::update(Input& in, const Load& load, float dt) {
    if (!visible()) return;
    m->pad = in.lastDevice() == InputDevice::Gamepad;
    m->messageLeft -= dt;
    // You walked off, or it is gone.
    if (m->index >= 0 && !m->loot->store(Where::Case, m->index)) {
        m->index = -1;
        if (m->held.from.where == Where::Case) m->held = {};
        m->casePanel->setVisible(false);
        m->setStart();
    }
    // The hand can't hold more than its slot still has.
    if (m->held.count > 0) {
        const Stack s = m->loot->at(m->held.from, m->index);
        if (s.item != m->held.item) m->held = {};
        else m->held.count = std::min(m->held.count, s.count);
    }

    struct Act {
        Key key;
        GamepadButton button;
        void (*run)(Impl&, const Loot::Slot&);
    };
    const bool looting = m->looting();
    const Act kActs[] = {
        {SDL_SCANCODE_F, SDL_GAMEPAD_BUTTON_WEST, [](Impl& i, const Loot::Slot& s) { i.half(s); }},
        {SDL_SCANCODE_G, SDL_GAMEPAD_BUTTON_NORTH,
         [](Impl& i, const Loot::Slot& s) {
             if (i.held.count <= 0) i.pick(s, false);
             if (i.held.count > 0) i.drop();
         }},
        {looting ? SDL_SCANCODE_R : SDL_SCANCODE_E, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
         [](Impl& i, const Loot::Slot& s) {
             if (i.held.count <= 0) i.pick(s, false);
             if (i.held.count > 0) i.send();
         }},
    };
    const bool opening = m->wait;
    if (m->wait) // E or X opened the case: that press is not one for the slots
        m->wait = in.held(SDL_SCANCODE_E) || std::any_of(std::begin(kActs), std::end(kActs), [&](const Act& a) { return in.held(a.key) || in.held(a.button); });
    // Take all belongs to the container, even when the pointer is between slots.
    if (looting && in.pressed(SDL_SCANCODE_E)) {
        in.consumePress(SDL_SCANCODE_E);
        if (!opening) m->takeAll();
    }
    Impl::SlotNode* at = m->current();
    if (m->sheet.visible() && !m->wait) {
        // G closes what G opened, so that it never drops anything here.
        if (in.pressed(SDL_SCANCODE_G)) {
            in.consumePress(SDL_SCANCODE_G);
            if (m->held.count > 0) m->held = {};
            m->sheetOnly ? m->leave() : m->closeSheet();
            if (!visible()) return;
        }
        if (in.pressed(SDL_GAMEPAD_BUTTON_NORTH)) in.consumePress(SDL_GAMEPAD_BUTTON_NORTH);
        if ((in.pressed(SDL_SCANCODE_F) || in.pressed(SDL_GAMEPAD_BUTTON_WEST)) && m->held.count == 0 && m->sheet.offFocused()) at = nullptr;
    }
    for (const Act& a : kActs) {
        const bool now = in.pressed(a.key) || in.pressed(a.button);
        in.consumePress(a.key);
        in.consumePress(a.button);
        if (now && !m->wait && at) a.run(*m, at->slot);
    }
    if (in.rawPressed(MouseButton::Right) && !m->sheet.offRight(m->ui->hovered()))
        if (const auto* under = dynamic_cast<Impl::SlotNode*>(m->ui->hovered())) m->half(under->slot);

    if (m->takingAll && m->index >= 0 && m->held.count == 0 && m->loot->cases()[static_cast<size_t>(m->index)].searched != m->taken) m->takeAll();
    if (m->sheet.visible()) {
        m->sheet.hold(m->held.count > 0 ? m->held.item : std::string());
        m->sheet.update(m->parts.change(), m->parts.share(), dt);
        if (!visible()) return;
    }
    m->refresh(load);
    if (!m->ui->focused()) m->setStart();
    m->card.update(dt);
    m->showHand(in.mousePosition());
}

} // namespace wl
