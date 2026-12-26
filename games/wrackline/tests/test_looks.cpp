// How the player's armour looks: what there is, buying and keeping it, taking plates off the suit, dyeing the sheets, and
// the page it is chosen on. Nothing is drawn on a device.
#include "Campaign.h"
#include "HomeScreen.h"
#include "LookArt.h"
#include "LookScreen.h"
#include "OwnTemp.h"
#include "Touching.h"
#include "TownFiles.h"
#include <doctest/doctest.h>
#include <filesystem>
#include <nlohmann/json.hpp>

using namespace wl;
namespace fs = std::filesystem;

namespace {

const LookData& shippedLooks() {
    static const LookData all = [] {
        LookData d;
        std::string error;
        const bool read = d.parse(dataText("looks.json"), &error);
        REQUIRE_MESSAGE(read, error);
        return d;
    }();
    return all;
}
const LookChoice& look(LookSlot slot, const char* id) {
    const LookChoice* c = shippedLooks().find(slot, id);
    REQUIRE(c);
    return *c;
}
const std::string kLookFiles = std::string(WL_DATA_DIR) + "/../models/looks/";

// A town with as much money as a test wants.
struct Purse {
    TownFiles files = shippedTown();
    Home home{files.items};
    HomeHoldings holdings{home};
    Town town{files.data, files.items, holdings};
    explicit Purse(int money) { town.start(1), town.earn(money - town.money()); }
};

size_t triangles(const ModelData& m, const std::string& part) {
    size_t n = 0;
    for (const ModelData::Part& p : m.parts)
        if (p.name == part) n += p.mesh.indices.size() / 3;
    return n;
}
Image flat(u8 r, u8 g, u8 b) {
    Image i;
    i.width = i.height = 4;
    for (int k = 0; k < 16; ++k) i.pixels.insert(i.pixels.end(), {r, g, b, 200});
    return i;
}

} // namespace

TEST_CASE("looks: every part and mask that the file names is there, on the player's own bones") {
    const ModelData suit = modelFile("wracker");
    for (const LookChoice& c : shippedLooks().all) {
        CAPTURE(c.name);
        if (c.model.empty()) continue;
        CHECK(static_cast<size_t>(c.slot) < kLookParts);
        CHECK_FALSE(c.about.empty());
        CHECK(fs::exists(kLookFiles + c.model + "_mask.png"));
        const auto part = gltf::parseFile(kLookFiles + c.model + ".glb");
        REQUIRE(part);
        REQUIRE(part->skeleton.joints.size() == suit.skeleton.joints.size());
        for (size_t i = 0; i < suit.skeleton.joints.size(); ++i) CHECK(part->skeleton.joints[i].name == suit.skeleton.joints[i].name);
        size_t all = 0;
        for (const ModelData::Part& p : part->parts) {
            CHECK(p.mesh.skinned());
            all += p.mesh.indices.size() / 3;
        }
        CHECK(all > 1000);
        CHECK(all < 20000);
    }
    for (const char* worn : {"wracker", "helmet_regular", "small_pack", "pack", "big_pack", "vest_50", "vest_75", "quiet_boots"}) CHECK_MESSAGE(fs::exists(kLookFiles + worn + "_mask.png"), worn);
}

TEST_CASE("looks: a file with a mistake is refused and changes nothing") {
    LookData d;
    REQUIRE(d.parse(dataText("looks.json")));
    const size_t before = d.all.size();
    const std::string good = dataText("looks.json");
    const auto with = [&](const std::string& from, const std::string& to) {
        std::string text = good;
        REQUIRE(text.find(from) != std::string::npos);
        return text.replace(text.find(from), from.size(), to);
    };
    std::string error;
    CHECK_FALSE(d.parse(with("\"slot\": \"helmet\"", "\"slot\": \"hat\""), &error));
    CHECK(error.find("hat") != std::string::npos);
    CHECK_FALSE(d.parse(with("\"id\": \"runner\"", "\"id\": \"rigger\""), &error));
    CHECK_FALSE(d.parse(with("\"price\": 60", "\"price\": -60"), &error));
    CHECK_FALSE(d.parse(with("#D9DAD6", "white"), &error));
    CHECK_FALSE(d.parse(with("\"name\": \"Regular\"", "\"name\": \"Regular\", \"price\": 5"), &error)); // the first is free
    CHECK_FALSE(d.parse(with("\"about\"", "\"abuot\""), &error));
    CHECK_FALSE(d.parse("{", &error));
    CHECK(d.all.size() == before);
}

TEST_CASE("looks: amber stays with the weak points of the machines") {
    for (const LookChoice* c : shippedLooks().of(LookSlot::Marks))
        if (c->colour) CHECK_FALSE(bool(c->colour->r > 0.4f && c->colour->g > 0.1f && c->colour->g < c->colour->r && c->colour->b < 0.1f));
}

TEST_CASE("wardrobe: a look is paid for once, and yours from then on") {
    Purse p(100);
    Wardrobe w(shippedLooks());
    CHECK(w.dress() == Dress{});
    const LookChoice &runner = look(LookSlot::Helmet, "runner"), &watcher = look(LookSlot::Helmet, "watcher"), &regular = look(LookSlot::Helmet, "regular");
    CHECK(w.owns(regular));
    CHECK_FALSE(w.owns(runner));
    CHECK(w.dress(runner).parts[0] == "helmet_runner"); // to look at, for nothing
    CHECK(w.dress() == Dress{});

    REQUIRE(w.put(runner, p.town));
    CHECK(p.town.money() == 100 - runner.price);
    CHECK(w.dress().parts[0] == "helmet_runner");
    const Can no = w.put(watcher, p.town);
    CHECK_FALSE(no);
    CHECK(no.why == "Needs " + p.town.coins(watcher.price - 40) + " more");
    CHECK(p.town.money() == 40);
    CHECK(w.dress().parts[0] == "helmet_runner");

    REQUIRE(w.put(regular, p.town));
    CHECK(w.dress() == Dress{});
    REQUIRE(w.put(runner, p.town));
    CHECK(p.town.money() == 40);
    REQUIRE(w.put(look(LookSlot::Plates, "rust"), p.town));
    CHECK(w.dress().colours[0].has_value());
    CHECK_FALSE(w.dress().colours[1].has_value());
}

TEST_CASE("wardrobe: it is kept, and a file from before or with something unknown is no trouble") {
    Purse p(1000);
    Wardrobe w(shippedLooks());
    REQUIRE(w.put(look(LookSlot::Arms, "heavy"), p.town));
    REQUIRE(w.put(look(LookSlot::Arms, "light"), p.town));
    REQUIRE(w.put(look(LookSlot::Cloth, "wine"), p.town));
    const Json kept = w.save();
    Wardrobe again(shippedLooks());
    REQUIRE(again.load(kept));
    CHECK(again.dress() == w.dress());
    CHECK(again.owns(look(LookSlot::Arms, "heavy")));
    CHECK(again.save() == kept);

    Json old = kept;
    old["worn"]["arms"] = "wings";
    old["owned"].push_back("arms/wings");
    REQUIRE(again.load(old));
    CHECK(again.worn(LookSlot::Arms).id == "regular");
    CHECK(again.owns(look(LookSlot::Arms, "heavy")));
    old["worn"]["helmet"] = "watcher"; // on, but never bought
    REQUIRE(again.load(old));
    CHECK(again.worn(LookSlot::Helmet).id == "regular");

    const Json before = again.save();
    std::string error;
    for (const Json& bad : {Json(3), Json::object(), Json{{"worn", 1}, {"owned", Json::array()}}, Json{{"worn", {{"arms", 2}}}, {"owned", Json::array()}}, Json{{"worn", Json::object()}, {"owned", {5}}}}) {
        CHECK_FALSE(again.load(bad, &error));
        CHECK_FALSE(error.empty());
        CHECK(again.save() == before);
    }
    REQUIRE(again.section().load(Json(), &error)); // a game from before there were looks
    CHECK(again.dress() == Dress{});
}

TEST_CASE("wardrobe: the campaign keeps it, also when you go down, and a new game starts without") {
    const fs::path dir = ownTemp() / "wrackline-looks-campaign";
    fs::remove_all(dir);
    TownFiles f = shippedTown();
    Campaign::Data data{std::move(f.items), std::move(f.data), RaidRules{}};
    data.looks = shippedLooks();
    std::string error;
    REQUIRE_MESSAGE(parseRaidRules(data.rules, dataText("raid.json"), &error), error);
    const LookChoice& heavy = *data.looks.find(LookSlot::Legs, "heavy");
    {
        SaveSystem saves(dir.string());
        Campaign g(saves, data);
        g.seed = 7;
        g.open(&error);
        g.town.earn(500);
        REQUIRE(g.wardrobe.put(heavy, g.town));
        REQUIRE(g.save(&error));
    }
    {
        SaveSystem saves(dir.string());
        Campaign g(saves, data);
        g.open(&error);
        CHECK(g.wardrobe.dress().parts[2] == "legs_heavy");
        REQUIRE(g.startNew(&error));
        CHECK(g.wardrobe.dress() == Dress{});
        CHECK_FALSE(g.wardrobe.owns(heavy));
    }
    fs::remove_all(dir);
}

TEST_CASE("looks: another part takes the suit's own off, and only that") {
    const ModelData whole = modelFile("wracker");
    ModelData same = whole;
    takePlates(same, {});
    for (const ModelData::Part& p : whole.parts) CHECK(triangles(same, p.name) == triangles(whole, p.name));
    const std::array<const char*, 3> pieces{"body_helmet", "body_arms", "body_legs"};
    for (size_t slot = 0; slot < kLookParts; ++slot) {
        Dress d;
        d.parts[slot] = "other";
        ModelData left = whole;
        takePlates(left, d);
        for (const ModelData::Part& p : whole.parts) {
            CAPTURE(p.name);
            if (p.name == pieces[slot]) CHECK(triangles(left, p.name) < triangles(whole, p.name));
            else CHECK(triangles(left, p.name) == triangles(whole, p.name));
        }
        CHECK((triangles(left, pieces[slot]) == 0) == (slot == 0)); // straps and guards of the joints stay
        for (const ModelData::Part& p : left.parts) {
            CHECK(p.mesh.skin.size() == p.mesh.vertices.size());
            for (const u32 i : p.mesh.indices) REQUIRE(i < p.mesh.vertices.size());
        }
    }
}

TEST_CASE("looks: a dye goes where the mask says, keeps light and dark, and stays off the rest") {
    Dress d;
    d.colours[0] = vec3(0.30f, 0.05f, 0.02f);
    const Image plate = flat(255, 0, 0), none = flat(0, 0, 0);
    Image light = flat(170, 168, 160), dark = flat(110, 108, 100), off = flat(170, 168, 160);
    dye(light, plate, d), dye(dark, plate, d), dye(off, none, d);
    CHECK(light.pixels[0] > light.pixels[1] + 60);
    CHECK(light.pixels[1] > light.pixels[2]);
    CHECK(light.pixels[0] > dark.pixels[0] + 20);
    CHECK(light.pixels[3] == 200);
    for (size_t i = 0; i < 3; ++i) CHECK(std::abs(int(off.pixels[i]) - int(flat(170, 168, 160).pixels[i])) <= 1);
}

TEST_CASE("looks: the suit's own helmet has a sheet of its own, and is dyed by its own mask") {
    const auto suit = gltf::parseFile(std::string(WL_DATA_DIR) + "/../models/stage-03/wracker.glb");
    REQUIRE(suit);
    int body = -1, helmet = -1;
    for (const ModelData::Part& p : suit->parts)
        if (p.albedoImage >= 0) (p.name == "body_helmet" ? helmet : body) = p.albedoImage;
    REQUIRE(body >= 0);
    REQUIRE(helmet >= 0);
    CHECK(body != helmet);
    ModelData dyed = *suit;
    assets::setRoot(std::string(WL_DATA_DIR) + "/../"); // the masks
    lookEdit(dressFrom(shippedLooks(), "plates=rust"), "wracker").apply(dyed);
    assets::setRoot("");
    // Rust is red: as many pale plates have turned on the helmet's sheet as its mask is plate.
    for (const auto& [i, mask] : {std::pair(body, "wracker"), std::pair(helmet, "helmet_regular")}) {
        CAPTURE(mask);
        const Image &was = suit->images[static_cast<size_t>(i)], &is = dyed.images[static_cast<size_t>(i)];
        const auto bytes = assets::readFileBytes(kLookFiles + mask + "_mask.png");
        REQUIRE(bytes);
        const auto plates = Image::decode(bytes->data(), bytes->size());
        REQUIRE(plates);
        REQUIRE(was.width % plates->width == 0);
        const u32 step = was.width / plates->width;
        size_t plate = 0, turned = 0, cloth = 0, spoilt = 0;
        for (u32 y = 0; y < plates->height; ++y)
            for (u32 x = 0; x < plates->width; ++x) {
                const u8* m = &plates->pixels[(static_cast<size_t>(y) * plates->width + x) * 4];
                const size_t at = (static_cast<size_t>(y) * step * was.width + static_cast<size_t>(x) * step) * 4;
                const bool changed = std::abs(int(is.pixels[at + 2]) - int(was.pixels[at + 2])) > 12;
                if (m[0] > 250 && was.pixels[at] > 120) ++plate, turned += changed;
                if (m[0] < 3 && x > 0 && y > 0 && x + 1 < plates->width && y + 1 < plates->height && m[-4] < 3 && m[4] < 3) ++cloth, spoilt += changed;
            }
        CHECK(plate > 1000);
        CHECK(static_cast<double>(turned) > 0.98 * static_cast<double>(plate));
        CHECK(static_cast<double>(spoilt) < 0.02 * static_cast<double>(cloth));
    }
}

TEST_CASE("looks: what nobody changed is the model that everybody has") {
    CHECK(lookEdit({}, "wracker").name.empty());
    Dress d = dressFrom(shippedLooks(), "helmet=runner");
    CHECK_FALSE(lookEdit(d, "wracker").name.empty());
    CHECK(lookEdit(d, "pack").name.empty());
    CHECK(lookEdit(d, "helmet_runner").name.empty());
    const Dress rust = dressFrom(shippedLooks(), "helmet=runner,plates=rust"), tar = dressFrom(shippedLooks(), "helmet=runner,plates=tar");
    CHECK_FALSE(lookEdit(rust, "pack").name.empty());
    CHECK(lookEdit(rust, "pack").name != lookEdit(tar, "pack").name);
    CHECK(lookEdit(rust, "wracker").name != lookEdit(rust, "pack").name);
    std::string error;
    CHECK(dressFrom(shippedLooks(), "helmet=crown,legs=light", &error).parts[2] == "legs_light");
    CHECK(error.find("crown") != std::string::npos);
}

TEST_CASE("looks: the guns stay out of the thickest parts too") {
    const std::array<std::string, kLookParts> thick{"helmet_breacher", "arms_heavy", "legs_heavy"};
    Touching f;
    f.art.shapes = FigureShapes::load([](const std::string& name) -> std::optional<ModelData> {
        for (const std::string& folder : {std::string(WL_DATA_DIR) + "/../models/stage-03/", std::string(WL_DATA_DIR) + "/../models/props/", kLookFiles})
            if (fs::exists(folder + name + ".glb")) return gltf::parseFile(folder + name + ".glb", gltf::Images::Shared);
        return std::nullopt;
    }, {}, thick);
    auto all = std::make_shared<FigureShapes>(*f.art.shapes);
    all->guns = figureShapes()->guns;
    f.art.shapes = all;
    for (size_t i = 0; i < kLookParts; ++i) {
        const auto file = gltf::parseFile(kLookFiles + thick[i] + ".glb", gltf::Images::Shared);
        REQUIRE(file);
        REQUIRE(all->worn[FigureShapes::LookHelmet + i]);
        f.art.looks[i] = bonesOf(*file, thick[i]);
        f.all.push_back({f.art.looks[i], all->worn[FigureShapes::LookHelmet + i]});
    }
    for (const auto& [g, what] : std::initializer_list<std::pair<int, const char*>>{{kDonkey, "sprint"}, {kKeelson, "aim"}, {kKeelson, "crouch walk"}, {kHalyard, "aim left shoulder"}})
        for (const Doing& d : doings()) {
            if (std::string(d.name) != what) continue;
            CAPTURE(g);
            CAPTURE(what);
            Overlap worst;
            int n = 0;
            f.run({-50.0f, 0.0f, 8.0f}, -0.5f * math::kPi, 60.0f, d.to, [&](float t) {
                if (t < 0.001f) f.give({g, kBodkin}, g);
                if (t > d.from && n++ % 6 == 0)
                    if (const Overlap o = f.now(t)[0][Touching::Gear]; o.depth > worst.depth) worst = o;
                d.play(f, t);
            });
            f.in = {};
            CAPTURE(worst.where);
            CAPTURE(worst.time);
            CHECK(worst.depth < (worst.where == "head" ? 0.032f : 0.025f)); // the cheek of a thick helmet lies on the stock
        }
}

// --- The page -------------------------------------------------------------------------------------

namespace {
constexpr u32 kPad = 5;
constexpr GamepadButton kA = SDL_GAMEPAD_BUTTON_SOUTH, kB = SDL_GAMEPAD_BUTTON_EAST;

struct LookBench {
    Scene scene;
    Purse purse;
    Wardrobe wardrobe{shippedLooks()};
    HomeScreen screen;
    LookScreen looks;
    Input in;
    vec2 size;
    int changed = 0;
    std::string said;

    explicit LookBench(int money = 500, vec2 s = {1920, 1080}) : purse(money), size(s) {
        UiTheme t = scene.ui().theme();
        t.font = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-Medium.ttf");
        t.bold = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-SemiBold.ttf");
        REQUIRE(t.font);
        scene.ui().setTheme(t);
        in.onGamepadAdded(kPad);
        in.onMouseMove({960, 5}, {0, 0});
        screen.addPage({"Looks", [this](UiNode& p) { looks.build(scene, purse.home, purse.town, wardrobe, p, nullptr); }, [this](bool s) { looks.show(s); },
                        [this](Input& i, float dt) { looks.update(i, dt); }, true});
        looks.changed = [this] { ++changed; };
        looks.say = [this](const std::string& s) { said = s; };
        screen.build(scene, purse.town, {[] {}, [] {}, [] {}});
        screen.open("Looks");
        for (int i = 0; i < 14; ++i) frame();
        REQUIRE(screen.page() == "Looks");
    }
    void frame() {
        scene.ui().update(in, size, 1.0f / 60.0f);
        screen.update(in, 1.0f / 60.0f);
        in.beginFrame();
    }
    void key(Key k) { in.onKey(k, true), frame(), in.onKey(k, false), frame(); }
    void button(GamepadButton b) { in.onGamepadButton(kPad, b, true), frame(), in.onGamepadButton(kPad, b, false), frame(); }
    UiNode* at(const std::string& id) {
        UiNode* n = scene.ui().root().find(id);
        REQUIRE_MESSAGE(n, id);
        return n;
    }
    void click(const std::string& id) {
        const vec2 p = at(id)->clipRect().center();
        in.onMouseMove(p, p - in.mousePosition() + vec2(0.01f)), frame();
        in.onMouseButton(MouseButton::Left, true), frame();
        in.onMouseButton(MouseButton::Left, false), frame();
    }
    std::string put() { return at("look_put")->text(); }
};
} // namespace

TEST_CASE("looks page: with the mouse, the first press tries it on and the second buys it") {
    LookBench b;
    CHECK(b.looks.tried() == nullptr);
    b.click("look_helmet_runner");
    REQUIRE(b.looks.tried());
    CHECK(b.looks.tried()->id == "runner");
    CHECK(b.put() == "Buy for " + b.purse.town.coins(60));
    CHECK(b.purse.town.money() == 500);
    CHECK(b.wardrobe.worn(LookSlot::Helmet).id == "regular");
    b.click("look_put");
    CHECK(b.purse.town.money() == 440);
    CHECK(b.wardrobe.worn(LookSlot::Helmet).id == "runner");
    CHECK(b.changed == 1);
    CHECK(b.put() == "On");
    b.click("look_put"); // nothing more to do
    CHECK(b.purse.town.money() == 440);
    b.click("look_helmet_regular"); // yours: at once
    CHECK(b.wardrobe.worn(LookSlot::Helmet).id == "regular");
    CHECK(b.changed == 2);
}

TEST_CASE("looks page: without the money it says how much is missing") {
    LookBench b(10);
    b.click("look_plates_rust");
    b.click("look_put");
    CHECK(b.wardrobe.worn(LookSlot::Plates).id == "bone");
    CHECK(b.said == "Needs " + b.purse.town.coins(20) + " more");
    CHECK(b.changed == 0);
}

TEST_CASE("looks page: the keys alone and the gamepad alone do everything") {
    for (const bool pad : {false, true}) {
        CAPTURE(pad);
        LookBench b;
        const auto right = [&] { pad ? b.button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) : b.key(SDL_SCANCODE_RIGHT); };
        const auto down = [&] { pad ? b.button(SDL_GAMEPAD_BUTTON_DPAD_DOWN) : b.key(SDL_SCANCODE_DOWN); };
        const auto yes = [&] { pad ? b.button(kA) : b.key(SDL_SCANCODE_RETURN); };
        const auto back = [&] { pad ? b.button(kB) : b.key(SDL_SCANCODE_ESCAPE); };
        right();
        REQUIRE(b.looks.tried());
        CHECK(b.looks.tried()->id == "runner");
        yes(); // to what says the price
        CHECK(b.wardrobe.worn(LookSlot::Helmet).id == "regular");
        back(); // or not
        CHECK(b.screen.visible());
        CHECK(b.scene.ui().focused() == b.at("look_helmet_runner"));
        yes(), yes();
        CHECK(b.wardrobe.worn(LookSlot::Helmet).id == "runner");
        back();
        std::set<LookSlot> seen;
        for (int i = 0; i < 9; ++i) seen.insert(b.looks.tried()->slot), down();
        CHECK(seen.size() == kLookSlots); // every row can be reached
        CHECK(b.purse.town.money() == 440);
    }
}

TEST_CASE("looks page: everything is on the screen, at every size and beside the town") {
    // Beside the town a page is 1600 wide and drawn at 0.84.
    for (const vec2 size : {vec2(1280, 720), vec2(1600, 900), vec2(1920, 1080), vec2(2560, 1080)}) {
        CAPTURE(size.x);
        LookBench b(500, size);
        for (const char* id : {"look_helmet_regular", "look_helmet_watcher", "look_arms_heavy", "look_legs_heavy", "look_plates_oilskin", "look_put"}) {
            CAPTURE(std::string(id));
            const vec2 all = b.at(id)->rect().size * b.at(id)->screenScale();
            const UiRect& seen = b.at(id)->clipRect();
            CHECK(seen.size.x == doctest::Approx(all.x).epsilon(0.01));
            CHECK(seen.size.y == doctest::Approx(all.y).epsilon(0.01));
            CHECK(seen.pos.x + seen.size.x <= size.x);
            CHECK(seen.pos.y + seen.size.y <= size.y);
        }
    }
}

TEST_CASE("looks: complete sets preview freely, mix and survive a save") {
    Purse p(0);
    Wardrobe w(shippedLooks());
    for (const char* id : {"caisson", "tern", "sounder", "shale", "bobbin"}) {
        CAPTURE(id);
        const Trim set = look(LookSlot::Helmet, id).collection;
        REQUIRE(set != Trim::None);
        for (const LookSlot slot : {LookSlot::Plates, LookSlot::Cloth, LookSlot::Marks}) {
            const LookChoice& dye = look(slot, id);
            REQUIRE(dye.colour);
            CHECK(glm::length(lookSrgb(*dye.colour) - dye.shown) < .005f);
        }
        const Json before = w.save();
        const Dress preview = w.previewSet(set);
        CHECK(w.save() == before);
        CHECK(preview == dressFrom(shippedLooks(), std::string("set=") + id));
        ModelData head;
        head.skeleton.joints.emplace_back().name = "head";
        fitArmour(head, preview, preview.parts[0]);
        REQUIRE(head.parts.size() == 4);
        CHECK(glm::length(color::toLinear(vec3(head.parts[1].material.color)) - *preview.colours[0]) < .005f);
        CHECK(glm::length(color::toLinear(vec3(head.parts[3].material.color)) - *preview.colours[2]) < .005f);
        w.putSet(set);
        CHECK(w.dress() == preview);
        for (size_t s = 0; s < kLookSlots; ++s) {
            const LookChoice& c = w.worn(static_cast<LookSlot>(s));
            CHECK(c.id == id);
            CHECK(w.owns(c));
        }
        REQUIRE(w.put(look(LookSlot::Legs, "regular"), p.town));
        CHECK(w.dress().trim[2] == Trim::None);
        Wardrobe again(shippedLooks());
        REQUIRE(again.load(w.save()));
        CHECK(again.dress() == dressFrom(shippedLooks(), std::string("set=") + id + ",legs=regular"));
        CHECK(p.town.money() == 0);
    }
}

TEST_CASE("looks: mirror and model have the same fitted pieces even without dyes") {
    for (const LookChoice& c : shippedLooks().all) {
        if (c.collection == Trim::None || c.model.empty()) continue;
        CAPTURE(c.id);
        CAPTURE(c.model);
        const Dress d = Wardrobe(shippedLooks()).dress(c);
        const auto edit = lookEdit(d, c.model);
        REQUIRE(edit.apply);
        Dress plain = d;
        plain.trim = {};
        CHECK(edit.name != lookEdit(plain, c.model).name);
        auto loaded = gltf::parseFile(kLookFiles + c.model + ".glb", gltf::Images::None);
        REQUIRE(loaded);
        ModelData mirror = *loaded;
        const size_t first = mirror.parts.size();
        fitArmour(mirror, d, c.model);
        edit.apply(*loaded);
        REQUIRE(loaded->parts.size() == first + 4);
        REQUIRE(mirror.parts.size() == loaded->parts.size());
        size_t total = 0;
        std::set<std::string> mounts;
        for (size_t i = first; i < mirror.parts.size(); ++i) {
            const MeshData& m = mirror.parts[i].mesh;
            REQUIRE(m.skinned());
            CHECK(m.indices == loaded->parts[i].mesh.indices);
            total += m.indices.size() / 3;
            bool valid = true;
            for (u32 v : m.indices) valid &= v < m.vertices.size();
            for (size_t v = 0; v < m.vertices.size(); ++v) {
                const auto joint = m.skin[v].joints[0];
                REQUIRE(joint < loaded->skeleton.joints.size());
                const std::string& name = loaded->skeleton.joints[joint].name;
                mounts.insert(name);
                valid &= m.skin[v].weights[0] == 1;
                if (name.ends_with("_R")) valid &= m.vertices[v].position.x > 0;
                if (name.ends_with("_L")) valid &= m.vertices[v].position.x < 0;
                valid &= std::abs(glm::length(m.vertices[v].normal) - 1.0f) < .001f;
            }
            CHECK(valid);
        }
        std::set<std::string> expected;
        if (c.slot == LookSlot::Helmet) expected = {"head"};
        if (c.slot == LookSlot::Arms) expected = {"plate_shoulder_R", "plate_shoulder_L", "fore_R", "fore_L"};
        if (c.slot == LookSlot::Legs) expected = {"thigh_R", "thigh_L", "knee_R", "knee_L", "shin_R", "shin_L"};
        CHECK(mounts == expected);
        CHECK(total > 100);
        CHECK(total < 10000);
    }
}

TEST_CASE("looks page: a set waits for confirmation and changes all six slots together") {
    LookBench b(0);
    b.click("look_collections");
    b.click("look_set_tern");
    CHECK(b.put() == "Put on set");
    CHECK(b.changed == 0);
    CHECK(b.wardrobe.dress() == Dress{});
    b.click("look_put");
    CHECK(b.changed == 1);
    CHECK(b.wardrobe.dress() == dressFrom(shippedLooks(), "set=tern"));
    b.click("look_helmet_shale");
    CHECK(b.changed == 2);
    CHECK(b.wardrobe.dress() == dressFrom(shippedLooks(), "set=tern,helmet=shale"));
    b.click("look_collections");
    b.click("look_helmet_regular");
    CHECK(b.wardrobe.dress() == dressFrom(shippedLooks(), "set=tern,helmet=regular"));
    CHECK(b.purse.town.money() == 0);
}

TEST_CASE("looks page: returning to sets restores the first preview and a pad can confirm it") {
    LookBench b(0, {1280, 720});
    for (int visit = 0; visit < 2; ++visit) {
        b.click("look_collections");
        b.frame();
        CHECK(b.scene.ui().focused() == b.at("look_set_caisson"));
        CHECK(b.at("look_set_caisson")->clipRect().size.y > 0);
        if (!visit) {
            b.scene.ui().setFocus(b.at("look_marks_bobbin"));
            b.frame();
            b.click("look_collections");
            b.frame();
        }
    }
    b.button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    CHECK(b.scene.ui().focused() == b.at("look_set_tern"));
    b.button(kA);
    CHECK(b.changed == 0);
    b.button(kA);
    CHECK(b.changed == 1);
    CHECK(b.wardrobe.dress() == dressFrom(shippedLooks(), "set=tern"));
    b.looks.previewSet("set=caisson,helmet=shale");
    b.frame();
    CHECK(b.put() == "Preview");
    CHECK(b.wardrobe.dress() == dressFrom(shippedLooks(), "set=tern"));
}

TEST_CASE("looks page: a gamepad can enter and leave sets from the first row") {
    LookBench b;
    for (const char* id : {"look_set_caisson", "look_helmet_regular"}) {
        b.button(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        REQUIRE(b.scene.ui().focused() == b.at("look_collections"));
        b.button(kA);
        b.frame();
        CHECK(b.scene.ui().focused() == b.at(id));
    }
    CHECK(b.changed == 0);
}
