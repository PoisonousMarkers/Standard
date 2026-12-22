// Painted storybook: the PaintLayer component, the painterly post-process settings and the
// Luau calls that flake paint off. (What it looks like is checked by the "storybook" render
// test.)
#include <doctest/doctest.h>
#include "assets/Assets.h"
#include "physics/PhysicsWorld.h"
#include "render/RenderSettings.h"
#include "scene/Components.h"
#include "scene/Reflection.h"
#include "scene/SettingsReflection.h"
#include "scene/World.h"
#include "scripting/ScriptEngine.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using namespace sd;
namespace fs = std::filesystem;

TEST_SUITE("paint") {

TEST_CASE("PaintLayer saves and loads with the scene, and paints a material") {
    registerBuiltinComponents();
    const ComponentInfo* info = components().find<PaintLayer>();
    REQUIRE(info);
    CHECK(info->name == "PaintLayer");

    PaintLayer p;
    p.loss = 0.4f;
    p.flakeSize = 0.2f;
    p.seed = 7.0f;
    p.underColor = {0.1f, 0.2f, 0.3f};
    p.underGrid = 0.0f;
    p.seamGlow = 2.5f;
    Json j;
    info->toJson(&p, j, {});
    CHECK(j["Loss"].template get<float>() == doctest::Approx(0.4f));
    CHECK(j.contains("Under Color"));
    CHECK(j.contains("Seam Glow"));

    PaintLayer q;
    info->fromJson(&q, j, {});
    CHECK(q.loss == doctest::Approx(0.4f));
    CHECK(q.flakeSize == doctest::Approx(0.2f));
    CHECK(q.seed == doctest::Approx(7.0f));
    CHECK(q.underColor == p.underColor);
    CHECK(q.underGrid == 0.0f);
    CHECK(q.seamGlow == doctest::Approx(2.5f));

    Material m;
    CHECK(m.paintLoss == 0.0f); // painted unless a PaintLayer says otherwise
    q.apply(m);
    CHECK(m.paintLoss == doctest::Approx(0.4f));
    CHECK(m.flakeSize == doctest::Approx(0.2f));
    CHECK(m.paintSeed == doctest::Approx(7.0f));
    CHECK(m.underColor == q.underColor);
    CHECK(m.seamGlow == doctest::Approx(2.5f));
}

TEST_CASE("the painterly settings are part of the scene's post-processing, off by default") {
    PostProcess pp;
    CHECK(pp.painterly == 0.0f); // existing scenes keep their look
    CHECK(RenderSettings{}.painterly); // the machine allows it; scenes opt in

    pp.painterly = 0.8f;
    pp.brushSize = 11.0f;
    CHECK(pp.detail == doctest::Approx(0.6f));
    pp.detail = 0.9f;
    pp.inkColor = {0.5f, 0.25f, 0.125f};
    pp.boil = 4.0f;
    Json j;
    fieldsToJson(postProcessInfo(), &pp, j, {});
    CHECK(j["Painterly"].template get<float>() == doctest::Approx(0.8f));
    CHECK(j.contains("Brush Size"));
    CHECK(j["Detail"].template get<float>() == doctest::Approx(0.9f));
    CHECK(j.contains("Ink Lines"));
    CHECK(j.contains("Paper Grain"));

    PostProcess back;
    fieldsFromJson(postProcessInfo(), &back, j, {});
    CHECK(back.painterly == doctest::Approx(0.8f));
    CHECK(back.brushSize == doctest::Approx(11.0f));
    CHECK(back.detail == doctest::Approx(0.9f));
    CHECK(back.inkColor == pp.inkColor);
    CHECK(back.boil == doctest::Approx(4.0f));

    RenderSettings rs;
    rs.painterly = false;
    Json r;
    fieldsToJson(renderSettingsInfo(), &rs, r, {});
    RenderSettings rsBack;
    fieldsFromJson(renderSettingsInfo(), &rsBack, r, {});
    CHECK_FALSE(rsBack.painterly);
}

TEST_CASE("scripts flake paint off with entity:setPaintLoss and read it back") {
    const fs::path dir = fs::temp_directory_path() /
                         ("sd_paint_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir / "scripts");
    assets::setRoot(dir.string());
    {
        World world;
        PhysicsWorld physics{world};
        ScriptEngine scripts{world, physics};
        std::ofstream(dir / "scripts/flake.luau", std::ios::binary) << R"lua(
local M = {}
function M.start(self)
    self.before = self.entity:paintLoss()
    self.entity:setPaintLoss(0.25, { flakeSize = 0.3, seamGlow = 1.5 })
end
function M.update(self, dt)
    -- The hint ladder: a little more each frame, clamped to 1.
    self.entity:setPaintLoss(self.entity:paintLoss() + 0.5)
    self.entity:setName(string.format("%.2f %.2f", self.before, self.entity:paintLoss()))
end
return M
)lua";
        Entity deer = world.create("Deer");
        world.add<Script>(deer, Script{"scripts/flake.luau"});
        scripts.fixedUpdate(1.0f / 60.0f);
        const PaintLayer* paint = world.tryGet<PaintLayer>(deer);
        REQUIRE(paint);
        CHECK(paint->loss == doctest::Approx(0.25f));
        CHECK(paint->flakeSize == doctest::Approx(0.3f));
        CHECK(paint->seamGlow == doctest::Approx(1.5f));
        scripts.update(1.0f / 60.0f);
        CHECK(world.get<Name>(deer).value == "0.00 0.75");
        scripts.update(1.0f / 60.0f);
        CHECK(world.get<PaintLayer>(deer).loss == doctest::Approx(1.0f));
        CHECK(scripts.errorCount() == 0);
    }
    assets::setRoot("");
    std::error_code ec;
    fs::remove_all(dir, ec);
}

} // TEST_SUITE
