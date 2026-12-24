#include "Weather.h"
#include <doctest/doctest.h>
#include <set>

using namespace sd;
using namespace wl;

namespace {
SkyClock at(double seconds, u32 seed, float water = -9.0f, double length = 1500.0) { return {seconds, length, water, seed}; }
Environment seen(const SkyLook& s) {
    Environment e;
    applySky(s, e);
    return e;
}
} // namespace

TEST_CASE("weather: five raids in a row have five kinds, and the first is overcast") {
    CHECK(weatherOf(1) == WeatherKind::Overcast);
    for (u32 first = 1; first < 200; first += kWeatherKinds) {
        std::set<WeatherKind> kinds;
        for (u32 i = 0; i < kWeatherKinds; ++i) kinds.insert(weatherOf(first + i));
        CHECK(kinds.size() == kWeatherKinds);
    }
}

TEST_CASE("weather: the clock and the seed alone say what it is") {
    for (u32 seed = 1; seed <= 5; ++seed) {
        const SkyLook a = skyLook(at(700.0, seed));
        skyLook(at(20.0, seed + 3)); // another one in between changes nothing
        const SkyLook b = skyLook(at(700.0, seed));
        CHECK(a.sun == b.sun);
        CHECK(a.cover == b.cover);
        CHECK(a.rain == b.rain);
        CHECK(a.fogDensity == b.fogDensity);
        CHECK(a.sunSide == b.sunSide);
        CHECK(a.wet == b.wet);
    }
}

TEST_CASE("weather: at every second a robot 45 m away can be seen, and nothing is wetter than it may be") {
    for (int k = 0; k < kWeatherKinds; ++k) {
        CAPTURE(weatherName(static_cast<WeatherKind>(k)));
        float worst = 1.0f, wettest = 0.0f, driest = 1.0f, jump = 0.0f;
        for (const double length : {1920.0, 1500.0, 1200.0}) {
            SkyLook was = skyLook(at(0.0, 9, 2.0f, length), static_cast<WeatherKind>(k));
            for (double t = 0.0; t <= length; t += 1.0) {
                const SkyLook s = skyLook(at(t, 9, 2.0f, length), static_cast<WeatherKind>(k));
                const Environment e = seen(s);
                worst = std::min(worst, clearness(e, 45.0f));
                wettest = std::max({wettest, e.wetness, e.wetLineStrength});
                driest = std::min(driest, e.wetness);
                REQUIRE(s.rain >= 0.0f);
                REQUIRE(s.rain <= 1.0f);
                REQUIRE(s.sunHeight > 8.0f);
                // From one second to the next nothing can be seen to change.
                jump = std::max({jump, std::abs(s.rain - was.rain), std::abs(s.wet - was.wet), std::abs(s.cover - was.cover), 0.5f * std::abs(s.sun - was.sun), 20.0f * std::abs(s.fogDensity - was.fogDensity)});
                was = s;
            }
        }
        CHECK(worst > 0.58f);
        CHECK(wettest <= kMostWet);
        CHECK(driest >= 0.0f);
        CHECK(jump < 0.03f);
    }
}

TEST_CASE("weather: calm at low water, darker when the sea is back") {
    for (int k = 0; k < kWeatherKinds; ++k) {
        const auto kind = static_cast<WeatherKind>(k);
        CAPTURE(weatherName(kind));
        const SkyLook low = skyLook(at(480.0, 4), kind), late = skyLook(at(1440.0, 4), kind);
        CHECK(late.sun < low.sun);
        CHECK(late.sunHeight < low.sunHeight);
        CHECK(late.fog.y < low.fog.y);
        CHECK(late.wind.x > low.wind.x - 0.01f);
        CHECK(late.rain >= low.rain);
    }
    CHECK(skyLook(at(480.0, 4), WeatherKind::Squall).rain == 0.0f);
    CHECK(skyLook(at(1110.0, 4), WeatherKind::Squall).rain > 0.9f);
}

TEST_CASE("weather: the wet line follows the sea down, dries behind it, and goes up with it") {
    const auto line = [](double t, float water) { return skyLook(at(t, 1, water)).wetLine; };
    CHECK(line(0.0, 2.0f) >= 2.0f);
    CHECK(line(240.0, -9.0f) > -2.0f); // the water is gone sooner than the walls are dry
    CHECK(line(600.0, -9.0f) < line(240.0, -9.0f));
    CHECK(line(1400.0, 5.0f) >= 5.0f);
    CHECK(skyLook({}).wetLineStrength == 0.0f); // no sea in the yard
}

TEST_CASE("weather: without a raid the sky stands still, and is no worse than overcast") {
    SkyClock c;
    c.seconds = 900.0;
    CHECK(skyLook(c, WeatherKind::Overcast).sunHeight == skyLook({}, WeatherKind::Overcast).sunHeight);
    CHECK(skyLook({}).rain == 0.0f);
}

TEST_CASE("weather: an environment nobody has touched has none of it") {
    const Environment e;
    CHECK(e.cloudCover == 0.0f);
    CHECK(e.cloudShadows == 0.0f);
    CHECK(e.wetness == 0.0f);
    CHECK(e.puddles == 0.0f);
    CHECK(e.rain == 0.0f);
    CHECK(e.wetLineStrength == 0.0f);
    CHECK(e.wetLinePuddles == 0.0f);
    CHECK(e.darkRoomCount == 0);
}

TEST_CASE("weather: applying it writes the whole picture, whatever an effect has left there") {
    Environment e = seen(skyLook({}));
    e.post.saturation = 0.0f;
    e.post.vignette = 1.0f;
    e.post.gain = vec3(3.0f);
    e.wetness = 1.0f;
    applySky(skyLook({}), e);
    const Environment fresh = seen(skyLook({}));
    CHECK(e.post.saturation == fresh.post.saturation);
    CHECK(e.post.vignette == 0.0f);
    CHECK(e.post.gain == vec3(1.0f));
    CHECK(e.wetness == fresh.wetness);
}
