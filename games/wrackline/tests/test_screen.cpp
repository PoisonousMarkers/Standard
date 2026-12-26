// The graphics settings, their page, what the screen effects do to the picture, and the benchmark's sums.
#include "FlatsBench.h"
#include "GraphicsBench.h"
#include "GraphicsPage.h"
#include "ScreenFx.h"
#include <cstring>
#include <doctest/doctest.h>

using namespace wl;

namespace {

constexpr quat kAhead{1.0f, 0.0f, 0.0f, 0.0f};

// Every number of the picture that an effect may touch.
std::vector<float> all(const PostProcess& p) {
    return {p.exposure, p.contrast, p.saturation, p.sharpen, p.bloomIntensity, p.bloomRadius, p.lensDirt, p.lensHalo, p.filmGrain, p.focusBlur, p.focusDistance, p.aperture,
            p.focusBand.start, p.focusBand.protect, p.focusBand.radius,
            p.edgeShade, p.edgeShadeFrom.x, p.edgeShadeFrom.y, p.lensWater, p.lensWobble, p.shock, p.shockAt.x, p.shockAt.y, p.shockAt.z, p.shockRadius, p.radialBlur,
            p.vignette, p.temperature, p.tint, p.gain.x, p.gain.y, p.gain.z, p.lift.x, p.highlightTint.x, p.shadowTint.x};
}
PostProcess yard() { // much like the game's own
    PostProcess p;
    p.exposure = 1.05f, p.bloomIntensity = 0.08f, p.contrast = 1.03f, p.saturation = 0.94f;
    p.vignette = p.filmGrain = p.chromaticAberration = 0.0f;
    return p;
}
struct Picture_ {
    ScreenFx fx;
    PostProcess p = yard();
    ScreenState s;
    Picture_(GraphicsSettings g = {}) { fx.setGraphics(g); }
    void run(float seconds, float dt = 1.0f / 60.0f, bool written = false) { // written: Weather writes everything afresh each frame
        for (int i = 0, n = static_cast<int>(std::lround(seconds / dt)); i < n; ++i) {
            if (written) p = yard();
            fx.apply(p, kAhead, s, dt);
        }
    }
};
const FxEvent kHit{.type = Fx::PlayerHit, .position = {5.0f, 0.0f, 0.0f}, .strength = 25.0f};
const FxEvent kShell{.type = Fx::Shell, .position = {0.0f, 0.0f, -4.0f}};

} // namespace

TEST_CASE("screen: every effect goes back to exactly the look before") {
    for (const bool written : {false, true}) {
        CAPTURE(written);
        Picture_ quiet, a;
        quiet.run(0.1f, 1.0f / 60.0f, written);
        a.run(0.1f, 1.0f / 60.0f, written);
        a.fx.play(kHit, {});
        a.fx.play(kShell, {});
        a.s.health = 0.05f, a.s.underWater = 1.0f, a.s.aim = 1.0f;
        a.run(1.0f, 1.0f / 60.0f, written);
        CHECK(all(a.p) != all(quiet.p));
        a.s.alive = false;
        a.run(3.0f, 1.0f / 60.0f, written);
        CHECK(a.p.saturation < 0.1f);
        a.s = {};
        a.run(8.0f, 1.0f / 60.0f, written);
        PostProcess end = a.p, before = quiet.p;
        end.shockAt = before.shockAt; // where the last blast was is of no use without one
        CHECK(all(end) == all(before));
    }
}

TEST_CASE("screen: nothing happens behind a menu, and it goes on after") {
    Picture_ quiet, a;
    quiet.run(0.1f);
    a.s.health = 0.05f;
    a.run(3.0f);
    const std::vector<float> low = all(a.p);
    a.s.playing = false;
    a.run(1.0f);
    CHECK(all(a.p) == all(quiet.p));
    a.s.playing = true;
    a.fx.apply(a.p, kAhead, a.s, 0.0f);
    CHECK(all(a.p) == low);
}

TEST_CASE("screen: the switch turns all of it off, but not the lens") {
    GraphicsSettings g;
    g.screenEffects = false;
    Picture_ quiet, a(g);
    quiet.run(0.1f);
    a.fx.play(kHit, {});
    a.s.health = 0.05f, a.s.underWater = 1.0f;
    a.run(0.1f);
    CHECK(all(a.p) == all(quiet.p));
}

TEST_CASE("screen: the same at any frame rate") {
    for (const float at : {0.1f, 0.2f, 1.0f, 2.0f}) {
        CAPTURE(at);
        Picture_ slow, fast;
        for (Picture_* it : {&slow, &fast}) {
            it->fx.play(kHit, {});
            it->fx.play(kShell, {});
            it->s.health = 0.15f, it->s.underWater = 0.5f;
        }
        slow.run(at, 1.0f / 20.0f);
        fast.run(at, 1.0f / 240.0f);
        const std::vector<float> a = all(slow.p), b = all(fast.p);
        for (size_t i = 0; i < a.size(); ++i) {
            CAPTURE(i);
            CHECK(a[i] == doctest::Approx(b[i]).epsilon(0.02));
        }
    }
}

TEST_CASE("screen: close to death a target stays readable") {
    Picture_ quiet, a;
    quiet.run(0.1f);
    a.s.health = 0.10f;
    float most = 0.0f;
    for (int i = 0; i < 600; ++i) { // over several beats
        if (i == 300) a.fx.play(kHit, {});
        a.fx.apply(a.p, kAhead, a.s, 1.0f / 60.0f);
        most = std::max(most, a.p.edgeShade);
        for (const float x : {0.25f, 0.5f, 0.75f}) CHECK(edgeShadeAt(a.p, {x, 0.5f}) == 0.0f); // where you aim
        CHECK(edgeShadeAt(a.p, {0.5f, 0.75f}) == 0.0f);
        CHECK(a.p.saturation >= 0.55f * quiet.p.saturation); // red and blue stay red and blue
        CHECK(a.p.exposure == quiet.p.exposure);
        CHECK(a.p.contrast >= quiet.p.contrast);
        if (i < 290) CHECK(edgeShadeAt(a.p, {0.98f, 0.5f}) < 0.30f); // a machine at the edge
    }
    CHECK(most > 0.3f);  // it is there
    CHECK(most < 0.80f); // for the moment of a hit
    CHECK(a.p.gain == quiet.p.gain); // no red, no yellow
    CHECK(a.p.temperature == 0.0f);
}

TEST_CASE("screen: a hit darkens the side it came from, for a moment") {
    struct Side { vec3 from; vec2 dark, light; };
    for (const Side& side : {Side{{5, 0, 0}, {0.98f, 0.5f}, {0.02f, 0.5f}}, Side{{-5, 0, 0}, {0.02f, 0.5f}, {0.98f, 0.5f}}, Side{{0, 0, 5}, {0.5f, 0.98f}, {0.5f, 0.02f}}}) {
        Picture_ a;
        FxEvent e = kHit;
        e.position = side.from;
        a.fx.play(e, {});
        a.run(1.0f / 60.0f);
        CHECK(edgeShadeAt(a.p, side.dark) > 0.15f);
        CHECK(edgeShadeAt(a.p, side.light) == 0.0f);
        CHECK(edgeShadeAt(a.p, {0.5f, 0.5f}) == 0.0f);
        a.run(0.35f);
        CHECK(a.p.edgeShade == 0.0f);
    }
    // The turn of the view counts: from the east while looking east is from ahead.
    Picture_ b;
    b.fx.play(kHit, {});
    b.fx.apply(b.p, glm::angleAxis(-0.5f * math::kPi, math::kUp), b.s, 0.01f);
    CHECK(edgeShadeAt(b.p, {0.5f, 0.02f}) > 0.15f);
    CHECK(edgeShadeAt(b.p, {0.98f, 0.5f}) < 0.05f);
}

TEST_CASE("screen: a blast shows near you and not far off, and nine rockets a second are not a constant shake") {
    Picture_ a;
    FxEvent far = kShell;
    far.position = {0, 0, -40};
    a.fx.play(far, {});
    a.run(0.05f);
    CHECK(a.p.shock == 0.0f);
    a.fx.play(kShell, {});
    a.run(0.05f);
    CHECK(a.p.shock > 0.3f);
    const float before = a.p.shock;
    a.fx.play(kShell, {});
    a.run(0.05f);
    CHECK(a.p.shock < before);
}

TEST_CASE("screen: coming up leaves water on the glass that runs off") {
    Picture_ a;
    a.run(0.2f);
    CHECK(a.p.lensWater == 0.0f);
    a.s.underWater = 0.4f;
    a.run(1.0f);
    CHECK(a.p.lensWater == 0.0f);
    CHECK(a.p.lensWobble > 0.0f);
    a.s.underWater = 0.0f;
    a.run(0.5f);
    CHECK(a.p.lensWater > 0.3f);
    a.run(2.5f);
    CHECK(a.p.lensWater == 0.0f);
}

TEST_CASE("screen: intermediate depth of field survives restart and leaves the subject at the same distance") {
    auto g = readGraphics(R"({"Graphics":{"Focus Blur":true}})");
    CHECK(g.focusBlur == 1.0f);
    CHECK(readGraphics(R"({"Graphics":{"Focus Blur":false}})").focusBlur == 0.0f);
    CHECK(readGraphics(R"({"Graphics":{"Focus Blur":1.5}})").focusBlur == 0.0f);
    g.focusBlur = 0.35f;
    Json file;
    file["Graphics"] = writeGraphics(g);
    Picture_ p(readGraphics(file.dump()));
    p.s.shoulder = true;
    p.run(0.1f);
    CHECK(p.p.focusBlur == doctest::Approx(0.35f));
    CHECK(p.p.focusDistance == 9.0f);
    p.s.playing = false;
    p.run(0.1f);
    CHECK(p.p.focusBlur == doctest::Approx(0.35f));
}

TEST_CASE("screen: field focus softens only the distance and only from the shoulder when enabled") {
    GraphicsSettings g;
    g.focusBlur = true;
    Picture_ on(g), off;
    off.s.shoulder = true;
    for (const float aim : {0.0f, 1.0f}) {
        off.s.aim = on.s.aim = aim;
        off.run(0.1f);
        on.run(0.1f);
        CHECK(off.p.focusBlur == 0.0f);
        CHECK(on.p.focusBlur == 0.0f); // detached view
        CHECK(off.p.focusBand.radius == 0.0f);
        CHECK(on.p.focusBand.radius == 0.0f);
    }
    on.s.shoulder = true;
    on.s.aim = 0.0f;
    for (const float target : {0.8f, 2.0f, 45.0f, 3.0f, 200.0f}) {
        on.s.aimDistance = target;
        on.run(0.1f);
        CHECK(on.p.focusBlur == 1.0f);
        CHECK(on.p.focusRange == sd::FocusRange::Far);
        CHECK_FALSE(on.p.autoFocus);
        CHECK(on.p.focusDistance == 9.0f); // no hunting across cover at the hip
        CHECK(on.p.focusBand.radius == 0.0f);
    }
    on.s.alive = false;
    on.run(0.1f);
    CHECK(on.p.focusBlur == 0.0f);
}

TEST_CASE("screen: aiming reaches the target without blurring the player or snapping back at cover") {
    GraphicsSettings g;
    g.focusBlur = true;
    for (const float dt : {1.0f / 30.0f, 1.0f / 120.0f}) {
        Picture_ on(g);
        on.s.shoulder = true;
        on.s.aimDistance = 45.0f;
        on.s.aim = 0.5f;
        on.run(dt, dt);
        CHECK(on.p.focusDistance > 9.0f);
        CHECK(on.p.focusDistance < on.s.aimDistance);
        on.s.aim = 1.0f;
        on.run(dt, dt);
        const float farFocus = on.p.focusDistance;
        CHECK(farFocus > on.s.aimDistance);
        on.s.aimDistance = 2.0f;
        on.run(dt, dt);
        CHECK(on.p.focusDistance > 9.0f);
        CHECK(on.p.focusDistance < farFocus);
        CHECK(on.p.focusBand.start <= on.s.aimDistance);
        on.run(1.0f, dt);
        CHECK(on.p.focusDistance == 9.0f);
        for (const float target : {0.8f, 2.0f, 45.0f, 120.0f}) {
            on.s.aimDistance = target;
            on.run(dt, dt);
            CHECK(on.p.focusBlur == 1.0f);
            CHECK(on.p.focusRange == sd::FocusRange::Far);
            CHECK(on.p.focusDistance > target);
        }
        on.s.aim = 0.0f;
        on.run(1.0f, dt);
        CHECK(on.p.focusDistance == 9.0f);
    }
}

TEST_CASE("screen: the aimed band keeps the player and the target clear without opening up at long range") {
    GraphicsSettings g;
    g.focusBlur = true;
    Picture_ on(g);
    on.s.shoulder = true;
    on.s.aim = 1.0f;
    for (const float target : {12.0f, 45.0f, 120.0f, 290.0f}) {
        CAPTURE(target);
        on.s.aimDistance = target;
        on.run(0.1f);
        const auto& band = on.p.focusBand;
        CHECK(band.protect >= 4.0f);
        CHECK(band.start > band.protect);
        CHECK(band.start >= target * 0.75f);
        CHECK(band.start <= target - 1.0f);
        CHECK(on.p.focusDistance >= target + 1.0f);
        CHECK(on.p.focusDistance - band.start <= 16.01f);
        CHECK(band.radius == 4.0f);
    }
    on.s.aimDistance = 0.0f; // no hit on the skyline
    on.run(0.1f);
    CHECK(on.p.focusBand.radius == 0.0f);
    CHECK(on.p.focusDistance == 9.0f);

    on.s.aimDistance = 45.0f;
    on.run(0.1f);
    CHECK(on.p.focusBand.radius > 0.0f);
    on.s.playing = false;
    on.run(0.1f);
    CHECK(on.p.focusBand.radius == 0.0f);
    CHECK(on.p.focusRange == sd::FocusRange::Both);
    on.s.playing = true;
    on.s.aim = 0.0f;
    on.run(0.1f);
    CHECK(on.p.focusBand.radius == 0.0f);
}

TEST_CASE("screen: menu blur covers both ranges and clears immediately on closing") {
    GraphicsSettings g;
    g.focusBlur = true;
    Picture_ on(g), off;
    on.s.playing = off.s.playing = false;
    on.fx.apply(on.p, kAhead, on.s, 0.0f);
    off.fx.apply(off.p, kAhead, off.s, 0.0f);
    CHECK(on.p.focusBlur == 1.0f);
    CHECK(on.p.focusRange == sd::FocusRange::Both);
    CHECK(on.p.focusDistance == 0.7f);
    CHECK(off.p.focusBlur == 0.0f);
    on.s.playing = true;
    on.fx.apply(on.p, kAhead, on.s, 0.0f);
    CHECK(on.p.focusBlur == 0.0f);
    on.s.shoulder = true;
    on.fx.apply(on.p, kAhead, on.s, 0.0f);
    CHECK(on.p.focusBlur == 1.0f);
    CHECK(on.p.focusRange == sd::FocusRange::Far);
    CHECK(on.p.focusDistance == 9.0f);
}

TEST_CASE("screen: camera turns smear less than moving objects") {
    GraphicsSettings g;
    g.motionBlur = true;
    Picture_ on(g);
    on.run(0.1f);
    CHECK(on.p.motionBlur > 0.0f);
    CHECK(on.p.motionBlurTurn > 0.0f);
    CHECK(on.p.motionBlurTurn < 1.0f);
}

TEST_CASE("graphics: the settings come back from the file as they were") {
    GraphicsSettings g;
    g.fullscreen = true;
    g.quality = Quality::Ultra, g.renderScale = 0.85f, g.effects = 0.3f;
    g.bloom = false, g.focusBlur = 0.45f, g.motionBlur = g.grain = true, g.lightShafts = g.weather = g.screenEffects = false, g.dlss = g.rayTracing = true;
    Json file;
    file["Controls"]["Volume"] = 0.5;
    file["Graphics"] = writeGraphics(g);
    std::string problem = "?";
    CHECK(readGraphics(file.dump(2), &problem) == g);
    CHECK(problem.empty());
}

TEST_CASE("graphics: an old or damaged file gives the defaults") {
    std::string problem;
    for (const char* fine : {"", "{}", R"({"Controls":{"Volume":0.5}})", R"({"Graphics":{}})", R"({"Graphics":{"Something new":3}})"}) {
        CHECK(readGraphics(fine, &problem) == GraphicsSettings{});
        CHECK_MESSAGE(problem.empty(), fine);
    }
    for (const char* bad : {"{", "[]", "\x01\x02", R"({"Graphics":7})", R"({"Graphics":{"Quality":"Best"}})", R"({"Graphics":{"Quality":9}})", R"({"Graphics":{"Picture Size":0.1}})",
                            R"({"Graphics":{"Picture Size":1e99}})", R"({"Graphics":{"Picture Size":"big"}})", R"({"Graphics":{"Effects":-1}})", R"({"Graphics":{"Bloom":1}})", R"({"Graphics":{"Bloom":null}})"}) {
        CHECK_MESSAGE(readGraphics(bad, &problem) == GraphicsSettings{}, bad);
        CHECK_MESSAGE(!problem.empty(), bad);
    }
    // One wrong value takes nothing else with it.
    const GraphicsSettings g = readGraphics(R"({"Graphics":{"Quality":"Low","Bloom":"no","Effects":0.5}})", &problem);
    CHECK(g.quality == Quality::Low);
    CHECK(g.bloom);
    CHECK(g.effects == 0.5f);
    CHECK(problem.find("Bloom") != std::string::npos);
}

TEST_CASE("graphics: what each quality means") {
    CHECK(qualityOf("ultra") == Quality::Ultra);
    CHECK_FALSE(qualityOf("best"));
    u32 shadows = 0, steps = 0;
    for (int i = 0; i < kQualities; ++i) {
        const auto q = static_cast<Quality>(i);
        const RenderSettings s = renderSettings(withQuality({}, q), {});
        CHECK(s.quality == q);
        CHECK(s.cascadeResolution >= shadows);
        CHECK(s.volumetricSteps >= steps);
        shadows = s.cascadeResolution, steps = s.volumetricSteps;
        CHECK_FALSE(s.motionBlur);
        CHECK_FALSE(s.rayTracing);
        CHECK(s.antiAliasing == AntiAliasing::TAA);
    }
    CHECK(renderSettings(withQuality({}, Quality::Low), {}).renderScale == 0.75f);
    GraphicsSettings g;
    CHECK(withQuality(g, Quality::High) == g); // the default is what High is
    g.bloom = false;
    CHECK_FALSE(withQuality(g, Quality::Low).bloom); // the switches stay
}

TEST_CASE("graphics: the switches, and what the card has not") {
    GraphicsSettings g;
    g.bloom = g.lightShafts = false, g.focusBlur = 1.0f, g.motionBlur = g.grain = g.dlss = g.rayTracing = true, g.renderScale = 0.67f;
    RenderSettings s = renderSettings(g, {});
    CHECK_FALSE(s.bloom);
    CHECK_FALSE(s.volumetricFog);
    CHECK(s.motionBlur);
    CHECK(s.depthOfField);
    CHECK(s.filmGrain);
    CHECK(s.renderScale == 0.67f);
    CHECK(s.antiAliasing == AntiAliasing::TAA);
    CHECK_FALSE(s.rayTracing);
    s = renderSettings(g, {true, true});
    CHECK(s.antiAliasing == AntiAliasing::DLSS);
    CHECK(s.dlssMode == DlssMode::Quality);
    CHECK(s.rayTracing);
}

TEST_CASE("graphics: the page shows what is set, and sets it") {
    UiContext ui;
    GraphicsSettings now;
    now.renderScale = 0.8f;
    int sets = 0;
    GraphicsActions a;
    a.now = [&] { return now; };
    a.set = [&](const GraphicsSettings& g) { now = g, ++sets; };
    UiNode& page = ui.root().add<UiPanel>();
    UiNode& begin = graphicsPage(page, a);
    CHECK(&begin == page.find("graphics/High"));
    CHECK(page.find("graphics/size")->value() == doctest::Approx(0.8f));
    CHECK_FALSE(page.find("graphics/DLSS")); // not there: not shown
    CHECK_FALSE(page.find("graphics/Ray tracing"));
    page.find("graphics/Low")->click();
    CHECK(sets == 1);
    CHECK(now == withQuality({}, Quality::Low));
    CHECK(page.find("graphics/size")->value() == doctest::Approx(0.75f));
    CHECK(page.find("graphics/effects")->value() == doctest::Approx(0.4f));
    UiNode* dof = page.find("graphics/focus");
    REQUIRE(dof);
    CHECK(dof->value() == 0.0f);
    Input input;
    ui.layout({1920, 1080});
    ui.setFocus(dof);
    const auto move = [&](Key key) {
        for (bool down : {true, false}) {
            input.beginFrame();
            input.onKey(key, down);
            ui.update(input, {1920, 1080}, 1.0f / 60.0f);
        }
    };
    move(SDL_SCANCODE_RIGHT);
    CHECK(now.focusBlur == doctest::Approx(0.05f));
    move(SDL_SCANCODE_LEFT);
    CHECK_FALSE(renderSettings(now, {}).depthOfField);
    auto* fullscreen = page.find<UiToggle>("graphics/Fullscreen (F11)");
    REQUIRE(fullscreen);
    fullscreen->setOn(true, true);
    CHECK(now.fullscreen);
    page.find("graphics/High")->click();
    CHECK(now.fullscreen);
    page.setVisible(false);
    UiNode& pause = ui.root().add<UiPanel>();
    graphicsPage(pause, a);
    auto* other = pause.find<UiToggle>("graphics/Fullscreen (F11)");
    REQUIRE(other);
    REQUIRE(other->on());
    const int before = sets;
    now.fullscreen = false; // F11 while the original page is hidden
    syncFullscreenRows(ui.root(), now.fullscreen);
    CHECK_FALSE(fullscreen->on());
    CHECK_FALSE(other->on());
    CHECK(sets == before);
    pause.find("graphics/Low")->click();
    CHECK_FALSE(now.fullscreen);
    // Built again, with a card that can do more.
    a.support = [] { return GraphicsSupport{true, true}; };
    CHECK(&graphicsPage(page, a) != nullptr);
    CHECK(page.find("graphics/DLSS"));
    CHECK(page.find("graphics/Ray tracing"));
}

TEST_CASE("bench: the Flats count every measured frame across stops of different lengths") {
    FlatsBenchTotals total;
    CHECK(total.fps() == 0.0);
    total.add({10.0f});
    total.add({20.0f, 20.0f, 20.0f, 20.0f, 20.0f});
    CHECK(total.frames == 6);
    CHECK(total.ms == 110.0);
    CHECK(total.fps() == doctest::Approx(6000.0 / 110.0));
}

TEST_CASE("bench: average, slowest hundredth, and the table") {
    FrameTimes t;
    CHECK(t.average() == 0.0f);
    CHECK(t.low() == 0.0f);
    for (int i = 0; i < 198; ++i) t.ms.push_back(10.0f);
    t.ms.push_back(30.0f), t.ms.push_back(50.0f);
    CHECK(t.average() == doctest::Approx(10.3f));
    CHECK(t.low() == doctest::Approx(40.0f));
    std::vector<BenchResult> results;
    results.push_back({.moment = "Yard", .quality = Quality::Low, .frameMs = 4.0f, .lowMs = 5.0f, .gpuMs = 3.0f, .passes = {{"Fog", 1.5f}}});
    results.push_back({.moment = "Raid", .feature = "As it is", .frameMs = 8.0f, .lowMs = 9.0f, .gpuMs = 6.0f});
    results.push_back({.moment = "Raid", .feature = "No bloom", .frameMs = 7.0f, .lowMs = 9.0f, .gpuMs = 5.5f});
    const BenchMachine m{.gpu = "A card", .width = 1920, .height = 1080, .frames = 200};
    const std::string table = benchTable(m, results);
    for (const char* part : {"A card", "1920 x 1080", "Fog", "1.500", "No bloom", "-1.00", "-0.50"}) CHECK_MESSAGE(table.find(part) != std::string::npos, part);
    const Json j = Json::parse(benchJson(m, results).dump());
    CHECK(j["results"].size() == 3);
    CHECK(j["results"][0]["passes"]["Fog"] == 1.5);
    CHECK_FALSE(j["results"][0].contains("feature"));
}
