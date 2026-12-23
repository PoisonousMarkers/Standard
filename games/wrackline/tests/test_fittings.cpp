// What the menus are dressed with must not get in the way: it takes no click, no room and no text from the page.
#include "Fittings.h"
#include <Standard.h>
#include <doctest/doctest.h>

using namespace wl;

namespace {
struct Page {
    Scene scene;
    Input in;
    UiNode& root = scene.ui().root();
    Page() {
        UiTheme t = scene.ui().theme();
        t.font = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-Medium.ttf");
        t.bold = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-SemiBold.ttf");
        REQUIRE(t.font);
        scene.ui().setTheme(t);
    }
    void frames(vec2 size, int n = 2) {
        for (int i = 0; i < n; ++i) scene.ui().update(in, size, 1.0f / 60.0f);
    }
};
} // namespace

TEST_CASE("fittings: a page that is too tall is shown smaller, all of it") {
    Page p;
    UiNode& all = p.root.add<UiNode>();
    all.layout.absolute = true;
    all.setSize(percent(100), percent(100)).setAlign(UiAlign::Center).setJustify(UiJustify::Center).setPadding(UiEdges(0.0f));
    UiNode& page = all.add<UiNode>();
    page.setSize(px(600.0f), px(1000.0f));
    fitIn(page);
    p.frames({1920.0f, 1200.0f});
    CHECK(page.scale == 1.0f);
    CHECK(page.rect().size.y == doctest::Approx(1000.0f));
    p.frames({1920.0f, 800.0f});
    CHECK(page.screenRect().pos.y >= 0.0f);
    CHECK(page.screenRect().max().y <= 800.0f);
    CHECK(page.screenRect().center().x == doctest::Approx(960.0f));
    p.frames({1920.0f, 1200.0f});
    CHECK(page.scale == 1.0f);
    CHECK(page.translate == vec2(0.0f));
}

TEST_CASE("fittings: surfaces take no room") {
    Page p;
    UiNode &plain = p.root.add<UiNode>(), &dressed = p.root.add<UiNode>();
    panelLook(dressed);
    frame(dressed);
    fitIn(dressed);
    for (UiNode* n : {&plain, &dressed}) {
        n->setPadding(UiEdges(10.0f)).setGap(10.0f);
        label(*n, "Bolts", 20.0f, kCream);
        label(*n, "Wiring", 20.0f, kCream);
    }
    p.frames({1920.0f, 1080.0f});
    CHECK(plain.rect().size.y > 20.0f);
    CHECK(dressed.rect().size.y == doctest::Approx(plain.rect().size.y));
}

TEST_CASE("fittings: key hints take the room of their lines") {
    Page p;
    KeyHints& hints = p.root.add<KeyHints>();
    hints.anchorTo(anchor::TopLeft); // as wide as it has to be
    hints.setText("Esc  close");
    p.frames({1920.0f, 1080.0f});
    const vec2 one = hints.rect().size;
    CHECK(one.x > 60.0f);
    hints.setText("Enter or click  take     Esc  close");
    p.frames({1920.0f, 1080.0f});
    CHECK(hints.rect().size.x > 2.0f * one.x);
    CHECK(hints.rect().size.y == doctest::Approx(one.y));
    hints.setText("Enter  take\nEsc  close");
    p.frames({1920.0f, 1080.0f});
    CHECK(hints.rect().size.y == doctest::Approx(2.0f * one.y));
    hints.setText("");
    p.frames({1920.0f, 1080.0f});
}

TEST_CASE("fittings: a name of one line gets smaller, and then shorter, to fit") {
    UiContext ui;
    OneLine& name = ui.root().add<OneLine>();
    name.setFontSize(20.0f);
    name.say("Long magazine 2", "Long magazine");
    CHECK(name.text() == "Long magazine 2");
    const TextLayout whole = name.fitted(ui, 1000.0f);
    CHECK(whole.size.x < 1000.0f);
    if (whole.size.x <= 0.0f) return; // no font here
    CHECK(name.fitted(ui, whole.size.x * 0.9f).size.x <= whole.size.x * 0.9f);
    CHECK(name.fitted(ui, whole.size.x * 0.4f).size.x <= whole.size.x * 0.4f);
}
