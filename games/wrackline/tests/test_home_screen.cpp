// High Staithe on the screen, driven the way the application does it: real input state goes through the
// scene's UI first, then through the screen. Nothing is drawn on a device.
#include "HomeScreen.h"
#include <doctest/doctest.h>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

using namespace wl;

namespace {

std::string file(const char* name) {
    std::ifstream in(std::string(WL_DATA_DIR) + "/" + name);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

constexpr u32 kPad = 5;
constexpr GamepadButton kA = SDL_GAMEPAD_BUTTON_SOUTH, kB = SDL_GAMEPAD_BUTTON_EAST;
// One active shelf (buy or sell), followed by the buy and sell lines of a mixed order.
constexpr size_t kTheirs = 0, kTake = 1, kGive = 2, kOurs = 0;
const std::vector<vec2> kSizes = {{1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1080}};

struct HomeBench {
    Scene scene;
    LootData items;
    TownData data;
    std::unique_ptr<Home> home;
    std::unique_ptr<HomeHoldings> holdings;
    std::unique_ptr<Town> town;
    HomeScreen screen;
    Input in;
    vec2 size{1920.0f, 1080.0f};
    int out = 0, closed = 0, changed = 0;

    explicit HomeBench(bool build = true) {
        std::string why;
        REQUIRE_MESSAGE(items.parseContainers(file("containers.json"), &why), why);
        REQUIRE_MESSAGE(items.parseItems(file("items.json"), &why), why);
        REQUIRE_MESSAGE(items.parseLoot(file("loot.json"), &why), why);
        REQUIRE_MESSAGE(data.parse(file("market.json"), file("workshop.json"), items, &why), why);
        UiTheme t = scene.ui().theme();
        t.font = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-Medium.ttf");
        t.bold = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-SemiBold.ttf");
        REQUIRE(t.font);
        scene.ui().setTheme(t);
        home = std::make_unique<Home>(items);
        holdings = std::make_unique<HomeHoldings>(*home);
        town = std::make_unique<Town>(data, items, *holdings);
        town->start(1);
        in.onGamepadAdded(kPad);
        in.onMouseMove({960, 5}, {0, 0});
        if (build) finish();
    }
    void finish() {
        screen.build(scene, *town, {[this] { ++out; }, [this] { ++closed; }, [this] { ++changed; }});
        frame();
    }
    UiContext& ui() { return scene.ui(); }

    void frame() {
        ui().update(in, size, 1.0f / 60.0f);
        screen.update(in, 1.0f / 60.0f);
        in.beginFrame();
    }
    void open(const std::string& page = {}) {
        screen.open(page);
        for (int i = 0; i < 12; ++i) frame(); // it fades in
        REQUIRE(screen.visible());
    }
    void key(Key k) {
        in.onKey(k, true);
        frame();
        in.onKey(k, false);
        frame();
    }
    void button(GamepadButton b) {
        in.onGamepadButton(kPad, b, true);
        frame();
        in.onGamepadButton(kPad, b, false);
        frame();
    }
    void trigger(GamepadAxis a) {
        in.onGamepadAxis(kPad, a, 1.0f);
        frame();
        frame(); // held, it is still one press
        in.onGamepadAxis(kPad, a, 0.0f);
        frame();
    }
    void mouse(vec2 p) {
        in.onMouseMove(p, p - in.mousePosition() + vec2(0.01f));
        frame();
    }
    void click(vec2 p) {
        mouse(p);
        in.onMouseButton(MouseButton::Left, true);
        frame();
        in.onMouseButton(MouseButton::Left, false);
        frame();
    }
    void click(UiNode* n) {
        REQUIRE(n);
        const UiRect& seen = n->clipRect();
        REQUIRE(seen.size.x > 1.0f);
        REQUIRE(seen.size.y > 1.0f);
        click(seen.center());
    }
    void click(const std::string& text) {
        CAPTURE(text);
        click(node(text));
    }

    void visit(const std::function<void(UiNode&)>& f) {
        const std::function<void(UiNode&)> walk = [&](UiNode& n) {
            if (!n.visible()) return;
            f(n);
            for (const auto& c : n.children()) walk(*c);
        };
        walk(ui().root());
    }
    // The first visible button or label that reads exactly like this.
    UiNode* node(const std::string& text) {
        UiNode* found = nullptr;
        visit([&](UiNode& n) {
            if (!found && n.text() == text) found = &n;
        });
        return found;
    }
    bool reads(const std::string& t) {
        bool found = false;
        visit([&](UiNode& n) { found = found || n.text().find(t) != std::string::npos; });
        return found;
    }
    std::vector<UiNode*> rows() {
        std::vector<UiNode*> out;
        visit([&](UiNode& n) {
            if (isRow(n)) out.push_back(&n);
        });
        return out;
    }
    // A line of a list, or a thing on a shelf or the table of the traders' page.
    static bool isRow(const UiNode& n) {
        const std::string type = n.typeName();
        return type == "home_row" || type == "trade_slot" || type == "table_slot";
    }
    static std::string nameOf(const UiNode* row) { return row ? row->children()[0]->text() : ""; }
    // Of a list: 0 is the left one. Its rows share the scroll view.
    std::vector<UiNode*> list(size_t index) {
        std::vector<UiNode*> out;
        UiNode* last = nullptr;
        size_t at = 0;
        bool any = false;
        visit([&](UiNode& n) {
            if (dynamic_cast<UiScrollView*>(&n)) {
                if (any) ++at;
                any = true;
                last = &n;
            } else if (last && at == index && isRow(n)) {
                out.push_back(&n);
            }
        });
        return out;
    }
    UiNode* rowOf(size_t index, const std::string& name) {
        for (UiNode* r : list(index))
            if (nameOf(r) == name) return r;
        return nullptr;
    }
    std::string column(UiNode* row, size_t i) {
        REQUIRE(row);
        return row->children()[i]->text();
    }
    // The marks in front of a bill's lines or behind a workshop's name: "110" is two filled and one not.
    std::string marks(UiNode* beside) {
        REQUIRE(beside);
        std::string out;
        for (const auto& c : beside->parent()->children())
            if (std::string(c->typeName()) == "mark" && c->visible()) out += c->value() > 0.5f ? "1" : "0";
        return out;
    }
    void focus(UiNode* n) {
        REQUIRE(n);
        n->setFocusable(true); // one out of sight is not there for the keys yet
        ui().setFocus(n);
        ui().setFocusVisible(true);
        frame();
    }
    std::string focusName() {
        UiNode* f = ui().focused();
        if (!f) return "";
        return isRow(*f) ? nameOf(f) : f->text();
    }
    void give(const std::string& item, int count) { REQUIRE(holdings->add(item, count) == count); }
    int have(const std::string& item) { return holdings->count(item); }
    // Everything there is, and money for it all.
    void rich() {
        for (const auto& d : items.items) give(d.id, d.stack * 3);
        town->earn(100000);
    }
    void levels(int n) {
        Json j = town->save();
        for (const Workshop& w : data.workshops) j["levels"][w.id] = n;
        std::string why;
        REQUIRE_MESSAGE(town->load(j, &why), why);
    }
    void contracts(const std::vector<std::string>& ids) {
        Json j = town->save();
        j["contracts"] = ids;
        std::string why;
        REQUIRE_MESSAGE(town->load(j, &why), why);
    }
    // The focused one is seen whole, also in a long list.
    void focusIsSeen() {
        frame();
        UiNode* f = ui().focused();
        REQUIRE(f);
        CAPTURE(focusName());
        CHECK(f->clipRect().size.x == doctest::Approx(f->screenRect().size.x).epsilon(0.001));
        CHECK(f->clipRect().size.y == doctest::Approx(f->screenRect().size.y).epsilon(0.001));
    }

    // Every text has room for itself, and everything is on the screen and in its panel.
    void fits() {
        ui().layout(size);
        CAPTURE(size.x);
        CAPTURE(size.y);
        CAPTURE(screen.page());
        visit([&](UiNode& n) {
            const auto* l = dynamic_cast<const UiLabel*>(&n);
            const auto* b = dynamic_cast<const UiButton*>(&n);
            if ((!l && !b) || (l && l->text().empty())) return;
            if (dynamic_cast<const OneLine*>(&n)) return; // it makes itself fit
            const std::string text = b && b->text().empty() ? nameOf(&n) : n.text();
            CAPTURE(text);
            const UiRect r = n.rect();
            // A panel holds all of it. A list holds its width; its height scrolls.
            bool scrolls = false;
            for (const UiNode* p = n.parent(); p; p = p->parent()) {
                const UiRect& box = p->rect();
                const bool view = dynamic_cast<const UiScrollView*>(p) != nullptr;
                if (view || dynamic_cast<const UiPanel*>(p) || !p->parent()) {
                    CHECK(r.pos.x >= box.pos.x - 0.1f);
                    CHECK(r.max().x <= box.max().x + 0.1f);
                    if (!view && !scrolls) {
                        CHECK(r.pos.y >= box.pos.y - 0.1f);
                        CHECK(r.max().y <= box.max().y + 0.1f);
                    }
                }
                scrolls = scrolls || view;
            }
            if (n.text().empty()) return;
            TextFormat f;
            f.font = (l && l->bold) || (b && b->style.bold) ? ui().boldFont() : ui().font();
            f.size = l ? l->fontSize : b->style.fontSize;
            f.rich = false;
            const vec2 room = r.size - n.layout.padding.size();
            const vec2 needs = layoutText(n.text(), f, l && l->wrap ? room.x + 0.5f : 0.0f).size;
            CHECK(needs.x <= room.x + 1.0f);
            CHECK(needs.y <= room.y + 1.0f);
        });
        // What stands in a row or a column doesn't lie on its neighbour.
        visit([&](UiNode& n) {
            const UiRect* before = nullptr;
            for (const auto& c : n.children()) {
                if (!c->visible() || c->layout.absolute || n.layout.wrap) continue;
                if (before) {
                    CAPTURE(c->text());
                    if (n.layout.direction == UiDirection::Row) CHECK(c->rect().pos.x >= before->max().x - 0.1f);
                    else CHECK(c->rect().pos.y >= before->max().y - 0.1f);
                }
                before = &c->rect();
            }
        });
    }
};

} // namespace

TEST_CASE("home screen: opens on a page, goes round the tabs and closes") {
    HomeBench b;
    CHECK_FALSE(b.screen.visible());
    CHECK_FALSE(b.reads("High Staithe"));
    b.open();
    CHECK(b.screen.page() == "Trade");
    CHECK(b.reads("High Staithe"));
    CHECK(b.reads(b.town->coins(b.town->money())));
    CHECK(b.reads("Town morale: Low"));
    CHECK(b.reads("No raids yet"));
    CHECK(b.node("Go out"));
    CHECK(b.ui().focused() == b.list(0).front());

    SUBCASE("keys") {
        for (const char* p : {"Contracts", "Workshops", "Build", "Trade"}) {
            b.key(SDL_SCANCODE_W);
            CHECK(b.screen.page() == p);
            CHECK(b.ui().focused() != nullptr);
        }
        b.key(SDL_SCANCODE_Q);
        CHECK(b.screen.page() == "Build");
        CHECK(b.reads("Esc  close"));
        b.key(SDL_SCANCODE_ESCAPE);
    }
    SUBCASE("pad") {
        b.trigger(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
        CHECK(b.screen.page() == "Contracts");
        CHECK(b.reads("B  close"));
        CHECK_FALSE(b.reads("Esc"));
        CHECK(b.node("LT"));
        b.trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
        b.trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
        CHECK(b.screen.page() == "Build");
        b.button(kB);
    }
    SUBCASE("mouse") {
        CHECK_FALSE(b.node("Workshops"));
        b.click("Workshop");
        CHECK(b.screen.page() == "Workshops");
        CHECK_FALSE(b.node("Trade"));
        b.click("Build");
        CHECK(b.screen.page() == "Build");
        b.click("Market");
        CHECK(b.screen.page() == "Trade");
        b.click("Workshop");
        CHECK(b.screen.page() == "Build");
        b.click("Close");
    }
    CHECK_FALSE(b.screen.visible());
    CHECK(b.closed == 1);
    CHECK(b.ui().focused() == nullptr);
    CHECK(b.changed == 0);
    b.in.onMouseButton(MouseButton::Left, true); // the scene has its mouse again
    b.ui().update(b.in, b.size, 0.016f);
    CHECK(b.in.pressed(MouseButton::Left));

    b.open("Workshops");
    CHECK(b.screen.page() == "Workshops");
    b.screen.close();
    CHECK_FALSE(b.screen.visible());
    CHECK(b.closed == 1);
    b.open("No such page");
    CHECK(b.screen.page() == "Trade");
}

TEST_CASE("home screen: the press that opened it turns no page") {
    HomeBench b;
    b.in.onKey(SDL_SCANCODE_W, true);
    b.ui().update(b.in, b.size, 0.016f);
    b.screen.open();
    b.screen.update(b.in, 0.016f);
    b.in.beginFrame();
    b.frame();
    CHECK(b.screen.page() == "Trade");
    b.in.onKey(SDL_SCANCODE_W, false);
    b.frame();
    b.key(SDL_SCANCODE_W);
    CHECK(b.screen.page() == "Contracts");
}

TEST_CASE("home screen: going out") {
    HomeBench b;
    b.open();
    SUBCASE("mouse") { b.click("Go out"); }
    SUBCASE("keyboard: G goes there, Escape back, Enter leaves") {
        b.key(SDL_SCANCODE_G);
        CHECK(b.focusName() == "Go out");
        CHECK(b.out == 0);
        b.key(SDL_SCANCODE_ESCAPE);
        CHECK(b.screen.visible());
        CHECK(b.ui().focused() == b.list(0).front());
        b.key(SDL_SCANCODE_UP); // also from the top of a list
        CHECK(b.focusName() == "Go out");
        b.key(SDL_SCANCODE_RETURN);
    }
    SUBCASE("pad") {
        b.button(SDL_GAMEPAD_BUTTON_BACK);
        CHECK(b.focusName() == "Go out");
        CHECK(b.reads("A  go out"));
        b.button(kA);
    }
    CHECK(b.out == 1);
    CHECK(b.screen.visible());
}

TEST_CASE("home screen: buying over the table") {
    HomeBench b;
    b.town->earn(1000);
    b.open();
    const std::string breaker = "breaker";
    const int stock = b.town->stock(breaker, "bolts"), price = b.town->askPrice(breaker, "bolts");
    REQUIRE(stock >= 5);
    UiNode* bolts = b.rowOf(kTheirs, "Bolts");
    REQUIRE(bolts);
    const i64 money = b.town->money();
    int n = 3;

    SUBCASE("mouse, a click for each") {
        for (int i = 0; i < 4; ++i) b.click(bolts);
        b.click(b.rowOf(kTake, "Bolts")); // one back
        CHECK(b.reads("Buy for " + b.town->coins(3 * price)));
        b.click(b.ui().find("home_deal"));
    }
    SUBCASE("mouse, with the buttons under the table") {
        b.click(bolts);
        b.click("+1");
        b.click("+10");
        b.click("-10");
        b.click("-1");
        b.click("+1");
        b.click("+1");
        n = 3; // reducing the order to zero returns to the single-item offer, then two more
        CHECK(b.reads("Buy for " + b.town->coins(static_cast<i64>(n) * price)));
        b.click(b.ui().find("home_deal"));
    }
    SUBCASE("mouse, dragged to the table: all that can be had") {
        n = stock;
        b.mouse(bolts->clipRect().center());
        b.in.onMouseButton(MouseButton::Left, true);
        b.frame();
        b.mouse(bolts->clipRect().center() + vec2(30.0f, 0.0f));
        CHECK(b.reads("Bolts x" + std::to_string(n))); // in the hand
        b.mouse(b.ui().find("home_deal")->clipRect().center());
        b.in.onMouseButton(MouseButton::Left, false);
        b.frame();
        b.frame();
        REQUIRE(b.rowOf(kTake, "Bolts"));
        CHECK(b.have("bolts") == 0);
        b.click(b.ui().find("home_deal"));
    }
    SUBCASE("keyboard") {
        b.focus(bolts);
        CHECK(b.reads("Bolts"));
        CHECK(b.reads("Scrap"));
        b.key(SDL_SCANCODE_D);
        CHECK(b.reads("They ask " + b.town->coins(price)));
        b.key(SDL_SCANCODE_D);
        for (int i = 0; i < 4; ++i) b.key(SDL_SCANCODE_RETURN);
        b.key(SDL_SCANCODE_R);
        CHECK(b.ui().focused() == bolts); // you stay where you are
        CHECK(b.have("bolts") == 0);
        CHECK(b.reads("After purchase   " + b.town->coins(money - 3 * price)));
        b.key(SDL_SCANCODE_E);
    }
    SUBCASE("pad, all there is") {
        n = stock;
        b.focus(bolts);
        b.button(SDL_GAMEPAD_BUTTON_NORTH);
        CHECK(b.reads("Buy for " + b.town->coins(static_cast<i64>(n) * price)));
        b.button(kA); // no more than that, and why
        CHECK(b.reads("There are no more of them"));
        b.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
        CHECK(b.rowOf(kTheirs, "Bolts") == nullptr);
        CHECK(b.ui().focused() == b.list(kTheirs).front()); // what stood beside it
        b.focusIsSeen();
    }
    CHECK(b.have("bolts") == n);
    CHECK(b.town->money() == money - static_cast<i64>(n) * price);
    CHECK(b.town->stock(breaker, "bolts") == stock - n);
    CHECK(b.changed == 1);
    CHECK(b.reads("Bought Bolts" + std::string(n > 1 ? " x" + std::to_string(n) : "") + " for " + b.town->coins(static_cast<i64>(n) * price)));
    CHECK(b.list(kTake).empty());
    b.key(SDL_SCANCODE_RIGHT);
    CHECK(b.rowOf(kOurs, "Bolts") != nullptr); // and it can be sold again
}

TEST_CASE("home screen: an empty order buys or sells the selected single item") {
    HomeBench b;
    b.town->earn(1000);
    b.open();
    b.focus(b.rowOf(kTheirs, "Bolts"));
    CHECK(b.screen.trade().counter().empty());
    b.click(b.ui().find("home_deal"));
    CHECK(b.have("bolts") == 1);
    b.key(SDL_SCANCODE_RIGHT);
    b.focus(b.rowOf(kOurs, "Bolts"));
    b.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    CHECK(b.have("bolts") == 0);
    CHECK(b.changed == 2);
}

TEST_CASE("home screen: trade filters follow each shelf and preserve the order") {
    HomeBench b;
    b.give("bodkin", 1);
    b.give("bodkin_barrel_long", 1);
    b.town->earn(1000);
    b.open("Trade");
    b.key(SDL_SCANCODE_X);
    REQUIRE(b.reads("Sells rounds"));
    b.click(b.ui().find("trade_filter_Weapons"));
    REQUIRE(b.list(kTheirs).size() == 1);
    CHECK(b.focusName() == "Bodkin pistol");
    b.key(SDL_SCANCODE_C);
    CHECK(b.rowOf(kTheirs, "Pistol rounds"));
    CHECK_FALSE(b.rowOf(kTheirs, "Bodkin pistol"));
    b.focus(b.rowOf(kTheirs, "Pistol rounds"));
    b.key(SDL_SCANCODE_RETURN);
    b.click("Sell");
    b.button(SDL_GAMEPAD_BUTTON_LEFT_STICK);
    CHECK(b.focusName() == "Bodkin pistol");
    REQUIRE(b.list(kOurs).size() == 1);
    b.key(SDL_SCANCODE_LEFT);
    CHECK(b.rowOf(kTheirs, "Pistol rounds"));
    CHECK_FALSE(b.rowOf(kTheirs, "Bodkin pistol"));
    b.key(SDL_SCANCODE_RIGHT);
    REQUIRE(b.list(kOurs).size() == 1);
    CHECK(b.screen.trade().counter().take.contains("bodkin_round"));
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_E);
    CHECK(b.have("bodkin") == 0);
    CHECK(b.have("bodkin_round") == 1);
    REQUIRE(b.list(kOurs).size() == 1);
    CHECK(b.ui().focused() == b.list(kOurs).front()); // no weapons left, back to All
    CHECK_FALSE(b.node("Weapons"));
    b.key(SDL_SCANCODE_X);
    CHECK(b.rowOf(kTheirs, "Bandage"));
}

TEST_CASE("home screen: buying without money says so and changes nothing") {
    HomeBench b;
    b.town->earn(-b.town->money());
    b.open();
    b.focus(b.rowOf(kTheirs, "Bolts"));
    b.key(SDL_SCANCODE_RETURN);
    const int price = b.town->askPrice("breaker", "bolts");
    CHECK(b.reads("You need " + b.town->coins(price) + " more"));
    b.key(SDL_SCANCODE_E);
    CHECK(b.have("bolts") == 0);
    CHECK(b.changed == 0);
    // With enough for two of them, F puts no third there and says why.
    b.town->earn(2 * price);
    b.key(SDL_SCANCODE_F);
    CHECK(b.reads("Buy for " + b.town->coins(b.town->money())));
    b.key(SDL_SCANCODE_F);
    CHECK(b.reads("You need " + b.town->coins(price) + " more"));
    CHECK(b.reads("Buy for " + b.town->coins(b.town->money())));
}

TEST_CASE("home screen: selling, with prices that fall") {
    HomeBench b;
    b.give("power_cell", 5);
    b.give("battery", 1);
    b.open();
    const Deal three = b.town->quoteSell("breaker", "power_cell", 3);
    const i64 money = b.town->money();
    b.click("Sell");
    UiNode* cells = b.rowOf(kOurs, "Power cell");
    REQUIRE(cells);

    SUBCASE("keyboard") {
        b.focus(b.rowOf(kOurs, "Battery"));
        b.key(SDL_SCANCODE_DOWN);
        CHECK(b.focusName() == "Power cell");
        for (int i = 0; i < 3; ++i) b.key(SDL_SCANCODE_RETURN);
        CHECK(b.reads("Sell for " + b.town->coins(three.money)));
        CHECK(b.reads("After sale   " + b.town->coins(money + three.money)));
        b.key(SDL_SCANCODE_E);
    }
    SUBCASE("mouse") {
        b.click(cells);
        b.click("Max");
        CHECK(b.reads("Sell for " + b.town->coins(b.town->quoteSell("breaker", "power_cell", 5).money)));
        b.click("-1");
        b.click("-1");
        b.click("Sell for " + b.town->coins(three.money));
    }
    SUBCASE("pad") {
        b.focus(cells);
        for (int i = 0; i < 4; ++i) b.button(kA);
        b.button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
        b.button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    }
    CHECK(b.have("power_cell") == 2);
    CHECK(b.town->money() == money + three.money);
    CHECK(b.reads("Sold Power cell x3 for " + b.town->coins(three.money)));
    CHECK(b.changed == 1);
    // The rest: the focus goes to the neighbour when nothing is left of it.
    b.focus(b.rowOf(kOurs, "Power cell"));
    b.key(SDL_SCANCODE_F);
    b.key(SDL_SCANCODE_E);
    CHECK(b.have("power_cell") == 0);
    CHECK(b.focusName() == "Battery");
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_E);
    CHECK(b.have("battery") == 0);
    b.click("Sell");
    CHECK(b.reads("You own nothing that they buy here."));
    CHECK(b.ui().focused() == b.list(kTheirs).front()); // across, when the whole shelf is empty
}

TEST_CASE("home screen: things for things, with an empty purse") {
    HomeBench b;
    b.town->earn(-b.town->money());
    b.give("power_cell", 1);
    b.open();
    const int price = b.town->askPrice("breaker", "bolts");
    const i64 cell = b.town->quoteSell("breaker", "power_cell", 1).money;
    REQUIRE(cell > 2 * price);
    b.focus(b.rowOf(kTheirs, "Bolts"));
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.reads("You need " + b.town->coins(2 * price) + " more"));
    b.button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    b.focus(b.rowOf(kOurs, "Power cell"));
    b.key(SDL_SCANCODE_RETURN);
    REQUIRE(b.rowOf(kTake, "Bolts"));
    REQUIRE(b.rowOf(kGive, "Power cell"));
    CHECK(b.reads("Swap and get " + b.town->coins(cell - 2 * price)));

    SUBCASE("it is made") {
        b.key(SDL_SCANCODE_E);
        CHECK(b.have("bolts") == 2);
        CHECK(b.have("power_cell") == 0);
        CHECK(b.town->money() == cell - 2 * price);
        CHECK(b.reads("Got Bolts x2 for Power cell"));
        CHECK(b.changed == 1);
    }
    SUBCASE("or cleared") {
        b.click(b.ui().find("trade_clear"));
        CHECK(b.screen.trade().counter().empty());
    }
    SUBCASE("another trader finds nothing there") {
        b.key(SDL_SCANCODE_X);
        CHECK(b.screen.trade().counter().empty());
    }
    SUBCASE("nor whoever comes back to it") {
        b.key(SDL_SCANCODE_W);
        b.key(SDL_SCANCODE_Q);
        CHECK(b.screen.trade().counter().empty());
    }
    if (b.changed == 0) CHECK(b.have("power_cell") == 1);
}

TEST_CASE("home screen: nobody buys rounds, and a low price never falls to nothing") {
    HomeBench b;
    b.give("bolts", 50);
    b.give("bodkin_round", 20);
    b.open();
    b.click("Sell");
    CHECK(b.rowOf(kOurs, "Pistol rounds") == nullptr);
    b.focus(b.rowOf(kOurs, "Bolts"));
    for (int i = 0; i < 49; ++i) b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_E);
    CHECK(b.have("bolts") == 1);
    b.click("Details");
    CHECK(b.reads("They pay 1 chit"));
    b.give("bodkin", 1); // the Gunsmith will buy the gun alone
    b.click("Gunsmith");
    b.click("Sell");
    REQUIRE(b.list(kOurs).size() == 1);
    CHECK(b.rowOf(kOurs, "Pistol rounds") == nullptr);
}

TEST_CASE("home screen: choosing the trader") {
    HomeBench b;
    b.give("medicine", 2);
    b.open();
    CHECK(b.reads("Takes machines apart"));
    SUBCASE("keyboard") {
        b.key(SDL_SCANCODE_X);
        CHECK(b.reads("Sells rounds"));
        CHECK(b.ui().focused() == b.list(0).front());
        b.key(SDL_SCANCODE_X);
    }
    SUBCASE("pad") {
        b.button(SDL_GAMEPAD_BUTTON_WEST);
        b.button(SDL_GAMEPAD_BUTTON_WEST);
    }
    SUBCASE("mouse") { b.click("Ship's chandler"); }
    CHECK(b.reads("Sells what you need on the Flats"));
    CHECK(b.rowOf(0, "Bandage"));
    b.click("Sell");
    CHECK(b.rowOf(kOurs, "Medicine"));
    b.key(SDL_SCANCODE_X);
    CHECK(b.reads("Takes machines apart"));
}

TEST_CASE("home screen: says what an item is still wanted for") {
    HomeBench b;
    b.contracts({"deck_repairs"});
    b.give("bolts", 1);
    b.give("tools", 1);
    b.open();
    b.click("Sell");
    b.click("Details");
    b.focus(b.rowOf(kOurs, "Bolts"));
    CHECK(b.reads("Contract \"Deck repairs\" needs 10"));
    CHECK(b.reads("Gun bench level 2 needs 10"));
    CHECK(b.reads("Net loft level 1 needs 5"));
    CHECK(b.reads("Scupper shotgun 8"));
    CHECK_FALSE(b.reads("Short barrel, Scupper")); // not learned yet
    b.click("Ship's chandler");
    b.click("Sell");
    b.click("Details");
    b.focus(b.rowOf(kOurs, "Tools"));
    CHECK(b.reads("Net loft level 1 needs 1"));
    CHECK_FALSE(b.reads("Contract \"")); // the carpenter's isn't up
}

TEST_CASE("home screen: a core says where it comes from and which levels want it, also later ones") {
    HomeBench b;
    b.contracts({"stern_ramp"});
    b.give("drover_core", 1);
    b.open();
    b.click("Sell");
    b.click("Details");
    b.focus(b.rowOf(kOurs, "Drover core"));
    CHECK(b.reads("Robot core"));
    CHECK(b.reads("1.8 kg"));
    CHECK(b.reads("Only from the wreck of a Drover."));
    CHECK(b.reads("Contract \"Drive the stern ramp\" needs 1"));
    CHECK(b.reads("Winch room level 3 needs 1")); // it is not even built yet
    b.levels(3);
    b.frame();
    CHECK_FALSE(b.reads("Winch room level"));
}

TEST_CASE("home screen: contracts") {
    HomeBench b;
    b.contracts({"infirmary", "school", "carpenter"});
    b.give("medicine", 6);
    b.give("tools", 1);
    b.open("Contracts");
    CHECK(b.reads("Fill the infirmary"));
    CHECK(b.node("6 / 5"));
    CHECK(b.node("0 / 4"));
    CHECK(b.node("1 / 2"));
    CHECK(b.marks(b.node("6 / 5")) == "1");
    CHECK(b.marks(b.node("0 / 4")) == "0");
    CHECK(b.node("60 chits")); // a line each, with its sign
    CHECK(b.node("Town morale +2"));
    CHECK(b.reads("Needs 1 more Tools"));
    UiNode* first = b.ui().focused();
    CHECK(first->text() == "Deliver");
    const i64 money = b.town->money();

    SUBCASE("mouse") { b.click("Deliver"); }
    SUBCASE("keyboard") { b.key(SDL_SCANCODE_RETURN); }
    SUBCASE("pad") { b.button(kA); }
    CHECK(b.have("medicine") == 1);
    CHECK(b.town->money() == money + 60);
    CHECK(b.changed == 1);
    CHECK_FALSE(b.node("Fill the infirmary"));
    CHECK(b.reads("Done: Fill the infirmary"));
    CHECK(b.ui().focused() == first); // now the one that moved up
    CHECK(b.reads("New contracts come up after a raid"));
    CHECK(b.town->news.empty());
    const std::vector<TownNews> news = b.screen.takeNews();
    REQUIRE(news.size() == 1);
    CHECK(news[0].type == TownNews::Type::Contract);
    CHECK(b.screen.takeNews().empty());

    // What can't be delivered says why and stays.
    b.key(SDL_SCANCODE_RIGHT);
    CHECK(b.ui().focused() != first);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.changed == 1);
    CHECK(b.town->contracts().size() == 2);
    // The last of a row goes: the focus to the one before it.
    b.give("tools", 1);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.town->contracts().size() == 1);
    CHECK(b.ui().focused() == first);
    b.give("books", 4);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.town->contracts().empty());
    CHECK(b.reads("The town asks for nothing now"));
    CHECK(b.focusName() == "Go out");
    b.key(SDL_SCANCODE_RETURN); // one press too many starts no raid
    CHECK(b.out == 0);
    CHECK(b.reads("Press once more to go out"));
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.out == 1);
    b.key(SDL_SCANCODE_ESCAPE);
    CHECK_FALSE(b.screen.visible());
}

TEST_CASE("home screen: with nothing on the page, G still goes out with one more press") {
    HomeBench b;
    b.contracts({"school"});
    b.give("books", 4);
    b.open("Contracts");
    b.key(SDL_SCANCODE_RETURN);
    REQUIRE(b.focusName() == "Go out");
    b.key(SDL_SCANCODE_G);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.out == 1);
    b.screen.close();
    b.open("Contracts");
    b.click("Go out");
    CHECK(b.out == 2);
}

TEST_CASE("home screen: empty lists say so from the start") {
    HomeBench b;
    Json j = b.town->save();
    j["stock"] = Json::object();
    REQUIRE(b.town->load(j));
    b.open();
    CHECK(b.reads("You own nothing that they buy here."));
    CHECK(b.reads("There is nothing to buy here until after the next raid."));
}

TEST_CASE("home screen: the hint for Esc is true with the mouse too") {
    HomeBench b;
    b.open();
    SUBCASE("a row") { b.click(b.list(0).front()); }
    SUBCASE("Go out") { b.click("Go out"); }
    CHECK_FALSE(b.reads("Esc  back"));
    CHECK(b.reads("Esc  close"));
    b.key(SDL_SCANCODE_ESCAPE);
    CHECK_FALSE(b.screen.visible());
}

TEST_CASE("home screen: building offers only what there is room for") {
    HomeBench b;
    b.give("bolts", 100);
    b.give("wiring", 50);
    b.items.rules.storageSlots = static_cast<int>(b.home->storage.slots.size()) + 20;
    b.home->fit();
    b.data.recipes[0].makes.count = 240; // takes more room than its parts leave
    REQUIRE(b.data.recipes[0].id == "bodkin_round");
    b.open("Build");
    b.key(SDL_SCANCODE_F);
    const std::string text = b.column(b.list(0).front(), 1);
    REQUIRE(text.starts_with("Can build "));
    const int most = std::stoi(text.substr(10)) / 240; // tiles show units, controls select batches
    CHECK(b.town->canBuild("bodkin_round", most));
    CHECK_FALSE(b.town->canBuild("bodkin_round", most + 1));
    CHECK(most < 25); // what the parts would do for
    const int had = b.have("bodkin_round");
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.have("bodkin_round") == had + 240 * most);
}

TEST_CASE("home screen: opening another page takes the question away") {
    HomeBench b;
    b.levels(2);
    b.rich();
    b.open("Workshops");
    b.key(SDL_SCANCODE_RETURN);
    REQUIRE(b.reads("This uses up"));
    b.screen.open("Trade");
    b.frame();
    CHECK_FALSE(b.reads("This uses up"));
    CHECK(b.screen.page() == "Trade");
}

TEST_CASE("home screen: built twice, it has each page once") {
    HomeBench b(false);
    int filled = 0;
    b.screen.addPage({"Storage", [&](UiNode&) { ++filled; }, nullptr, nullptr});
    b.finish();
    b.finish();
    b.open();
    CHECK(b.screen.page() == "Storage");
    CHECK(filled == 2);
    const auto visibleTabs = [&](const char* name) {
        int count = 0;
        b.visit([&](UiNode& x) { count += x.text() == name ? 1 : 0; });
        return count;
    };
    CHECK(visibleTabs("Storage") == 1);
    CHECK(visibleTabs("Contracts") == 0);
    b.click("Market");
    CHECK(visibleTabs("Contracts") == 1);
    CHECK(visibleTabs("Storage") == 0);
    b.click("Gear");
    CHECK(visibleTabs("Storage") == 1);
}

TEST_CASE("home screen: the trader stays when the file's order changes") {
    HomeBench b;
    b.open();
    b.key(SDL_SCANCODE_X);
    REQUIRE(b.reads("Sells rounds"));
    std::swap(b.data.traders[1], b.data.traders[2]);
    b.town->fit();
    b.frame();
    CHECK(b.reads("Sells rounds"));
}

TEST_CASE("home screen: workshops") {
    HomeBench b;
    b.give("bolts", 5);
    b.give("copper_cable", 3);
    b.open("Workshops");
    for (const Workshop& w : b.data.workshops) CHECK(b.node(w.name));
    CHECK(b.reads("Bandages and a real pack"));
    CHECK(b.reads("Needs 1 more Tools"));
    CHECK(b.reads("Level 1 of 3"));
    CHECK(b.marks(b.node("Level 1 of 3")) == "100");
    CHECK(b.marks(b.node("Not built yet")) == "000");
    CHECK(b.node(std::to_string(b.town->money()) + " / 30"));
    b.key(SDL_SCANCODE_RIGHT);
    UiNode* loft = b.ui().focused();
    b.key(SDL_SCANCODE_RETURN); // not enough
    CHECK(b.town->level("net_loft") == 0);
    CHECK(b.changed == 0);
    b.give("tools", 1);
    b.frame();
    const i64 money = b.town->money();
    SUBCASE("keyboard") { b.key(SDL_SCANCODE_RETURN); }
    SUBCASE("pad") { b.button(kA); }
    SUBCASE("mouse") { b.click(loft); }
    CHECK(b.town->level("net_loft") == 1);
    CHECK(b.town->money() == money - 30);
    CHECK(b.have("bolts") == 0);
    CHECK(b.changed == 1);
    CHECK(b.reads("Net loft is now level 1"));
    CHECK(b.reads("Vest of 50 points, fog pots"));
    CHECK(b.ui().focused() == loft);
    REQUIRE(b.screen.takeNews().size() == 1);

    b.levels(3);
    b.frame();
    CHECK(b.marks(b.node("Level 3 of 3")) == "111");
    CHECK(b.reads("Highest level"));
    CHECK(b.reads("This is the highest level"));
    CHECK_FALSE(b.reads("Level 4"));
}

TEST_CASE("home screen: a level that uses up a drawing asks once") {
    HomeBench b;
    b.levels(2);
    b.rich();
    b.open("Workshops");
    const int drawings = b.have("workshop_drawing");
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.reads("Upgrade Gun bench to level 3?"));
    CHECK(b.reads("This uses up 1 Workshop drawing."));
    CHECK(b.town->level("gun_bench") == 2);
    CHECK(b.ui().find("home_dialog")->screenRect().size == b.size); // dark to the edges
    b.key(SDL_SCANCODE_W); // no page turns behind the question
    CHECK(b.screen.page() == "Workshops");
    SUBCASE("pressing twice keeps it") {
        b.key(SDL_SCANCODE_RETURN);
        CHECK(b.town->level("gun_bench") == 2);
        CHECK(b.node("Upgrade")); // the question is gone, the focus back
        CHECK(b.ui().focused()->text() == "Upgrade");
    }
    SUBCASE("Escape is no") {
        b.key(SDL_SCANCODE_ESCAPE);
        CHECK(b.screen.visible());
        CHECK(b.town->level("gun_bench") == 2);
    }
    SUBCASE("yes") {
        b.key(SDL_SCANCODE_RIGHT);
        b.key(SDL_SCANCODE_RETURN);
        CHECK(b.town->level("gun_bench") == 3);
        CHECK(b.have("workshop_drawing") == drawings - 1);
        CHECK(b.changed == 1);
    }
    CHECK_FALSE(b.reads("This uses up"));
    CHECK(b.ui().focused() != nullptr);
}

TEST_CASE("home screen: ready recipes come first and update after spending the last materials") {
    HomeBench b;
    b.give("bolts", 8);
    b.give("copper_cable", 2);
    b.open("Build");
    CHECK(b.node("1 of 4 ready"));
    REQUIRE(b.list(0).size() == 4);
    CHECK(b.column(b.list(0).front(), 1) == "Can build 28");
    CHECK(b.column(b.list(0)[1], 1) == "Need 1 Wiring");
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.node("0 of 4 ready"));
    CHECK(b.have("halyard_round") == 28);
    CHECK(b.have("bolts") == 0);
    b.key(SDL_SCANCODE_ESCAPE);
    CHECK(b.ui().focused() == b.list(0).front()); // still under the pointer after spending
    b.click(b.ui().find("home_shelf_7"));
    CHECK(b.node("No drawings in storage"));
    CHECK(b.list(0).empty());
    b.button(SDL_GAMEPAD_BUTTON_DPAD_UP);
    b.button(kA);
    CHECK_FALSE(b.list(0).empty());
    CHECK(b.ui().focused() == b.list(0).front());
    b.click(b.ui().find("home_shelf_2")); // five gear choices, one alone in the last row
    REQUIRE(b.list(0).size() == 5);
    b.focus(b.list(0)[3]);
    b.key(SDL_SCANCODE_DOWN);
    CHECK(b.ui().focused() == b.list(0)[4]);
    b.key(SDL_SCANCODE_UP);
    CHECK(b.ui().focused() == b.list(0)[3]);
}

TEST_CASE("home screen: the Winch room offers distinct bell batches") {
    HomeBench b;
    b.levels(3);
    b.give("battery", 3);
    b.give("copper_cable", 4);
    b.open("Build");
    b.click(b.ui().find("home_shelf_3"));
    CHECK_FALSE(b.rowOf(0, "Line gun"));
    CHECK(b.rowOf(0, "Decoy bell"));
    CHECK(b.rowOf(0, "Decoy bell x2"));
    UiNode* trio = b.rowOf(0, "Decoy bell x3");
    REQUIRE(trio);
    b.focus(trio);
    CHECK(b.reads("3 per batch"));
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.have("decoy_bell") == 3);
    CHECK(b.have("battery") == 0);
    CHECK(b.have("copper_cable") == 0);
}

TEST_CASE("home screen: building") {
    HomeBench b;
    b.give("bolts", 14);
    b.give("wiring", 9);
    b.open("Build");
    CHECK(b.reads("Category"));
    CHECK(b.reads("of 4 ready"));
    CHECK_FALSE(b.rowOf(0, "Halyard rifle"));
    UiNode* rounds = b.list(0).front();
    CHECK(HomeBench::nameOf(rounds) == "Pistol rounds");
    CHECK(b.column(rounds, 1) == "Can build 72");
    CHECK(b.reads("24 per batch"));
    CHECK(b.node("Have / Need"));
    CHECK(b.node("14 / 4"));

    SUBCASE("keyboard") {
        b.key(SDL_SCANCODE_RETURN);
        CHECK(b.ui().focused() == b.ui().find("home_build"));
        b.key(SDL_SCANCODE_RIGHT);
        CHECK(b.node("14 / 8"));
        CHECK(b.node("9 / 2"));
        CHECK(b.node("Build 48"));
        b.key(SDL_SCANCODE_RETURN);
    }
    SUBCASE("mouse") {
        b.click(rounds);
        b.click("+10");
        CHECK(b.node("Build 72"));
        CHECK(b.reads("Needs 2 more Bolts")); // for a fourth
        b.click("-1");
        b.click("Build 48");
    }
    SUBCASE("pad") {
        b.button(SDL_GAMEPAD_BUTTON_NORTH);
        CHECK(b.node("Build 72"));
        b.button(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        b.button(kA);
    }
    CHECK(b.have("bodkin_round") == 48);
    CHECK(b.have("bolts") == 6);
    CHECK(b.have("wiring") == 7);
    CHECK(b.changed == 1);
    CHECK(b.reads("Built Pistol rounds x48"));

    b.key(SDL_SCANCODE_ESCAPE);
    if (b.screen.visible()) CHECK(b.ui().focused() == rounds); // a step back; with the mouse there is none
    else b.open("Build");

    // Locked: why, by level and by drawing.
    b.click(b.ui().find("home_shelf_1"));
    b.focus(b.rowOf(0, "Halyard rifle"));
    CHECK(b.column(b.ui().focused(), 1) == "Needs level 2");
    CHECK(b.reads("Needs Gun bench level 2"));
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.changed == 1);
    // A gun part is one tile, whatever its tier.
    b.click(b.ui().find("home_shelf_4"));
    CHECK(b.rowOf(0, "Long barrel 2, rifles") == nullptr);
    b.focus(b.rowOf(0, "Long barrel 1, rifles"));
    CHECK(b.column(b.ui().focused(), 1) == "Need 3 Shell plate");
    b.ui().find("home_tier_2")->click();
    b.frame();
    CHECK(b.rowOf(0, "Long barrel 1, rifles") == nullptr);
    CHECK(b.column(b.rowOf(0, "Long barrel 2, rifles"), 1) == "Level 2 + drawing");
    b.ui().find("home_tier_3")->click();
    b.frame();
    CHECK(b.column(b.rowOf(0, "Long barrel 3, rifles"), 1) == "Level 3 + drawing");
    CHECK(b.reads("Needs a Weapon drawing to learn it from\nNeeds Gun bench level 3"));
    b.focus(b.rowOf(0, "Muffled barrel 1, rifles"));
    b.focus(b.rowOf(0, "Long barrel 3, rifles")); // it stays as you left it
    b.click(b.ui().find("home_shelf_5"));
    b.focus(b.rowOf(0, "Heavy rounds, Halyard"));
    CHECK_FALSE(b.ui().find("home_tier_1")->parent()->visible());
    CHECK(b.reads("Needs a Beam emitter to learn it from"));
}

TEST_CASE("home screen: the crafting detail includes upgraded guns without making them spendable") {
    HomeBench b;
    b.home->giveBack({.item = "halyard", .count = 1, .level = kMostLevel});
    b.open("Build");
    b.click(b.ui().find("home_shelf_1"));
    b.focus(b.rowOf(0, "Halyard rifle"));
    CHECK(b.reads("In storage: 1"));
    CHECK(b.have("halyard") == 0);
}

TEST_CASE("home screen: a gun that was lost says at what level it comes back") {
    HomeBench b;
    b.rich();
    b.town->gunLost("scupper", 3);
    b.open("Build");
    b.click(b.ui().find("home_shelf_1"));
    b.focus(b.rowOf(0, "Bodkin pistol"));
    CHECK_FALSE(b.reads("back at level"));
    b.focus(b.rowOf(0, "Scupper shotgun"));
    CHECK(b.node("Comes back at level III"));
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_RIGHT);
    CHECK(b.node("The first comes back at level III"));
    b.key(SDL_SCANCODE_LEFT);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.reads("Scupper shotgun III is rebuilt, at the level it had"));
    CHECK_FALSE(b.reads("back at level"));
}

TEST_CASE("home screen: a full storage refuses what was built") {
    HomeBench b;
    b.give("bolts", 10); // more than it takes, so its slot stays
    b.give("wiring", 5);
    b.items.rules.storageSlots = 2;
    b.home->fit();
    b.open("Build");
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.reads("There is no room for it in your storage"));
    CHECK(b.have("bolts") == 10);
    CHECK(b.changed == 0);
}

TEST_CASE("home screen: studying a drawing") {
    HomeBench b;
    b.give("weapon_drawing", 2);
    b.open("Build");
    b.click(b.ui().find("home_shelf_7"));
    CHECK(b.reads("Drawings you own"));
    UiNode* drawing = b.list(0).front();
    CHECK(HomeBench::nameOf(drawing) == "Weapon drawing");
    b.click(drawing);
    const auto could = b.town->teaches("weapon_drawing");
    CHECK(b.list(1).size() == could.size());
    const std::string second = could[1]->id, name = b.items.find(could[1]->makes.item)->name;

    SUBCASE("mouse") {
        b.click(b.rowOf(1, name));
        CHECK(b.reads("Learn to build " + name + "?"));
        CHECK(b.reads("You have 2."));
        CHECK(b.have("weapon_drawing") == 2);
        b.click("Learn it");
    }
    SUBCASE("keyboard") {
        CHECK(b.ui().focused() == b.list(1).front()); // the click went on to the choices
        b.key(SDL_SCANCODE_LEFT);
        CHECK(b.ui().focused() == drawing);
        b.key(SDL_SCANCODE_RETURN);
        b.key(SDL_SCANCODE_DOWN);
        b.key(SDL_SCANCODE_RETURN);
        CHECK(b.focusName() == "Keep the drawing");
        b.key(SDL_SCANCODE_RETURN);
        CHECK(b.have("weapon_drawing") == 2);
        CHECK(b.focusName() == name);
        b.key(SDL_SCANCODE_RETURN);
        b.key(SDL_SCANCODE_RIGHT);
        b.key(SDL_SCANCODE_RETURN);
    }
    SUBCASE("pad") {
        b.button(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        b.button(kA);
        b.button(kB);
        CHECK(b.screen.visible());
        CHECK(b.have("weapon_drawing") == 2);
        b.button(kA);
        b.button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
        b.button(kA);
    }
    CHECK(b.town->knows(*b.data.recipe(second)));
    CHECK(b.have("weapon_drawing") == 1);
    CHECK(b.changed == 1);
    CHECK(b.reads("Learned to build: " + name));
    CHECK(b.rowOf(1, name) == nullptr);
    CHECK(b.ui().focused() == b.list(1)[1]); // the next one
    CHECK(b.screen.takeNews().at(0).something());

    // The last drawing goes: the focus to what stands there now.
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_RIGHT);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.have("weapon_drawing") == 0);
    CHECK_FALSE(b.reads("Drawings you own"));
    CHECK(b.focusName() == "Pistol rounds");
    b.focusIsSeen();
}

TEST_CASE("home screen: a drawing that teaches by chance") {
    HomeBench b;
    b.data.rules.chooseFromDrawing = false;
    b.give("weapon_drawing", 1);
    b.open("Build");
    b.click(b.ui().find("home_shelf_7"));
    CHECK(b.reads("It teaches one of these, by chance"));
    CHECK(b.list(1).empty());
    const size_t could = b.town->teaches("weapon_drawing").size();
    SUBCASE("keyboard") {
        b.key(SDL_SCANCODE_RETURN);
        CHECK(b.focusName() == "Study it");
        b.key(SDL_SCANCODE_RETURN);
        CHECK(b.reads("Study the Weapon drawing?"));
        b.key(SDL_SCANCODE_RIGHT);
        b.key(SDL_SCANCODE_RETURN);
    }
    SUBCASE("mouse") {
        b.click(b.ui().find("home_study"));
        b.click(b.ui().find("home_yes"));
    }
    CHECK(b.town->teaches("weapon_drawing").size() == could - 1);
    CHECK(b.have("weapon_drawing") == 0);
    CHECK(b.reads("Learned to build: "));
    CHECK(b.focusName() == "Pistol rounds");
}

TEST_CASE("home screen: long lists keep the focus in view") {
    HomeBench b;
    b.size = {1280, 720};
    b.rich();
    b.open("Build");
    b.focusIsSeen();
    b.key(SDL_SCANCODE_LEFT);
    CHECK(b.ui().focused() == b.ui().find("home_shelf_0"));
    b.button(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    b.button(kA);
    const size_t n = b.list(0).size();
    REQUIRE(n == 12); // guns only, in two columns
    b.key(SDL_SCANCODE_RIGHT);
    CHECK(b.ui().focused() == b.list(0)[1]);
    for (size_t i = 1; i + 2 < n; i += 2) {
        b.key(SDL_SCANCODE_DOWN);
        CHECK(b.ui().focused() == b.list(0)[i + 2]);
        b.focusIsSeen();
    }
    for (size_t i = n - 1; i >= 2; i -= 2) {
        b.key(SDL_SCANCODE_UP);
        CHECK(b.ui().focused() == b.list(0)[i - 2]);
        b.focusIsSeen();
    }
    b.key(SDL_SCANCODE_LEFT);
    CHECK(b.ui().focused() == b.list(0).front());

    // The wheel scrolls for the mouse, and leaves the focus alone.
    UiNode* first = b.ui().focused();
    b.mouse(b.list(0)[3]->screenRect().center());
    for (int i = 0; i < 60; ++i) {
        b.in.onMouseWheel(-1.0f);
        b.frame();
    }
    CHECK(b.ui().focused() == first);
    UiNode* last = b.list(0).back();
    b.click(last);
    CHECK(b.reads(HomeBench::nameOf(last)));

    // Everything sold from the end on: each time the one that is last then.
    b.open("Trade");
    b.click("Sell");
    b.focus(b.list(kOurs).back());
    while (b.list(kOurs).size() > 1) {
        const size_t before = b.list(kOurs).size();
        const std::string name = HomeBench::nameOf(b.list(kOurs).back());
        CAPTURE(name);
        b.key(SDL_SCANCODE_F);
        b.key(SDL_SCANCODE_E);
        REQUIRE(b.list(kOurs).size() == before - 1);
        CHECK(b.ui().focused() == b.list(kOurs).back());
        b.focusIsSeen();
    }
}

TEST_CASE("home screen: the lists follow what happens elsewhere") {
    HomeBench b;
    b.give("battery", 2);
    b.give("power_cell", 2);
    b.open();
    b.click("Sell");
    b.focus(b.rowOf(kOurs, "Power cell"));
    b.key(SDL_SCANCODE_F);
    // Something new above it: the focus stays with the power cells.
    b.give("camera_glass", 1);
    b.frame();
    CHECK(b.focusName() == "Power cell");
    CHECK(b.reads("Sell for "));
    CHECK(b.holdings->take("power_cell", 2)); // from under the table, too
    b.frame();
    CHECK(b.screen.trade().counter().empty());
    CHECK(b.focusName() == "Battery");
    b.town->raidOver();
    b.frame();
    CHECK(b.reads("1 raid behind you"));
    CHECK(b.ui().focused() != nullptr);
}

TEST_CASE("home screen: nodes stay while nothing changes") {
    HomeBench b;
    b.rich();
    for (const char* page : {"Trade", "Contracts", "Workshops", "Build"}) {
        b.open(page);
        std::vector<u32> before, after;
        b.visit([&](UiNode& n) { before.push_back(n.handle()); });
        for (int i = 0; i < 5; ++i) b.frame();
        b.visit([&](UiNode& n) { after.push_back(n.handle()); });
        CHECK(before == after);
    }
}

TEST_CASE("home screen: a page from outside comes first") {
    HomeBench b(false);
    int shown = 0, hidden = 0, updates = 0, clicks = 0, back = 0;
    bool takesG = false;
    b.screen.addPage({"Storage",
                      [&](UiNode& parent) {
                          UiButton& n = parent.add<UiButton>("Sort it");
                          n.onClick([&] { ++clicks; });
                          n.onBack([&] { return ++back == 1; });
                      },
                      [&](bool on) { ++(on ? shown : hidden); },
                      [&](Input& in, float) {
                          ++updates;
                          if (takesG) in.consumePress(SDL_SCANCODE_G);
                      }});
    b.finish();
    b.open();
    CHECK(b.screen.page() == "Storage");
    CHECK(shown == 1);
    CHECK(updates > 0);
    CHECK(b.focusName() == "Sort it");
    b.key(SDL_SCANCODE_RETURN);
    CHECK(clicks == 1);
    takesG = true;
    b.key(SDL_SCANCODE_G);
    CHECK(b.focusName() == "Sort it");
    b.key(SDL_SCANCODE_ESCAPE); // its own step back first
    CHECK(b.screen.visible());
    b.key(SDL_SCANCODE_W);
    CHECK(b.screen.page() == "Trade");
    CHECK(hidden == 1);
    const int before = updates;
    b.frame();
    CHECK(updates == before);
    b.key(SDL_SCANCODE_Q);
    CHECK(shown == 2);
    b.key(SDL_SCANCODE_ESCAPE);
    CHECK_FALSE(b.screen.visible());
    CHECK(hidden == 2);
}

TEST_CASE("home screen: lines go away, and news from before it opened is shown") {
    HomeBench b;
    b.town->news.push_back({TownNews::Type::Morale, "Town morale is now \"Steady\""});
    b.open();
    CHECK(b.reads("Town morale is now \"Steady\""));
    CHECK(b.screen.takeNews().size() == 1);
    b.screen.say("Saved");
    b.frame();
    CHECK(b.reads("Saved"));
    for (int i = 0; i < 320; ++i) b.frame();
    CHECK_FALSE(b.reads("Saved"));
}

TEST_CASE("home screen: everything fits at every size") {
    // 0: poor. 1: rich, one level below the top. 2: rich, all levels, everything learned.
    int state = 0;
    SUBCASE("poor") { state = 0; }
    SUBCASE("rich") { state = 1; }
    SUBCASE("all done") { state = 2; }
    for (const vec2 size : kSizes) {
        HomeBench b(false);
        b.size = size;
        b.screen.addPage({"Storage", [](UiNode& p) { p.add<UiButton>("Sort it"); }, {}, {}});
        b.finish();
        if (state == 0) {
            b.town->earn(-b.town->money());
            for (const auto& d : b.items.items) b.give(d.id, 1);
        } else {
            b.rich();
            b.levels(state + 1);
        }
        if (state == 2) {
            Json j = b.town->save();
            for (const Recipe& r : b.data.recipes) j["learned"].push_back(r.id);
            j["raids"] = 1234;
            j["morale"] = 50;
            j["money"] = 1'000'000'000;
            REQUIRE(b.town->load(j));
        }
        for (const Recipe& r : b.data.recipes) b.town->gunLost(r.makes.item, 4);
        // Every trader and thing, and every contract, three at a time.
        b.open("Trade");
        for (size_t t = 0; t < b.data.traders.size(); ++t) {
            for (UiNode* r : b.rows()) {
                b.focus(r);
                b.fits();
                b.key(SDL_SCANCODE_F);
                b.key(SDL_SCANCODE_RETURN); // one too many, for the reason
                b.fits();
            }
            b.key(SDL_SCANCODE_X);
        }
        b.open("Contracts");
        for (size_t i = 0; i < b.data.contracts.size(); ++i) {
            std::vector<std::string> ids;
            for (size_t k = 0; k < 3; ++k) ids.push_back(b.data.contracts[(i + k) % b.data.contracts.size()].id);
            b.contracts(ids);
            b.frame();
            b.fits();
        }
        std::vector<std::string> all;
        for (const Contract& c : b.data.contracts) all.push_back(c.id);
        b.contracts(all);
        b.frame();
        b.fits();
        for (int i = 0; i < 4; ++i) b.key(SDL_SCANCODE_DOWN), b.focusIsSeen();
        b.open("Workshops");
        b.fits();
        b.open("Build");
        for (int i = 0; i < 8; ++i) {
            b.click(b.ui().find("home_shelf_" + std::to_string(i)));
            REQUIRE_FALSE(b.list(0).empty());
            for (UiNode* r : b.list(0)) {
                b.focus(r);
                b.fits();
                b.key(SDL_SCANCODE_F);
                b.fits();
            }
        }
        b.focus(b.list(0).front());
        b.key(SDL_SCANCODE_RETURN);
        b.key(SDL_SCANCODE_RETURN); // the question about the drawing, where there is one
        b.fits();
        b.button(SDL_GAMEPAD_BUTTON_LEFT_STICK); // the pad's hints
        b.fits();
        b.data.rules.chooseFromDrawing = false;
        b.frame();
        b.fits();
    }
}

TEST_CASE("home screen: a drawing that only the workshops need says so") {
    HomeBench b;
    b.give("workshop_drawing", 1);
    b.open("Build");
    b.click(b.ui().find("home_shelf_7"));
    CHECK(b.column(b.list(0).front(), 1) == "For workshop upgrades");
    CHECK(b.reads("the higher levels of the workshops need it"));
    b.levels(3);
    b.frame();
    CHECK(b.column(b.list(0).front(), 1) == "Nothing to learn");
}

TEST_CASE("home screen: town section buttons stay put when switching pages") {
    for (const vec2 size : {vec2(1024, 768), vec2(1920, 1080), vec2(3440, 1440)}) {
        CAPTURE(size.x);
        HomeBench b(false);
        b.size = size;
        b.screen.addPage({"Storage", [](UiNode&) {}, nullptr, nullptr});
        b.screen.addPage({"Skills", [](UiNode&) {}, nullptr, nullptr});
        HomeScreen::Actions a;
        a.back = [] {};
        b.screen.build(b.scene, *b.town, a);
        b.open("Trade");
        for (const char* name : {"Gear", "Market", "Workshop", "Progress"}) {
            CAPTURE(name);
            REQUIRE(b.node(name));
            const auto before = b.node(name)->screenRect();
            for (const char* page : {"Storage", "Workshops", "Skills", "Trade"}) {
                CAPTURE(page);
                b.open(page);
                REQUIRE(b.screen.page() == page);
                REQUIRE(b.node(name));
                const auto after = b.node(name)->screenRect();
                CHECK(after.pos == before.pos);
                CHECK(after.size == before.size);
            }
        }
    }
}

TEST_CASE("home screen: beside the town, Esc shuts it and M leads to the main menu") {
    HomeBench b(false);
    int back = 0;
    HomeScreen::Actions a;
    a.closed = [&] { ++b.closed; };
    a.back = [&] { ++back; };
    b.screen.build(b.scene, *b.town, a);
    b.open("Trade");
    b.key(SDL_SCANCODE_ESCAPE);
    CHECK(!b.screen.visible());
    CHECK(back == 1);
    CHECK(b.closed == 0);
    b.open("Trade");
    b.click(b.ui().find("home_walk"));
    CHECK_FALSE(b.screen.visible());
    CHECK(back == 2);
    CHECK(b.closed == 0);
    b.open("Trade");
    b.button(kB);
    CHECK_FALSE(b.screen.visible());
    CHECK(back == 3);
    b.open("Trade");
    b.key(SDL_SCANCODE_M);
    CHECK(b.closed == 1);
    CHECK(back == 3);
}

TEST_CASE("home screen: beside the town, the place is seen at every size and the pages stay on the screen") {
    for (const vec2 size : {vec2(1024, 768), vec2(1280, 720), vec2(1600, 900), vec2(1920, 1080), vec2(2560, 1080)}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        HomeBench b(false);
        b.size = size;
        HomeScreen::Actions a;
        a.back = [] {};
        b.screen.build(b.scene, *b.town, a);
        for (const char* page : {"Trade", "Contracts", "Workshops", "Build"}) {
            CAPTURE(page);
            b.open(page);
            CHECK(b.screen.free() >= 0.0f);
            CHECK(b.screen.free() < 0.6f);
            if (size.x / size.y > 1.7f) CHECK(b.screen.free() > 0.15f);
            const UiNode* walk = b.ui().root().find("home_walk");
            REQUIRE(walk);
            CHECK(walk->clipRect().size.x == doctest::Approx(walk->screenRect().size.x));
            const UiNode* out = b.ui().root().find("home_out");
            REQUIRE(out);
            CHECK(out->clipRect().size.x > 20.0f);
        }
    }
}

TEST_CASE("home screen: a place turns the page to its trader or workshop") {
    HomeBench b;
    CHECK(b.screen.has("Trade"));
    CHECK(!b.screen.has("Looks"));
    b.open("Trade");
    for (const Trader& t : b.data.traders) {
        b.screen.turnTo(t.id);
        b.frame();
        CHECK(b.screen.about() == t.id);
    }
    b.open("Workshops");
    for (const Workshop& w : b.data.workshops) {
        b.screen.turnTo(w.id);
        b.frame();
        b.frame();
        CHECK(b.screen.about() == w.id);
    }
}
