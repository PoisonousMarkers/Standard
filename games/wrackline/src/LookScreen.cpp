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

// The toggle sits below the mirror, far from the first row in spatial navigation.
struct LookButton : UiButton {
    using UiButton::UiButton;
    UiButton* toPage = nullptr;
    bool navigate(UiContext& ctx, int dx, int) override {
        if (dx >= 0 || !toPage) return false;
        ctx.setFocus(toPage);
        return true;
    }
};

struct SetButton : LookButton {
    const LookChoice& helmet;
    std::array<vec3, kLookColours> palette{};
    bool selected = false;
    SetButton(const LookChoice& c, const LookData& data) : LookButton(c.name), helmet(c) {
        for (size_t i = 0; i < palette.size(); ++i) {
            const auto slot = static_cast<LookSlot>(i + kLookParts);
            if (const LookChoice* dye = data.find(slot, c.id)) palette[i] = dye->shown;
        }
    }
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
        UiButton::draw(ctx, list, p);
        const float s = p.scale, width = p.rect.size.x - 16*s;
        const vec2 start = p.rect.pos + vec2(8*s, p.rect.size.y - 11*s);
        float x = 0;
        for (size_t i = 0; i < palette.size(); ++i) {
            const float share = i == 0 ? .50f : i == 1 ? .32f : .18f;
            list.rect(start + vec2(x, 0), {width*share, 6*s}, vec4(palette[i], p.opacity), 0);
            x += width*share;
        }
        if (selected) list.rect(p.rect.pos, p.rect.size, vec4(0.0f), 8*s, 3*s, {vec3(kCream), p.opacity});
    }
};

// One part or colour. A ring round what you look at, a bar under what you have on.
struct ChoiceButton : LookButton {
    const LookChoice* choice = nullptr;
    bool chosen = false, on = false, yours = true;
    explicit ChoiceButton(const LookChoice& c) : LookButton(static_cast<size_t>(c.slot) < kLookParts ? c.name : ""), choice(&c) {}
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
    std::optional<Dress> stagedMix;
    UiButton* focusAfterLayout = nullptr;

    bool collection = false, whole = false;
    UiScrollView* pages[2]{};
    UiButton* toggle = nullptr;
    std::vector<SetButton*> sets;
    Looking* picture = nullptr;
    std::vector<ChoiceButton*> buttons;
    UiLabel *name = nullptr, *about = nullptr, *price = nullptr;
    UiButton* act = nullptr;

    ChoiceButton* buttonOf(const LookChoice* c) const {
        for (ChoiceButton* b : buttons)
            if (b->choice == c) return b;
        return nullptr;
    }
    void page(bool setsPage) {
        stagedMix.reset();
        focusAfterLayout = nullptr;
        collection = setsPage;
        pages[collection]->setScroll(0);
        pages[0]->setVisible(!collection);
        pages[1]->setVisible(collection);
        setText(*toggle, collection ? "Back to standard pieces" : "Explore sets");
        tried = nullptr;
        whole = false;
        mirror.look(LookMirror::Near::All);
    }
    void preview(const LookChoice& c) {
        stagedMix.reset();
        tried = &c;
        whole = true;
        mirror.look(LookMirror::Near::All);
    }
    void look(const LookChoice& c) {
        stagedMix.reset();
        whole = false;
        tried = &c;
        mirror.look(c.slot == LookSlot::Helmet ? LookMirror::Near::Head : c.slot == LookSlot::Arms ? LookMirror::Near::Arms : c.slot == LookSlot::Legs ? LookMirror::Near::Legs : LookMirror::Near::All);
    }
    void put() {
        if (!tried || stagedMix) return;
        if (whole) {
            if (setOn(*tried)) return;
            wardrobe->putSet(tried->collection);
            if (screen->say) screen->say("You put on the " + tried->name + " set");
            if (screen->changed) screen->changed();
            return;
        }
        if (isOn(*tried)) return;
        const bool buys = !wardrobe->owns(*tried);
        if (const Can can = wardrobe->put(*tried, *town); !can) {
            if (screen->say) screen->say(can.why);
            return;
        }
        if (screen->say) screen->say(buys ? tried->name + " is yours" : "You put on: " + tried->name);
        if (screen->changed) screen->changed();
    }
    bool setOn(const LookChoice& c) const {
        for (size_t s = 0; s < kLookSlots; ++s)
            if (wardrobe->worn(static_cast<LookSlot>(s)).collection != c.collection) return false;
        return true;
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
        for (SetButton* b : sets) b->selected = whole && &b->helmet == tried;
        for (ChoiceButton* b : buttons) b->chosen = !whole && b->choice == tried, b->on = isOn(*b->choice), b->yours = wardrobe->owns(*b->choice);
        const LookChoice& c = tried ? *tried : wardrobe->worn(LookSlot::Helmet);
        const bool yours = wardrobe->owns(c), on = whole ? setOn(c) : isOn(c);
        setText(*name, std::string(whole ? "Set" : lookSlotName(c.slot)) + ": " + c.name);
        setText(*about, c.about);
        about->setVisible(!c.about.empty());
        const Can can = wardrobe->canPut(c, *town);
        setText(*price, on ? "You have it on." : yours ? "It is yours." : can ? "Yours for good, also when you go down." : can.why + ".");
        setText(*act, on ? "On" : whole ? "Put on set" : yours ? "Put on" : "Buy for " + town->coins(c.price));
        act->style.normal.text = act->style.hover.text = act->style.focused.text = act->style.pressed.text = can && !on ? kInk : kInkSoft;
        if (stagedMix) {
            setText(*name, "Mixed set");
            about->setVisible(false);
            setText(*price, "Preview only");
            setText(*act, "Preview");
            mirror.show(*stagedMix, wears());
        } else mirror.show(whole ? wardrobe->previewSet(c.collection) : wardrobe->dress(c), wears());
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
        toggle = &button(left, "Explore sets", 20.0f);
        buttonLook(toggle->style);
        toggle->setId("look_collections");
        toggle->onClick([this] {
            page(!collection);
            if (collection && !sets.empty()) focusAfterLayout = sets.front();
            if (!collection && !buttons.empty()) focusAfterLayout = buttons.front();
        });
        for (int page = 0; page < 2; ++page) {
            UiScrollView& view = right.add<UiScrollView>();
            pages[page] = &view;
            view.setVisible(page == 0);
            flat(view, vec4(0.0f), 0.0f);
            view.setHeight(fill()).setGap(8.0f);
            if (page) {
                label(view, "Preview a complete set", 20.0f, kCream, true);
                UiNode& row = view.add<UiNode>();
                row.row().setWrap().setGap(kGap).setPadding(UiEdges(4.0f));
                for (const LookChoice* c : wardrobe->data().of(LookSlot::Helmet)) {
                    if (c->collection == Trim::None) continue;
                    SetButton& b = row.add<SetButton>(*c, wardrobe->data());
                    b.setPadding(UiEdges(14.0f, 9.0f, 14.0f, 18.0f));
                    b.style.fontSize = 20.0f;
                    b.style.bold = true;
                    ceramicLook(b.style);
                    b.setId("look_set_" + c->id);
                    b.onFocus([this, c](bool on) { if (on) preview(*c); });
                    b.onClick([this, c] { preview(*c); ui->setFocus(act); });
                    if (sets.empty()) b.toPage = toggle;
                    sets.push_back(&b);
                }
            }
            for (size_t s = 0; s < kLookSlots; ++s) {
                const LookSlot slot = static_cast<LookSlot>(s);
                label(view, lookSlotName(slot), 20.0f, kCream, true);
                UiNode& row = view.add<UiNode>();
                row.row().setWrap().setGap(kGap + 2.0f).setPadding(UiEdges(4.0f, 0.0f, 4.0f, 8.0f));
                for (const LookChoice* c : wardrobe->data().of(slot)) {
                    if ((c->collection != Trim::None) != (page == 1)) continue;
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
                    if (buttons.empty()) b.toPage = toggle;
                    buttons.push_back(&b);
                }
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
            if (whole && tried) {
                for (SetButton* set : sets)
                    if (&set->helmet == tried) {
                        ui->setFocus(set);
                        return true;
                    }
            }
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
    if (shown) {
        m->page(m->wardrobe->worn(LookSlot::Helmet).collection != Trim::None);
        m->refresh();
    } else m->mirror.leave();
}

void LookScreen::previewSet(const std::string& spec) {
    if (!m || !m->shown || !spec.starts_with("set=")) return;
    const size_t end = spec.find(',');
    const LookChoice* c = m->wardrobe->data().find(LookSlot::Helmet, spec.substr(4, end - 4));
    if (!c || c->collection == Trim::None) return;
    m->page(true);
    m->wantFocus = false;
    m->preview(*c);
    if (end != std::string::npos) {
        m->whole = false;
        m->tried = nullptr;
        m->stagedMix = dressFrom(m->wardrobe->data(), spec);
    }
    m->refresh();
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
    if (UiButton* b = std::exchange(i.focusAfterLayout, nullptr)) {
        i.ui->setFocus(b);
        i.pages[i.collection]->setScroll(0);
    }
    if (std::exchange(i.wantFocus, false) && !i.buttons.empty()) {
        const LookChoice* first = &i.wardrobe->worn(LookSlot::Helmet);
        i.ui->setFocus(i.buttonOf(first));
        i.whole = false;
        i.tried = nullptr, i.mirror.look(LookMirror::Near::All); // all of you, until you choose
    }
}

} // namespace wl
