#include "PackScreen.h"
#include <algorithm>
#include <cstdio>
#include <utility>

namespace wl {

namespace {

// The cream of the HUD page. No amber anywhere here: that means a weak point.
const vec4 kCream = color::hex(0xece9e2, 1.0f), kSoft = color::hex(0xb4b6b2, 1.0f);
const vec4 kPanel = vec4(0.035f, 0.045f, 0.05f, 0.90f), kBox = vec4(0.035f, 0.045f, 0.05f, 0.62f), kTrack = vec4(1.0f, 1.0f, 1.0f, 0.16f);
constexpr float kMargin = 36.0f, kGap = 8.0f, kInset = 20.0f; // units
const vec2 kSlot(116.0f, 100.0f);
constexpr int kPackColumns = 5, kCaseColumns = 2, kBagColumns = 4; // a case has 8 slots, a lost pack up to 20
constexpr float kDragStart = 6.0f; // units the mouse moves before a press becomes a drag
const vec2 kGun(230.0f, 126.0f); // what Hud::gun takes up in the corner
constexpr float kMessageTime = 4.0f, kFadeTime = 4.0f; // s

using Where = Loot::Where;

std::string number(const char* format, double v) {
    char b[32];
    std::snprintf(b, sizeof(b), format, v);
    return b;
}
std::string kilos(float kg) { return number("%.1f kg", kg); }

vec4 kindColour(ItemKind k) {
    switch (k) {
    case ItemKind::Scrap: return color::hex(0x9b958b, 1.0f);
    case ItemKind::Part: return color::hex(0x6f8791, 1.0f);
    case ItemKind::Mod: return color::hex(0xdfe4e6, 1.0f);
    case ItemKind::Power: return color::hex(0x6fa9c9, 1.0f);
    case ItemKind::Goods: return color::hex(0xc07a6c, 1.0f);
    default: return color::hex(0xe6e0cf, 1.0f);
    }
}

UiLabel& label(UiNode& parent, const std::string& text, float size, vec4 colour, bool bold = false) {
    UiLabel& l = parent.add<UiLabel>(text);
    l.setFontSize(size).setColor(colour);
    l.rich = false;
    l.bold = bold;
    return l;
}
void setText(UiLabel& l, const std::string& t) {
    if (l.text() != t) l.setText(t);
}
void flat(UiNode& n, vec4 back, float radius) {
    n.style.normal = {};
    n.style.normal.background = back;
    n.style.hover = n.style.pressed = n.style.focused = n.style.disabled = n.style.normal;
    n.style.shadowColor = vec4(0.0f);
    n.style.radius = radius;
}
void buttonLook(UiStyle& s) {
    s.radius = 6.0f;
    s.shadowColor = vec4(0.0f);
    s.normal = {};
    s.normal.background = vec4(1.0f, 1.0f, 1.0f, 0.05f);
    s.normal.text = kCream;
    s.normal.border = vec4(1.0f, 1.0f, 1.0f, 0.10f);
    s.normal.borderWidth = 1.5f;
    s.hover = s.normal;
    s.hover.background = vec4(1.0f, 1.0f, 1.0f, 0.11f);
    s.hover.border = vec4(vec3(kCream), 0.55f);
    s.pressed = s.focused = s.hover;
    s.focused.border = kCream;
    s.focused.borderWidth = 3.0f;
}

struct Bar : UiNode {
    float share = 0.0f;
    const char* typeName() const override { return "bar"; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
        const vec2 at = p.rect.pos, size = p.rect.size;
        const float w = size.x * math::saturate(share), r = size.y * 0.5f;
        list.rect(at, size, {vec3(kTrack), kTrack.a * p.opacity}, r);
        if (w > 0.5f) list.rect(at, {std::max(w, size.y), size.y}, {vec3(kCream), p.opacity}, r);
    }
};

} // namespace

// --- The pack ---------------------------------------------------------------------------------

struct PackScreen::Impl {
    // One slot. It shows what lies in it and passes what the mouse and the keys do to it on.
    struct SlotNode : UiButton {
        Impl* m;
        Loot::Slot slot;
        UiNode* kind;
        UiLabel *name, *count, *kg;
        vec2 from{0.0f};
        bool dragging = false;

        SlotNode(Impl& owner, Loot::Slot s) : m(&owner), slot(s) {
            focusRing = false; // its border shows it, in cream
            setSize(px(kSlot.x), px(kSlot.y)).setPadding(UiEdges(10.0f, 6.0f, 6.0f, 6.0f));
            kind = &add<UiNode>();
            kind->anchorTo(anchor::TopLeft, {-6.0f, 1.0f}).setSize(px(3.0f), px(kSlot.y - 14.0f));
            name = &label(*this, "", 17.0f, kCream);
            name->setHeight(fill());
            UiNode& foot = add<UiNode>();
            foot.row().setJustify(UiJustify::SpaceBetween);
            count = &label(foot, "", 17.0f, kCream, true);
            kg = &label(foot, "", 16.0f, kSoft);
            for (UiLabel* l : {count, kg}) l->wrap = false;
        }
        const char* typeName() const override { return "pack_slot"; }
        void applyTheme(const UiTheme& theme) override {
            UiButton::applyTheme(theme);
            buttonLook(style);
        }
        void activate(UiContext&) override { m->press(slot); }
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
    Held held;
    std::string message;
    float messageLeft = 0.0f;

    Page* page = nullptr;
    UiNode *casePanel = nullptr, *caseGrid = nullptr, *packGrid = nullptr, *pouchGrid = nullptr, *packPanel = nullptr;
    std::vector<SlotNode*> caseSlots, packSlots, pouchSlots;
    UiLabel *caseName = nullptr, *caseKg = nullptr, *packKg = nullptr, *loadLine = nullptr;
    UiLabel *itemName = nullptr, *itemLine = nullptr, *messageLine = nullptr, *hints = nullptr;
    Bar* bar = nullptr;
    UiNode* hand = nullptr;
    UiLabel* handText = nullptr;

    // --- What can be done ---
    // Loot says in `notice` why something was refused. It stays there for the scene; here is a copy.
    template <typename F> int act(F&& f) {
        const std::string before = std::exchange(loot->notice, {});
        const int n = f();
        if (loot->notice.empty()) loot->notice = before;
        else say(loot->notice);
        return n;
    }
    void say(const std::string& text) {
        message = text;
        messageLeft = kMessageTime;
    }
    void pick(const Loot::Slot& s, bool half) {
        const Stack stack = loot->at(s, index);
        held = {};
        if (!stack.empty()) held = {s, stack.item, half ? (stack.count + 1) / 2 : stack.count};
    }
    void put(const Loot::Slot& to) {
        if (to == held.from) {
            held = {};
            return;
        }
        const int n = act([&] { return loot->move(held.from, to, held.count, index); });
        if (n > 0) held.count -= n; // the rest stays in the hand
        if (held.count <= 0) held = {};
    }
    void press(const Loot::Slot& s) {
        if (!open) return;
        if (held.count > 0) put(s);
        else pick(s, false);
    }
    void half(const Loot::Slot& s) {
        if (held.count > 0) held.count = (held.count + 1) / 2;
        else pick(s, true);
    }
    void drop() {
        act([&] { return loot->drop(held.from, held.count, index); });
        held = {};
    }
    Where opposite(Where w) const { return w == Where::Case ? Where::Pack : index >= 0 ? Where::Case : w == Where::Pack ? Where::Pouch : Where::Pack; }
    void send() {
        act([&] { return loot->moveAny(held.from, opposite(held.from.where), held.count, index); });
        held = {};
    }
    void takeAll() {
        held = {};
        const Store* from = loot->store(Where::Case, index);
        if (!from) return;
        if (from->empty()) return say("There is nothing left in it");
        act([&] {
            int n = 0;
            for (int i = 0; i < static_cast<int>(from->slots.size()); ++i) n += loot->moveAny({Where::Case, i}, Where::Pack, 1 << 20, index);
            return n;
        });
        if (!from->empty()) say("The rest does not fit in the pack");
    }
    void leave() {
        shut();
        if (closed) {
            const auto f = closed;
            f();
        }
    }
    void shut() {
        held = {};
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
        for (size_t i = 0; i < slots.size(); ++i) slots[i]->setVisible(i < want);
        grid.setWidth(px(static_cast<float>(columns) * (kSlot.x + kGap) - kGap));
    }
    void showCase() {
        const Store* store = loot->store(Where::Case, index);
        if (!store) index = -1;
        casePanel->setVisible(store != nullptr);
        if (!store) return;
        fit(*caseGrid, caseSlots, Where::Case, store->slots.size() > 8 ? kBagColumns : kCaseColumns);
        setText(*caseName, loot->cases()[static_cast<size_t>(index)].name);
        setText(*caseKg, store->empty() ? "Empty" : kilos(store->weight(loot->data())));
    }
    void show(SlotNode& n) {
        const Stack s = loot->at(n.slot, index);
        const ItemDef* d = loot->data().find(s.item);
        const int out = held.count > 0 && held.from == n.slot ? held.count : 0;
        const int left = s.count - out;
        const bool some = d && !s.empty();
        setText(*n.name, some ? d->name : "");
        setText(*n.count, some && (left > 1 || (out > 0 && left > 0)) ? "x" + std::to_string(left) : "");
        setText(*n.kg, some ? kilos(d->kg * static_cast<float>(left > 0 ? left : s.count)) : "");
        n.kind->setVisible(some);
        if (some) flat(*n.kind, kindColour(d->kind), 1.5f);
        for (const auto& c : n.children()) c->opacity = left > 0 ? 1.0f : 0.35f;
    }
    void refresh(const Load& load) {
        showCase();
        fit(*packGrid, packSlots, Where::Pack, kPackColumns);
        fit(*pouchGrid, pouchSlots, Where::Pouch, std::max(static_cast<int>(loot->pack.pouch.slots.size()), 1));
        for (const auto* slots : {&caseSlots, &packSlots, &pouchSlots})
            for (SlotNode* s : *slots) show(*s);

        // A very wide screen is too low for the panel above the gun's block: beside it then.
        const bool low = ui->size().y - kMargin - kGun.y < packPanel->rect().max().y;
        packPanel->layout.offset.x = -(kMargin + (low ? kGun.x : 0.0f));

        const LootData& data = loot->data();
        const float kg = loot->pack.bag.weight(data), most = data.rules.packKg;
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
        const Stack s = held.count > 0 ? Stack{held.item, held.count} : at ? loot->at(at->slot, index) : Stack{};
        const ItemDef* d = s.empty() ? nullptr : data.find(s.item);
        setText(*itemName, d ? d->name : "");
        if (d) {
            std::string about = std::string(kindName(d->kind)) + ", " + kilos(d->kg) + " each";
            if (s.count > 1) about += ", " + kilos(d->kg * static_cast<float>(s.count)) + " together";
            about += d->stack > 1 ? ". Up to " + std::to_string(d->stack) + " in a slot." : ". One in a slot.";
            setText(*itemLine, about);
        } else {
            setText(*itemLine, "");
        }
        setText(*messageLine, messageLeft > 0.0f ? message : "");

        const char* to = index >= 0 ? "to or from the case" : "to or from the pouch";
        if (held.count > 0)
            setText(*hints, pad ? "A  put here     X  half     Y  drop\nB  put back"
                                : "Enter or click  put here     F or right click  half     G  drop\nEsc  put back");
        else
            setText(*hints, pad ? std::string("A  take     X  take half     Y  drop\nRB  ") + to + "     B  close"
                                : std::string("Enter or click  take     F or right click  half     G  drop\nE  ") + to + "     Tab or Esc  close");
    }
    void showHand(vec2 mouse) {
        hand->setVisible(held.count > 0);
        if (held.count <= 0) return;
        const ItemDef* d = loot->data().find(held.item);
        setText(*handText, (d ? d->name : held.item) + (held.count > 1 ? " x" + std::to_string(held.count) : ""));
        vec2 at = mouse / ui->scale() + vec2(18.0f, 14.0f);
        if (ui->focusVisible() && ui->focused()) {
            const UiRect& r = ui->focused()->rect();
            at = r.pos + vec2(12.0f, r.size.y - 14.0f);
        }
        const vec2 room = ui->size() - vec2(320.0f, 60.0f); // its size is only known after the layout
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
        else self->leave();
        return true;
    });
    const auto panel = [&](vec2 at, vec2 offset) -> UiPanel& {
        UiPanel& p = m->page->add<UiPanel>();
        p.anchorTo(at, offset).setPadding(UiEdges(kInset, 16.0f)).setGap(10.0f);
        flat(p, kPanel, 10.0f);
        return p;
    };
    const auto head = [&](UiNode& parent, const char* title, UiLabel*& name, UiLabel*& value) {
        UiNode& row = parent.add<UiNode>();
        row.row().setAlign(UiAlign::End).setGap(12.0f);
        name = &label(row, title, 28.0f, kCream, true);
        name->setWidth(fill());
        value = &label(row, "", 23.0f, kCream);
        value->wrap = false;
    };

    // The case on the left, what you carry on the right: the middle stays free, the machines don't wait.
    UiPanel& left = panel(anchor::Left, {kMargin, 0.0f});
    m->casePanel = &left;
    UiLabel* packName = nullptr;
    head(left, "", m->caseName, m->caseKg);
    m->caseGrid = &left.add<UiNode>();
    m->caseGrid->row().setWrap().setGap(kGap);
    UiButton& all = left.add<UiButton>("Take all");
    buttonLook(all.style);
    all.focusRing = false;
    all.style.fontSize = 21.0f;
    all.style.bold = true;
    all.setPadding(UiEdges(16.0f, 9.0f)).setId("pack_take_all");
    all.onClick([self] { self->takeAll(); });

    // From the top, so it ends above the gun's block of the HUD.
    UiPanel& right = panel(anchor::TopRight, {-kMargin, kMargin});
    m->packPanel = &right;
    head(right, "Pack", packName, m->packKg);
    m->bar = &right.add<Bar>();
    m->bar->setHeight(px(8.0f));
    m->packGrid = &right.add<UiNode>();
    m->packGrid->row().setWrap().setGap(kGap);
    UiNode& pouch = right.add<UiNode>();
    pouch.row().setGap(18.0f).setAlign(UiAlign::Center).setMargin(UiEdges(0.0f, 6.0f, 0.0f, 0.0f));
    m->pouchGrid = &pouch.add<UiNode>();
    m->pouchGrid->row().setWrap().setGap(kGap);
    UiNode& about = pouch.add<UiNode>();
    about.setWidth(px(3.0f * (kSlot.x + kGap) - 18.0f)).setGap(3.0f); // no wider than the slots above
    label(about, "Dry pouch", 23.0f, kCream, true);
    label(about, "Small things, up to " + number("%.0f kg", loot.data().rules.pouchSlotKg) + " in a slot. It stays yours if you go down.", 18.0f, kSoft);
    // These keep their height, so nothing jumps when a line comes or goes.
    m->loadLine = &label(right, "", 19.0f, kCream);
    m->loadLine->setHeight(px(24.0f));
    UiNode& item = right.add<UiNode>();
    item.setGap(2.0f);
    m->itemName = &label(item, "", 21.0f, kCream, true);
    m->itemName->setHeight(px(26.0f));
    m->itemLine = &label(item, "", 18.0f, kSoft);
    m->itemLine->setHeight(px(23.0f));
    m->messageLine = &label(right, "", 19.0f, kCream, true);
    m->messageLine->setHeight(px(24.0f));
    m->hints = &label(right, "", 17.0f, kSoft);
    m->hints->setHeight(px(44.0f));

    m->hand = &m->page->add<UiNode>();
    m->hand->setPadding(UiEdges(10.0f, 5.0f));
    m->hand->anchorTo(anchor::TopLeft);
    flat(*m->hand, vec4(vec3(kCream), 0.96f), 5.0f);
    m->handText = &label(*m->hand, "", 19.0f, color::hex(0x14181a, 1.0f), true);
    m->handText->wrap = false;
    m->hand->setVisible(false);

    m->refresh({});
    m->page->setVisible(false);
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
    m->open = m->wait = true;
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
    static constexpr Act kActs[] = {
        {SDL_SCANCODE_F, SDL_GAMEPAD_BUTTON_WEST, [](Impl& i, const Loot::Slot& s) { i.half(s); }},
        {SDL_SCANCODE_G, SDL_GAMEPAD_BUTTON_NORTH,
         [](Impl& i, const Loot::Slot& s) {
             if (i.held.count <= 0) i.pick(s, false);
             if (i.held.count > 0) i.drop();
         }},
        {SDL_SCANCODE_E, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
         [](Impl& i, const Loot::Slot& s) {
             if (i.held.count <= 0) i.pick(s, false);
             if (i.held.count > 0) i.send();
         }},
    };
    if (m->wait) // E or X opened the case: that press is not one for the slots
        m->wait = std::any_of(std::begin(kActs), std::end(kActs), [&](const Act& a) { return in.held(a.key) || in.held(a.button); });
    Impl::SlotNode* at = m->current();
    for (const Act& a : kActs) {
        const bool now = in.pressed(a.key) || in.pressed(a.button);
        in.consumePress(a.key);
        in.consumePress(a.button);
        if (now && !m->wait && at) a.run(*m, at->slot);
    }
    if (in.rawPressed(MouseButton::Right))
        if (const auto* under = dynamic_cast<Impl::SlotNode*>(m->ui->hovered())) m->half(under->slot);

    m->refresh(load);
    if (!m->ui->focused()) m->setStart();
    m->showHand(in.mousePosition());
}

// --- While playing ----------------------------------------------------------------------------

struct LootHud::Impl {
    // Comes with a change and fades after a while, as the HUD page asks of everything.
    struct Weight : UiNode {
        std::string shown;
        float age = 0.0f;
        void update(UiContext& ctx, float dt) override {
            UiNode::update(ctx, dt);
            age += dt;
            opacity = math::saturate((kFadeTime + 0.5f - age) / 0.5f);
        }
    };
    UiNode *all = nullptr, *prompt = nullptr, *promptBox = nullptr;
    UiLabel *promptText = nullptr, *kg = nullptr;
    Bar* bar = nullptr;
    Weight* weight = nullptr;
};

void LootHud::build(Scene& scene) {
    m = std::make_shared<Impl>();
    UiNode& all = scene.ui().root().add<UiNode>();
    all.layout.absolute = true;
    all.setSize(percent(100), percent(100));
    m->all = &all;

    m->prompt = &all.add<UiNode>();
    m->prompt->anchorTo(anchor::Bottom, {0.0f, -150.0f}).setAlign(UiAlign::Center).setGap(10.0f);
    m->promptBox = &m->prompt->add<UiNode>();
    m->promptBox->setPadding(UiEdges(16.0f, 8.0f));
    flat(*m->promptBox, kBox, 6.0f);
    m->promptText = &label(*m->promptBox, "", 23.0f, kCream);
    m->promptText->wrap = false;
    m->bar = &m->prompt->add<Bar>();
    m->bar->setSize(px(260.0f), px(8.0f));
    m->prompt->setVisible(false);

    m->weight = &all.add<Impl::Weight>();
    m->weight->anchorTo(anchor::BottomRight, {-kMargin, -(kMargin + kGun.y + 12.0f)}).setPadding(UiEdges(12.0f, 6.0f));
    flat(*m->weight, kBox, 6.0f);
    m->kg = &label(*m->weight, "", 21.0f, kCream, true);
    m->kg->wrap = false;
}

void LootHud::update(const LootHudState& s) {
    if (!m) return;
    m->all->setVisible(s.visible);
    const bool opening = s.progress > 0.0f;
    m->prompt->setVisible(opening || !s.prompt.empty());
    m->promptBox->setVisible(!s.prompt.empty());
    setText(*m->promptText, s.prompt);
    m->bar->setVisible(opening);
    m->bar->share = s.progress;
    const std::string kg = number("%.0f", s.kg) + number(" of %.0f kg", s.mostKg);
    if (kg != m->weight->shown) {
        m->weight->shown = kg;
        m->weight->age = 0.0f;
        m->weight->opacity = 1.0f;
        setText(*m->kg, kg);
    }
}

} // namespace wl
