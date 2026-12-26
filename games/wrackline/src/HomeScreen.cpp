#include "HomeScreen.h"
#include "Fittings.h"
#include "TownSounds.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>
#include <utility>

namespace wl {

namespace {

const vec4 kBack = vec4(0.02f, 0.028f, 0.032f, 0.55f);
constexpr float kMargin = 36.0f, kSpace = 16.0f, kInset = 20.0f; // units
// Beside a place the pages are laid out as wide as they need to be, and then drawn a little smaller. PLACEHOLDERS.
constexpr float kBeside = 1600.0f, kSmaller = 0.84f; // units, and times that
constexpr float kLeast = 300.0f;                     // units of the place that are worth showing
constexpr float kNumber = 78.0f; // a column of numbers in a list
constexpr float kRowPicture = 42.0f, kBillPicture = 34.0f, kWanted = 118.0f; // units, of things in a list, a bill, and on a contract
const vec4 kReady = color::hex(0x8edbc2, 1.0f);
constexpr int kCardsInRow = 3;
constexpr float kMessageTime = 5.0f; // s
constexpr float kPulled = 0.5f; // of a trigger, to count as a press
constexpr int kMostTimes = 9999; // what Town builds at once

std::string times(const std::string& name, i64 n) { return n > 1 ? name + " x" + std::to_string(n) : name; }
std::string capital(std::string s) {
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

UiLabel& numberLabel(UiNode& parent, const std::string& text, float size, vec4 colour, float width) {
    UiLabel& l = label(parent, text, size, colour);
    l.setAlign(TextAlign::Right).setWidth(px(width));
    l.wrap = false;
    return l;
}
// A line that takes no room while it has nothing to say.
void setLine(UiLabel& l, const std::string& t) {
    setText(l, t);
    l.setVisible(!t.empty());
}
UiScrollView& scrollView(UiNode& parent) {
    UiScrollView& v = parent.add<UiScrollView>();
    flat(v, vec4(0.0f), 0.0f);
    v.style.normal.accent = vec4(vec3(kCream), 0.35f);
    v.style.hover = v.style.pressed = v.style.focused = v.style.disabled = v.style.normal;
    v.setPadding(UiEdges(0.0f, 0.0f, 16.0f, 0.0f)).setGap(5.0f).setHeight(fill());
    return v;
}
// `off` only looks it: a disabled node can't have the focus, and pressing this one says what is missing.
struct Button : SignButton {
    enum class Kind { Plain, Strong, Dark, Nav, Section }; // Strong: the one thing to do here. Dark: on a plate.
    Kind kind = Kind::Plain;
    bool off = false, chosen = false;
    bool denies = true; // `off` means that pressing it does nothing, and it sounds like that
    float size = 21.0f;
    std::function<bool(int dx, int dy)> steps; // arrows while it has the focus; true: used

    explicit Button(std::string text = "") : SignButton(std::move(text)) {
        focusRing = false; // its border shows it, in cream
        setPadding(UiEdges(16.0f, 9.0f));
    }
    void applyTheme(const UiTheme& theme) override {
        SignButton::applyTheme(theme);
        look();
    }
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
        SignButton::draw(ctx, list, p);
        if (kind == Kind::Nav && chosen) {
            const float line = 2.0f * p.scale;
            list.rect(p.rect.pos + vec2(0, p.rect.size.y - line), {p.rect.size.x, line}, vec4(1, 1, 1, p.opacity));
        }
    }
    void be(Kind k) {
        kind = k;
        look();
    }
    bool navigate(UiContext&, int dx, int dy) override { return steps && steps(dx, dy); }
    void set(bool isOff, bool isChosen) {
        if (isOff == off && isChosen == chosen) return;
        off = isOff;
        chosen = isChosen;
        look();
    }

protected:
    virtual void look() {
        if (kind == Kind::Section) {
            style = {};
            style.radius = 5.0f;
            style.bold = true;
            style.fontSize = size;
            style.clickSound = uiSound("ui_click");
            style.normal.text = chosen ? kInk : kCream;
            style.normal.background = chosen ? color::hex(0xf3f7f6, 1.0f) : color::hex(0x182329, 0.90f);
            style.normal.border = vec4(1,1,1,0.21f);
            style.normal.borderWidth = 1.0f;
            style.hover = style.pressed = style.focused = style.normal;
            style.hover.background = chosen ? vec4(1.0f) : color::hex(0x344850, 1.0f);
            style.pressed = style.hover;
            return;
        }
        if (kind == Kind::Nav) {
            style = {};
            style.fontSize = size;
            style.bold = chosen;
            style.clickSound = uiSound("ui_click");
            style.normal.text = chosen ? vec4(1.0f) : color::hex(0xcad4d8, 1.0f);
            style.hover.text = style.focused.text = style.pressed.text = vec4(1.0f);
            style.hover.background = style.focused.background = vec4(1, 1, 1, 0.13f);
            style.pressed.background = vec4(1, 1, 1, 0.24f);
            return;
        }
        if (chosen || (kind == Kind::Strong && !off)) ceramicLook(style);
        else if (kind == Kind::Dark) darkLook(style);
        else buttonLook(style);
        style.clickSound = uiSound(off && denies ? "ui_deny" : "ui_click");
        style.fontSize = size;
        style.bold = true;
        if (off)
            for (UiVisual* v : {&style.normal, &style.hover, &style.pressed, &style.focused}) v->text = vec4(vec3(kSoft), 0.6f);
    }
};
Button& button(UiNode& parent, const std::string& text, std::function<void()> run, float size = 21.0f) {
    Button& b = parent.add<Button>(text);
    b.size = b.style.fontSize = size;
    b.onClick(std::move(run));
    return b;
}
// One for the mouse alone: a click on it leaves the focus where it is.
Button& mouseButton(UiNode& parent, const std::string& text, std::function<void()> run, float size = 21.0f) {
    Button& b = button(parent, text, std::move(run), size);
    b.setFocusable(false);
    return b;
}

// Filled or not: a level you have, or enough of something.
struct Mark : UiNode {
    bool on = false;
    const char* typeName() const override { return "mark"; }
    float value() const override { return on ? 1.0f : 0.0f; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
        const float r = std::min(p.rect.size.x, p.rect.size.y) * 0.5f;
        if (on && p.rect.size.x > 2.0f * p.rect.size.y) list.shadow(p.rect.pos, p.rect.size, {vec3(kCream), 0.35f * p.opacity}, r, 6.0f * p.scale); // a level: lit
        if (on) list.rect(p.rect.pos, p.rect.size, {vec3(kCream), p.opacity}, r);
        else list.rect(p.rect.pos, p.rect.size, vec4(0.0f), r, 1.5f * p.scale, {vec3(kSoft), 0.7f * p.opacity});
    }
};

// A row of a list: a name and up to two columns.
struct Row : Button {
    TextureRef well = art("well.png");
    UiNode* holder = nullptr;
    UiLabel* heading = nullptr; // above the first of a group
    UiLabel *name, *a, *b;
    TextureRef image; // of the thing, at the left end
    std::string of;
    bool core = false;
    float picture = kRowPicture;
    Row() {
        row().setAlign(UiAlign::Center).setPadding(UiEdges(12.0f + kRowPicture + 12.0f, 5.0f, 14.0f, 5.0f)).setGap(10.0f);
        layout.minSize.y = kRowPicture + 6.0f;
        name = &label(*this, "", 20.0f, kCream);
        name->setWidth(fill());
        name->wrap = false;
        a = &numberLabel(*this, "", 19.0f, kSoft, kNumber);
        b = &numberLabel(*this, "", 19.0f, kSoft, kNumber);
    }
    const char* typeName() const override { return "home_row"; }
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
        Button::draw(ctx, list, p);
        const float s = p.scale;
        const UiRect tray = {p.rect.pos + vec2(9.0f * s, 0.5f * (p.rect.size.y - picture * s)), vec2(picture * s)};
        if ((image || core) && well) list.nineSlice(well.get(), glm::round(tray.pos), glm::round(tray.size), vec4(14.0f), {1.0f, 1.0f, 1.0f, p.opacity}, 0.5f * s);
        if (core) {
            drawCore(list, image, tray, p.opacity * name->opacity);
            drawEdge(list, tray, s, {vec3(kCore), 0.95f * p.opacity * name->opacity});
        } else {
            drawPicture(list, image, tray, vec4(1.0f), p.opacity * name->opacity);
        }
    }
    void show(const ItemDef* d, const std::string& n, const std::string& first, const std::string& second, bool dim, bool isChosen) {
        if (const std::string item = d ? d->id : ""; item != of) {
            of = item;
            image = pictureOf(item);
        }
        core = isCore(d);
        wl::setText(*name, n);
        wl::setText(*a, first);
        wl::setText(*b, second);
        const bool plate = isChosen && well; // ink on ceramic
        name->color = plate ? (dim ? kInkSoft : kInk) : dim ? kSoft : kCream;
        a->color = b->color = plate ? kInkSoft : kSoft;
        name->opacity = a->opacity = b->opacity = dim ? 0.7f : 1.0f;
        set(false, isChosen);
    }

protected:
    void look() override {
        if (!chosen) return buttonLook(style);
        if (well) return ceramicLook(style);
        buttonLook(style);
        markedLook(style);
    }
};

// Rows by key. They stay and only show something else, so nothing is deleted while a click runs in it.
struct List {
    UiScrollView* view = nullptr;
    UiNode* grid = nullptr; // optional wrapping container inside the scroll view
    UiLabel* nothing = nullptr; // what stands there when it is empty
    std::vector<std::string> keys;
    std::vector<Row*> rows;
    std::function<void(Row&, size_t)> made; // once for each row

    int find(const std::string& key) const {
        const auto it = std::find(keys.begin(), keys.end(), key);
        return it == keys.end() ? -1 : static_cast<int>(it - keys.begin());
    }
    Row* at(int i) const { return i >= 0 && i < static_cast<int>(keys.size()) ? rows[static_cast<size_t>(i)] : nullptr; }
    // The row to go to when the one at `i` is gone: what took its place, or the last.
    Row* near(int i) const { return keys.empty() ? nullptr : at(std::clamp(i, 0, static_cast<int>(keys.size()) - 1)); }
    int indexOf(const UiNode* n) const {
        for (size_t i = 0; n && i < rows.size(); ++i)
            if (rows[i] == n) return static_cast<int>(i);
        return -1;
    }
    // True when something changed. `focus` then gets the row that the focused one has become.
    bool set(std::vector<std::string> now, const UiNode* focused, UiNode*& focus) {
        if (nothing) nothing->setVisible(now.empty());
        if (now == keys && (rows.size() >= now.size())) return false;
        const int had = indexOf(focused);
        const std::string key = had >= 0 && had < static_cast<int>(keys.size()) ? keys[static_cast<size_t>(had)] : "";
        keys = std::move(now);
        while (rows.size() < keys.size()) {
            UiNode& holder = (grid ? grid : view)->add<UiNode>();
            holder.setGap(5.0f);
            UiLabel& heading = label(holder, "", 18.0f, kSoft, true);
            heading.setMargin(UiEdges(2.0f, 10.0f, 0.0f, 0.0f));
            heading.setVisible(false);
            Row& r = holder.add<Row>();
            r.holder = &holder;
            r.heading = &heading;
            rows.push_back(&r);
            made(r, rows.size() - 1);
        }
        for (size_t i = 0; i < rows.size(); ++i) rows[i]->holder->setVisible(i < keys.size());
        if (had >= 0) {
            const int same = find(key);
            focus = same >= 0 ? at(same) : near(had);
        }
        return true;
    }
    // Going up to the first of a group shows its heading too.
    void showHeading(const Row& r) const {
        if (r.heading->visible() && r.holder->rect().pos.y < view->rect().pos.y) view->scrollIntoView(*r.holder);
    }
};

// What something costs, with what you have of it.
struct BillView {
    struct Line {
        UiNode* box;
        Mark* mark;
        Picture* image;
        UiLabel *name, *count;
        std::string of;
    };
    UiNode* box = nullptr;
    std::vector<Line> lines;
    bool pictures = true;

    void build(UiNode& parent) {
        box = &parent.add<UiNode>();
        box->setGap(4.0f);
    }
    void line(size_t i, const std::string& item, const std::string& name, i64 have, i64 want, bool core = false) {
        while (lines.size() <= i) {
            UiNode& row = box->add<UiNode>();
            row.row().setAlign(UiAlign::Center).setGap(10.0f);
            Mark& mark = row.add<Mark>();
            mark.setSize(px(11.0f), px(11.0f));
            Picture& image = picture(row, nullptr, vec2(kBillPicture));
            UiLabel& n = label(row, "", 19.0f, kCream);
            n.setWidth(fill());
            UiLabel& c = label(row, "", 19.0f, kCream, true);
            c.wrap = false;
            lines.push_back({&row, &mark, &image, &n, &c, {}});
        }
        Line& l = lines[i];
        l.box->setVisible(true);
        l.mark->on = have >= want;
        if (l.of != name) { // coins have a sign, things a picture
            l.of = name;
            l.image->image = item.empty() ? sign("chits") : pictureOf(item);
            l.image->setVisible(pictures);
            l.image->tint = item.empty() ? kSoft : vec4(1.0f);
            l.image->core = core;
        }
        setText(*l.name, name);
        setText(*l.count, std::to_string(have) + " / " + std::to_string(want));
        l.name->color = l.count->color = l.mark->on ? kCream : kSoft;
    }
    void show(const Town& town, const Bill& bill, i64 money, i64 count = 1) {
        size_t n = 0;
        for (const Amount& a : bill) {
            const ItemDef* d = town.items().find(a.item);
            line(n++, a.item, d ? d->name : a.item, town.holdings().count(a.item), a.count * count, isCore(d));
        }
        if (money > 0) line(n++, "", capital(town.data().rules.coins), town.money(), money * count);
        for (; n < lines.size(); ++n) lines[n].box->setVisible(false);
    }
};

// How many: a number with buttons for the mouse. The keys reach it through the button that does the thing.
struct HowMany {
    int value = 1, most = 0;
    bool pushed = false; // you wanted more than there can be, so the line below says why
    UiNode* box = nullptr;
    UiLabel* number = nullptr;
    Button* all = nullptr;

    void reset() {
        value = 1;
        pushed = false;
    }
    void step(int by) {
        const int top = std::max(most, 1);
        pushed = value + by > top;
        value = std::clamp(value + by, 1, top);
    }
    void toMost() {
        value = std::max(most, 1);
        pushed = false;
    }
    void limit(int n) {
        most = std::max(n, 0);
        value = std::clamp(value, 1, std::max(most, 1));
        setText(*number, std::to_string(value));
        setText(*all, "Most: " + std::to_string(most));
        all->set(most <= 1, false);
    }
    void build(UiNode& parent) {
        box = &parent.add<UiNode>();
        box->row().setAlign(UiAlign::Center).setGap(6.0f);
        const auto small = [&](const char* text, int by) { mouseButton(*box, text, [this, by] { step(by); }, 19.0f).setPadding(UiEdges(4.0f, 8.0f)).setWidth(px(50.0f)); };
        small("-10", -10);
        small("-1", -1);
        number = &label(*box, "1", 24.0f, kCream, true);
        number->setAlign(TextAlign::Center).setWidth(fill());
        number->wrap = false;
        small("+1", 1);
        small("+10", 10);
        all = &mouseButton(*box, "", [this] { toMost(); }, 19.0f);
        all->setPadding(UiEdges(4.0f, 8.0f)).setWidth(px(126.0f));
    }
    // For the arrows on that button: one to the sides, ten up and down.
    std::function<bool(int, int)> keys() {
        return [this](int dx, int dy) {
            const int was = value;
            step(dx - dy * 10);
            if (pushed || value != was) uiCue(pushed ? "ui_deny" : "ui_move");
            return true;
        };
    }
};

} // namespace

struct HomeScreen::Impl {
    struct Tab {
        Page page;
        // Only for the pages of this file.
        std::function<void()> refresh;
        std::function<UiNode*()> start;           // where the focus begins
        std::function<bool()> back;               // a step back inside the page
        std::function<std::string(bool pad)> hints;
        UiNode* body = nullptr;
        Button* button = nullptr;
        bool outside = false;
    };
    // All of the screen. It keeps clicks from what is behind it.
    struct Root : UiNode {
        Root() {
            layout.absolute = true;
            setSize(percent(100), percent(100)).setModal(true).setBlocksInput(true);
        }
        TextureRef edge = art("fade.png");
        const char* typeName() const override { return "home_page"; }
        void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
            UiNode::draw(ctx, list, p);
            if (!edge) return;
            const vec4 tint(0.025f, 0.045f, 0.065f, 0.97f * p.opacity);
            const auto size = p.rect.size;
            list.image(edge.get(), p.rect.pos, {size.x, size.y * 0.31f}, tint, {0, 1}, {1, 0}, 0.0f);
            list.image(edge.get(), p.rect.pos + vec2(0, size.y * 0.57f), {size.x, size.y * 0.43f}, tint);
        }
    };

    // From nothing on its left to the ink on its right.
    struct Fade : UiNode {
        explicit Fade(float most) : m_most(most), m_image(art("fade_side.png")) {}
        const char* typeName() const override { return "fade"; }
        void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
            if (m_image) list.image(m_image.get(), p.rect.pos, p.rect.size, {vec3(kInk), m_most * p.opacity}, vec2(1.0f, 0.0f), vec2(0.0f, 1.0f), 0.0f);
        }

    private:
        float m_most;
        TextureRef m_image;
    };

    UiContext* ui = nullptr;
    Town* town = nullptr;
    Actions actions;
    std::vector<Tab> tabs;
    enum Section { GearSection, MarketSection, WorkshopSection, ProgressSection, SectionCount };
    struct Group {
        const char* name;
        const char* icon;
        Button* button = nullptr;
        size_t last = 0;
    };
    Group groups[SectionCount] = {{"Gear", "storage"}, {"Market", "trade"}, {"Workshop", "workshops"}, {"Progress", "skills"}};
    static Section sectionOf(const std::string& page) {
        if (page == "Storage" || page == "Looks") return GearSection;
        if (page == "Trade" || page == "Contracts") return MarketSection;
        if (page == "Workshops" || page == "Build" || page == "Upgrades") return WorkshopSection;
        return ProgressSection;
    }
    size_t added = 0; // pages from outside
    size_t current = 0;
    bool open = false, wait = false, pad = false;
    std::string message;
    float messageLeft = 0.0f;
    std::vector<TownNews> news;
    UiNode* want = nullptr; // gets the focus once the layout knows where it is

    Root* root = nullptr;
    UiNode *header = nullptr, *column = nullptr, *vendor = nullptr, *facts = nullptr;
    UiLabel *seller = nullptr, *role = nullptr, *description = nullptr;
    UiNode *dim = nullptr, *dimEdge = nullptr;
    bool trading() const { return current < tabs.size() && tabs[current].page.name == "Trade"; }
    float beside(bool shop) const {
        const float wide = ui->size().x;
        if (!actions.back) return 0.0f;
        if (shop) return std::clamp(wide - 1150.0f, 0.0f, wide * 0.54f);
        const float over = wide - kBeside * kSmaller;
        return over >= kLeast ? over : 0.0f;
    }
    static constexpr float kTop = 20, kSections = 72, kTabs = 45, kGap = 10;
    void makeRoom() {
        const bool shop = trading();
        const float x = beside(shop), wide = ui->size().x, high = ui->size().y;
        // Trade has a wider content layout. Keep both navigation rows in the same screen space.
        const float nav = beside(false) > 0 ? kSmaller : std::min(1.0f, wide / kBeside);
        const vec2 bar(wide / nav, kTop + kSections + kGap + kTabs);
        header->scale = nav;
        header->anchorTo(anchor::TopLeft, -0.5f * (1.0f - nav) * bar).setSize(px(bar.x), px(bar.y));
        const float s = shop ? std::min(1.0f, wide / 1560.0f) : nav;
        const vec2 size = vec2(wide, high) / s;
        column->scale = s;
        column->anchorTo(anchor::TopLeft, -0.5f * (1.0f - s) * size).setSize(px(size.x), px(size.y));
        const float inset = shop ? 66.0f : kMargin;
        column->setPadding(UiEdges(inset, (bar.y + kGap) * nav / s, inset, 20.0f));
        pages->setPadding(UiEdges(std::max(x / s - inset, 0.0f), 0, 0, 0));
        facts->setVisible(!shop || !actions.back);
        if (!dim) return;
        const float start = shop ? std::max(0.0f, x - 12.0f) : x;
        const float soft = shop ? std::min(start, wide * 0.255f) : 150.0f;
        dim->anchorTo(anchor::TopLeft, vec2(start, 0.0f)).setSize(px(wide - start), percent(100));
        dimEdge->anchorTo(anchor::TopLeft, vec2(start - soft, 0.0f)).setSize(px(soft), percent(100)).setVisible(start > 0.0f);
        dim->opacity = dimEdge->opacity = shop ? 1.0f : 0.79f;
        const Trader* t = shop ? town->data().trader(trade.trader()) : nullptr;
        vendor->setVisible(t && x > 350.0f);
        if (t && x > 350.0f) {
            const auto person = actions.nameOf ? actions.nameOf(t->id) : "";
            setText(*seller, person.empty() ? t->name : person);
            setText(*role, person.empty() ? "" : t->name);
            setText(*description, t->about);
            vendor->setWidth(px(x - 112.0f)).anchorTo(anchor::BottomLeft, {66.0f, -148.0f});
        }
    }
    UiNode *tabRow = nullptr, *pages = nullptr;
    UiNode *moraleBox = nullptr;
    UiLabel *money = nullptr, *morale = nullptr, *raids = nullptr, *messageLine = nullptr;
    UiNode* hints = nullptr;
    KeyHints *turnLeft = nullptr, *turnRight = nullptr, *menuKey = nullptr;
    Button* out = nullptr;

    // --- Names and lines ---
    const ItemDef* thing(const std::string& id) const { return town->items().find(id); }
    std::string itemName(const std::string& id) const {
        const ItemDef* d = thing(id);
        return d ? d->name : id;
    }
    std::string recipeName(const Recipe& r) const {
        // Alternate batches of the same item need distinct names in the recipe list.
        const std::string name = itemName(r.makes.item);
        return r.id == r.makes.item ? name : times(name, r.makes.count);
    }
    std::string workshopName(const std::string& id) const {
        const Workshop* w = town->data().workshop(id);
        return w ? w->name : id;
    }
    std::string kindLine(const std::string& id) const {
        const ItemDef* d = town->items().find(id);
        return d ? std::string(kindName(d->kind)) + ", " + kilos(d->kg) + " each. In storage: " + std::to_string(town->holdings().stored(id)) : "";
    }
    static int in(const Bill& bill, const std::string& item) {
        for (const Amount& a : bill)
            if (a.item == item) return a.count;
        return 0;
    }
    // Everything that still asks for it, so you don't part with what you need.
    std::string wantedFor(const std::string& item) const {
        std::string out, builds;
        const auto add = [&](const std::string& line) { out += (out.empty() ? "" : "\n") + line; };
        for (const std::string& id : town->contracts())
            if (const Contract* c = town->data().contract(id))
                if (const int n = in(c->wants, item)) add("Contract \"" + c->name + "\" needs " + std::to_string(n));
        const size_t ahead = isCore(thing(item)) ? 99 : 1; // a core is rare enough to keep for a level further on
        for (const Workshop& w : town->data().workshops) {
            const size_t now = static_cast<size_t>(town->level(w.id));
            for (size_t i = now; i < std::min(w.levels.size(), now + ahead); ++i)
                if (const int n = in(w.levels[i].cost, item)) add(w.name + " level " + std::to_string(i + 1) + " needs " + std::to_string(n));
        }
        int fewest = 0, most = 0; // for a gun part: there are too many to name them all
        for (const Recipe& r : town->data().recipes) {
            const int n = town->knows(r) ? in(r.cost, item) : 0;
            if (n == 0) continue;
            if (familyOf(r).empty()) builds += (builds.empty() ? "" : "; ") + recipeName(r) + " " + std::to_string(n);
            else fewest = fewest == 0 ? n : std::min(fewest, n), most = std::max(most, n);
        }
        if (most > 0) builds += (builds.empty() ? "Gun parts " : "; gun parts ") + std::to_string(fewest) + (most > fewest ? " to " + std::to_string(most) : "");
        if (!builds.empty()) add("To build: " + builds);
        return out;
    }
    bool forLevels(const std::string& item) const { // of any level still to come
        for (const Workshop& w : town->data().workshops)
            for (size_t i = static_cast<size_t>(town->level(w.id)); i < w.levels.size(); ++i)
                if (in(w.levels[i].cost, item) > 0) return true;
        return false;
    }
    bool isDrawing(const std::string& item) const {
        const ItemDef* d = town->items().find(item);
        return d && d->kind == ItemKind::Plan;
    }

    // --- What happens ---
    void say(const std::string& text) {
        message = text;
        messageLeft = kMessageTime;
    }
    void collect() {
        if (town->news.empty()) return;
        std::string text;
        for (TownNews& n : town->news) {
            text += (text.empty() ? "" : ". ") + n.text;
            townCue(n);
            news.push_back(std::move(n));
        }
        town->news.clear();
        say(text);
    }
    void acted() {
        collect();
        if (const auto f = actions.changed) f();
    }
    // For what gives only yes or a reason.
    void result(const Can& can, const std::string& done) {
        if (!can) return say(can.why);
        say(done);
        acted();
    }
    void leave() {
        shut();
        if (const auto f = actions.closed) f();
    }
    void goOut() {
        // The last thing on a page may have gone under a finger that is still pressing.
        if (std::exchange(outByItself, false) && ui->focusVisible()) return say("Press once more to go out");
        if (const auto f = actions.goOut) f();
    }

    // --- Pages ---
    Tab* tab() { return current < tabs.size() ? &tabs[current] : nullptr; }
    void showPage(size_t i) {
        if (i >= tabs.size()) return;
        if (i != current && tab()->page.show) tab()->page.show(false);
        const bool same = i == current;
        current = i;
        const Section section = sectionOf(tabs[i].page.name);
        groups[section].last = i;
        for (Group& group : groups)
            if (group.button) group.button->set(false, &group == &groups[section]);
        for (size_t k = 0; k < tabs.size(); ++k) {
            tabs[k].button->setVisible(sectionOf(tabs[k].page.name) == section);
            tabs[k].body->setVisible(k == i);
            tabs[k].button->set(false, k == i);
        }
        if (!same) {
            uiCue("ui_click");
            want = nullptr;
            ui->setFocus(nullptr); // settle() finds a place for it
            if (tabs[i].page.show) tabs[i].page.show(true);
        }
        if (tabs[i].refresh) tabs[i].refresh();
    }
    void shut() {
        closeDialog();
        want = nullptr;
        open = false;
        if (tab() && tab()->page.show) tab()->page.show(false);
        ui->setFocus(nullptr); // so Enter and the pad belong to the scene again
        root->hide(UiTransition::None);
    }
    bool within(const UiNode* n, const UiNode* box) const {
        for (; n; n = n->parent())
            if (n == box) return true;
        return false;
    }
    bool back() {
        if (dialog->visible()) {
            closeDialog();
            return true;
        }
        // With the mouse the step between a list and its button isn't seen, so it isn't one.
        if (ui->focusVisible()) {
            if (ui->focused() == out) {
                if (UiNode* n = begin(); n && n != out) {
                    ui->setFocus(n);
                    return true;
                }
            } else if (tab() && tab()->back && tab()->back()) {
                return true;
            }
        }
        if (actions.back) walkAround();
        else leave();
        return true;
    }
    void walkAround() {
        const auto resume = actions.back;
        shut();
        resume();
    }
    UiNode* begin() {
        Tab* t = tab();
        if (t && t->start) {
            if (UiNode* n = t->start()) return n;
        } else if (t) {
            for (UiNode* n : ui->focusableNodes())
                if (within(n, t->body)) return n;
        }
        return out;
    }
    bool outByItself = false, askedOut = false; // how the focus came to "Go out"
    // The focus is always somewhere on the page, and what has it can be seen.
    void settle() {
        if (dialog->visible() && want) before = std::exchange(want, nullptr); // for when it is answered
        if (!want) {
            const UiNode* at = ui->focused();
            const UiNode* box = dialog->visible() ? dialog : tab() ? tab()->body : nullptr;
            bool seen = at && at->focusable();
            for (const UiNode* n = at; n && seen; n = n->parent()) seen = n->visible();
            if (ui->popup() || (seen && (within(at, box) || (at == out && !dialog->visible())))) return;
            want = dialog->visible() ? no : begin();
        }
        if (want == out) outByItself = !askedOut;
        ui->layout(ui->screenSize()); // a row that is new or was hidden has no place yet
        ui->setFocus(std::exchange(want, nullptr));
    }

    // --- The question before a drawing is used up ---
    UiNode* dialog = nullptr;
    UiLabel* question = nullptr;
    Button *yes = nullptr, *no = nullptr;
    std::function<void()> onYes;
    UiNode* before = nullptr;

    void ask(const std::string& text, const std::string& yesText, const std::string& noText, std::function<void()> run) {
        setText(*question, text);
        setText(*yes, yesText);
        setText(*no, noText);
        onYes = std::move(run);
        before = ui->focused();
        dialog->show(UiTransition::Fade, 0.10f);
        ui->setFocus(no); // pressing twice by mistake keeps the drawing
    }
    void closeDialog() {
        if (!dialog->visible()) return;
        dialog->hide(UiTransition::None);
        ui->setFocus(std::exchange(before, nullptr));
        onYes = nullptr;
    }
    void agree() {
        const auto run = onYes;
        closeDialog();
        if (run) run();
    }
    void buildDialog() {
        dialog = &root->add<UiNode>();
        dialog->layout.absolute = true;
        dialog->setSize(percent(100), percent(100)).setModal(true).setBlocksInput(true).setId("home_dialog");
        flat(*dialog, vec4(0.0f, 0.0f, 0.0f, 0.55f), 0.0f);
        UiPanel& p = dialog->add<UiPanel>();
        p.anchorTo(anchor::Center).setPadding(28.0f).setGap(22.0f).setWidth(px(620.0f));
        plateLook(p);
        p.setPadding(UiEdges(46.0f, 34.0f));
        question = &label(p, "", 24.0f, kInk);
        UiNode& row = p.add<UiNode>();
        row.row().setGap(12.0f);
        no = &button(row, "", [this] { closeDialog(); });
        yes = &button(row, "", [this] { agree(); });
        no->setWidth(fill()).setId("home_no");
        yes->setWidth(fill()).setId("home_yes");
        no->be(Button::Kind::Dark);
        yes->be(Button::Kind::Dark);
        dialog->setVisible(false);
    }

    TradePage trade;

    // --- Contracts ---
    struct Card {
        UiPanel* box = nullptr;
        std::string id;
        UiLabel *name = nullptr, *about = nullptr, *head = nullptr, *text = nullptr, *why = nullptr, *level = nullptr, *from = nullptr;
        Picture* scene = nullptr;         // a workshop's
        UiNode* tray = nullptr;           // a contract's: what it asks for, large
        std::vector<Picture*> wanted;
        std::string shown;                // whose pictures these are
        struct Gain {
            UiNode* row;
            Picture* image;
            UiLabel* text;
        };
        UiNode* gain = nullptr; // what a contract gives, a line each
        std::vector<Gain> gains;
        std::vector<Mark*> marks;
        BillView bill;
        Button* act = nullptr;
        Lamp* ready = nullptr; // lit when it can be done
        UiNode* emblem = nullptr;
    };
    std::vector<std::unique_ptr<Card>> contracts, workshops;
    std::vector<UiNode*> contractRows;
    UiNode* contractView = nullptr;
    UiLabel* contractNote = nullptr;

    int cardWithFocus(const std::vector<std::unique_ptr<Card>>& cards) const {
        for (size_t i = 0; i < cards.size(); ++i)
            if (cards[i]->act == ui->focused()) return static_cast<int>(i);
        return -1;
    }
    void showGives(Card& c, const Contract& k) const {
        size_t n = 0;
        const auto line = [&](TextureRef image, vec4 tint, const std::string& text) {
            while (c.gains.size() <= n) {
                UiNode& row = c.gain->add<UiNode>();
                row.row().setAlign(UiAlign::Center).setGap(10.0f);
                Picture& i = picture(row, nullptr, vec2(26.0f));
                UiLabel& l = label(row, "", 20.0f, kCream);
                l.setWidth(fill());
                c.gains.push_back({&row, &i, &l});
            }
            auto& [row, i, l] = c.gains[n++];
            row->setVisible(true);
            i->image = std::move(image);
            i->tint = tint;
            setText(*l, text);
        };
        if (k.money > 0) line(sign("chits"), kSoft, town->coins(k.money));
        for (const Amount& a : k.gives) line(pictureOf(a.item), vec4(1.0f), times(itemName(a.item), a.count));
        if (k.morale > 0) line(sign("morale"), kSoft, "Town morale +" + std::to_string(k.morale));
        for (; n < c.gains.size(); ++n) c.gains[n].row->setVisible(false);
    }
    void deliver(size_t i) {
        const Contract* c = i < contracts.size() ? town->data().contract(contracts[i]->id) : nullptr;
        if (!c) return;
        const auto run = [this, id = c->id] { result(town->deliver(id), ""); };
        if (town->canDeliver(c->id)) askIfDrawing(c->wants, 1, "Deliver \"" + c->name + "\"?", "Deliver", run);
        else run();
    }
    // Asks once when the bill has a drawing in it, and does it straight away otherwise.
    void askIfDrawing(const Bill& bill, int count, const std::string& what, const std::string& yesText, std::function<void()> run) {
        std::string drawings;
        for (const Amount& a : bill)
            if (isDrawing(a.item)) drawings += (drawings.empty() ? "" : " and ") + std::to_string(a.count * count) + " " + itemName(a.item);
        if (drawings.empty()) return run();
        ask(what + "\nThis uses up " + drawings + ".", yesText, "Keep it", std::move(run));
    }
    void refreshContracts() {
        const auto& ids = town->contracts();
        const int had = cardWithFocus(contracts);
        const std::string hadId = had >= 0 ? contracts[static_cast<size_t>(had)]->id : "";
        const float width = std::floor((contractView->rect().size.x - 16.0f - kSpace * (kCardsInRow - 1)) / kCardsInRow);
        while (contracts.size() < ids.size()) {
            const size_t i = contracts.size();
            if (i % kCardsInRow == 0) {
                contractRows.push_back(&contractView->add<Coupled>());
                contractRows.back()->row().setGap(kSpace);
            }
            contracts.push_back(std::make_unique<Card>());
            buildCard(*contracts.back(), *contractRows.back(), [this, i] { deliver(i); });
            contracts.back()->text->setVisible(false);
        }
        for (size_t i = 0; i < contracts.size(); ++i) {
            Card& c = *contracts[i];
            const Contract* k = i < ids.size() ? town->data().contract(ids[i]) : nullptr;
            c.box->setVisible(k != nullptr);
            if (i % kCardsInRow == 0) contractRows[i / kCardsInRow]->setVisible(i < ids.size());
            c.id = k ? k->id : "";
            if (!k) continue;
            c.box->setWidth(px(width > 200.0f ? width : 580.0f)); // the first time there is no layout yet
            setText(*c.name, k->name);
            setLine(*c.from, actions.nameOf ? actions.nameOf(k->from) : "");
            setLine(*c.about, k->about);
            if (c.shown != k->id) {
                c.shown = k->id;
                while (c.wanted.size() < k->wants.size()) {
                    UiNode& tray = c.tray->add<UiNode>();
                    tray.setWidth(fill()).setPadding(6.0f).setAlign(UiAlign::Center);
                    wellLook(tray);
                    c.wanted.push_back(&picture(tray, nullptr, vec2(kWanted)));
                    frame(tray);
                }
                for (size_t n = 0; n < c.wanted.size(); ++n) {
                    c.wanted[n]->parent()->setVisible(n < k->wants.size());
                    if (n < k->wants.size()) c.wanted[n]->image = pictureOf(k->wants[n].item), c.wanted[n]->core = isCore(thing(k->wants[n].item));
                }
            }
            c.bill.pictures = false; // they are above it, large
            c.bill.show(*town, k->wants, 0);
            setText(*c.head, "You get");
            showGives(c, *k);
            const Can can = town->canDeliver(k->id);
            setText(*c.act, "Deliver");
            c.act->set(!can, false);
            c.ready->on = static_cast<bool>(can);
            setText(*c.why, can.why);
        }
        std::string note;
        if (ids.empty()) note = "The town asks for nothing now.";
        const auto ordinary = std::count_if(ids.begin(), ids.end(), [&](const std::string& id) { const Contract* k = town->data().contract(id); return k && !k->story; }); // the story's come by themselves
        if (ordinary < town->data().rules.contractsOpen) note += (note.empty() ? "" : " ") + std::string("New contracts come up after a raid.");
        setLine(*contractNote, note);
        // One that is done makes way for the next beside it.
        if (had >= 0 && (static_cast<size_t>(had) >= ids.size() || contracts[static_cast<size_t>(had)]->id != hadId)) {
            const auto same = std::find(ids.begin(), ids.end(), hadId);
            const size_t to = same != ids.end() ? static_cast<size_t>(same - ids.begin()) : std::min(static_cast<size_t>(had), ids.empty() ? 0 : ids.size() - 1);
            want = ids.empty() ? static_cast<UiNode*>(out) : contracts[to]->act;
        }
    }
    void buildCard(Card& c, UiNode& parent, std::function<void()> run) {
        c.box = &panel(parent);
        UiNode& head = c.box->add<UiNode>();
        plateLook(head, false);
        head.row().setAlign(UiAlign::Center).setGap(12.0f).setPadding(UiEdges(14.0f, 7.0f));
        c.emblem = &picture(head, sign("contracts"), vec2(26.0f), kInk);
        c.name = &label(head, "", 25.0f, kInk, true);
        c.name->setWidth(fill());
        c.ready = &head.add<Lamp>();
        c.tray = &c.box->add<UiNode>();
        c.tray->row().setGap(8.0f);
        UiNode& marks = c.box->add<UiNode>();
        marks.row().setAlign(UiAlign::Center).setGap(8.0f);
        for (int i = 0; i < 3; ++i) {
            c.marks.push_back(&marks.add<Mark>());
            c.marks.back()->setSize(px(36.0f), px(10.0f));
        }
        c.level = &label(marks, "", 18.0f, kSoft);
        c.level->setWidth(fill()).setMargin(UiEdges(6.0f, 0.0f, 0.0f, 0.0f));
        marks.setVisible(false);
        c.from = &label(*c.box, "", 19.0f, kCream, true); // who asks for a contract
        c.from->setVisible(false);
        c.about = &label(*c.box, "", 18.0f, kSoft);
        // What it brings stands above the bill for a workshop and below it for a contract; see buildWorkshops.
        c.bill.build(*c.box);
        c.head = &label(*c.box, "", 18.0f, kSoft, true);
        c.head->setMargin(UiEdges(0.0f, 6.0f, 0.0f, 0.0f));
        c.text = &label(*c.box, "", 20.0f, kCream); // a workshop's; a contract has lines with pictures
        c.gain = &c.box->add<UiNode>();
        c.gain->setGap(4.0f);
        c.box->add<UiNode>().setHeight(fill());
        c.why = &label(*c.box, "", 18.0f, kSoft);
        c.why->setHeight(px(46.0f)); // two lines
        c.act = &button(*c.box, "", std::move(run));
        c.act->be(Button::Kind::Strong);
    }
    void buildContracts(UiNode& body) {
        contractNote = &label(body, "", 20.0f, kSoft);
        contractView = &scrollView(body);
        contractView->setGap(kSpace);
    }

    // --- Workshops ---
    UiNode* workshopRow = nullptr;

    void upgrade(size_t i) {
        const std::string id = i < workshops.size() ? workshops[i]->id : "";
        const auto run = [this, id] { result(town->upgrade(id), ""); };
        if (!town->canUpgrade(id)) return run();
        askIfDrawing(town->next(id)->cost, 1, "Upgrade " + workshopName(id) + " to level " + std::to_string(town->level(id) + 1) + "?", "Upgrade", run);
    }
    void refreshWorkshops() {
        const auto& all = town->data().workshops;
        while (workshops.size() < all.size()) {
            const size_t i = workshops.size();
            workshops.push_back(std::make_unique<Card>());
            Card& c = *workshops.back();
            buildCard(c, *workshopRow, [this, i] { upgrade(i); });
            c.box->setWidth(fill());
            c.tray->setVisible(false);
            c.gain->setVisible(false);
            UiNode& room = c.box->add<UiNode>();
            room.setWidth(percent(100)).setHeight(px(182.0f)).setIndexInParent(c.tray->indexInParent());
            c.scene = &backdrop(room, "", vec2(0.5f), 5.0f);
            shade(room, 0.55f);
            frame(room);
            c.level->parent()->setVisible(true);
            const size_t at = c.bill.box->indexInParent();
            c.head->setIndexInParent(at);
            c.text->setIndexInParent(at + 1);
            c.bill.box->setMargin(UiEdges(0.0f, 8.0f, 0.0f, 0.0f));
        }
        for (size_t i = 0; i < workshops.size(); ++i) {
            Card& c = *workshops[i];
            c.box->setVisible(i < all.size());
            if (i >= all.size()) continue;
            const Workshop& w = all[i];
            const int level = town->level(w.id), top = static_cast<int>(w.levels.size());
            const WorkshopLevel* next = town->next(w.id);
            c.id = w.id;
            setText(*c.name, w.name);
            c.emblem->setVisible(false); // the picture says it
            c.scene->parent()->setHeight(px(ui->size().y < 1000.0f ? 140.0f : 182.0f));
            if (c.shown != w.id) {
                c.shown = w.id;
                c.scene->image = art("scenes/workshop_" + w.id + ".jpg");
            }
            c.scene->tint = level > 0 ? vec4(1.0f) : vec4(0.55f, 0.55f, 0.55f, 1.0f); // dark until it is there
            for (size_t k = 0; k < c.marks.size(); ++k) {
                c.marks[k]->setVisible(static_cast<int>(k) < top);
                c.marks[k]->on = static_cast<int>(k) < level;
            }
            setText(*c.level, level > 0 ? "Level " + std::to_string(level) + " of " + std::to_string(top) : "Not built yet");
            setLine(*c.about, w.about);
            setText(*c.head, next ? "Level " + std::to_string(level + 1) + " brings" : "What it does now");
            setText(*c.text, next ? next->gives : level > 0 ? w.levels[static_cast<size_t>(level - 1)].gives : "");
            c.bill.show(*town, next ? next->cost : Bill{}, next ? next->money : 0);
            const Can can = town->canUpgrade(w.id);
            setText(*c.act, !next ? "Highest level" : level > 0 ? "Upgrade" : "Build it");
            c.act->set(!can, false);
            c.ready->on = static_cast<bool>(can);
            setText(*c.why, can.why);
        }
    }
    void buildWorkshops(UiNode& body) {
        workshopRow = &body.add<Coupled>();
        workshopRow->row().setGap(kSpace);
    }

    // --- Build ---
    enum Shelf : size_t { Ammo, Guns, Gear, Supplies, Barrels, Magazines, Fittings, Drawings, ShelfCount };
    static constexpr std::array<const char*, ShelfCount> shelfNames = {
        "Ammo", "Guns", "Gear", "Supplies", "Barrels", "Magazines", "Sights & stocks", "Drawings"
    };
    static Shelf shelfOf(const ItemDef& d) {
        switch (d.kind) {
        case ItemKind::Ammo: return Ammo;
        case ItemKind::Gun: return Guns;
        case ItemKind::Pack:
        case ItemKind::Wear: return Gear;
        case ItemKind::Mod:
            if (d.part == "barrel") return Barrels;
            if (d.part == "magazine") return Magazines;
            return Fittings;
        default: return Supplies;
        }
    }
    struct Building {
        Shelf shelf = Ammo;
        bool entering = false, sortOnOpen = true;
        bool cameFromRight = false;
        struct Category {
            Button* pick = nullptr;
            UiLabel *name = nullptr, *count = nullptr;
        };
        std::array<Category, ShelfCount> categories;
        UiLabel *title = nullptr, *summary = nullptr;
        std::string key; // "recipe id", or "?item" for a drawing
        int index = 0;
        List things, lessons;
        std::map<std::string, std::string> tierOf; // family of gun parts to the recipe looked at last
        HowMany amount;
        UiNode *some = nullptr, *recipe = nullptr, *drawing = nullptr, *tiers = nullptr;
        std::array<Button*, 3> tier{};
        ItemPlate plate;
        UiLabel *makes = nullptr, *lock = nullptr, *why = nullptr;
        UiLabel *teaches = nullptr, *wanted = nullptr;
        BillView bill;
        Button *act = nullptr, *study = nullptr;
    } making;

    static bool isDrawingKey(const std::string& key) { return !key.empty() && key[0] == '?'; }
    std::string drawing() const { return isDrawingKey(making.key) ? making.key.substr(1) : ""; }
    const Recipe* recipe() const { return isDrawingKey(making.key) ? nullptr : town->data().recipe(making.key); }
    std::string benchSeen() const { return recipe() ? recipe()->workshop : std::string(); }
    // The workshop whose card has the focus, or had it last.
    std::string lastShop;
    const std::string& shopSeen() {
        for (const auto& c : workshops)
            if (within(ui->focused(), c->box)) lastShop = c->id;
        return lastShop;
    }
    bool levelMissing(const Recipe& r) const { return town->level(r.workshop) < r.level; }
    int partsFor(const Recipe& r) const { // how often what you have is enough
        if (!town->knows(r) || levelMissing(r)) return 0;
        i64 n = kMostTimes / std::max(r.makes.count, 1);
        for (const Amount& a : r.cost) n = std::min<i64>(n, town->holdings().count(a.item) / std::max(a.count, 1));
        if (r.money > 0) n = std::min(n, town->money() / r.money);
        return static_cast<int>(n);
    }
    int mostTimes(const Recipe& r) const { // and there is room for it
        int no = partsFor(r), yes = 0;
        if (no == 0 || town->canBuild(r.id, no)) return no;
        while (no - yes > 1) {
            const int middle = yes + (no - yes) / 2;
            (town->canBuild(r.id, middle) ? yes : no) = middle;
        }
        return yes;
    }
    const std::string& familyOf(const Recipe& r) const {
        static const std::string none;
        const ItemDef* d = town->items().find(r.makes.item);
        return d ? d->family : none;
    }
    // All tiers of one gun part are one line: the tier chosen last, or else the best you can make.
    const Recipe& lineOf(const std::string& family, const Recipe& first) const {
        if (const Recipe* now = recipe(); now && familyOf(*now) == family) return *now;
        if (const auto it = making.tierOf.find(family); it != making.tierOf.end())
            if (const Recipe* r = town->data().recipe(it->second)) return *r;
        const Recipe *unlocked = nullptr, *ready = nullptr;
        for (const Recipe& r : town->data().recipes) {
            if (familyOf(r) != family || !town->knows(r) || levelMissing(r)) continue;
            unlocked = &r;
            if (town->canBuild(r.id, 1)) ready = &r;
        }
        return ready ? *ready : unlocked ? *unlocked : first;
    }
    const Recipe* tierOf(const Recipe& r, int tier) const { // of the same part; null: there is none
        const std::string& family = familyOf(r);
        for (const Recipe& o : town->data().recipes)
            if (!family.empty() && familyOf(o) == family && town->items().find(o.makes.item)->tier == tier) return &o;
        return nullptr;
    }
    UiNode* makingStart() {
        if (Row* r = making.things.at(making.things.find(making.key))) return r;
        return making.categories[making.shelf].pick;
    }
    void openShelf(Shelf shelf) {
        making.shelf = shelf;
        making.index = 0;
        making.entering = making.sortOnOpen = true;
        making.cameFromRight = false;
        making.things.view->setScroll(0.0f);
    }
    void chooseThing(const std::string& key) {
        if (making.key == key) return;
        making.key = key;
        making.amount.reset();
        making.lessons.view->setScroll(0.0f);
    }
    void enterThing() {
        if (recipe()) ui->setFocus(making.act);
        else if (making.study->visible()) ui->setFocus(making.study);
        else if (Row* r = making.lessons.at(0)) ui->setFocus(r);
    }
    void doBuild() {
        const Recipe* r = recipe();
        if (!r) return;
        const int n = making.amount.value;
        const auto run = [this, n, id = r->id, text = "Built " + times(itemName(r->makes.item), static_cast<i64>(r->makes.count) * n)] {
            const Can can = town->build(id, n);
            if (can) making.amount.reset(), uiCue("craft_done");
            result(can, text);
        };
        if (town->canBuild(r->id, n)) askIfDrawing(r->cost, n, "Build " + itemName(r->makes.item) + "?", "Build", run);
        else run();
    }
    void learn(const std::string& what) { // empty: by chance
        const std::string from = drawing();
        if (from.empty()) return;
        const Recipe* r = town->data().recipe(what);
        const std::string text = r ? "Learn to build " + itemName(r->makes.item) + "?" : "Study the " + itemName(from) + "? You learn one of its things, by chance.";
        ask(text + "\nThis uses up 1 " + itemName(from) + ". You have " + std::to_string(town->holdings().count(from)) + ".", r ? "Learn it" : "Study it", "Keep the drawing", [this, from, what] {
            std::string why;
            if (!town->study(from, what, &why)) return say(why);
            acted();
        });
    }
    void refreshBuild() {
        Building& b = making;
        const TownData& data = town->data();
        // Count visible recipes, not the three tiers of the same fitting. Always keep
        // locked recipes reachable, with the reason in the detail panel.
        std::array<int, ShelfCount> available{};
        std::vector<std::string> keys, shortOfParts, locked;
        std::set<std::string> listed;
        for (const Recipe& first : data.recipes) {
            const std::string& family = familyOf(first);
            if (!family.empty() && !listed.insert(family).second) continue;
            const Recipe& r = family.empty() ? first : lineOf(family, first);
            const Shelf shelf = shelfOf(*thing(r.makes.item));
            if (town->canBuild(r.id, 1)) {
                ++available[shelf];
                if (shelf == b.shelf) keys.push_back(r.id);
            } else if (shelf == b.shelf) {
                (levelMissing(r) || !town->knows(r) ? locked : shortOfParts).push_back(r.id);
            }
        }
        const std::set<std::string> readyKeys(keys.begin(), keys.end());
        keys.insert(keys.end(), shortOfParts.begin(), shortOfParts.end());
        keys.insert(keys.end(), locked.begin(), locked.end());
        // Sort once on entry. A purchase changes the count on a tile, not its place
        // under the pointer. Tier changes replace the same family's tile in place.
        if (!std::exchange(b.sortOnOpen, false) && b.shelf != Drawings && keys.size() == b.things.keys.size()) {
            for (size_t i = 0; i < keys.size(); ++i) {
                const std::string& old = b.things.keys[i];
                const Recipe* was = data.recipe(old);
                if (!was) continue;
                const auto& family = familyOf(*was);
                const auto same = std::find_if(keys.begin() + i, keys.end(), [&](const std::string& key) {
                    return key == old || (!family.empty() && familyOf(*data.recipe(key)) == family);
                });
                if (same != keys.end()) std::swap(keys[i], *same);
            }
        }
        for (const ItemDef& d : town->items().items) {
            if (d.kind != ItemKind::Plan && std::none_of(data.recipes.begin(), data.recipes.end(), [&](const Recipe& r) { return r.drawing == d.id; })) continue;
            if (town->holdings().count(d.id) <= 0) continue;
            ++available[Drawings];
            if (b.shelf == Drawings) keys.push_back("?" + d.id);
        }
        if (b.shelf == Drawings && keys.empty() && isDrawingKey(b.key)) {
            openShelf(Ammo); // used the last one
            return refreshBuild();
        }
        for (size_t i = 0; i < ShelfCount; ++i) {
            const auto& c = b.categories[i];
            c.pick->set(false, i == b.shelf);
            const bool light = i == b.shelf;
            c.name->color = light ? kInk : kCream;
            c.count->color = light ? kInk : available[i] ? kReady : kSoft;
            setText(*c.count, std::to_string(available[i]));
        }
        setText(*b.title, b.shelf == Drawings ? "Drawings you own" : shelfNames[b.shelf]);
        setText(*b.summary, b.shelf == Drawings ? "" : std::to_string(available[b.shelf]) + " of " + std::to_string(keys.size()) + " ready");
        setText(*b.things.nothing, b.shelf == Drawings ? "No drawings in storage" : "No recipes here");
        const bool inside = ui->focused() && within(ui->focused(), b.some);
        b.things.set(std::move(keys), ui->focused(), want);
        if (b.things.find(b.key) < 0) {
            const Row* r = b.things.near(b.index);
            chooseThing(r ? b.things.keys[static_cast<size_t>(b.things.indexOf(r))] : "");
            if (inside) want = makingStart();
        }
        b.index = std::max(b.things.find(b.key), 0);
        if (std::exchange(b.entering, false)) want = makingStart();
        for (size_t i = 0; i < b.things.keys.size(); ++i) {
            const std::string& key = b.things.keys[i];
            Row& row = *b.things.rows[i];
            if (isDrawingKey(key)) {
                const std::string item = key.substr(1);
                const size_t n = town->teaches(item).size();
                row.show(thing(item), itemName(item), n > 0 ? "Teaches 1 of " + std::to_string(n) : forLevels(item) ? "For workshop upgrades" : "Nothing to learn", "", n == 0 && !forLevels(item), key == b.key);
                continue;
            }
            const Recipe& r = *data.recipe(key);
            std::string state;
            if (levelMissing(r)) state = "Needs level " + std::to_string(r.level);
            if (!town->knows(r)) state = state.empty() ? "Needs a drawing" : "Level " + std::to_string(r.level) + " + drawing";
            const bool ready = readyKeys.contains(key);
            if (ready) {
                const int units = mostTimes(r) * r.makes.count;
                state = "Can build " + std::to_string(units);
            } else if (state.empty()) {
                state = "Storage full";
                if (r.money > town->money()) state = "Short of chits";
                for (const Amount& part : r.cost) {
                    const int missing = part.count - town->holdings().count(part.item);
                    if (missing <= 0) continue;
                    state = "Need " + std::to_string(missing) + " " + itemName(part.item);
                    break;
                }
            }
            row.show(thing(r.makes.item), recipeName(r), state, "", !ready, key == b.key);
            if (ready && !(row.chosen && row.well)) row.a->color = kReady;
        }

        b.some->setVisible(!b.key.empty());
        const Recipe* r = recipe();
        const std::string item = r ? r->makes.item : drawing();
        b.recipe->setVisible(r != nullptr);
        b.drawing->setVisible(!r && !item.empty());
        b.plate.show(thing(item), itemName(item), kindLine(item), whatItDoes(town->items(), Stack{.item = item, .count = 1}));
        if (r) {
            b.tiers->setVisible(tierOf(*r, 1) != nullptr);
            for (size_t i = 0; i < b.tier.size(); ++i)
                if (const Recipe* t = tierOf(*r, static_cast<int>(i) + 1)) b.tier[i]->set(!town->knows(*t) || levelMissing(*t), t == r);
            b.amount.limit(mostTimes(*r));
            const int n = b.amount.value;
            const i64 count = static_cast<i64>(r->makes.count) * n;
            const int level = town->lostLevel(r->makes.item);
            if (level > 1) {
                setText(*b.makes, std::string(count > 1 ? "The first comes" : "Comes") + " back at level " + levelName(level));
            } else {
                const std::string batch = r->makes.count > 1 ? "    " + std::to_string(r->makes.count) + " per batch" : "";
                setText(*b.makes, workshopName(r->workshop) + batch);
            }
            b.bill.show(*town, r->cost, r->money, n);
            std::string lock;
            if (!town->knows(*r)) lock = "Needs a " + itemName(r->drawing) + " to learn it from";
            if (levelMissing(*r)) lock += (lock.empty() ? "" : "\n") + std::string("Needs ") + workshopName(r->workshop) + " level " + std::to_string(r->level);
            setLine(*b.lock, lock);
            const Can can = town->canBuild(r->id, n);
            setText(*b.act, count > 1 && can ? "Build " + std::to_string(count) : "Build");
            b.act->set(!can, false);
            setText(*b.why, !lock.empty() ? "" : !can ? can.why : b.amount.pushed ? town->canBuild(r->id, n + 1).why : "");
        } else if (!item.empty()) {
            const std::vector<const Recipe*> could = town->teaches(item);
            const bool choose = data.rules.chooseFromDrawing;
            std::vector<std::string> ids;
            std::string names;
            for (const Recipe* c : could) {
                if (choose) ids.push_back(c->id);
                names += (names.empty() ? "" : "; ") + itemName(c->makes.item);
            }
            const std::string wants = wantedFor(item);
            setText(*b.teaches, could.empty() ? (forLevels(item) ? "There is nothing to learn from it, but the higher levels of the workshops need it." : "There is nothing more to learn from it.") : choose ? "Choose what to learn. You can build it from then on." : "It teaches one of these, by chance: " + names + ".");
            setLine(*b.wanted, wants.empty() ? "" : "Still wanted\n" + wants);
            b.study->setVisible(!choose && !could.empty());
            b.lessons.view->setVisible(!ids.empty());
            const bool atLesson = b.lessons.indexOf(ui->focused()) >= 0;
            if (b.lessons.set(std::move(ids), ui->focused(), want) && atLesson && !want) want = makingStart();
            for (size_t i = 0; i < b.lessons.keys.size(); ++i) {
                const Recipe& c = *data.recipe(b.lessons.keys[i]);
                b.lessons.rows[i]->show(thing(c.makes.item), itemName(c.makes.item), "", levelMissing(c) ? "Needs level " + std::to_string(c.level) : "", false, false);
            }
            if (ui->focused() == b.study && !b.study->visible()) want = makingStart();
        }
    }
    void buildBuild(UiNode& body) {
        Building& b = making;
        UiNode& row = body.add<Coupled>();
        row.row().setGap(kSpace).setHeight(fill());
        UiPanel& rail = panel(row);
        rail.setWidth(px(272.0f));
        numberLabel(section(rail, "", "Category", 21.0f), "Ready", 17.0f, kSoft, 60.0f);
        for (size_t i = 0; i < ShelfCount; ++i) {
            if (i == Barrels || i == Drawings) {
                UiNode& group = section(rail, "", i == Barrels ? "Gun parts" : "Plans", 19.0f);
                group.setMargin(UiEdges(0.0f, 12.0f, 0.0f, 0.0f));
                if (i == Drawings) numberLabel(group, "Owned", 17.0f, kSoft, 65.0f);
            }
            auto& c = b.categories[i];
            c.pick = &button(rail, "", [this, i] { openShelf(static_cast<Shelf>(i)); });
            c.pick->setId("home_shelf_" + std::to_string(i));
            c.pick->row().setPadding(UiEdges(14.0f, 8.0f)).setHeight(px(54.0f)).setAlign(UiAlign::Center);
            c.name = &label(*c.pick, shelfNames[i], 20.0f, kCream, true);
            c.name->setWidth(fill());
            c.count = &numberLabel(*c.pick, "", 20.0f, kReady, 32.0f);
            c.pick->steps = [this, i](int dx, int dy) {
                if (dx > 0) openShelf(static_cast<Shelf>(i));
                else if (dy != 0) {
                    const int next = std::clamp(static_cast<int>(i) + dy, 0, static_cast<int>(ShelfCount) - 1);
                    ui->setFocus(making.categories[static_cast<size_t>(next)].pick);
                }
                return true;
            };
        }
        UiPanel& left = panel(row);
        left.setWidth(fill());
        UiNode& head = left.add<UiNode>();
        head.row().setAlign(UiAlign::Center).setGap(12.0f);
        roundel(head, "build", 36.0f);
        b.title = &label(head, "", 26.0f, kCream, true);
        head.add<Rule>();
        b.summary = &label(head, "", 19.0f, kReady);
        startList(b.things, left, "");
        b.things.grid = &b.things.view->add<UiNode>();
        b.things.grid->row().setWrap().setGap(10.0f);
        b.things.made = [this](Row& r, size_t i) {
            r.holder->setWidth(percent(49.0f));
            r.picture = 76.0f;
            r.column().setAlign(UiAlign::Stretch).setHeight(px(108.0f)).setGap(3.0f);
            r.setPadding(UiEdges(96.0f, 9.0f, 10.0f, 10.0f));
            r.name->wrap = r.name->bold = r.name->centerVertically = true;
            r.name->setFontSize(19.0f).setHeight(fill());
            r.a->setAlign(TextAlign::Left).setFontSize(17.0f).setWidth(fill());
            r.b->setVisible(false);
            r.steps = [this, i](int dx, int dy) {
                if (dx < 0 && i % 2 == 0) ui->setFocus(making.categories[making.shelf].pick);
                else if (dx > 0 && (i % 2 == 1 || i + 1 == making.things.keys.size())) enterThing();
                else {
                    int next = static_cast<int>(i) + dx + 2 * dy;
                    const bool lone = dy > 0 && next == static_cast<int>(making.things.keys.size()) && i % 2 == 1;
                    if (lone) --next;
                    if (dy < 0 && making.cameFromRight && i + 1 == making.things.keys.size()) ++next;
                    if (Row* to = making.things.at(next)) {
                        ui->setFocus(to);
                        making.cameFromRight = lone;
                    }
                }
                return true;
            };
            r.onFocus([this, &r, i](bool on) {
                if (on && i < making.things.keys.size()) chooseThing(making.things.keys[i]), making.things.showHeading(r);
            });
            r.onClick([this] { enterThing(); });
        };

        UiPanel& p = panel(row);
        p.setWidth(percent(36.0f));
        b.some = &p.add<UiNode>();
        b.some->setGap(10.0f).setHeight(fill());
        b.plate.build(*b.some, 150.0f);
        b.recipe = &b.some->add<UiNode>();
        b.recipe->setGap(10.0f).setHeight(fill());
        b.tiers = &b.recipe->add<UiNode>();
        b.tiers->row().setGap(8.0f).setAlign(UiAlign::Center);
        label(*b.tiers, "Tier", 19.0f, kSoft);
        for (size_t i = 0; i < b.tier.size(); ++i) {
            b.tier[i] = &button(*b.tiers, std::to_string(i + 1), [this, i] {
                const Recipe* r = recipe();
                if (const Recipe* t = r ? tierOf(*r, static_cast<int>(i) + 1) : nullptr) making.tierOf[familyOf(*t)] = t->id, chooseThing(t->id);
            }, 20.0f);
            b.tier[i]->setWidth(px(56.0f));
            b.tier[i]->denies = false; // one that is locked can still be looked at
            b.tier[i]->setId("home_tier_" + std::to_string(i + 1));
        }
        UiNode& billHead = b.recipe->add<UiNode>();
        billHead.row().setAlign(UiAlign::Center).setGap(8.0f);
        b.makes = &label(billHead, "", 19.0f, kCream, true);
        b.makes->setWidth(fill());
        numberLabel(billHead, "Have / Need", 17.0f, kSoft, 116.0f);
        b.bill.build(*b.recipe);
        b.lock = &label(*b.recipe, "", 19.0f, kCream, true);
        b.lock->setMargin(UiEdges(0.0f, 8.0f, 0.0f, 0.0f));
        b.recipe->add<UiNode>().setHeight(fill());
        b.amount.build(*b.recipe);
        b.act = &button(*b.recipe, "", [this] { doBuild(); }, 23.0f);
        b.act->steps = b.amount.keys();
        b.act->be(Button::Kind::Strong);
        b.act->setId("home_build");
        b.why = &label(*b.recipe, "", 19.0f, kSoft);
        b.why->setHeight(px(24.0f));

        b.drawing = &b.some->add<UiNode>();
        b.drawing->setGap(10.0f).setHeight(fill());
        b.wanted = &label(*b.drawing, "", 18.0f, kCream);
        b.teaches = &label(*b.drawing, "", 19.0f, kSoft);
        startList(b.lessons, *b.drawing, "");
        b.lessons.made = [this](Row& r, size_t i) {
            r.a->setVisible(false);
            r.b->setWidth(px(140.0f));
            r.onClick([this, i] {
                if (i < making.lessons.keys.size()) learn(making.lessons.keys[i]);
            });
            r.steps = [this](int dx, int) { // to the side: back to the drawing, not to what happens to be there
                if (dx < 0) ui->setFocus(makingStart());
                return dx != 0;
            };
        };
        b.study = &button(*b.drawing, "Study it", [this] { learn(""); }, 23.0f);
        b.study->be(Button::Kind::Strong);
        b.study->setId("home_study");
    }

    // --- Building the screen ---
    UiPanel& panel(UiNode& parent) {
        UiPanel& p = parent.add<UiPanel>();
        p.setPadding(UiEdges(kInset, 16.0f)).setGap(10.0f);
        panelLook(p);
        return p;
    }
    void startList(List& l, UiNode& parent, const std::string& nothing) {
        l = {};
        l.nothing = &label(parent, nothing, 19.0f, kSoft);
        l.nothing->setVisible(false);
        l.view = &scrollView(parent);
    }
    void addOwn() {
        const auto keys = [this](HowMany& amount, bool (Impl::*ready)() const, Button*& act) {
            return [this, &amount, ready, &act](Input& in) {
                if (!took(in, SDL_SCANCODE_F, SDL_GAMEPAD_BUTTON_NORTH) || !(this->*ready)()) return;
                amount.toMost();
                uiCue("ui_move");
                ui->setFocus(act);
            };
        };
        Tab t;
        t.page.name = "Trade";
        t.page.build = [this](UiNode& n) {
            trade.build(*ui, n, *town, actions.gear,
                        {.say = [this](const std::string& text) { say(text); },
                         .acted = [this] { acted(); },
                         .wantedFor = [this](const std::string& item) { return wantedFor(item); },
                         .goOut = [this] { want = out; askedOut = true; },
                         .showsTrader = [this] { return beside(trading()) > 350.0f; },
                         .focus = [this](UiNode* n) { want = n; }});
        };
        t.page.show = [this](bool shown) { trade.show(shown); };
        t.page.update = [this](Input& in, float dt) { trade.update(in, dt, !wait && !dialog->visible()); };
        t.refresh = [this] { trade.refresh(); };
        t.start = [this] { return trade.start(); };
        t.hints = [this](bool p) { return trade.hints(p); };
        tabs.push_back(t);

        t = {};
        t.page.name = "Contracts";
        t.page.build = [this](UiNode& n) { buildContracts(n); };
        t.refresh = [this] { refreshContracts(); };
        t.start = [this]() -> UiNode* { return contracts.empty() || !contracts[0]->box->visible() ? nullptr : contracts[0]->act; };
        t.hints = [](bool p) -> std::string { return p ? "A  deliver" : "Enter  deliver"; };
        tabs.push_back(t);

        t = {};
        t.page.name = "Workshops";
        t.page.build = [this](UiNode& n) { buildWorkshops(n); };
        t.refresh = [this] { refreshWorkshops(); };
        t.start = [this]() -> UiNode* { return workshops.empty() || !workshops[0]->box->visible() ? nullptr : workshops[0]->act; };
        t.hints = [](bool p) -> std::string { return p ? "A  upgrade" : "Enter  upgrade"; };
        tabs.push_back(t);

        t = {};
        t.page.name = "Build";
        t.page.build = [this](UiNode& n) { buildBuild(n); };
        t.page.show = [this](bool on) { if (on) making.sortOnOpen = true; };
        t.page.update = [most = keys(making.amount, &Impl::canMake, making.act)](Input& in, float) { most(in); };
        t.refresh = [this] { refreshBuild(); };
        t.start = [this] { return makingStart(); };
        t.back = [this] { return !drawing().empty() ? stepBack(within(ui->focused(), making.some) ? ui->focused() : nullptr, makingStart()) : stepBack(making.act, makingStart()); };
        t.hints = [this](bool p) -> std::string {
            for (const auto& c : making.categories)
                if (ui->focused() == c.pick) return p ? "Up Down  category     A  open" : "Up Down  category     Enter  open";
            if (ui->focused() == making.act) return p ? "Left Right  one     Up Down  ten     Y  most     A  build     B  back" : "Left Right  one     Up Down  ten     F  most     Enter  build     Esc  back";
            if (!drawing().empty()) return within(ui->focused(), making.some) ? (p ? "A  learn     B  back" : "Enter  learn     Esc  back") : (p ? "A  study" : "Enter  study");
            return p ? "Left  categories     A  how many     Y  most" : "Left  categories     Enter  how many     F  most";
        };
        tabs.push_back(t);
    }
    bool canMake() const { return recipe() != nullptr; }
    bool stepBack(UiNode* from, UiNode* to) {
        if (!from || ui->focused() != from || !to) return false;
        ui->setFocus(to);
        return true;
    }

    void buildAll() {
        root = &ui->root().add<Root>();
        if (actions.back) {
            flat(*root, vec4(0.0f), 0.0f);
            const auto absolute = [this]() -> UiNode& {
                UiNode& n = root->add<UiNode>();
                n.layout.absolute = true;
                return n;
            };
            dim = &absolute(); // dark behind the pages, and soft towards the place
            flat(*dim, vec4(0.038f, 0.070f, 0.090f, 0.94f), 0.0f);
            dimEdge = &root->add<Fade>(0.94f);
            dimEdge->layout.absolute = true;
        } else {
            flat(*root, kBack, 0.0f);
            // The town, darker where the pages are.
            backdrop(*root, "scenes/ferry.jpg", {0.5f, 0.45f}).tint = vec4(vec3(0.72f), 1.0f);
            root->add<Mist>().strength = 0.35f;
            shade(*root, 0.80f);
        }
        root->onBack([this] { return back(); });

        vendor = &root->add<UiNode>();
        vendor->layout.absolute = true;
        vendor->setVisible(false).setGap(6.0f);
        role = &label(*vendor, "", 19.0f, kSoft, true);
        seller = &label(*vendor, "", 44.0f, kCream, true);
        description = &label(*vendor, "", 20.0f, kCream);

        header = &root->add<UiNode>();
        header->setGap(kGap).setPadding(UiEdges(kMargin, kTop, kMargin, 0));
        tabRow = &header->add<UiNode>();
        tabRow->row().setAlign(UiAlign::Center).setGap(12.0f).setHeight(px(kSections));
        picture(*tabRow, sign("staithe"), vec2(38.0f), kCream);
        label(*tabRow, "High Staithe", 29.0f, kCream, true).setWidth(fill());
        for (int k = 0; k < SectionCount; ++k) {
            Group& group = groups[k];
            const auto first = std::find_if(tabs.begin(), tabs.end(), [k](const Tab& t) { return sectionOf(t.page.name) == k; });
            if (first == tabs.end()) continue;
            group.last = static_cast<size_t>(first - tabs.begin());
            if (k == WorkshopSection) {
                for (size_t i = 0; i < tabs.size(); ++i)
                    if (tabs[i].page.name == "Workshops") group.last = i;
            }
            Button& b = mouseButton(*tabRow, group.name, [this, k] { showPage(groups[k].last); }, 23.0f);
            b.setId(std::string("home_section_") + group.icon);
            b.be(Button::Kind::Section);
            b.setSign(group.icon);
            b.setPadding(UiEdges(58, 9, 22, 9)).setSize(px(222), px(62));
            group.button = &b;
        }
        UiNode& sub = header->add<UiNode>();
        sub.row().setAlign(UiAlign::Center).setGap(kGap).setHeight(px(kTabs));
        facts = &sub.add<UiNode>();
        facts->row().setAlign(UiAlign::Center).setGap(26.0f);
        sub.add<UiNode>().setWidth(fill());
        turnLeft = &sub.add<KeyHints>();
        for (size_t i = 0; i < tabs.size(); ++i) {
            Button& b = mouseButton(sub, tabs[i].page.name, [this, i] { showPage(i); }, 21.0f);
            b.be(Button::Kind::Nav);
            b.setPadding(UiEdges(18.0f, 6.0f)).setHeight(px(44.0f));
            tabs[i].button = &b;
        }
        turnRight = &sub.add<KeyHints>();
        money = &label(*facts, "", 22.0f, kCream, true);
        moraleBox = morale = &label(*facts, "", 20.0f, kSoft);
        raids = &label(*facts, "", 20.0f, kSoft);
        UiNode& all = *(column = &root->add<UiNode>());
        all.setGap(kGap);
        pages = &all.add<UiNode>();
        pages->setHeight(fill());
        for (Tab& t : tabs) {
            t.body = &pages->add<UiNode>();
            t.body->setGap(14.0f).setHeight(fill());
            if (t.page.build) t.page.build(*t.body);
            t.body->setVisible(false);
        }

        UiNode& foot = all.add<UiNode>();
        foot.row().setAlign(UiAlign::Center).setGap(15.0f).setHeight(px(64.0f));
        if (actions.back) {
            Button& walk = mouseButton(foot, "Walk around", [this] { walkAround(); }, 21.0f);
            walk.be(Button::Kind::Nav);
            walk.setId("home_walk");
            menuKey = &foot.add<KeyHints>();
        }
        Button& close = mouseButton(foot, actions.leave, [this] { leave(); }, 19.0f);
        close.be(Button::Kind::Nav);
        close.setId("home_close");
        messageLine = &label(foot, "", 20.0f, kCream, true);
        messageLine->setWidth(fill());
        hints = &foot.add<KeyHints>();
        out = &button(foot, "Go out", [this] { goOut(); }, 22.0f);
        out->be(Button::Kind::Nav);
        out->setId("home_out");

        buildDialog();
    }
    void refresh() {
        makeRoom();
        setText(*money, town->coins(town->money()));
        setText(*morale, town->moraleName().empty() ? "" : "Town morale: " + town->moraleName());
        moraleBox->setVisible(!town->moraleName().empty());
        setText(*raids, town->raids() == 0 ? "No raids yet" : std::to_string(town->raids()) + (town->raids() == 1 ? " raid" : " raids") + " behind you");
        if (menuKey) setText(*menuKey, pad ? "Menu" : "M");
        setText(*turnLeft, pad ? "LT" : "Q");
        setText(*turnRight, pad ? "RT" : "W");
        setText(*messageLine, messageLeft > 0.0f ? message : "");
        std::string line;
        if (dialog->visible()) line = pad ? "Left Right  choose     A  yes or no     B  keep it" : "Left Right  choose     Enter  yes or no     Esc  keep it";
        else if (ui->focused() == out) line = pad ? "A  go out     B  back" : "Enter  go out     Esc  back";
        else {
            line = tab() && tab()->hints ? tab()->hints(pad) : "";
            // "Esc back" stands in the page's own part already when that is what it would do.
            const bool inside = line.find(pad ? "B  back" : "Esc  back") != std::string::npos;
            if (!inside) line += (line.empty() ? "" : "     ") + std::string(pad ? "View  to Go out" : "G  to Go out") + (tab() && tab()->page.ownBack && tab()->page.ownBack() ? "" : pad ? "     B  close" : "     Esc  close");
        }
        // With the mouse there is no step back, see back().
        if (const size_t at = line.rfind("back"); !dialog->visible() && !ui->focusVisible() && at != std::string::npos) line.replace(at, 4, "close");
        if (actions.back && !dialog->visible()) {
            if (line.ends_with("  close")) line.replace(line.size() - 5, 5, "walk around");
        }
        if (trading() && actions.back && !dialog->visible() && ui->focused() != out)
            line = pad ? "LS  Filter     RB  Trade     X  Trader     RS  Details     View" : "C  Filter     E  Trade     X  Trader     D  Details     G";
        setText(*hints, line);
    }

    // --- Keys ---
    bool leftWas = false, rightWas = false; // the triggers were pulled
    static bool pulled(float trigger, bool& was) { // only in the moment it is
        const bool before = std::exchange(was, trigger > kPulled);
        return was && !before;
    }
    bool took(Input& in, Key k, GamepadButton b) const {
        const bool pad = in.pressed(b);
        in.consumePress(b);
        return took(in, k, pad);
    }
    bool took(Input& in, Key k, bool alsoNow) const {
        const bool now = in.pressed(k) || alsoNow;
        in.consumePress(k);
        if (!now || wait || dialog->visible()) return false;
        ui->setFocusVisible(true);
        return true;
    }
};

void HomeScreen::addPage(Page page) {
    if (!m) m = std::make_shared<Impl>();
    Impl::Tab t;
    t.page = std::move(page);
    t.outside = true;
    m->tabs.insert(m->tabs.begin() + static_cast<std::ptrdiff_t>(m->added++), std::move(t));
}

void HomeScreen::build(Scene& scene, Town& town, Actions actions) {
    const auto old = std::exchange(m, std::make_shared<Impl>()); // built again, it starts afresh, with the same pages
    if (old)
        for (Impl::Tab& t : old->tabs)
            if (t.outside) addPage(std::move(t.page));
    m->ui = &scene.ui(); // the nodes live in the scene's tree, as in Menu
    m->town = &town;
    m->actions = std::move(actions);
    m->addOwn();
    std::stable_partition(m->tabs.begin(), m->tabs.end(), [](const Impl::Tab& t) { return !t.page.last; });
    m->buildAll();
    m->root->setVisible(false);
}

void HomeScreen::open(const std::string& page) {
    if (!m || !m->root) return;
    size_t i = 0;
    for (size_t k = 0; k < m->tabs.size(); ++k)
        if (m->tabs[k].page.name == page) i = k;
    if (m->open) {
        m->closeDialog();
        return m->showPage(i);
    }
    m->open = m->wait = true;
    m->message.clear();
    m->messageLeft = 0.0f;
    m->current = i;
    m->root->show(UiTransition::Fade, 0.12f);
    m->ui->setFocus(nullptr);
    m->ui->setFocusVisible(true); // until the mouse moves
    if (m->tabs[i].page.show) m->tabs[i].page.show(true);
    m->showPage(i);
    m->collect();
    m->refresh();
}

void HomeScreen::close() {
    if (visible()) m->shut();
}

bool HomeScreen::visible() const { return m && m->open; }

bool HomeScreen::has(const std::string& page) const {
    return m && std::any_of(m->tabs.begin(), m->tabs.end(), [&](const Impl::Tab& t) { return t.page.name == page; });
}

const std::string& HomeScreen::page() const {
    static const std::string kNone;
    return m && m->tab() ? m->tab()->page.name : kNone;
}

bool HomeScreen::goingOut() const { return visible() && m->ui->focused() == m->out && m->ui->focusVisible() && !m->outByItself; }

float HomeScreen::free() const { return visible() ? m->beside(m->trading()) / std::max(m->ui->size().x, 1.0f) : 1.0f; }

const TradePage& HomeScreen::trade() const { return m->trade; }
std::string HomeScreen::about() const {
    if (!visible() || !m->tab()) return {};
    const std::string& name = m->tab()->page.name;
    if (name == "Trade") return m->trade.trader();
    if (name == "Workshops") return m->shopSeen();
    if (name == "Build") return m->benchSeen();
    return {};
}

void HomeScreen::turnTo(const std::string& id) {
    if (!visible() || !m->tab()) return;
    const TownData& d = m->town->data();
    if (m->tab()->page.name == "Trade") {
        m->trade.turnTo(id);
    } else if (m->tab()->page.name == "Workshops") {
        for (size_t i = 0; i < d.workshops.size() && i < m->workshops.size(); ++i)
            if (d.workshops[i].id == id) m->want = m->workshops[i]->act;
    }
}

void HomeScreen::say(const std::string& text) {
    if (m) m->say(text);
}

std::string HomeScreen::wantedFor(const std::string& item) const { return m && m->town ? m->wantedFor(item) : std::string(); }
std::vector<std::string> HomeScreen::worthOf(const std::string& item) const {
    std::vector<std::string> all;
    if (!m || !m->town) return all;
    for (const Trader& t : m->town->data().traders)
        if (const int pay = m->town->payPrice(t.id, item); pay > 0) all.push_back(t.name + " pays " + m->town->coins(pay));
    return all;
}

std::vector<TownNews> HomeScreen::takeNews() { return m ? std::exchange(m->news, {}) : std::vector<TownNews>{}; }

void HomeScreen::update(Input& in, float dt) {
    if (!visible()) return;
    const std::shared_ptr<Impl> keep = m; // a page's update may do anything
    Impl& i = *m;
    i.pad = in.lastDevice() == InputDevice::Gamepad;
    i.messageLeft -= dt;
    if (i.wait) // the press that opened the screen is not one for it
        i.wait = in.held(SDL_SCANCODE_Q) || in.held(SDL_SCANCODE_W) || in.held(SDL_SCANCODE_F) || in.held(SDL_SCANCODE_X) || in.held(SDL_SCANCODE_G) || in.held(SDL_SCANCODE_E) || in.held(SDL_SCANCODE_R) ||
                 in.leftTrigger() > kPulled || in.rightTrigger() > kPulled || in.held(SDL_GAMEPAD_BUTTON_NORTH) || in.held(SDL_GAMEPAD_BUTTON_WEST) || in.held(SDL_GAMEPAD_BUTTON_BACK) || in.held(SDL_GAMEPAD_BUTTON_START);
    const size_t n = i.tabs.size();
    // Not the shoulders and E, as one might expect: the storage needs those.
    if (i.took(in, SDL_SCANCODE_Q, i.pulled(in.leftTrigger(), i.leftWas))) i.showPage((i.current + n - 1) % n);
    if (i.took(in, SDL_SCANCODE_W, i.pulled(in.rightTrigger(), i.rightWas))) i.showPage((i.current + 1) % n);
    if (const auto f = i.tab()->page.update) f(in, dt);
    if (!i.open) return;
    if (i.actions.back && i.took(in, SDL_SCANCODE_M, SDL_GAMEPAD_BUTTON_START)) return i.leave(); // Esc only shuts it
    if (i.took(in, SDL_SCANCODE_G, SDL_GAMEPAD_BUTTON_BACK)) i.want = i.out, i.askedOut = true, uiCue("ui_move");
    i.collect();
    if (i.tab()->refresh) i.tab()->refresh();
    i.settle();
    if (std::exchange(i.askedOut, false)) i.outByItself = false;
    if (i.ui->focused() != i.out) i.outByItself = false;
    if (i.tab()->refresh) i.tab()->refresh(); // the focus chooses what the page shows
    i.refresh();
}

} // namespace wl
