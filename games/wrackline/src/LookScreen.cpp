#include "LookScreen.h"
#include "Fittings.h"
#include "ItemUi.h"
#include "UiSounds.h"
#include <algorithm>
#include <utility>

namespace wl {

namespace {
constexpr float kSpace = 18.0f, kSwatch = 50.0f;
constexpr float kTurn = 2.4f;  // radians a second, with the keys and the stick
constexpr float kDrag = 0.010f; // radians for a unit the mouse moves

struct Looking : Picture { // turned by pulling at it
    float pulled = 0.0f;
    vec2 last{0.0f};
    const char* typeName() const override { return "looking"; }
    void pointerDown(UiContext&, vec2 pixel) override { last = pixel; }
    void pointerDrag(UiContext&, vec2 pixel) override { pulled += (pixel.x - last.x) / std::max(screenScale(), 0.01f), last = pixel; }
};

// One part or colour. A ring round what you look at, a bar under what you have on.
struct ChoiceButton : UiButton {
    const LookChoice* choice = nullptr;
    bool chosen = false, on = false, yours = true;
    explicit ChoiceButton(const LookChoice& c) : UiButton(static_cast<size_t>(c.slot) < kLookParts ? c.name : ""), choice(&c) {}
    const char* typeName() const override { return "look"; }
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
        const float s = p.scale;
        if (static_cast<size_t>(choice->slot) >= kLookParts) {
            const vec2 size = p.rect.size - vec2(12.0f * s);
            list.rect(p.rect.pos, p.rect.size, vec4(vec3(kTrack), kTrack.a * p.opacity * (hovered() ? 1.8f : 1.0f)), 8.0f * s);
            list.rect(p.rect.pos + vec2(6.0f * s), size, vec4(color::hex(static_cast<u32>(choice->shown.r * 255.0f + 0.5f) << 16 | static_cast<u32>(choice->shown.g * 255.0f + 0.5f) << 8 | static_cast<u32>(choice->shown.b * 255.0f + 0.5f)), p.opacity), 5.0f * s,
                      1.0f * s, {1.0f, 1.0f, 1.0f, 0.25f * p.opacity});
        } else UiButton::draw(ctx, list, p);
        if (!yours) list.rect(p.rect.pos + vec2(p.rect.size.x - 15.0f * s, 5.0f * s), vec2(10.0f * s), {vec3(kPlayer), p.opacity}, 5.0f * s, 1.5f * s, {vec3(kInk), p.opacity});
        if (on) list.rect(p.rect.pos + vec2(8.0f * s, p.rect.size.y + 3.0f * s), {p.rect.size.x - 16.0f * s, 3.0f * s}, {vec3(kCream), p.opacity}, 1.5f * s);
        if (chosen) list.rect(p.rect.pos, p.rect.size, vec4(0.0f), 8.0f * s, 3.0f * s, {vec3(kCream), p.opacity});
    }
};
} // namespace

struct LookScreen::Impl {
    LookScreen* screen = nullptr;
    UiContext* ui = nullptr;
    const Home* home = nullptr;
    Town* town = nullptr;
    Wardrobe* wardrobe = nullptr;
    LookMirror mirror;
    bool shown = false, wantFocus = false;
    const LookChoice* tried = nullptr;

    Looking* picture = nullptr;
    std::vector<ChoiceButton*> buttons;
    UiLabel *name = nullptr, *about = nullptr, *price = nullptr;
    UiButton* act = nullptr;

    ChoiceButton* buttonOf(const LookChoice* c) const {
        for (ChoiceButton* b : buttons)
            if (b->choice == c) return b;
        return nullptr;
    }
    void look(const LookChoice& c) {
        tried = &c;
        mirror.look(c.slot == LookSlot::Helmet ? LookMirror::Near::Head : c.slot == LookSlot::Arms ? LookMirror::Near::Arms : c.slot == LookSlot::Legs ? LookMirror::Near::Legs : LookMirror::Near::All);
    }
    void put() {
        if (!tried || isOn(*tried)) return;
        const bool buys = !wardrobe->owns(*tried);
        if (const Can can = wardrobe->put(*tried, *town); !can) {
            if (screen->say) screen->say(can.why);
            return;
        }
        if (screen->say) screen->say(buys ? tried->name + " is yours" : "You put on: " + tried->name);
        if (screen->changed) screen->changed();
    }
    bool isOn(const LookChoice& c) const { return &wardrobe->worn(c.slot) == &c; }
    // What you take along is what you see yourself in.
    LookMirror::Wears wears() const {
        LookMirror::Wears w;
        const auto& kit = home->pack.kit.slots;
        w.pack = kit[Pack::kPack].item, w.vest = kit[Pack::kVest].item;
        w.quietBoots = kit[Pack::kBoots].item == "quiet_boots";
        return w;
    }
    void refresh() {
        for (ChoiceButton* b : buttons) b->chosen = b->choice == tried, b->on = isOn(*b->choice), b->yours = wardrobe->owns(*b->choice);
        const LookChoice& c = tried ? *tried : wardrobe->worn(LookSlot::Helmet);
        const bool yours = wardrobe->owns(c), on = isOn(c);
        setText(*name, std::string(lookSlotName(c.slot)) + ": " + c.name);
        setText(*about, c.about);
        about->setVisible(!c.about.empty());
        const Can can = wardrobe->canPut(c, *town);
        setText(*price, on ? "You have it on." : yours ? "It is yours." : can ? "Yours for good, also when you go down." : can.why + ".");
        setText(*act, on ? "On" : yours ? "Put on" : "Buy for " + town->coins(c.price));
        act->style.normal.text = act->style.hover.text = act->style.focused.text = act->style.pressed.text = can && !on ? kInk : kInkSoft;
        mirror.show(wardrobe->dress(c), wears());
        picture->image = mirror.picture();
    }

    void build(UiNode& body, Renderer* renderer) {
        UiNode& all = body.add<Coupled>();
        all.row().setGap(kSpace).setHeight(fill());

        UiPanel& left = all.add<UiPanel>();
        left.setPadding(UiEdges(20.0f, 14.0f)).setGap(8.0f).setWidth(percent(42.0f)).setHeight(percent(100));
        panelLook(left);
        picture = &left.add<Looking>();
        picture->setWidth(fill()).setHeight(fill()).setBlocksInput(true);
        picture->fit = Picture::Fit::Whole;
        label(left, "Pull at the picture, or hold A or D, to turn round. On a gamepad: the right stick.", 17.0f, kSoft).setAlign(TextAlign::Center);

        UiPanel& right = all.add<UiPanel>();
        right.setPadding(UiEdges(26.0f, 18.0f)).setGap(12.0f).setWidth(fill()).setHeight(percent(100));
        panelLook(right);
        UiLabel& what = label(right, "Looks change nothing about how you move, carry or get hurt. A blue dot: not yours yet.", 18.0f, kSoft);
        what.setWidth(fill());
        UiScrollView& view = right.add<UiScrollView>();
        flat(view, vec4(0.0f), 0.0f);
        view.setHeight(fill()).setGap(8.0f);
        for (size_t s = 0; s < kLookSlots; ++s) {
            const LookSlot slot = static_cast<LookSlot>(s);
            label(view, lookSlotName(slot), 20.0f, kCream, true);
            UiNode& row = view.add<UiNode>();
            row.row().setWrap().setGap(kGap + 2.0f).setPadding(UiEdges(4.0f, 0.0f, 4.0f, 8.0f));
            for (const LookChoice* c : wardrobe->data().of(slot)) {
                ChoiceButton& b = row.add<ChoiceButton>(*c);
                if (s < kLookParts) buttonLook(b.style), b.setPadding(UiEdges(18.0f, 9.0f));
                else b.setSize(px(kSwatch), px(kSwatch)).setTooltip(c->name);
                b.setId(std::string("look_") + lookSlotId(slot) + "_" + c->id);
                b.onFocus([this, c](bool on) {
                    if (on) look(*c);
                });
                b.onClick([this, c] { // yours: on with it. Else one more press, on what says the price
                    look(*c);
                    if (wardrobe->owns(*c)) put();
                    else ui->setFocus(act);
                });
                buttons.push_back(&b);
            }
        }
        UiNode& foot = right.add<UiNode>();
        foot.row().setAlign(UiAlign::Center).setGap(20.0f);
        UiNode& words = foot.add<UiNode>();
        words.setWidth(fill()).setGap(3.0f);
        name = &label(words, "", 25.0f, kCream, true);
        about = &label(words, "", 19.0f, kSoft);
        price = &label(words, "", 19.0f, kCream);
        for (UiLabel* l : {name, about, price}) l->setWidth(percent(100));
        act = &button(foot, "", 23.0f);
        ceramicLook(act->style);
        act->setWidth(px(250.0f)).setId("look_put");
        act->onClick([this] { put(); });
        act->onBack([this] { // a step back, to what it is about
            ChoiceButton* b = buttonOf(tried);
            if (b) ui->setFocus(b);
            return b != nullptr;
        });
        if (renderer) mirror.build(*renderer);
    }
};

void LookScreen::build(Scene& scene, const Home& home, Town& town, Wardrobe& wardrobe, UiNode& parent, Renderer* renderer) {
    m = std::make_shared<Impl>();
    m->screen = this;
    m->ui = &scene.ui();
    m->home = &home;
    m->town = &town;
    m->wardrobe = &wardrobe;
    m->build(parent, renderer);
}

const LookChoice* LookScreen::tried() const { return m ? m->tried : nullptr; }

void LookScreen::show(bool shown) {
    if (!m) return;
    m->shown = m->wantFocus = shown;
    if (shown) m->tried = nullptr, m->mirror.look(LookMirror::Near::All), m->refresh();
    else m->mirror.leave();
}

void LookScreen::update(Input& in, float dt) {
    if (!m || !m->shown) return;
    Impl& i = *m;
    const float keys = (in.held(SDL_SCANCODE_D) ? 1.0f : 0.0f) - (in.held(SDL_SCANCODE_A) ? 1.0f : 0.0f), stick = in.rightStick().x;
    i.mirror.turn((keys + (std::abs(stick) > 0.15f ? stick : 0.0f)) * kTurn * dt + std::exchange(i.picture->pulled, 0.0f) * kDrag);
    i.refresh();
    // In a panel that is taller than wide its sides are cut off, or the figure would be small.
    const vec2 room = i.picture->rect().size;
    const bool tall = room.x > 0.0f && room.x < room.y;
    i.picture->fit = tall ? Picture::Fit::Cover : Picture::Fit::Whole;
    i.mirror.update(dt, tall ? room.x / room.y : 1.0f);
    i.picture->image = i.mirror.picture();
    if (std::exchange(i.wantFocus, false) && !i.buttons.empty()) {
        const LookChoice* first = &i.wardrobe->worn(LookSlot::Helmet);
        i.ui->setFocus(i.buttonOf(first));
        i.tried = nullptr, i.mirror.look(LookMirror::Near::All); // all of you, until you choose
    }
}

} // namespace wl
