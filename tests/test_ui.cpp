#include <doctest/doctest.h>
#include "assets/Assets.h"
#include "input/Input.h"
#include "physics/PhysicsWorld.h"
#include "scene/World.h"
#include "scripting/ScriptEngine.h"
#include "ui/UiContext.h"
#include "ui/UiDocument.h"
#include "ui/UiWidgets.h"
#include <SDL3/SDL_timer.h>
#include <cmath>
#include <filesystem>
#include <fstream>

using namespace sd;

namespace {

const FontRef& testFont() {
    static FontRef f = Font::fromFile(SD_TEST_DATA_DIR "/../../sandbox/assets/fonts/Inter-Regular.ttf");
    return f;
}
const FontRef& testBold() {
    static FontRef f = Font::fromFile(SD_TEST_DATA_DIR "/../../sandbox/assets/fonts/Inter-SemiBold.ttf");
    return f;
}

TextFormat fmt(float size = 20.0f) {
    TextFormat f;
    f.font = testFont();
    f.bold = testBold();
    f.size = size;
    return f;
}

// A context at the reference resolution (1 UI unit = 1 pixel) with the test fonts.
struct Ui {
    UiContext ctx;
    Input in;
    vec2 screen{1920.0f, 1080.0f};
    Ui() {
        UiTheme t = UiTheme::dark();
        t.font = testFont();
        t.bold = testBold();
        ctx.setTheme(t);
    }
    void frame(float dt = 1.0f / 60.0f) { ctx.update(in, screen, dt); }
    // Next frame's input: call, feed events, then frame().
    void next() { in.beginFrame(); }
    void moveMouse(vec2 p) { in.onMouseMove(p, p - in.mousePosition() + vec2(0.001f)); }
    void tapKey(Key k) {
        next();
        in.onKey(k, true);
        frame();
        next();
        in.onKey(k, false);
        frame();
    }
    void click(vec2 p) {
        next();
        moveMouse(p);
        frame();
        next();
        in.onMouseButton(MouseButton::Left, true);
        frame();
        next();
        in.onMouseButton(MouseButton::Left, false);
        frame();
    }
};

bool near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }

} // namespace

TEST_SUITE("ui") {

TEST_CASE("utf-8 decoding and encoding") {
    const std::string s = "a\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80"; // a é € 😀
    size_t i = 0;
    CHECK(decodeUtf8(s, i) == 'a');
    CHECK(decodeUtf8(s, i) == 0xE9);
    CHECK(decodeUtf8(s, i) == 0x20AC);
    CHECK(decodeUtf8(s, i) == 0x1F600);
    CHECK(i == s.size());
    CHECK(utf8Length(s) == 4);
    std::string out;
    for (u32 cp : {u32('a'), 0xE9u, 0x20ACu, 0x1F600u}) appendUtf8(out, cp);
    CHECK(out == s);
    CHECK(utf8Prev(s, s.size()) == s.size() - 4);
    const std::string bad = "\xFF" "a";
    i = 0;
    CHECK(decodeUtf8(bad, i) == 0xFFFD);
    CHECK(decodeUtf8(bad, i) == 'a');
}

TEST_CASE("TrueType font: metrics, kerning and the SDF atlas") {
    const FontRef& f = testFont();
    REQUIRE(f);
    CHECK(f->ascent(32) > 20.0f);
    CHECK(f->descent(32) > 4.0f);
    CHECK(f->lineHeight(32) >= f->ascent(32) + f->descent(32));
    CHECK(near(f->advance('M', 40), 2.0f * f->advance('M', 20), 0.01f));
    CHECK(f->kerning('A', 'V', 40) < 0.0f); // Inter kerns AV
    CHECK(f->hasGlyph(0xE9));
    const u32 v0 = f->atlasVersion();
    const Font::Glyph& g = f->glyph(0x20AC); // € rasterised on demand
    CHECK(g.atlasSize.x > 0.0f);
    CHECK(f->atlasVersion() > v0);
    // A space has an advance but no bitmap.
    CHECK(f->glyph(' ').advance > 0.0f);
    CHECK(f->glyph(' ').atlasSize.x == 0.0f);
    CHECK_FALSE(Font::fromMemory({1, 2, 3}));
}

TEST_CASE("text measuring scales with size; wrapping and line breaks") {
    const vec2 a = measureText("Hello world", fmt(20));
    const vec2 b = measureText("Hello world", fmt(40));
    CHECK(a.x > 50.0f);
    CHECK(near(b.x, a.x * 2.0f, 0.5f));
    CHECK(near(b.y, a.y * 2.0f, 0.5f));

    const std::string text = "The quick brown fox jumps over the lazy dog again and again";
    const TextLayout one = layoutText(text, fmt(20));
    CHECK(one.lines.size() == 1);
    const TextLayout wrapped = layoutText(text, fmt(20), 200.0f);
    CHECK(wrapped.lines.size() >= 3);
    for (const auto& l : wrapped.lines) CHECK(l.width <= 200.01f);
    CHECK(wrapped.size.x <= 200.01f);
    CHECK(near(wrapped.size.y, static_cast<float>(wrapped.lines.size()) * testFont()->lineHeight(20)));
    // A word wider than the line is split by characters.
    const TextLayout split = layoutText("Supercalifragilisticexpialidocious", fmt(20), 80.0f);
    CHECK(split.lines.size() >= 3);
    // Explicit breaks, including an empty line.
    CHECK(layoutText("a\n\nb", fmt(20)).lines.size() == 3);
    // Empty text still has one line's height.
    CHECK(layoutText("", fmt(20)).size.y > 0.0f);

    // Alignment inside the widest line.
    TextFormat c = fmt(20);
    c.align = TextAlign::Center;
    const TextLayout centred = layoutText("wide line here\nx", c);
    float minX = 1e9f;
    for (const auto& g : centred.glyphs)
        if (g.pos.y > centred.lines[1].y - 1.0f) minX = std::min(minX, g.pos.x);
    CHECK(minX > centred.size.x * 0.3f);
}

TEST_CASE("rich text: color, bold, size, escapes and malformed tags") {
    TextFormat f = fmt(20);
    f.color = vec4(1.0f);
    auto spans = parseRichText("Hi <color=#ff0000>red <b>bold</b></color> <size=40>big</size>", f);
    REQUIRE(spans.size() == 5);
    CHECK(spans[0].text == "Hi ");
    CHECK(spans[1].text == "red ");
    CHECK(spans[1].color == vec4(1, 0, 0, 1));
    CHECK(spans[2].text == "bold");
    CHECK(spans[2].bold);
    CHECK(spans[2].color == vec4(1, 0, 0, 1));
    CHECK(spans[3].text == " ");
    CHECK(spans[4].text == "big");
    CHECK(spans[4].size == 40.0f);

    CHECK(stripRichText("a <b>b</b> <color=#0f0>c</color><br>d") == "a b c\nd");
    CHECK(stripRichText("1 << 2") == "1 < 2");
    CHECK(stripRichText("x <unknown> y") == "x <unknown> y");
    CHECK(stripRichText("x <color=nothex>y") == "x <color=nothex>y");
    CHECK(stripRichText("<size=150%>s</size>") == "s");
    vec4 c;
    CHECK(parseHexColor("#abc", c));
    CHECK(near(c.r, 0xaa / 255.0f));
    CHECK(parseHexColor("11223344", c));
    CHECK(near(c.a, 0x44 / 255.0f));
    CHECK_FALSE(parseHexColor("#12345", c));

    // Laid out: bold uses the other font, plain offsets index the stripped text.
    const TextLayout tl = layoutText("a<b>b</b>", f);
    REQUIRE(tl.glyphs.size() == 2);
    CHECK(tl.glyphs[0].font == testFont().get());
    CHECK(tl.glyphs[1].font == testBold().get());
    CHECK(tl.glyphs[1].plainOffset == 1);
    CHECK(tl.plainLength == 2);
}

TEST_CASE("layout: column with padding and gap, row with fill and percent") {
    Ui ui;
    auto& col = ui.ctx.root().add<UiNode>();
    col.setSize(px(400), autoSize()).setPadding(UiEdges(10, 20, 30, 40)).setGap(5);
    auto& a = col.add<UiNode>().setHeight(px(50));
    auto& b = col.add<UiNode>().setSize(px(100), px(60));
    ui.frame();
    CHECK(col.rect().size == vec2(400, 20 + 50 + 5 + 60 + 40));
    CHECK(a.rect().pos == vec2(10, 20));
    CHECK(a.rect().size == vec2(360, 50)); // stretched across
    CHECK(b.rect().pos == vec2(10, 75));
    CHECK(b.rect().size == vec2(100, 60));

    col.setAlign(UiAlign::Center);
    ui.frame();
    CHECK(near(b.rect().pos.x, 10 + (360 - 100) * 0.5f));

    auto& row = ui.ctx.root().add<UiNode>();
    row.row().setSize(px(600), px(100)).setGap(10);
    auto& f1 = row.add<UiNode>().setWidth(fill(1));
    auto& f2 = row.add<UiNode>().setWidth(fill(2));
    auto& pc = row.add<UiNode>().setWidth(percent(25));
    ui.frame();
    CHECK(near(pc.rect().size.x, 150));
    const float rest = 600 - 150 - 20;
    CHECK(near(f1.rect().size.x, rest / 3));
    CHECK(near(f2.rect().size.x, rest * 2 / 3));
    CHECK(near(f2.rect().pos.x, row.rect().pos.x + rest / 3 + 10));
    CHECK(near(f1.rect().size.y, 100)); // stretched

    // Justify.
    auto& j = ui.ctx.root().add<UiNode>();
    j.row().setSize(px(300), px(50)).setJustify(UiJustify::SpaceBetween).setAlign(UiAlign::Start);
    j.add<UiNode>().setSize(px(50), px(20));
    auto& last = j.add<UiNode>().setSize(px(50), px(20));
    ui.frame();
    CHECK(near(last.rect().max().x, j.rect().max().x));
}

TEST_CASE("layout: auto sizes follow content (labels wrap to the parent width)") {
    Ui ui;
    auto& panel = ui.ctx.root().add<UiPanel>();
    panel.setPadding(16).setGap(8).anchorTo(anchor::Center); // absolute: sized by its content
    auto& btn = panel.add<UiButton>("Play");
    ui.frame();
    const vec2 text = measureText("Play", [] {
        TextFormat f = fmt(UiTheme::dark().button.fontSize);
        f.font = testBold();
        return f;
    }());
    CHECK(near(btn.rect().size.x, text.x + 64.0f, 1.0f)); // padding 32 each side
    CHECK(near(panel.rect().size.x, btn.rect().size.x + 32.0f, 1.0f));

    auto& box = ui.ctx.root().add<UiNode>().setWidth(px(200));
    auto& label = box.add<UiLabel>("This is a fairly long sentence that has to wrap onto several lines");
    ui.frame();
    CHECK(label.rect().size.x == 200.0f);
    CHECK(label.rect().size.y > testFont()->lineHeight(label.style.fontSize) * 2.5f);
    CHECK(box.rect().size.y == label.rect().size.y);
}

TEST_CASE("layout: wrapped text in a fill-width child of a row gets the height it wraps to") {
    // A list row: text that fills what a fixed-width button leaves. The text must wrap at
    // that leftover width when the row measures its height, not at the row's whole width.
    Ui ui;
    auto& list = ui.ctx.root().add<UiNode>().setWidth(px(1000)); // column, auto height
    auto& row = list.add<UiNode>();
    row.row().setGap(20).setAlign(UiAlign::Center);
    auto& text = row.add<UiNode>().setWidth(fill(1));
    const char* sentence = "Buys the best-value lamp every second, forever";
    auto& label = text.add<UiLabel>(sentence);
    auto& button = row.add<UiNode>().setSize(px(500), px(30));
    ui.frame();
    const float line = testFont()->lineHeight(label.style.fontSize);
    const float oneLine = measureText(sentence, fmt(label.style.fontSize)).x;
    REQUIRE(oneLine > 490.0f);
    REQUIRE(oneLine < 980.0f);
    CHECK(near(text.rect().size.x, 480.0f));
    CHECK(near(button.rect().pos.x, row.rect().pos.x + 500.0f));
    REQUIRE(label.rect().size.y > line * 1.5f); // wraps at 480, would fit one line at 1000
    CHECK(text.rect().size.y == label.rect().size.y);
    CHECK(row.rect().size.y >= text.rect().size.y); // the row grew to hold it
    CHECK(text.rect().max().y <= row.rect().max().y + 0.01f);
}

TEST_CASE("layout: a fill-width child's min width counts when its row measures its height") {
    // The row measures the fill child at the width arrangeFlow gives it: the leftover
    // (480) clamped to the child's min width (990), so the text is one line, not two.
    Ui ui;
    auto& list = ui.ctx.root().add<UiNode>().setWidth(px(1000));
    auto& row = list.add<UiNode>();
    row.row().setGap(20).setAlign(UiAlign::Start);
    auto& text = row.add<UiNode>().setWidth(fill(1));
    text.layout.minSize.x = 990.0f;
    const char* sentence = "Buys the best-value lamp every second, forever";
    auto& label = text.add<UiLabel>(sentence);
    row.add<UiNode>().setSize(px(500), px(4));
    ui.frame();
    const float line = testFont()->lineHeight(label.style.fontSize);
    const float oneLine = measureText(sentence, fmt(label.style.fontSize)).x;
    REQUIRE(oneLine > 490.0f);
    REQUIRE(oneLine < 980.0f);
    CHECK(near(text.rect().size.x, 990.0f));
    CHECK(label.rect().size.y < line * 1.5f); // one line at 990
    CHECK(near(row.rect().size.y, text.rect().size.y)); // not the two lines it would wrap to at 480
}

TEST_CASE("layout: anchors pin HUD elements to corners; percent of the screen") {
    Ui ui;
    auto& br = ui.ctx.root().add<UiNode>().setSize(px(200), px(100)).anchorTo(anchor::BottomRight, vec2(-20, -10));
    auto& c = ui.ctx.root().add<UiNode>().setSize(percent(50), percent(10)).anchorTo(anchor::Center);
    auto& tl = ui.ctx.root().add<UiNode>().setSize(px(10), px(10)).anchorTo(anchor::TopLeft, vec2(5, 6));
    ui.frame();
    CHECK(br.rect().pos == vec2(1920 - 200 - 20, 1080 - 100 - 10));
    CHECK(c.rect().size == vec2(960, 108));
    CHECK(c.rect().pos == vec2(480, 486));
    CHECK(tl.rect().pos == vec2(5, 6));
}

TEST_CASE("layout: reference resolution scaling") {
    CHECK(near(UiContext::computeScale({1920, 1080}, {1920, 1080}, 0.5f), 1.0f));
    CHECK(near(UiContext::computeScale({3840, 2160}, {1920, 1080}, 0.5f), 2.0f));
    CHECK(near(UiContext::computeScale({1280, 720}, {1920, 1080}, 0.0f), 2.0f / 3.0f));
    CHECK(near(UiContext::computeScale({1920, 540}, {1920, 1080}, 0.0f), 1.0f)); // match width
    CHECK(near(UiContext::computeScale({1920, 540}, {1920, 1080}, 1.0f), 0.5f)); // match height
    CHECK(near(UiContext::computeScale({1920, 540}, {1920, 1080}, 0.5f), std::sqrt(0.5f)));
    CHECK(near(UiContext::computeScale({3440, 1440}, {1920, 1080}, 0.5f, 1.0f), 1440.0f / 1080.0f)); // wider: by its height
    CHECK(near(UiContext::computeScale({1280, 1024}, {1920, 1080}, 0.5f, 1.0f), UiContext::computeScale({1280, 1024}, {1920, 1080}, 0.5f)));

    Ui ui;
    auto& br = ui.ctx.root().add<UiNode>().setSize(px(200), px(100)).anchorTo(anchor::BottomRight, vec2(-20, -10));
    for (vec2 screen : {vec2(1280, 720), vec2(3840, 2160), vec2(1920, 1080)}) {
        ui.screen = screen;
        ui.frame();
        const float s = screen.x / 1920.0f;
        CHECK(near(ui.ctx.scale(), s));
        CHECK(near(ui.ctx.size().x, 1920.0f));
        CHECK(near(br.screenRect().size.x, 200 * s, 0.01f));
        CHECK(near(br.screenRect().max().x, screen.x - 20 * s, 0.01f));
        CHECK(near(br.screenRect().max().y, screen.y - 10 * s, 0.01f));
    }
    // Ultra-wide: the root is wider in UI units.
    ui.screen = vec2(2560, 1080);
    ui.ctx.setReferenceResolution({1920, 1080}, 1.0f);
    ui.frame();
    CHECK(near(ui.ctx.scale(), 1.0f));
    CHECK(near(ui.ctx.size().x, 2560.0f));
}

TEST_CASE("layout: wrapping rows make grids") {
    Ui ui;
    auto& grid = ui.ctx.root().add<UiNode>();
    grid.row().setWrap().setGap(10).setWidth(px(340));
    std::vector<UiNode*> cells;
    for (int i = 0; i < 7; ++i) cells.push_back(&grid.add<UiNode>().setSize(px(100), px(100)));
    ui.frame();
    // 3 per line: 100 + 10 + 100 + 10 + 100 = 320 <= 340.
    CHECK(cells[2]->rect().pos.y == cells[0]->rect().pos.y);
    CHECK(cells[3]->rect().pos.y == cells[0]->rect().pos.y + 110);
    CHECK(cells[3]->rect().pos.x == cells[0]->rect().pos.x);
    CHECK(grid.rect().size.y == 3 * 100 + 2 * 10);
}

TEST_CASE("mouse: hit testing, click, capture and input consumption") {
    Ui ui;
    int clicks = 0;
    auto& panel = ui.ctx.root().add<UiPanel>().setSize(px(400), px(300)).anchorTo(anchor::TopLeft, vec2(100, 100));
    panel.setPadding(20);
    auto& btn = panel.add<UiButton>("OK");
    btn.onClick([&] { ++clicks; });
    ui.frame();
    const vec2 inBtn = btn.screenRect().center();
    CHECK(ui.ctx.hitTest(inBtn) == &btn);
    CHECK(ui.ctx.hitTest(vec2(110, 390)) == &panel); // panel background blocks
    CHECK(ui.ctx.hitTest(vec2(50, 50)) == nullptr);

    ui.click(inBtn);
    CHECK(clicks == 1);

    // While over UI, gameplay doesn't see the button; outside it does.
    ui.next();
    ui.in.onMouseButton(MouseButton::Left, true);
    ui.frame();
    CHECK(ui.in.rawPressed(MouseButton::Left));
    CHECK_FALSE(ui.in.pressed(MouseButton::Left));
    CHECK(ui.ctx.mouseOverUi());
    ui.next();
    ui.moveMouse({1500, 900}); // drag off the button while held: still captured
    ui.frame();
    CHECK(ui.ctx.captured() == &btn);
    CHECK_FALSE(ui.in.held(MouseButton::Left));
    ui.next();
    ui.in.onMouseButton(MouseButton::Left, false);
    ui.frame();
    CHECK(clicks == 1); // released outside: no click

    // A click quicker than a frame still counts.
    ui.next();
    ui.moveMouse(inBtn);
    ui.in.onMouseButton(MouseButton::Left, true);
    ui.in.onMouseButton(MouseButton::Left, false);
    ui.frame();
    ui.next();
    ui.frame();
    CHECK(clicks == 2);
    clicks = 1;
    ui.moveMouse({1500, 900});
    ui.next();
    ui.in.onMouseButton(MouseButton::Left, true);
    ui.frame();
    CHECK(ui.in.pressed(MouseButton::Left)); // empty space: gameplay gets it
    CHECK_FALSE(ui.ctx.mouseOverUi());

    // HUD panels can let clicks through; disabled widgets don't click.
    panel.setBlocksInput(false);
    btn.setEnabled(false);
    ui.next();
    ui.in.onMouseButton(MouseButton::Left, false);
    ui.frame();
    ui.click(inBtn);
    CHECK(clicks == 1);
    CHECK(ui.ctx.hitTest(vec2(110, 390)) == nullptr);
    // Hidden nodes are not hit.
    btn.setEnabled(true);
    panel.setVisible(false);
    ui.frame();
    CHECK(ui.ctx.hitTest(inBtn) == nullptr);
}

TEST_CASE("keyboard: focus moves by geometry, Enter activates and is consumed") {
    Ui ui;
    // 2x2 grid of buttons plus one far right.
    auto& g = ui.ctx.root().add<UiNode>().anchorTo(anchor::Center);
    g.row().setGap(20);
    auto& c0 = g.add<UiNode>().setGap(20);
    auto& c1 = g.add<UiNode>().setGap(20);
    auto& a = c0.add<UiButton>("A");
    auto& b = c1.add<UiButton>("B");
    auto& c = c0.add<UiButton>("C");
    auto& d = c1.add<UiButton>("D");
    auto& e = g.add<UiButton>("E");
    std::string pressed;
    for (UiButton* btn : {&a, &b, &c, &d, &e}) btn->onClick([&pressed, btn] { pressed += btn->text(); });
    ui.frame();
    CHECK(ui.ctx.focused() == nullptr);
    ui.tapKey(SDL_SCANCODE_DOWN); // first press focuses the first widget
    CHECK(ui.ctx.focused() == &a);
    CHECK(ui.ctx.focusVisible());
    ui.tapKey(SDL_SCANCODE_RIGHT);
    CHECK(ui.ctx.focused() == &b);
    ui.tapKey(SDL_SCANCODE_DOWN);
    CHECK(ui.ctx.focused() == &d);
    ui.tapKey(SDL_SCANCODE_LEFT);
    CHECK(ui.ctx.focused() == &c);
    ui.tapKey(SDL_SCANCODE_DOWN); // nothing below: stays
    CHECK(ui.ctx.focused() == &c);
    ui.tapKey(SDL_SCANCODE_RIGHT);
    ui.tapKey(SDL_SCANCODE_RIGHT);
    CHECK(ui.ctx.focused() == &e);

    ui.next();
    ui.in.onKey(SDL_SCANCODE_RETURN, true);
    ui.frame();
    CHECK(pressed == "E");
    CHECK_FALSE(ui.in.pressed(SDL_SCANCODE_RETURN));        // consumed
    CHECK_FALSE(ui.in.pressedSinceLastStep(SDL_SCANCODE_RETURN));
    CHECK(ui.in.held(SDL_SCANCODE_RETURN));
    ui.next();
    ui.in.onKey(SDL_SCANCODE_RETURN, false);
    ui.frame();

    // Tab cycles in tree order.
    ui.tapKey(SDL_SCANCODE_TAB);
    CHECK(ui.ctx.focused() == &a);

    // Holding a direction repeats after the delay.
    ui.ctx.setFocus(&a);
    ui.next();
    ui.in.onKey(SDL_SCANCODE_RIGHT, true);
    ui.frame();
    CHECK(ui.ctx.focused() == &b);
    for (int i = 0; i < 40; ++i) {
        ui.next();
        ui.frame();
    }
    CHECK(ui.ctx.focused() == &e);
}

TEST_CASE("keyboard: Space activates only a visibly focused widget; a mouse user's Space is the game's") {
    Ui ui;
    auto& panel = ui.ctx.root().add<UiPanel>().anchorTo(anchor::Center);
    auto& a = panel.add<UiButton>("A");
    auto& b = panel.add<UiButton>("B");
    int clicksA = 0, clicksB = 0;
    a.onClick([&] { ++clicksA; });
    b.onClick([&] { ++clicksB; });
    ui.frame();
    // Nothing focused: Space is left to gameplay and focuses nothing.
    ui.next();
    ui.in.onKey(SDL_SCANCODE_SPACE, true);
    ui.frame();
    CHECK(ui.in.pressed(SDL_SCANCODE_SPACE));
    CHECK(ui.ctx.focused() == nullptr);
    ui.next();
    ui.in.onKey(SDL_SCANCODE_SPACE, false);
    ui.frame();
    // A mouse click focuses B without a ring; Space then doesn't click it again.
    ui.click(b.screenRect().center());
    CHECK(clicksB == 1);
    CHECK(ui.ctx.focused() == &b);
    CHECK_FALSE(ui.ctx.focusVisible());
    ui.next();
    ui.in.onKey(SDL_SCANCODE_SPACE, true);
    ui.frame();
    CHECK(clicksB == 1);
    CHECK(ui.in.pressed(SDL_SCANCODE_SPACE)); // not consumed
    ui.next();
    ui.in.onKey(SDL_SCANCODE_SPACE, false);
    ui.frame();
    // Keyboard navigation shows the ring: now Space activates and is consumed.
    ui.tapKey(SDL_SCANCODE_UP);
    CHECK(ui.ctx.focused() == &a);
    CHECK(ui.ctx.focusVisible());
    ui.next();
    ui.in.onKey(SDL_SCANCODE_SPACE, true);
    ui.frame();
    CHECK(clicksA == 1);
    CHECK_FALSE(ui.in.pressed(SDL_SCANCODE_SPACE));
    ui.next();
    ui.in.onKey(SDL_SCANCODE_SPACE, false);
    ui.frame();
    // Enter still activates a mouse-focused widget (unchanged).
    ui.click(b.screenRect().center());
    ui.tapKey(SDL_SCANCODE_RETURN);
    CHECK(clicksB == 3);
}

TEST_CASE("buttons, toggles and sliders fire their events") {
    Ui ui;
    auto& col = ui.ctx.root().add<UiNode>().anchorTo(anchor::TopLeft, vec2(50, 50)).setGap(10);
    auto& tg = col.add<UiToggle>("Fullscreen");
    auto& sl = col.add<UiSlider>(0.0f, 10.0f, 5.0f, 1.0f);
    sl.setWidth(px(500));
    std::vector<float> toggles, slides;
    tg.onChange([&](float v) { toggles.push_back(v); });
    sl.onChange([&](float v) { slides.push_back(v); });
    ui.frame();

    ui.click(tg.screenRect().center());
    REQUIRE(toggles.size() == 1);
    CHECK(toggles[0] == 1.0f);
    CHECK(tg.on());
    tg.click();
    CHECK_FALSE(tg.on());
    tg.setOn(true); // programmatic: no event
    CHECK(toggles.size() == 2);

    // Keyboard steps by `step`, clamped.
    ui.ctx.setFocus(&sl);
    ui.tapKey(SDL_SCANCODE_RIGHT);
    CHECK(sl.value() == 6.0f);
    CHECK(ui.ctx.focused() == &sl); // left / right adjust instead of moving focus
    ui.tapKey(SDL_SCANCODE_LEFT);
    ui.tapKey(SDL_SCANCODE_LEFT);
    CHECK(sl.value() == 4.0f);
    sl.setValue(42.0f);
    CHECK(sl.value() == 10.0f);
    sl.setValue(3.4f);
    CHECK(sl.value() == 3.0f);

    // Mouse: press at the track's left end, drag to the right end.
    const float left = sl.valueAt(-1e6f), right = sl.valueAt(1e6f);
    CHECK(left == 0.0f);
    CHECK(right == 10.0f);
    const UiRect r = sl.screenRect();
    ui.next();
    ui.moveMouse({r.pos.x + 30, r.center().y});
    ui.frame();
    ui.next();
    ui.in.onMouseButton(MouseButton::Left, true);
    ui.frame();
    CHECK(sl.value() == 0.0f);
    ui.next();
    ui.moveMouse({r.max().x + 300, r.center().y + 200}); // dragging outside keeps going
    ui.frame();
    CHECK(sl.value() == 10.0f);
    ui.next();
    ui.in.onMouseButton(MouseButton::Left, false);
    ui.frame();
    CHECK(slides.back() == 10.0f);

    // Progress bars clamp and ease toward the value.
    auto& pb = col.add<UiProgressBar>(0.5f);
    ui.frame();
    pb.setValue(2.0f);
    CHECK(pb.value() == 1.0f);
    ui.frame();
    CHECK(pb.displayed() > 0.5f);
    CHECK(pb.displayed() < 1.0f);
}

TEST_CASE("scroll views clip their content and scroll focus into view") {
    Ui ui;
    auto& sv = ui.ctx.root().add<UiScrollView>();
    sv.setSize(px(300), px(200)).anchorTo(anchor::TopLeft, vec2(100, 100));
    sv.setPadding(0).setGap(0);
    std::vector<UiButton*> items;
    for (int i = 0; i < 10; ++i) {
        auto& b = sv.add<UiButton>("Item " + std::to_string(i));
        b.setHeight(px(50));
        items.push_back(&b);
    }
    ui.frame();
    CHECK(sv.contentSize().y == 500.0f);
    CHECK(sv.maxScroll() == 300.0f);
    // Items 0..3 are visible, 4 is cut by half... item 5 is fully clipped away.
    CHECK(items[0]->clipRect().size.y == 50.0f);
    CHECK(items[5]->clipRect().empty());
    CHECK(ui.ctx.hitTest(items[5]->screenRect().center()) == nullptr);

    // Wheel scrolling over the list.
    ui.next();
    ui.moveMouse(items[1]->screenRect().center());
    ui.in.onMouseWheel(-1.0f);
    ui.frame();
    CHECK(sv.scroll() == sv.wheelSpeed);
    CHECK(ui.in.wheelDelta() == 0.0f); // consumed
    sv.setScroll(1e6f);
    CHECK(sv.scroll() == 300.0f);
    sv.setScroll(0.0f);
    ui.next();
    ui.frame();

    // Focus on a hidden item scrolls it into view.
    ui.ctx.setFocus(items[7]);
    ui.next();
    ui.frame();
    CHECK(sv.scroll() == 200.0f); // bottom of item 7 (400) at the bottom of the view
    CHECK(items[7]->clipRect().size.y == 50.0f);
    CHECK(items[0]->clipRect().empty());

    // Clip rectangles are passed to the draw list.
    UiDrawList list;
    ui.ctx.draw(list, ui.screen);
    bool clipped = false;
    for (const auto& c : list.commands())
        if (c.clip.z >= 0.0f && near(c.clip.x, 100) && near(c.clip.w, 200)) clipped = true;
    CHECK(clipped);

    UiRect r{{0, 0}, {10, 10}};
    CHECK(r.intersect({{5, 5}, {10, 10}}).size == vec2(5, 5));
    CHECK(r.intersect({{20, 20}, {10, 10}}).empty());
}

TEST_CASE("back: modals keep focus inside, onBack handlers bubble up") {
    Ui ui;
    auto& menu = ui.ctx.root().add<UiPanel>().anchorTo(anchor::Center);
    auto& play = menu.add<UiButton>("Play");
    auto& dlg = ui.ctx.root().add<UiPanel>().setModal(true).anchorTo(anchor::Center, vec2(0, 200));
    auto& yes = dlg.add<UiButton>("Yes");
    auto& no = dlg.add<UiButton>("No");
    bool backed = false;
    dlg.onBack([&] {
        backed = true;
        dlg.setVisible(false);
        return true;
    });
    ui.frame();
    auto nodes = ui.ctx.focusableNodes();
    CHECK(nodes.size() == 2);
    CHECK(ui.ctx.hitTest(play.screenRect().center()) == nullptr); // modal blocks the menu
    ui.tapKey(SDL_SCANCODE_DOWN);
    CHECK(ui.ctx.focused() == &yes);
    ui.tapKey(SDL_SCANCODE_DOWN);
    CHECK(ui.ctx.focused() == &no);
    ui.tapKey(SDL_SCANCODE_DOWN);
    CHECK(ui.ctx.focused() == &no); // can't leave the modal

    ui.next();
    ui.in.onKey(SDL_SCANCODE_ESCAPE, true);
    ui.frame();
    CHECK(backed);
    CHECK_FALSE(ui.in.pressed(SDL_SCANCODE_ESCAPE)); // handled, so consumed
    ui.next();
    ui.in.onKey(SDL_SCANCODE_ESCAPE, false);
    ui.frame();
    CHECK(ui.ctx.focused() == nullptr); // focus was inside the hidden dialog
    CHECK(ui.ctx.focusableNodes().size() == 1);

    // Unhandled back reaches gameplay.
    ui.next();
    ui.in.onKey(SDL_SCANCODE_ESCAPE, true);
    ui.frame();
    CHECK(ui.in.pressed(SDL_SCANCODE_ESCAPE));
    int ctxBack = 0;
    ui.ctx.onBack = [&] { return ++ctxBack > 0; };
    CHECK(ui.ctx.back());
    CHECK(ctxBack == 1);
}

TEST_CASE("show / hide animate with tweens; removal is deferred") {
    Ui ui;
    auto& p = ui.ctx.root().add<UiPanel>().setSize(px(100), px(100));
    p.setId("p");
    p.show(UiTransition::SlideUp, 0.2f);
    CHECK(p.opacity == 0.0f);
    CHECK(p.translate.y > 0.0f);
    for (int i = 0; i < 20; ++i) ui.frame();
    CHECK(near(p.opacity, 1.0f));
    CHECK(near(p.translate.y, 0.0f));
    p.hide(UiTransition::Scale, 0.1f);
    CHECK(p.visible());
    CHECK_FALSE(p.shown());
    for (int i = 0; i < 10; ++i) ui.frame();
    CHECK_FALSE(p.visible());
    CHECK(p.opacity == 1.0f); // reset for the next show

    const u32 h = p.handle();
    CHECK(ui.ctx.byHandle(h) == &p);
    p.remove();
    CHECK(ui.ctx.find("p") == nullptr);
    ui.frame();
    CHECK(ui.ctx.byHandle(h) == nullptr);
    CHECK(ui.ctx.root().children().empty());
}

TEST_CASE("dropdown, text input and tooltips") {
    Ui ui;
    auto& col = ui.ctx.root().add<UiNode>().anchorTo(anchor::TopLeft, vec2(100, 100)).setGap(10);
    auto& dd = col.add<UiDropdown>(std::vector<std::string>{"1280x720", "1920x1080", "2560x1440"}, 1);
    auto& input = col.add<UiTextInput>("", "Name");
    auto& tipped = col.add<UiButton>("Hover me");
    tipped.setTooltip("A helpful tip");
    int changed = -1;
    dd.onChange([&](float v) { changed = static_cast<int>(v); });
    std::string submitted;
    input.onSubmit([&](const std::string& s) { submitted = s; });
    ui.frame();
    CHECK(dd.text() == "1920x1080");

    // Keyboard: open, move down, pick.
    ui.ctx.setFocus(&dd);
    ui.tapKey(SDL_SCANCODE_RETURN);
    CHECK(dd.open());
    REQUIRE(ui.ctx.popup());
    CHECK(ui.ctx.focusableNodes().size() == 3); // only the list
    ui.tapKey(SDL_SCANCODE_DOWN);
    ui.tapKey(SDL_SCANCODE_RETURN);
    CHECK_FALSE(dd.open());
    CHECK(changed == 2);
    CHECK(dd.text() == "2560x1440");
    CHECK(ui.ctx.focused() == &dd);
    // Back closes an open list without changing it.
    ui.tapKey(SDL_SCANCODE_RETURN);
    CHECK(dd.open());
    ui.tapKey(SDL_SCANCODE_ESCAPE);
    CHECK_FALSE(dd.open());
    CHECK(dd.selected() == 2);

    // Text input: click to focus, type, backspace, Enter submits.
    ui.click(input.screenRect().center());
    CHECK(input.editing());
    CHECK(ui.in.textInputWanted());
    ui.next();
    ui.in.onTextInput("Zoë");
    ui.in.onKey(SDL_SCANCODE_Z, true);
    ui.frame();
    CHECK_FALSE(ui.in.pressed(SDL_SCANCODE_Z)); // typing doesn't reach gameplay
    ui.tapKey(SDL_SCANCODE_BACKSPACE);
    CHECK(input.text() == "Zo");
    ui.tapKey(SDL_SCANCODE_RETURN);
    CHECK(submitted == "Zo");
    ui.click({1800, 1000}); // click elsewhere: stop editing
    CHECK_FALSE(input.editing());
    CHECK_FALSE(ui.in.textInputWanted());

    // Tooltip after hovering for the delay.
    ui.next();
    ui.moveMouse(tipped.screenRect().center());
    ui.frame();
    CHECK(ui.ctx.activeTooltip().empty());
    for (int i = 0; i < 40; ++i) {
        ui.next();
        ui.frame();
    }
    CHECK(ui.ctx.activeTooltip() == "A helpful tip");
    UiDrawList list;
    ui.ctx.draw(list, ui.screen);
    CHECK_FALSE(list.empty());
}

TEST_CASE("dialogue box: typewriter reveal, skip, continue and choices") {
    Ui ui;
    auto& box = ui.ctx.root().add<UiDialogueBox>();
    std::vector<int> chosen;
    box.onChoice([&](int i) { chosen.push_back(i); });
    box.say("Guard", "Halt! <color=#ff0>Who</color> goes there?");
    ui.frame();
    CHECK(box.typing());
    CHECK(ui.ctx.focused() == &box);
    CHECK(box.bodyLabel().visibleBytes < box.typewriter().text().size());
    ui.tapKey(SDL_SCANCODE_RETURN); // skips the reveal
    CHECK_FALSE(box.typing());
    CHECK(chosen.empty());
    ui.tapKey(SDL_SCANCODE_RETURN); // continues
    REQUIRE(chosen.size() == 1);
    CHECK(chosen[0] == -1);

    box.say("Guard", "Friend or foe?", {"Friend", "Foe"});
    box.skip();
    ui.frame();
    ui.frame();
    auto nodes = ui.ctx.focusableNodes();
    CHECK(nodes.size() == 3); // the box and two choices
    REQUIRE(ui.ctx.focused());
    CHECK(ui.ctx.focused()->text() == "Friend");
    ui.tapKey(SDL_SCANCODE_DOWN);
    ui.tapKey(SDL_SCANCODE_RETURN);
    REQUIRE(chosen.size() == 2);
    CHECK(chosen[1] == 1);
}

TEST_CASE("draw list: slanted lines, arcs and turned images are boxes that lie as they should") {
    using V = std::vector<UiVertex>;
    const auto near = [](vec2 a, vec2 b, float by = 0.01f) { return glm::length(a - b) < by; };
    const auto corners = [](const V& v) { return std::array{v[0], v[1], v[2], v[5]}; }; // round the box, from the upper left
    {
        UiDrawList list;
        list.line({10, 10}, {40, 50}, vec4(1), 4.0f, 9.0f); // 50 long
        REQUIRE(list.vertices().size() == 6);
        const auto c = corners(list.vertices());
        CHECK(c[0].halfSize == vec2(25, 2));
        CHECK(c[0].params.x == 2.0f); // no rounder than it is thick
        CHECK(c[0].params.w == UiDrawList::Shape);
        CHECK(near((c[0].position + c[2].position) * 0.5f, {25, 30}));
        CHECK(near(glm::normalize(c[1].position - c[0].position), {0.6f, 0.8f}));
        for (const UiVertex& v : c) { // a pixel more all round, for the soft edge, which the shader is told
            CHECK(std::abs(v.local.x) == doctest::Approx(26.0f));
            CHECK(std::abs(v.local.y) == doctest::Approx(3.0f));
        }
        list.line({10, 10}, {40, 10}, vec4(1), 4.0f); // a level one is a plain box, on the pixels it says
        REQUIRE(list.vertices().size() == 12);
        CHECK(list.vertices()[6].halfSize == vec2(15, 2));
        list.line({10, 10}, {10, 10}, vec4(1), 4.0f);
        list.line({10, 10}, {40, 50}, vec4(0), 4.0f);
        CHECK(list.vertices().size() == 12); // nothing to see
        CHECK(list.commands().size() == 1);
    }
    {
        // Every point of the ring's piece is inside its box, whichever way it is turned and however long it is.
        constexpr float kPi = 3.14159265f, radius = 40.0f, thick = 6.0f;
        const vec2 centre(100, 200);
        for (int from = 0; from < 12; ++from)
            for (const float length : {0.02f, 0.4f, 1.5f, kPi, 4.0f, 2.0f * kPi}) {
                const float a = static_cast<float>(from) * kPi / 6.0f;
                CAPTURE(from);
                CAPTURE(length);
                UiDrawList list;
                list.arc(centre, radius, thick, a, a + length, vec4(1));
                REQUIRE(list.vertices().size() == 6);
                const auto c = corners(list.vertices());
                CHECK(c[0].params.w == UiDrawList::Arc);
                CHECK(c[0].params.x == doctest::Approx(length * 0.5f));
                CHECK(c[0].halfSize == vec2(radius, thick * 0.5f));
                const vec2 right = glm::normalize(c[1].position - c[0].position), down = glm::normalize(c[3].position - c[0].position), size(glm::length(c[1].position - c[0].position), glm::length(c[3].position - c[0].position));
                int out = 0;
                for (int i = 0; i <= 40; ++i)
                    for (const float r : {radius - thick * 0.5f, radius + thick * 0.5f}) {
                        const float t = a + length * static_cast<float>(i) / 40.0f; // clockwise from straight up
                        const vec2 d = centre + r * vec2(std::sin(t), -std::cos(t)) - c[0].position;
                        out += glm::dot(d, right) < 0.0f || glm::dot(d, down) < 0.0f || glm::dot(d, right) > size.x || glm::dot(d, down) > size.y;
                    }
                CHECK(out == 0);
                // What the shader measures from: the ring's own middle.
                const vec2 zero = c[0].position - right * c[0].local.x - down * c[0].local.y;
                CHECK(near(zero, centre));
            }
        UiDrawList list;
        list.arc(centre, radius, thick, 1.0f, 0.5f, vec4(1), 1.0f, vec4(0, 0, 0, 1)); // the other way round is the same piece
        REQUIRE(list.vertices().size() == 6);
        CHECK(list.vertices()[0].params.x == doctest::Approx(0.25f));
        CHECK(list.vertices()[0].params.y == 1.0f);
        list.arc(centre, 0.0f, thick, 0.0f, 1.0f, vec4(1));
        list.arc(centre, radius, 0.0f, 0.0f, 1.0f, vec4(1));
        list.arc(centre, radius, thick, 1.0f, 1.0f, vec4(1));
        list.arc(centre, radius, thick, 0.0f, 1.0f, vec4(0));
        CHECK(list.vertices().size() == 6);
    }
    {
        UiDrawList list;
        list.imageTurned(nullptr, {50, 50}, {20, 10}, 3.14159265f * 0.5f, vec4(1), {0.25f, 0.0f}, {0.75f, 1.0f}); // a quarter turn to the right
        REQUIRE(list.vertices().size() == 6);
        const auto c = corners(list.vertices());
        CHECK(near(c[0].position, {55, 40}, 1.5f)); // its upper left is at the upper right now
        CHECK(near(c[1].position, {55, 60}, 1.5f)); // and a pixel more all round
        CHECK(near(c[2].position, {45, 60}, 1.5f));
        CHECK(near(c[0].uv, {0.25f, 0.0f}, 0.15f));
        CHECK(near(c[2].uv, {0.75f, 1.0f}, 0.15f));
        list.imageTurned(nullptr, {50, 50}, {0, 10}, 0.0f);
        CHECK(list.vertices().size() == 6);
    }
}

TEST_CASE("draw list: a turned picture, and water on a picture of heights") {
    UiDrawList list;
    list.imageTurned(nullptr, {100, 50}, {40, 20}, math::kPi * 0.5f);
    REQUIRE(list.vertices().size() == 6);
    vec2 lo(1e9f), hi(-1e9f);
    for (const UiVertex& v : list.vertices()) lo = glm::min(lo, v.position), hi = glm::max(hi, v.position);
    CHECK((lo.x + hi.x) * 0.5f == doctest::Approx(100.0f));
    CHECK((lo.y + hi.y) * 0.5f == doctest::Approx(50.0f));
    CHECK(hi.x - lo.x < hi.y - lo.y); // it stands on its end now
    CHECK(list.vertices()[0].halfSize == vec2(20, 10)); // and is shaded as it was
    list.imageTurned(nullptr, {0, 0}, {0, 20}, 1.0f);
    list.levels(nullptr, {0, 0}, {100, 100}, {}); // no heights, no water
    CHECK(list.vertices().size() == 6);
}

TEST_CASE("draw list: rounded rects, shadows, images, text and clip commands") {
    UiDrawList list;
    list.rect({0, 0}, {100, 50}, vec4(1), 8.0f, 2.0f, vec4(1, 0, 0, 1));
    list.shadow({0, 0}, {100, 50}, vec4(0, 0, 0, 0.5f), 8.0f, 10.0f);
    REQUIRE(list.commands().size() == 1);
    CHECK(list.vertices().size() == 12);
    CHECK(list.vertices()[0].params.x == 8.0f);
    CHECK(list.vertices()[0].params.y == 2.0f);
    CHECK(list.vertices()[0].halfSize == vec2(50, 25));
    CHECK(list.vertices()[6].params.w == UiDrawList::Shadow);
    list.pushClip({10, 10}, {20, 20});
    list.rect({0, 0}, {5, 5}, vec4(1));
    list.pushClip({0, 0}, {15, 15});
    CHECK(list.currentClip() == vec4(10, 10, 5, 5)); // nested clips intersect
    list.popClip();
    list.popClip();
    CHECK(list.commands().size() == 2);
    CHECK(list.commands()[1].clip == vec4(10, 10, 20, 20));
    list.text(layoutText("Hi", fmt(20)), {0, 0});
    CHECK(list.commands().back().font == testFont().get());
    CHECK(list.vertices().back().params.w == UiDrawList::Text);
    const size_t before = list.vertices().size();
    list.text(layoutText("Hi", fmt(20)), {0, 0}, 1.0f, 1); // reveal one byte
    CHECK(list.vertices().size() == before + 6);
    list.rect({0, 0}, {0, 10}, vec4(1)); // empty: nothing
    CHECK(list.vertices().size() == before + 6);
    list.clear();
    CHECK(list.empty());
}

TEST_CASE("gamepad: connection, buttons, sticks with dead zone, consumption") {
    Input in;
    CHECK(in.gamepadCount() == 0);
    in.onGamepadAdded(42);
    in.onGamepadAdded(7);
    CHECK(in.gamepadCount() == 2);
    CHECK(in.gamepadId(0) == 42);
    CHECK(in.gamepadsAddedThisFrame() == 2);
    in.beginFrame();
    CHECK(in.gamepadsAddedThisFrame() == 0);

    in.onGamepadButton(7, SDL_GAMEPAD_BUTTON_SOUTH, true);
    CHECK(in.pressed(SDL_GAMEPAD_BUTTON_SOUTH));
    CHECK(in.pressed(SDL_GAMEPAD_BUTTON_SOUTH, 1));
    CHECK_FALSE(in.pressed(SDL_GAMEPAD_BUTTON_SOUTH, 0));
    CHECK(in.lastDevice() == InputDevice::Gamepad);
    in.beginFrame();
    CHECK_FALSE(in.pressed(SDL_GAMEPAD_BUTTON_SOUTH));
    CHECK(in.held(SDL_GAMEPAD_BUTTON_SOUTH));
    CHECK(in.pressedSinceLastStep(SDL_GAMEPAD_BUTTON_SOUTH)); // latched for the fixed step
    in.consumeStepEdges();
    CHECK_FALSE(in.pressedSinceLastStep(SDL_GAMEPAD_BUTTON_SOUTH));
    in.onGamepadButton(7, SDL_GAMEPAD_BUTTON_SOUTH, false);
    CHECK(in.released(SDL_GAMEPAD_BUTTON_SOUTH));

    in.onGamepadAxis(42, SDL_GAMEPAD_AXIS_LEFTX, 0.1f);
    CHECK(in.leftStick().x == 0.0f); // inside the dead zone
    in.onGamepadAxis(42, SDL_GAMEPAD_AXIS_LEFTX, -1.0f);
    CHECK(near(in.leftStick().x, -1.0f));
    in.onGamepadAxis(42, SDL_GAMEPAD_AXIS_LEFTX, 0.6f);
    CHECK(near(in.axis(SDL_GAMEPAD_AXIS_LEFTX), (0.6f - 0.2f) / 0.8f));
    in.onGamepadAxis(7, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1.0f);
    CHECK(near(in.rightTrigger(), 1.0f));
    CHECK(near(in.rightTrigger(0), 0.0f));

    in.beginFrame();
    in.onGamepadButton(42, SDL_GAMEPAD_BUTTON_EAST, true);
    in.consumePress(SDL_GAMEPAD_BUTTON_EAST);
    CHECK_FALSE(in.pressed(SDL_GAMEPAD_BUTTON_EAST));
    CHECK(in.held(SDL_GAMEPAD_BUTTON_EAST));

    in.onGamepadRemoved(42);
    CHECK(in.gamepadCount() == 1);
    CHECK(in.gamepadsRemovedThisFrame() == 1);
    CHECK_FALSE(in.held(SDL_GAMEPAD_BUTTON_EAST));
    // Events from an unknown pad add it.
    in.onGamepadButton(99, SDL_GAMEPAD_BUTTON_START, true);
    CHECK(in.gamepadCount() == 2);
    // Invalid buttons are ignored.
    in.onGamepadButton(99, SDL_GAMEPAD_BUTTON_INVALID, true);
    CHECK_FALSE(in.held(SDL_GAMEPAD_BUTTON_INVALID));

    // Keys: consumePress hides the press only.
    in.beginFrame();
    in.onKey(SDL_SCANCODE_E, true);
    in.consumePress(SDL_SCANCODE_E);
    CHECK_FALSE(in.pressed(SDL_SCANCODE_E));
    CHECK_FALSE(in.pressedSinceLastStep(SDL_SCANCODE_E));
    CHECK(in.held(SDL_SCANCODE_E));
    in.blockMouse();
    in.onMouseButton(MouseButton::Left, true);
    CHECK_FALSE(in.held(MouseButton::Left));
    CHECK(in.rawHeld(MouseButton::Left));
    in.beginFrame();
    CHECK(in.held(MouseButton::Left));
}

TEST_CASE("gamepad drives UI navigation: d-pad, stick, A and B") {
    Ui ui;
    auto& col = ui.ctx.root().add<UiNode>().anchorTo(anchor::Center).setGap(10);
    auto& a = col.add<UiButton>("A");
    auto& b = col.add<UiButton>("B");
    int clicked = 0;
    b.onClick([&] { ++clicked; });
    bool backed = false;
    col.onBack([&] { return backed = true; });
    ui.in.onGamepadAdded(1);
    auto pad = [&](GamepadButton btn) {
        ui.next();
        ui.in.onGamepadButton(1, btn, true);
        ui.frame();
        ui.next();
        ui.in.onGamepadButton(1, btn, false);
        ui.frame();
    };
    ui.frame();
    pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    CHECK(ui.ctx.focused() == &a);
    // Stick past the threshold moves once, then repeats only after the delay.
    ui.next();
    ui.in.onGamepadAxis(1, SDL_GAMEPAD_AXIS_LEFTY, 0.9f);
    ui.frame();
    CHECK(ui.ctx.focused() == &b);
    ui.next();
    ui.in.onGamepadAxis(1, SDL_GAMEPAD_AXIS_LEFTY, 0.0f);
    ui.frame();
    ui.next();
    ui.in.onGamepadButton(1, SDL_GAMEPAD_BUTTON_SOUTH, true);
    ui.frame();
    CHECK(clicked == 1);
    CHECK_FALSE(ui.in.pressed(SDL_GAMEPAD_BUTTON_SOUTH)); // consumed
    ui.next();
    ui.in.onGamepadButton(1, SDL_GAMEPAD_BUTTON_SOUTH, false);
    ui.frame();
    pad(SDL_GAMEPAD_BUTTON_EAST);
    CHECK(backed);
}

TEST_CASE("Luau bindings build menus and wire callbacks") {
    World world;
    PhysicsWorld physics(world);
    ScriptEngine scripts(world, physics);
    Ui ui;
    scripts.setUi(&ui.ctx);
    REQUIRE(scripts.run(R"(
        ui.panel{id = "menu", anchor = "center", padding = 24, gap = 12, width = 400, children = {
            ui.label{id = "title", text = "<b>Menu</b>", fontSize = 40},
            ui.label{id = "status", text = "idle"},
            ui.button{id = "play", text = "Play", onClick = function()
                ui.find("status"):setText("playing")
            end},
            ui.slider{id = "vol", min = 0, max = 10, step = 1, value = 3, onChange = function(v)
                ui.find("status"):setText("vol " .. v)
            end},
            ui.toggle{id = "fs", text = "Fullscreen"},
            ui.dropdown{id = "res", options = {"a", "b", "c"}, value = 2},
            ui.node{id = "row", direction = "row", gap = 8, width = "fill"},
        }}
        local menu = ui.find("menu")
        assert(menu:type() == "panel")
        assert(menu:find("play"):text() == "Play")
        assert(ui.find("vol"):value() == 3)
        assert(ui.find("res"):text() == "c")
        assert(ui.find("nothing") == nil)
        assert(ui.find("play") == ui.find("play"))
        ui.find("row"):add(ui.button("Extra"))
    )", "ui_test"));
    UiNode* menu = ui.ctx.find("menu");
    REQUIRE(menu);
    CHECK(menu->children().size() == 7);
    CHECK(menu->layout.absolute);
    CHECK(menu->layout.width.value == 400.0f);
    CHECK(ui.ctx.find("row")->children().size() == 1);
    CHECK(ui.ctx.root().children().size() == 1); // children were moved out of the root

    ui.ctx.find("play")->click();
    CHECK(ui.ctx.find("status")->text() == "playing");
    ui.ctx.setFocus(ui.ctx.find("vol"));
    ui.frame();
    ui.tapKey(SDL_SCANCODE_RIGHT);
    CHECK(ui.ctx.find("status")->text() == "vol 4");

    REQUIRE(scripts.run(R"(ui.find("menu"):hide("fade", 0.1))", "ui_hide"));
    for (int i = 0; i < 12; ++i) ui.frame();
    CHECK_FALSE(menu->visible());

    // Errors in callbacks are reported, not thrown.
    REQUIRE(scripts.run(R"(ui.button{id = "bad", onClick = function() error("boom") end})", "ui_err"));
    const size_t errors = scripts.errorCount();
    ui.ctx.find("bad")->click();
    CHECK(scripts.errorCount() == errors + 1);
    // Removed nodes raise a script error instead of crashing.
    REQUIRE(scripts.run(R"(ui.find("bad"):remove())", "ui_rm"));
    ui.frame();
    CHECK_FALSE(scripts.run(R"(local n = ui.button("x"); n:remove(); n:setText("y"))", "ui_gone"));
    CHECK(scripts.lastError().find("removed") != std::string::npos);
}

TEST_CASE("UI callbacks run on the budget their script set") {
    const auto dir = std::filesystem::temp_directory_path() / ("sd_ui_budget_" + std::to_string(SDL_GetTicksNS()));
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "menu.luau", std::ios::binary) << R"(
local S = {}
function S.start(self)
    script.setBudget(5)
    ui.label{id = "status", text = "idle"}
    ui.button{id = "slow", onClick = function()
        local t = os.clock()
        while os.clock() - t < 0.1 do end
        ui.find("status"):setText("done")
    end}
end
return S
)";
    assets::setRoot(dir.string());
    {
        World world;
        PhysicsWorld physics(world);
        ScriptEngine scripts(world, physics);
        scripts.setCallBudget(0.02);
        Ui ui;
        scripts.setUi(&ui.ctx);
        world.add<Script>(world.create("Menu"), Script{"menu.luau"});
        scripts.update(1.0f / 60.0f);
        REQUIRE(ui.ctx.find("slow"));
        ui.ctx.find("slow")->click();
        CHECK(ui.ctx.find("status")->text() == "done");
        CHECK(scripts.errorCount() == 0);
    }
    assets::setRoot("");
    std::filesystem::remove_all(dir);
}

TEST_CASE("Luau ui props: offsets and pivots as {x, y} tables, edges as tables") {
    // Regression: toVec2 read the table at a relative index after pushing onto the stack,
    // so `offset = {x, y}` crashed (found by games/lamplit).
    World world;
    PhysicsWorld physics(world);
    ScriptEngine scripts(world, physics);
    Ui ui;
    scripts.setUi(&ui.ctx);
    REQUIRE(scripts.run(R"(
        ui.panel{id = "p", anchor = "topright", offset = {-24, 30}, pivot = {1, 0}, padding = {1, 2, 3, 4}, margin = {5, 6}}
        ui.find("p"):set{offset = {7, 8}}
    )", "ui_vec2"));
    UiNode* p = ui.ctx.find("p");
    REQUIRE(p);
    CHECK(p->layout.offset == vec2(7.0f, 8.0f));
    CHECK(p->layout.pivot == vec2(1.0f, 0.0f));
    CHECK(p->layout.padding.left == 1.0f);
    CHECK(p->layout.padding.bottom == 4.0f);
    CHECK(p->layout.margin.left == 5.0f);
    CHECK(p->layout.margin.top == 6.0f);

    // Per-state backgrounds, border and shadow.
    REQUIRE(scripts.run(R"(
        ui.button{id = "b", text = "Tab", background = "#102030", hoverBackground = "#203040",
                  pressedBackground = "#304050", disabledBackground = "#405060",
                  borderColor = "#ff0000", borderWidth = 3, shadow = false}
        ui.panel{id = "q", shadow = "#00000080"}
    )", "ui_states"));
    UiNode* b = ui.ctx.find("b");
    REQUIRE(b);
    CHECK(b->style.normal.background.r == doctest::Approx(0x10 / 255.0f));
    CHECK(b->style.hover.background.r == doctest::Approx(0x20 / 255.0f));
    CHECK(b->style.focused.background.r == doctest::Approx(0x20 / 255.0f));
    CHECK(b->style.pressed.background.r == doctest::Approx(0x30 / 255.0f));
    CHECK(b->style.disabled.background.r == doctest::Approx(0x40 / 255.0f));
    CHECK(b->style.hover.border == vec4(1, 0, 0, 1));
    CHECK(b->style.disabled.borderWidth == 3.0f);
    CHECK(b->style.shadowColor.a == 0.0f);
    CHECK(ui.ctx.find("q")->style.shadowColor.a == doctest::Approx(0x80 / 255.0f));

    // Reordering siblings (sorting a list in place).
    REQUIRE(scripts.run(R"(
        local list = ui.node{id = "list", children = {ui.label{id = "a"}, ui.label{id = "b"}, ui.label{id = "c"}}}
        assert(ui.find("c"):index() == 3)
        ui.find("c"):setIndex(1)
        assert(ui.find("c"):index() == 1 and ui.find("a"):index() == 2)
    )", "ui_index"));
    CHECK(ui.ctx.find("list")->children()[0]->id() == "c");
}

TEST_CASE("Luau ui.image: pictures with tint, and 9-slice backgrounds on any node") {
    // games/lamplit needed icons and framed panels from Luau; there was no image constructor.
    World world;
    PhysicsWorld physics(world);
    ScriptEngine scripts(world, physics);
    Ui ui;
    scripts.setUi(&ui.ctx);
    std::vector<std::string> loaded;
    const ui::TextureLoader previous = ui::defaultTextureLoader();
    ui::setDefaultTextureLoader([&loaded](const std::string& path) {
        loaded.push_back(path);
        return TextureRef{}; // no GPU here: the path is what we check
    });
    REQUIRE(scripts.run(R"(
        local row = ui.node{id = "row", direction = "row", children = {
            ui.image{id = "icon", image = "ui/icon_glow.png", width = 48, height = 48, tint = "#ff800080",
                     preserveAspect = true},
        }}
        assert(ui.find("icon"):type() == "image")
        ui.panel{id = "framed", image = "ui/panel_frame.png", slice = 32, sliceScale = 0.5, background = "#ffffff"}
        ui.image{id = "nine", image = "ui/row_frame.png", nineSlice = true, slice = {1, 2, 3, 4}}
        ui.find("icon"):set{image = "ui/icon_ember.png", tint = "#ffffff"}
    )", "ui_image"));
    ui::setDefaultTextureLoader(previous);

    auto* icon = dynamic_cast<UiImage*>(ui.ctx.find("icon"));
    REQUIRE(icon);
    CHECK(icon->parent() == ui.ctx.find("row"));
    CHECK(icon->path == "ui/icon_ember.png");
    CHECK(icon->tint == vec4(1.0f));
    CHECK(icon->preserveAspect);
    CHECK(icon->layout.width.value == 48.0f);
    auto* nine = dynamic_cast<UiImage*>(ui.ctx.find("nine"));
    REQUIRE(nine);
    CHECK(nine->nineSlice);
    CHECK(nine->style.imageSlice == vec4(1, 2, 3, 4));
    UiNode* framed = ui.ctx.find("framed");
    REQUIRE(framed);
    CHECK(framed->style.imageSlice == vec4(32.0f));
    CHECK(framed->style.imageScale == 0.5f);
    CHECK(loaded == std::vector<std::string>{"ui/icon_glow.png", "ui/panel_frame.png", "ui/row_frame.png",
                                             "ui/icon_ember.png"});
    // A tint before the change was half-transparent orange.
    REQUIRE(scripts.run(R"(ui.image{id = "t", tint = "#ff800080"})", "ui_tint"));
    CHECK(dynamic_cast<UiImage*>(ui.ctx.find("t"))->tint.a == doctest::Approx(0x80 / 255.0f));
}

TEST_CASE("Luau ui.image: the image path stays inside the assets folder") {
    World world;
    PhysicsWorld physics(world);
    ScriptEngine scripts(world, physics);
    Ui ui;
    scripts.setUi(&ui.ctx);
    std::vector<std::string> loaded;
    const ui::TextureLoader previous = ui::defaultTextureLoader();
    ui::setDefaultTextureLoader([&loaded](const std::string& path) {
        loaded.push_back(path);
        return TextureRef{};
    });
    for (const char* bad : {"ui.image{image = '../../secret.png'}", "ui.panel{image = '/etc/x.png'}",
                            "ui.image{id = 'ok', image = 'ui/a.png'}; ui.find('ok'):set{image = 'ui/../../b.png'}",
                            "ui.image{image = 'C:/x.png'}"}) {
        CAPTURE(bad);
        CHECK_FALSE(scripts.run(bad, "ui_image_path"));
        CHECK(scripts.lastError().find("not a path inside the assets folder") != std::string::npos);
    }
    CHECK(scripts.run("ui.image{image = ''}", "ui_image_empty")); // no picture
    ui::setDefaultTextureLoader(previous);
    CHECK(loaded == std::vector<std::string>{"ui/a.png"});
}

TEST_CASE("labels and buttons cache their text layout but follow every change") {
    Ui ui;
    auto& col = ui.ctx.root().add<UiNode>();
    col.setAlign(UiAlign::Start); // children at their natural width
    auto& l = col.add<UiLabel>("12");
    auto& b = col.add<UiButton>("Buy");
    ui.frame();
    const float w1 = l.rect().size.x, bw1 = b.rect().size.x;
    ui.frame(); // cached: same result
    CHECK(l.rect().size.x == w1);
    l.setText("12,345,678"); // longer text, wider label
    b.setText("Buy x100");
    ui.frame();
    CHECK(l.rect().size.x > w1);
    CHECK(b.rect().size.x > bw1);
    const float w2 = l.rect().size.x;
    l.fontSize = 56.0f; // format change
    ui.frame();
    CHECK(l.rect().size.x > w2 * 1.5f);
    l.setText("12");
    l.fontSize = 0.0f;
    ui.frame();
    CHECK(l.rect().size.x == doctest::Approx(w1));
    // Wrapping width is part of the key: a narrow parent wraps the same text onto more lines.
    auto& narrow = ui.ctx.root().add<UiNode>();
    narrow.setWidth(px(60));
    auto& wrapped = narrow.add<UiLabel>("one two three four five");
    ui.frame();
    const float tall = wrapped.rect().size.y;
    narrow.setWidth(px(1000));
    ui.frame();
    CHECK(wrapped.rect().size.y < tall);
}

TEST_CASE("button text: every line is centred") {
    Ui ui;
    auto& b = ui.ctx.root().add<UiButton>("A much wider first line\nX");
    b.setWidth(px(600));
    ui.frame();
    UiDrawList list;
    ui.ctx.draw(list, ui.screen);
    // The last glyph quad is the "X": it sits in the middle of the button, not at the left
    // edge of the text block.
    REQUIRE(list.vertices().size() >= 6);
    float minX = 1e9f, maxX = -1e9f;
    for (size_t i = list.vertices().size() - 6; i < list.vertices().size(); ++i) {
        minX = std::min(minX, list.vertices()[i].position.x);
        maxX = std::max(maxX, list.vertices()[i].position.x);
    }
    const UiRect r = b.screenRect();
    CHECK((minX + maxX) * 0.5f == doctest::Approx(r.pos.x + r.size.x * 0.5f).epsilon(0.02));
}

TEST_CASE("Luau ui calls fail cleanly without a context; callbacks outlive the engine safely") {
    World world;
    PhysicsWorld physics(world);
    Ui ui;
    {
        ScriptEngine scripts(world, physics);
        CHECK_FALSE(scripts.run(R"(ui.button("x"))", "no_ui"));
        scripts.setUi(&ui.ctx);
        REQUIRE(scripts.run(R"(ui.button{id = "b", onClick = function() end})", "ui"));
    }
    UiNode* b = ui.ctx.find("b");
    REQUIRE(b);
    b->click(); // the engine is gone: a no-op
}

} // TEST_SUITE
