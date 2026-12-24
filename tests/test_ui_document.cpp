#include <doctest/doctest.h>
#include "input/Input.h"
#include "physics/PhysicsWorld.h"
#include "scene/World.h"
#include "scripting/ScriptEngine.h"
#include "ui/UiDocument.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdio>
#include <filesystem>

using namespace sd;

namespace {

const FontRef& docFont() {
    static FontRef f = Font::fromFile(SD_TEST_DATA_DIR "/../../sandbox/assets/fonts/Inter-Regular.ttf");
    return f;
}

struct DocUi {
    UiContext ctx;
    Input in;
    DocUi() {
        UiTheme t = UiTheme::dark();
        t.font = docFont();
        t.bold = docFont();
        ctx.setTheme(t);
    }
    void frame() { ctx.update(in, {1920.0f, 1080.0f}, 1.0f / 60.0f); }
    void click(vec2 p) {
        in.beginFrame();
        in.onMouseMove(p, vec2(1.0f));
        frame();
        in.beginFrame();
        in.onMouseButton(MouseButton::Left, true);
        frame();
        in.beginFrame();
        in.onMouseButton(MouseButton::Left, false);
        frame();
    }
};

const char* kMenu = R"({
  "format": "standard.ui", "version": 1, "reference": [1280, 720], "match": 1,
  "root": { "type": "node", "name": "screen", "anchor": [0, 0], "width": "100%", "height": "100%",
    "children": [
      { "type": "panel", "name": "menu", "anchor": [0.5, 0.5], "width": 520, "padding": [40, 32], "gap": 12,
        "style": { "radius": 24, "normal": { "background": "#20304080" } },
        "children": [
          { "type": "label", "name": "title", "text": "<b>PAUSED</b>", "fontSize": 48, "textAlign": "center" },
          { "type": "button", "name": "resume", "text": "Resume", "height": 64 },
          { "type": "slider", "name": "volume", "min": 0, "max": 10, "step": 1, "value": 7 },
          { "type": "toggle", "name": "vsync", "text": "VSync", "on": true },
          { "type": "dropdown", "name": "quality", "options": ["Low", "High"], "selected": 1 },
          { "type": "node", "direction": "row", "justify": "spaceBetween", "margin": [0, 8, 0, 0],
            "children": [ { "type": "image", "name": "icon", "image": "textures/icon.png", "width": 32, "height": "fill:2" } ] }
        ] }
    ] }
})";

} // namespace

TEST_SUITE("ui") {

TEST_CASE("UI documents: node factory and size values") {
    for (const std::string& t : ui::nodeTypes()) {
        auto n = ui::createNode(t);
        REQUIRE(n);
        CHECK(t == n->typeName());
    }
    CHECK_FALSE(ui::createNode("spaceship"));
    UiSize s;
    CHECK((ui::sizeFromJson(ui::Json(12.5), s) && s.unit == UiUnit::Px && s.value == 12.5f));
    CHECK((ui::sizeFromJson(ui::Json("40%"), s) && s.unit == UiUnit::Percent && s.value == 40.0f));
    CHECK((ui::sizeFromJson(ui::Json("fill:3"), s) && s.unit == UiUnit::Fill && s.value == 3.0f));
    CHECK((ui::sizeFromJson(ui::Json("auto"), s) && s.unit == UiUnit::Auto));
    CHECK_FALSE(ui::sizeFromJson(ui::Json("wide"), s));
    CHECK(ui::sizeToJson(fill()) == "fill");
    CHECK(ui::sizeToJson(percent(25)) == "25%");
    CHECK(ui::colorToHex({1, 0, 0.5f, 1}) == "#ff0080");
    CHECK(ui::colorToHex({0, 0, 0, 0.5f}) == "#00000080");
}

TEST_CASE("UI documents: load builds the tree, games find widgets by name") {
    DocUi u;
    std::vector<std::string> loaded;
    ui::LoadOptions opts;
    opts.loadTexture = [&](const std::string& p) {
        loaded.push_back(p);
        return TextureRef();
    };
    ui::DocumentInfo info;
    std::string error;
    UiNode* root = ui::loadDocument(ui::Json::parse(kMenu), u.ctx.root(), opts, &info, &error);
    REQUIRE_MESSAGE(root, error);
    CHECK(info.reference == vec2(1280, 720));
    CHECK(info.match == 1.0f);
    CHECK(root->id() == "screen");
    auto* menu = u.ctx.find<UiPanel>("menu");
    REQUIRE(menu);
    CHECK(menu->layout.absolute);
    CHECK(menu->layout.pivot == vec2(0.5f)); // defaults to the anchor
    CHECK(menu->layout.padding.left == 40.0f);
    CHECK(menu->layout.padding.top == 32.0f);
    CHECK(menu->style.radius == 24.0f);
    CHECK(std::fabs(menu->style.normal.background.a - 128.0f / 255.0f) < 1e-4f);
    CHECK(menu->style.normal.borderWidth == u.ctx.theme().panel.normal.borderWidth); // the rest is the theme's
    auto* title = u.ctx.find<UiLabel>("title");
    REQUIRE(title);
    CHECK(title->fontSize == 48.0f);
    CHECK(title->align == TextAlign::Center);
    CHECK(u.ctx.find<UiSlider>("volume")->value() == 7.0f);
    CHECK(u.ctx.find<UiToggle>("vsync")->on());
    CHECK(u.ctx.find<UiDropdown>("quality")->selected() == 1);
    auto* icon = u.ctx.find<UiImage>("icon");
    REQUIRE(icon);
    CHECK(icon->path == "textures/icon.png");
    CHECK(icon->layout.height.unit == UiUnit::Fill);
    CHECK(loaded == std::vector<std::string>{"textures/icon.png"});

    // Bind a callback by name and click the button.
    int clicks = 0;
    auto* resume = u.ctx.find<UiButton>("resume");
    REQUIRE(resume);
    resume->onClick([&] { ++clicks; });
    u.frame();
    u.click(resume->screenRect().center());
    CHECK(clicks == 1);
}

TEST_CASE("UI documents: save writes only what differs and round-trips") {
    DocUi u;
    UiNode* root = ui::loadDocument(ui::Json::parse(kMenu), u.ctx.root());
    REQUIRE(root);
    const ui::Json saved = ui::saveDocument(*root, {{1280, 720}, 1.0f});
    CHECK(saved["format"] == "standard.ui");
    const ui::Json& menu = saved["root"]["children"][0];
    CHECK(menu["type"] == "panel");
    CHECK(menu["style"].size() == 2); // radius and the normal background
    CHECK(menu["style"]["normal"].size() == 1);
    CHECK_FALSE(menu.contains("blocksInput")); // the panel default
    const ui::Json& button = menu["children"][1];
    CHECK_FALSE(button.contains("style"));
    CHECK_FALSE(button.contains("padding")); // the button's own default padding

    // Load the saved document again: it saves the same.
    DocUi v;
    UiNode* again = ui::loadDocument(saved, v.ctx.root());
    REQUIRE(again);
    CHECK(ui::saveDocument(*again, {{1280, 720}, 1.0f}) == saved);

    // Edits show up.
    v.ctx.find("title")->setText("Paused");
    v.ctx.find<UiPanel>("menu")->layout.gap = 20.0f;
    const ui::Json edited = ui::saveDocument(*again);
    CHECK(edited["root"]["children"][0]["gap"] == 20.0);
    CHECK(edited["root"]["children"][0]["children"][0]["text"] == "Paused");

    // Through a file.
    const std::string path = (std::filesystem::temp_directory_path() / "sd_test_menu.ui.json").string();
    REQUIRE(ui::saveDocumentFile(path, *again, {{1280, 720}, 1.0f}));
    DocUi w;
    ui::DocumentInfo info;
    UiNode* fromFile = ui::loadDocumentFile(path, w.ctx.root(), {}, &info);
    REQUIRE(fromFile);
    CHECK(info.reference == vec2(1280, 720));
    CHECK(w.ctx.find("title")->text() == "Paused");
    std::remove(path.c_str());
}

TEST_CASE("UI documents: errors and node order") {
    DocUi u;
    std::string error;
    CHECK_FALSE(ui::loadDocument(ui::Json::parse(R"({"root": {"type": "spaceship"}})"), u.ctx.root(), {}, nullptr, &error));
    CHECK(error.find("spaceship") != std::string::npos);
    CHECK_FALSE(ui::loadDocument(ui::Json::parse(R"({"root": {"type": "panel", "width": "wide"}})"), u.ctx.root(), {}, nullptr, &error));
    CHECK(error.find("width") != std::string::npos);
    CHECK_FALSE(ui::loadDocument(ui::Json::parse(R"({"root": {"type": "panel", "style": {"imageSlice": [1, 2, "x", 4]}}})"), u.ctx.root(), {}, nullptr, &error));
    CHECK(error.find("imageSlice") != std::string::npos);
    CHECK_FALSE(ui::loadDocument(ui::Json::parse(R"({"version": 99, "root": {}})"), u.ctx.root(), {}, nullptr, &error));
    CHECK_FALSE(ui::loadDocumentFile("no/such/file.ui.json", u.ctx.root(), {}, nullptr, &error));

    // nodeFromJson at an index, setIndexInParent.
    UiNode& box = u.ctx.root().add<UiNode>();
    box.add<UiLabel>("a").setId("a");
    box.add<UiLabel>("b").setId("b");
    UiNode* c = ui::nodeFromJson(ui::Json::parse(R"({"type": "label", "name": "c"})"), box, {}, nullptr, 0);
    REQUIRE(c);
    CHECK(box.children()[0].get() == c);
    c->setIndexInParent(5);
    CHECK(box.children()[2].get() == c);
    CHECK(c->indexInParent() == 2);
    box.find("a")->setIndexInParent(1);
    CHECK(box.children()[0]->id() == "b");
}

TEST_CASE("UI documents: ui.load from Luau") {
    DocUi u;
    // Forward slashes: the path goes into a Luau string literal, where backslashes are escapes.
    const std::string path = (std::filesystem::temp_directory_path() / "sd_test_script_menu.ui.json").generic_string();
    {
        DocUi tmp;
        UiNode* root = ui::loadDocument(ui::Json::parse(kMenu), tmp.ctx.root());
        REQUIRE(root);
        REQUIRE(ui::saveDocumentFile(path, *root));
    }
    World world;
    PhysicsWorld physics(world);
    ScriptEngine scripts(world, physics);
    scripts.setUi(&u.ctx);
    std::string code = "local menu = ui.load(\"" + path + "\")\n"
                       "assert(menu:id() == 'screen')\n"
                       "ui.find('resume'):set{text = 'Continue'}\n";
    REQUIRE(scripts.run(code, "ui_load"));
    CHECK(u.ctx.find("resume")->text() == "Continue");
    std::remove(path.c_str());
}

} // TEST_SUITE
