#include <ostream>
#include <doctest/doctest.h>
#include "render/Overlay2D.h"
#include "render/Typewriter.h"
#include <string>

using namespace sd;

namespace {
// Digits, space and the letters a-e, g, h, n, o, u advance 6 font pixels in stb_easy_font.
constexpr float kAdv = 6.0f;
} // namespace

TEST_CASE("wrapText: basic word wrap") {
    Overlay2D ov;
    // scale 1, 11 chars max ("abcde abcde" = 66 px).
    auto lines = ov.wrapText("abcde abcde abc abd", 11 * kAdv, 1.0f);
    REQUIRE(lines.size() == 2);
    CHECK(lines[0] == "abcde abcde");
    CHECK(lines[1] == "abc abd");

    // Scale is applied: at scale 2 the same width holds half as many chars.
    lines = ov.wrapText("abcde abcde", 11 * kAdv, 2.0f);
    REQUIRE(lines.size() == 2);
    CHECK(lines[0] == "abcde");
    CHECK(lines[1] == "abcde");

    // Every line fits the width.
    std::string para = "the quick brown fox jumps over the lazy dog and keeps on running far away";
    for (const auto& l : ov.wrapText(para, 100.0f, 2.0f)) CHECK(ov.measureText(l, 2.0f).x <= 100.0f);
}

TEST_CASE("wrapText: long words are split by characters") {
    Overlay2D ov;
    auto lines = ov.wrapText("ab 0123456789 cd", 4 * kAdv, 1.0f);
    REQUIRE(lines.size() == 5);
    CHECK(lines[0] == "ab");
    CHECK(lines[1] == "0123");
    CHECK(lines[2] == "4567");
    CHECK(lines[3] == "89");
    CHECK(lines[4] == "cd");

    // A word that just fits is not split.
    lines = ov.wrapText("0123", 4 * kAdv, 1.0f);
    REQUIRE(lines.size() == 1);
    CHECK(lines[0] == "0123");
}

TEST_CASE("wrapText: explicit newlines and blank lines") {
    Overlay2D ov;
    auto lines = ov.wrapText("one\n\ntwo three", 0.0f, 2.0f);
    REQUIRE(lines.size() == 3);
    CHECK(lines[0] == "one");
    CHECK(lines[1] == "");
    CHECK(lines[2] == "two three");

    lines = ov.wrapText("a\n", 100.0f, 1.0f);
    REQUIRE(lines.size() == 2);
    CHECK(lines[1] == "");

    CHECK(ov.wrapText("", 100.0f, 1.0f).empty());
}

TEST_CASE("wrapText: no trailing spaces") {
    Overlay2D ov;
    for (const auto& l : ov.wrapText("aaa   bbb   ccc   \nddd   ", 7 * kAdv, 1.0f)) {
        CHECK_FALSE(l.empty());
        CHECK(l.back() != ' ');
    }
    auto lines = ov.wrapText("aaa   bbb", 0.0f, 1.0f);
    REQUIRE(lines.size() == 1);
    CHECK(lines[0] == "aaa   bbb"); // inner spacing kept when it fits
}

TEST_CASE("wrapText: maxWidth <= 0 disables wrapping") {
    Overlay2D ov;
    std::string s = "a fairly long line that would otherwise wrap many times";
    auto lines = ov.wrapText(s, 0.0f, 2.0f);
    REQUIRE(lines.size() == 1);
    CHECK(lines[0] == s);
    CHECK(ov.wrapText(s, -5.0f, 2.0f).size() == 1);
}

TEST_CASE("measureWrapped matches line count and line height") {
    Overlay2D ov;
    TextStyle st;
    st.scale = 2.0f;
    std::string s = "abcde abcde abc abd ebd cab";
    const float w = 11 * kAdv * 2.0f;
    auto lines = ov.wrapText(s, w, st.scale);
    vec2 size = ov.measureWrapped(s, w, st);
    CHECK(size.y == doctest::Approx(12.0f * 2.0f * static_cast<float>(lines.size())));
    CHECK(size.x <= w);
    float widest = 0;
    for (const auto& l : lines) widest = std::max(widest, ov.measureText(l, 2.0f).x);
    CHECK(size.x == doctest::Approx(widest));

    // Single line matches measureText.
    CHECK(ov.measureWrapped("hello", 0.0f, st).x == doctest::Approx(ov.measureText("hello", 2.0f).x));
    CHECK(ov.measureWrapped("hello", 0.0f, st).y == doctest::Approx(ov.measureText("hello", 2.0f).y));

    // Line spacing scales the pitch between lines, not the last line.
    st.lineSpacing = 1.5f;
    vec2 spaced = ov.measureWrapped("a\nb\nc", 0.0f, st);
    CHECK(spaced.y == doctest::Approx(24.0f * (1.0f + 2 * 1.5f)));
    CHECK(ov.measureWrapped("", 100.0f, st) == vec2(0.0f));
}

TEST_CASE("Typewriter progression without punctuation pauses") {
    Typewriter tw;
    tw.charsPerSecond = 10.0f;
    tw.punctuationPause = 0.0f;
    tw.start("ab. cd");
    CHECK(tw.visibleChars() == 0);
    CHECK_FALSE(tw.done());
    tw.update(0.05f);
    CHECK(tw.visibleChars() == 0);
    tw.update(0.06f);
    CHECK(tw.visibleChars() == 1);
    tw.update(0.25f);
    CHECK(tw.visibleChars() == 3);
    tw.update(0.3f);
    CHECK(tw.visibleChars() == 6);
    CHECK(tw.done());
    tw.update(1.0f);
    CHECK(tw.visibleChars() == 6);
    CHECK(tw.text() == "ab. cd");
}

TEST_CASE("Typewriter punctuation pause") {
    Typewriter tw;
    tw.charsPerSecond = 10.0f;
    tw.punctuationPause = 0.5f;
    tw.start("a, b");
    tw.update(0.21f); // 'a' at 0.1, ',' at 0.2
    CHECK(tw.visibleChars() == 2);
    tw.update(0.3f); // 0.51: still pausing after ','
    CHECK(tw.visibleChars() == 2);
    tw.update(0.3f); // 0.81 >= 0.2 + 0.5 + 0.1
    CHECK(tw.visibleChars() == 3);
    tw.update(0.1f);
    CHECK(tw.done());

    // Restart resets progress.
    tw.start("x");
    CHECK(tw.visibleChars() == 0);
}

TEST_CASE("Typewriter skip and done") {
    Typewriter tw;
    tw.start("Hello there. General.");
    CHECK_FALSE(tw.done());
    tw.skip();
    CHECK(tw.done());
    CHECK(tw.visibleChars() == tw.text().size());

    tw.start("");
    CHECK(tw.done());

    tw.charsPerSecond = 0.0f;
    tw.start("instant");
    tw.update(0.0f);
    CHECK(tw.done());
}

TEST_CASE("textBlock with visibleChars") {
    Overlay2D ov;
    TextStyle st;
    std::string s = "hello world, this wraps";
    vec2 full = ov.measureWrapped(s, 80.0f, st);
    vec2 r = ov.textBlock({10, 10}, s, 80.0f, st, 0);
    CHECK(ov.vertices().empty());
    CHECK(r == full);

    ov.textBlock({10, 10}, s, 80.0f, st);
    size_t all = ov.vertices().size();
    CHECK(all > 0);
    ov.clear();
    ov.textBlock({10, 10}, s, 80.0f, st, 5);
    size_t partial = ov.vertices().size();
    CHECK(partial > 0);
    CHECK(partial < all);
    ov.clear();
    ov.textBlock({10, 10}, s, 80.0f, st, s.size());
    CHECK(ov.vertices().size() == all);

    // A shadow doubles the geometry.
    ov.clear();
    st.shadowColor = {0, 0, 0, 0.5f};
    ov.textBlock({10, 10}, s, 80.0f, st);
    CHECK(ov.vertices().size() == all * 2);
}

namespace {
void bounds(const Overlay2D& ov, size_t from, size_t to, vec2& mn, vec2& mx) {
    mn = vec2(1e9f);
    mx = vec2(-1e9f);
    for (size_t i = from; i < to; ++i) {
        mn = glm::min(mn, ov.vertices()[i].position);
        mx = glm::max(mx, ov.vertices()[i].position);
    }
}
} // namespace

TEST_CASE("Center alignment centres each line") {
    Overlay2D ov;
    TextStyle st;
    st.align = TextAlign::Center;
    // Symmetric glyph check: line "0" vs line "000"; draw each line separately to get bounds.
    ov.textBlock({200, 50}, "000", 0.0f, st);
    vec2 mn, mx;
    bounds(ov, 0, ov.vertices().size(), mn, mx);
    float w = ov.measureText("000", st.scale).x;
    CHECK(mn.x >= 200.0f - w * 0.5f - 0.01f);
    CHECK(mx.x <= 200.0f + w * 0.5f + 0.01f);

    // Two lines of different widths: each starts at centre - width / 2.
    ov.clear();
    ov.textBlock({200, 50}, "0\n00000", 0.0f, st);
    size_t firstLine = ov.vertices().size();
    ov.clear();
    ov.text({0, 0}, "0", vec4(1), st.scale);
    size_t zeroVerts = ov.vertices().size();
    CHECK(firstLine > zeroVerts);
    ov.clear();
    ov.textBlock({200, 50}, "0\n00000", 0.0f, st);
    bounds(ov, 0, zeroVerts, mn, mx);
    float w1 = ov.measureText("0", st.scale).x;
    float glyphMinX = 0, glyphMaxX = 0;
    {
        Overlay2D ref;
        ref.text({0, 0}, "0", vec4(1), st.scale);
        vec2 a, b;
        bounds(ref, 0, ref.vertices().size(), a, b);
        glyphMinX = a.x;
        glyphMaxX = b.x;
    }
    CHECK(mn.x == doctest::Approx(200.0f - w1 * 0.5f + glyphMinX));
    CHECK(mx.x == doctest::Approx(200.0f - w1 * 0.5f + glyphMaxX));
    bounds(ov, zeroVerts, ov.vertices().size(), mn, mx);
    float w5 = ov.measureText("00000", st.scale).x;
    CHECK(mn.x == doctest::Approx(200.0f - w5 * 0.5f + glyphMinX));
    CHECK(mn.y >= 50.0f + 12.0f * st.scale - 0.01f); // second line is one pitch down

    // Right alignment ends at pos.x.
    ov.clear();
    st.align = TextAlign::Right;
    ov.textBlock({300, 0}, "00000", 0.0f, st);
    bounds(ov, 0, ov.vertices().size(), mn, mx);
    CHECK(mn.x == doctest::Approx(300.0f - w5 + glyphMinX));

    // textCentered centres the block vertically too.
    ov.clear();
    ov.textCentered({100, 100}, "0", st);
    bounds(ov, 0, ov.vertices().size(), mn, mx);
    CHECK(mn.x == doctest::Approx(100.0f - w1 * 0.5f + glyphMinX));
    CHECK(mn.y >= 100.0f - 12.0f);
    CHECK(mx.y <= 100.0f + 12.0f);
}

TEST_CASE("fullscreenFade draws last after finalize; clear resets") {
    Overlay2D ov;
    ov.setLinearOutput(false);
    ov.fullscreenFade({1, 0, 0, 0.5f});
    ov.rect({0, 0}, {10, 10}, {0, 1, 0, 1});
    ov.fullscreenFade({0, 0, 1, 0.25f});
    ov.text({0, 0}, "hi");
    CHECK(ov.vertices().size() > 6);
    size_t before = ov.vertices().size();
    ov.finalize({640, 480});
    REQUIRE(ov.vertices().size() == before + 12);
    const auto& v = ov.vertices();
    for (size_t i = before; i < before + 6; ++i) CHECK(v[i].color == vec4(1, 0, 0, 0.5f));
    for (size_t i = before + 6; i < before + 12; ++i) CHECK(v[i].color == vec4(0, 0, 1, 0.25f));
    vec2 mn, mx;
    bounds(ov, before, before + 6, mn, mx);
    CHECK(mn == vec2(0.0f));
    CHECK(mx == vec2(640, 480));

    // finalize consumes the fades.
    ov.finalize({640, 480});
    CHECK(ov.vertices().size() == before + 12);

    ov.fullscreenFade({0, 0, 0, 1});
    ov.clear();
    CHECK(ov.vertices().empty());
    ov.finalize({640, 480});
    CHECK(ov.vertices().empty());
}
