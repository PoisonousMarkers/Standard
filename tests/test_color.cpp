#include <doctest/doctest.h>
#include "render/Color.h"

using namespace sd;

TEST_SUITE("color") {

TEST_CASE("color::toLinear maps the endpoints 0 and 1 to themselves") {
    CHECK(color::toLinear(0.0f) == doctest::Approx(0.0f));
    CHECK(color::toLinear(1.0f) == doctest::Approx(1.0f));
}

TEST_CASE("color::toLinear converts sRGB mid grey 0.5 to about 0.214") {
    CHECK(color::toLinear(0.5f) == doctest::Approx(0.21404f).epsilon(1e-3));
    // Another reference point from the sRGB curve: 0.735 -> ~0.5.
    CHECK(color::toLinear(0.735357f) == doctest::Approx(0.5f).epsilon(1e-3));
}

TEST_CASE("color::toLinear linear segment below the 0.04045 knee divides by 12.92") {
    CHECK(color::toLinear(0.02f) == doctest::Approx(0.02f / 12.92f));
    CHECK(color::toLinear(0.04045f) == doctest::Approx(0.04045f / 12.92f));
}

TEST_CASE("color::toLinear is continuous across the 0.04045 knee") {
    const float knee = 0.04045f;
    float below = color::toLinear(knee - 1e-5f);
    float at = color::toLinear(knee);
    float above = color::toLinear(knee + 1e-5f);
    CHECK(at == doctest::Approx(0.0031308f).epsilon(1e-3));
    CHECK(above - at == doctest::Approx(at - below).epsilon(0.05));
    CHECK(std::abs(above - below) < 1e-5f);
}

TEST_CASE("color::toLinear is monotonically increasing over 0..1") {
    float prev = color::toLinear(0.0f);
    for (int i = 1; i <= 255; ++i) {
        float v = color::toLinear(static_cast<float>(i) / 255.0f);
        CHECK(v > prev);
        prev = v;
    }
}

TEST_CASE("color::toLinear vec3 converts each channel independently") {
    vec3 c = color::toLinear(vec3(0.0f, 0.5f, 1.0f));
    CHECK(c.r == doctest::Approx(0.0f));
    CHECK(c.g == doctest::Approx(color::toLinear(0.5f)));
    CHECK(c.b == doctest::Approx(1.0f));
}

TEST_CASE("color::toLinear vec4 passes alpha through unchanged") {
    vec4 c = color::toLinear(vec4(0.5f, 0.5f, 0.5f, 0.5f));
    CHECK(c.r == doctest::Approx(color::toLinear(0.5f)));
    CHECK(c.g == doctest::Approx(color::toLinear(0.5f)));
    CHECK(c.b == doctest::Approx(color::toLinear(0.5f)));
    CHECK(c.a == doctest::Approx(0.5f));
    CHECK(color::toLinear(vec4(1.0f, 1.0f, 1.0f, 0.25f)).a == doctest::Approx(0.25f));
}

TEST_CASE("color::hex reads 0xRRGGBB in red then green then blue order") {
    vec3 r = color::hex(0xFF0000u);
    CHECK(r.r == doctest::Approx(1.0f));
    CHECK(r.g == doctest::Approx(0.0f));
    CHECK(r.b == doctest::Approx(0.0f));
    vec3 g = color::hex(0x00FF00u);
    CHECK(g.r == doctest::Approx(0.0f));
    CHECK(g.g == doctest::Approx(1.0f));
    CHECK(g.b == doctest::Approx(0.0f));
    vec3 b = color::hex(0x0000FFu);
    CHECK(b.r == doctest::Approx(0.0f));
    CHECK(b.g == doctest::Approx(0.0f));
    CHECK(b.b == doctest::Approx(1.0f));
    vec3 mixed = color::hex(0x336699u);
    CHECK(mixed.r == doctest::Approx(0x33 / 255.0f));
    CHECK(mixed.g == doctest::Approx(0x66 / 255.0f));
    CHECK(mixed.b == doctest::Approx(0x99 / 255.0f));
}

TEST_CASE("color::hex ignores bits above 0xFFFFFF") {
    vec3 c = color::hex(0xAB123456u);
    CHECK(c.r == doctest::Approx(0x12 / 255.0f));
    CHECK(c.g == doctest::Approx(0x34 / 255.0f));
    CHECK(c.b == doctest::Approx(0x56 / 255.0f));
}

TEST_CASE("color::hex with alpha keeps the alpha value and the rgb channels") {
    vec4 c = color::hex(0x804020u, 0.75f);
    CHECK(c.r == doctest::Approx(0x80 / 255.0f));
    CHECK(c.g == doctest::Approx(0x40 / 255.0f));
    CHECK(c.b == doctest::Approx(0x20 / 255.0f));
    CHECK(c.a == doctest::Approx(0.75f));
    CHECK(color::hex(0x000000u, 0.0f).a == doctest::Approx(0.0f));
}

} // TEST_SUITE
