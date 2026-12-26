// Scripted looks and the fonts on the live keys.
#include "UiFonts.h"
#include <ui/Font.h>
#include "PictureLooks.h"
#include <cmath>
#include <doctest/doctest.h>
#include <set>
#include <vector>

using namespace wl;

namespace {

std::vector<float> all(const PostProcess& p) {
    std::vector<float> v{p.exposure, p.contrast, p.saturation, p.temperature, p.tint, p.vignette, p.chromaticAberration, p.sharpen, p.bloomIntensity, p.bloomRadius, p.lensDirt, p.lensHalo,
                         p.painterly, p.brushSize, p.detail, p.inkLines, p.paperGrain, p.wobble, p.pigmentEdges, p.styleAmount, static_cast<float>(p.style), static_cast<float>(p.tonemapper)};
    for (const vec3& c : {p.lift, p.gamma, p.gain, p.shadowTint, p.highlightTint, p.styleInk, p.stylePaper})
        for (int i = 0; i < 3; ++i) v.push_back(c[i]);
    return v;
}
PostProcess with(int look, PostProcess p = {}) {
    if (const PictureLook& l = pictureLook(look); l.on) l.on(p);
    return p;
}

} // namespace

TEST_CASE("Looks: the first is the game's own and changes nothing") {
    CHECK(pictureLook(0).on == nullptr);
    CHECK(LookSwitch().at() == 0);
    for (int i = 1; i < pictureLooks(); ++i) CHECK(pictureLook(i).on != nullptr);
}

TEST_CASE("Looks: there are many, each with a name of its own and a picture of its own") {
    REQUIRE(pictureLooks() >= 20);
    std::set<std::string> names;
    std::set<std::vector<float>> pictures;
    for (int i = 0; i < pictureLooks(); ++i) {
        const PictureLook& l = pictureLook(i);
        CAPTURE(l.name);
        CHECK(names.insert(l.name).second);
        CHECK(std::string(l.what).size() > 5);
        CHECK(pictures.insert(all(with(i))).second);
        for (const float v : all(with(i))) CHECK(std::isfinite(v));
    }
}

TEST_CASE("Looks: what happens to you still shows through the ones that are only graded") {
    PostProcess hurt;
    hurt.edgeShade = 0.4f, hurt.shock = 0.5f, hurt.lensWater = 0.3f, hurt.radialBlur = 0.2f;
    for (int i = 0; i < pictureLooks(); ++i) {
        const PostProcess p = with(i, hurt);
        CAPTURE(pictureLook(i).name);
        CHECK(p.edgeShade == hurt.edgeShade);
        CHECK(p.shock == hurt.shock);
        CHECK(p.lensWater == hurt.lensWater);
        CHECK(p.radialBlur == hurt.radialBlur);
    }
}

TEST_CASE("Looks: they are found by number and by name") {
    CHECK(pictureLookOf("1") == 0);
    CHECK(pictureLookOf(std::to_string(pictureLooks())) == pictureLooks() - 1);
    CHECK(pictureLookOf("0") == -1);
    CHECK(pictureLookOf(std::to_string(pictureLooks() + 1)) == -1);
    CHECK(pictureLookOf("") == -1);
    CHECK(pictureLookOf("nothing like it") == -1);
    for (int i = 0; i < pictureLooks(); ++i) CHECK(pictureLookOf(pictureLook(i).name) == i);
    CHECK(pictureLookOf("oil PAINTING") == pictureLookOf("Oil painting"));
}

TEST_CASE("Looks: showing goes round in both directions") {
    LookSwitch s;
    s.show(-1);
    CHECK(s.at() == pictureLooks() - 1);
    s.show(s.at() + 1);
    CHECK(s.at() == 0);
}

TEST_CASE("UI fonts: names survive a restart, numbers start at one and both keys wrap") {
    CHECK(uiFontOf("Barlow") == 0);
    CHECK(wrapUiFont(-1) == kUiFamilyCount - 1);
    CHECK(wrapUiFont(kUiFamilyCount) == 0);
    CHECK(uiFontOf("") == -1);
    CHECK(uiFontOf("0") == -1);
    CHECK(uiFontOf(std::to_string(kUiFamilyCount + 1)) == -1);
    for (int i = 0; i < kUiFamilyCount; ++i) {
        const UiFamily& f = kUiFamilies[i];
        CHECK(uiFontOf(f.name) == i);
        CHECK(uiFontOf(std::to_string(i + 1)) == i);
        for (const char* file : {f.plain, f.bold}) {
            CAPTURE(file);
            const auto face = Font::fromFile(std::string(WL_DATA_DIR "/../fonts/") + file);
            REQUIRE(face);
            for (char ch : std::string("0123456789:/.ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")) CHECK(face->hasGlyph(static_cast<u32>(ch)));
        }
    }
}
