// The map: what is printed has to be where the game has it, your marks have to stay where you made them, and the page
// has to do what its keys say.
#include "ChartPage.h"
#include "FlatsLand.h"
#include "RaidSea.h"
#include "RaidSave.h"
#include <Standard.h>
#include <doctest/doctest.h>

using namespace wl;

namespace {
std::shared_ptr<const ChartSheet> flats() {
    assets::setRoot(WL_DATA_DIR "/..");
    std::string why;
    const auto sheet = ChartSheet::load("flats", &why);
    REQUIRE_MESSAGE(sheet, why);
    return sheet;
}

// The page as in a raid, with a mouse and a pad.
struct Hand {
    Scene scene;
    Input in;
    ChartNotes notes;
    ChartPage page;
    RaidRules rules;
    RealTide tide{rules, Difficulty::Fair};
    ChartState s;
    int closed = 0, changed = 0;
    vec2 size{1920.0f, 1080.0f};

    Hand() {
        UiTheme t = scene.ui().theme();
        t.font = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-Medium.ttf");
        t.bold = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-SemiBold.ttf");
        REQUIRE(t.font);
        scene.ui().setTheme(t);
        page.build(scene, notes, [this] { ++closed; }, [this] { ++changed; });
        page.show(flats());
        s.raid = true;
        s.length = static_cast<double>(rules.timesFor(Difficulty::Fair).length);
        s.seconds = 300.0;
        s.tide = &tide;
        s.you = {0.0f, -300.0f};
        s.ways.push_back({.name = "Skip A", .status = "Closes in 15:00", .kind = ExitKind::Skip, .at = {-102.4f, -252.0f}, .from = 240.0, .to = 1200.0, .open = true});
        s.sites.push_back({"Pumphouse Nine", 0.0f});
        frame(3);
        page.open(true);
        frame(3);
    }
    void frame(int n = 1) {
        for (int i = 0; i < n; ++i) {
            scene.ui().update(in, size, 1.0f / 60.0f);
            page.update(in, s, 1.0f / 60.0f);
            UiDrawList list;
            scene.ui().draw(list, size); // nothing in it may trip over a page without pictures
            in.beginFrame();
        }
    }
    void to(vec2 p) {
        in.onMouseMove(p, p - in.mousePosition());
        frame();
    }
    void click(MouseButton b) {
        in.onMouseButton(b, true);
        frame();
        in.onMouseButton(b, false);
        frame();
    }
    void key(Key k) {
        in.onKey(k, true);
        frame();
        in.onKey(k, false);
        frame();
    }
    vec2 pixel(vec2 world) { return page.view().toScreen(flats()->toSheet({world.x, 0.0f, world.y})); }
};
} // namespace

TEST_CASE("chart: the printed heights are those of the ground") {
    const auto sheet = flats();
    const auto land = FlatsLand::load();
    int far = 0, all = 0;
    float worst = 0.0f;
    for (float x = -444.0f; x <= 444.0f; x += 8.0f)
        for (float z = -444.0f; z <= 444.0f; z += 8.0f) {
            bool built = false; // a site's own floors are boxes, not terrain
            for (const SiteFile& f : land->files())
                if (!f.land() && x > f.bounds.min.x - 4.0f && x < f.bounds.max.x + 4.0f && z > f.bounds.min.y - 4.0f && z < f.bounds.max.y + 4.0f) built = true;
            const float h = land->height(x, z);
            if (built || h < sheet->low || h > sheet->high) continue;
            const float d = std::abs(sheet->height({x, z}) - h);
            worst = std::max(worst, d);
            ++all;
            if (d > 0.35f) ++far;
        }
    REQUIRE(all > 5000);
    // More than this: the ground has changed since tools/map/chart.py printed the sheet. Run it again.
    CHECK_MESSAGE(far < all / 50, far, " of ", all, " points are off, the worst by ", worst, " m: run tools/map/chart.py");
}

TEST_CASE("chart: every site, way out and square is where the game has it") {
    const auto sheet = flats();
    const auto land = FlatsLand::load();
    for (const ExitPlace& e : land->map().exits) CHECK(sheet->onGround(sheet->toSheet(e.at)));
    for (const SiteFile& f : land->files())
        if (!f.land()) CHECK_MESSAGE(std::abs(sheet->height({f.at.x, f.at.z}) - f.at.y) < 2.2f, f.name);
    CHECK(sheet->names.size() == 7); // printed, for the slips to keep clear of
    for (const UiRect& r : sheet->names) CHECK(sheet->ground.contains(r.center()));
    CHECK(sheet->squareOf({-449.0f, -449.0f}) == "A1");
    CHECK(sheet->squareOf({0.0f, 0.0f}) == "E5");
    CHECK(sheet->squareOf({449.0f, 449.0f}) == "I9");
    CHECK(sheet->squareOf({460.0f, 0.0f}) == "");
    const vec2 there(123.0f, -87.0f), back = sheet->toWorld(sheet->toSheet({there.x, 5.0f, there.y}));
    CHECK(glm::length(back - there) < 0.01f);
    CHECK(wayText({0.0f, 0.0f}, {0.0f, -240.0f}) == "240 m N"); // the bank is north
    CHECK(wayText({0.0f, 0.0f}, {-100.0f, 100.0f}) == "141 m SW");
    std::string why;
    CHECK_FALSE(ChartSheet::load("nowhere", &why));
    CHECK_FALSE(why.empty());
    CHECK(greyLand()->chart().empty());
}

TEST_CASE("chart: marks") {
    ChartNotes n;
    CHECK(n.save().is_null());
    CHECK(n.add(Sign::Ring, {10.0f, 20.0f}));
    CHECK(n.add(Sign::Course, {30.0f, 40.0f}));
    CHECK(n.add(Sign::Course, {-50.0f, 60.3f}));
    CHECK(n.marks().size() == 2); // there is one course
    REQUIRE(n.course());
    CHECK(n.course()->x == -50.0f);
    CHECK(n.nearest({12.0f, 20.0f}, 5.0f) == 0);
    CHECK(n.nearest({12.0f, 20.0f}, 1.0f) == -1);
    CHECK(n.walk(3, {0.0f, 0.0f}));
    CHECK_FALSE(n.walk(3, {1.0f, 0.0f}));
    CHECK(n.walk(3, {7.0f, 0.0f}));

    ChartNotes back;
    back.load(Json::parse(n.save().dump()));
    CHECK(back.marks() == n.marks());
    CHECK(back.trail() == n.trail());
    CHECK_FALSE(back.walk(3, {8.0f, 0.0f})); // the same raid goes on
    CHECK(back.walk(4, {8.0f, 0.0f}));       // the next one starts anew
    CHECK(back.trail().size() == 1);
    CHECK(back.marks().size() == 2);

    // What is damaged is left out.
    back.load(Json::parse(R"({"marks":[["ring",10,20],["nothing",1,2],["ring","a",2],7,["cross",1e30,2],["cross",5,5]],"trail":[1,2,"x",4,5],"raid":"no"})"));
    CHECK(back.marks().size() == 2);
    CHECK(back.trail().size() == 1);
    back.load(Json("nonsense"));
    CHECK(back.marks().empty());

    ChartNotes full;
    for (size_t i = 0; i < ChartNotes::kMost; ++i) CHECK(full.add(Sign::Cross, {static_cast<float>(i), 0.0f}));
    CHECK_FALSE(full.add(Sign::Cross, {99.0f, 0.0f}));
    CHECK(full.add(Sign::Course, {99.0f, 0.0f})); // where you go always has room
    ChartNotes same;
    same.load(full.save());
    CHECK(same.marks().size() == full.marks().size());
    for (int i = 0; i < 5000; ++i) full.walk(1, {static_cast<float>(i) * 7.0f, 0.0f});
    CHECK(full.trail().size() <= ChartNotes::kTrail);
    CHECK(full.trail().back().x == 4999.0f * 7.0f);
}

TEST_CASE("chart: they are kept in the save, and older saves have none") {
    RaidProfile p;
    CHECK_FALSE(p.toJson().contains("chart"));
    ChartNotes n;
    n.add(Sign::Danger, {1.0f, 2.0f});
    p.chart = Json{{"flats", n.save()}};
    RaidProfile q;
    REQUIRE(RaidProfile::fromJson(p.toJson(), q));
    CHECK(q.chart == p.chart);
    q.callOff(); // a raid that never was takes no marks along
    CHECK(q.chart == p.chart);
    Json old = p.toJson();
    old.erase("chart");
    REQUIRE(RaidProfile::fromJson(old, q));
    CHECK(q.chart.is_null());
}

TEST_CASE("chart: how it is held") {
    ChartView v;
    const UiRect window{{100.0f, 50.0f}, {1200.0f, 900.0f}};
    v.fit({4096.0f, 3072.0f}, window);
    CHECK(v.sheet().size.x == doctest::Approx(1200.0f));
    const vec2 p(400.0f, 700.0f), under = v.toSheet(p);
    v.zoomAt(p, 2.0f);
    CHECK(glm::length(v.toSheet(p) - under) < 0.5f); // what is under the hand stays there
    v.pan({5000.0f, 5000.0f});
    CHECK(v.sheet().pos.x == doctest::Approx(100.0f)); // and never leaves the window
    CHECK(v.sheet().pos.y == doctest::Approx(50.0f));
    v.zoomAt(p, 100.0f);
    CHECK(v.zoom() == ChartView::kClosest);
    v.zoomAt(p, 0.001f);
    CHECK(v.zoom() == 1.0f);
    CHECK(v.sheet().center().x == doctest::Approx(window.center().x));
}

TEST_CASE("chart: the mouse makes and rubs out marks, moves the sheet and turns the tide") {
    Hand h;
    const vec2 a(50.0f, -100.0f), b(-150.0f, 200.0f);
    h.to(h.pixel(a));
    h.click(MouseButton::Left);
    REQUIRE(h.notes.marks().size() == 1);
    CHECK(h.notes.marks()[0].sign == Sign::Ring);
    CHECK(glm::length(h.notes.marks()[0].at - a) < 2.0f);
    CHECK(h.changed == 1);
    h.key(SDL_SCANCODE_3);
    h.to(h.pixel(b));
    h.click(MouseButton::Left);
    REQUIRE(h.notes.marks().size() == 2);
    CHECK(h.notes.marks()[1].sign == Sign::Danger);
    h.click(MouseButton::Right); // on it: rubs it out
    CHECK(h.notes.marks().size() == 1);
    h.click(MouseButton::Right); // on nothing: the course
    REQUIRE(h.notes.course());
    CHECK(glm::length(*h.notes.course() - b) < 2.0f);

    // A drag moves the sheet and makes no mark.
    h.in.onMouseWheel(4.0f);
    h.frame(60);
    CHECK(h.page.view().zoom() > 1.5f);
    const vec2 before = h.page.view().toSheet({600.0f, 500.0f});
    h.in.onMouseButton(MouseButton::Left, true);
    h.frame();
    h.to(h.in.mousePosition() + vec2(-120.0f, -60.0f));
    h.in.onMouseButton(MouseButton::Left, false);
    h.frame();
    CHECK(glm::length(h.page.view().toSheet({600.0f, 500.0f}) - before) > 40.0f);
    CHECK(h.notes.marks().size() == 2);

    // The tide ahead, as long as it is held; never what has been.
    const UiRect line = h.page.timeline();
    h.to(line.center());
    h.in.onMouseButton(MouseButton::Left, true);
    h.frame();
    REQUIRE(h.page.previewed());
    CHECK(*h.page.previewed() == doctest::Approx(0.5 * h.s.length).epsilon(0.01));
    h.to({line.pos.x + 2.0f, line.center().y});
    CHECK(*h.page.previewed() == h.s.seconds);
    h.in.onMouseButton(MouseButton::Left, false);
    h.frame();
    CHECK_FALSE(h.page.previewed());

    CHECK(h.closed == 0);
    h.key(SDL_SCANCODE_ESCAPE);
    CHECK(h.closed == 1);
    CHECK_FALSE(h.page.visible());
}

TEST_CASE("chart: with a pad") {
    Hand h;
    h.in.onGamepadAdded(1);
    const auto press = [&](GamepadButton b) {
        h.in.onGamepadButton(1, b, true);
        h.frame();
        h.in.onGamepadButton(1, b, false);
        h.frame();
    };
    press(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER); // the next sign
    press(SDL_GAMEPAD_BUTTON_SOUTH);          // where you are
    REQUIRE(h.notes.marks().size() == 1);
    CHECK(h.notes.marks()[0].sign == Sign::Cross);
    CHECK(glm::length(h.notes.marks()[0].at - h.s.you) < 2.0f);
    h.in.onGamepadAxis(1, SDL_GAMEPAD_AXIS_LEFTX, 1.0f);
    h.frame(12);
    h.in.onGamepadAxis(1, SDL_GAMEPAD_AXIS_LEFTX, 0.0f);
    press(SDL_GAMEPAD_BUTTON_NORTH);
    REQUIRE(h.notes.course());
    CHECK(h.notes.course()->x > h.s.you.x + 30.0f);
    press(SDL_GAMEPAD_BUTTON_WEST);
    CHECK_FALSE(h.notes.course());
    CHECK(h.notes.marks().size() == 1);
    h.in.onGamepadAxis(1, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1.0f);
    h.frame(30);
    CHECK(h.page.view().zoom() > 1.3f);
    h.in.onGamepadAxis(1, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.0f);
    h.in.onGamepadButton(1, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true);
    h.frame(30);
    REQUIRE(h.page.previewed());
    CHECK(*h.page.previewed() > h.s.seconds + 60.0);
    h.in.onGamepadButton(1, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, false);
    press(SDL_GAMEPAD_BUTTON_EAST);
    CHECK(h.closed == 1);
}
