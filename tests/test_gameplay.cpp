#include <doctest/doctest.h>
#include "core/Tween.h"
#include "gameplay/Action.h"
#include "gameplay/Condition.h"
#include "gameplay/GameData.h"
#include "gameplay/GameState.h"
#include "gameplay/GameplayComponents.h"
#include "gameplay/GameplaySystem.h"
#include "scene/SceneFile.h"
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using namespace sd;

namespace {

namespace fs = std::filesystem;

// Records everything the system asks the game to do. Dialogue is "read" by calling finish().
struct FakeHost : GameplayHost {
    struct Said {
        std::string npc, id;
        std::vector<std::string> lines;
        int voiceOffset = 0;
    };
    std::vector<std::string> looks, hooks, full, areas;
    std::vector<Said> said;
    std::vector<std::function<void()>> pending;
    std::vector<EnvTarget> targets;
    int nothing = 0;
    std::string lastSound;
    float lastVolume = 0.0f, lastPitch = 0.0f;
    bool autoFinish = true;

    void look(const std::string& text) override { looks.push_back(text); }
    void say(const NpcDef& npc, const DialogueNode& node, std::function<void()> done) override {
        said.push_back({npc.id, node.id, node.lines, node.voiceOffset});
        if (autoFinish) done();
        else pending.push_back(std::move(done));
    }
    void sound(const std::string& id, float volume, float pitch) override {
        lastSound = id;
        lastVolume = volume;
        lastPitch = pitch;
    }
    bool hook(const std::string& name, const Action&) override {
        hooks.push_back(name);
        return name != "unknown";
    }
    void areaChanged(const Area* area, const EnvTarget& target) override {
        areas.push_back(area ? area->id : "<none>");
        targets.push_back(target);
    }
    void nothingHappens() override { ++nothing; }
    void inventoryFull(const std::string& item) override { full.push_back(item); }

    void finish() {
        auto done = std::move(pending);
        pending.clear();
        for (auto& fn : done) fn();
    }
};

Action action(ActionType type, std::string target = {}, int value = 0, float at = 0.0f) {
    Action a;
    a.type = type;
    a.target = std::move(target);
    a.value = value;
    a.at = at;
    return a;
}

DialogueNode node(std::string id, std::vector<std::string> lines, std::string when = {}, NodeMode mode = NodeMode::Normal) {
    DialogueNode n;
    n.id = std::move(id);
    n.lines = std::move(lines);
    n.when = std::move(when);
    n.mode = mode;
    return n;
}

struct Rig {
    FakeHost host;
    World world;
    Tweens tweens;
    GameData data;
    GameplaySystem play{host};

    Rig() { registerGameplayComponents(); }
    void begin() { play.begin(world, tweens, data); }
    void advance(float seconds, float step = 0.05f) {
        for (float t = 0.0f; t < seconds - 1e-4f; t += step) tweens.update(step);
    }
};

struct TempDir {
    fs::path path;
    explicit TempDir(const char* name) : path(fs::temp_directory_path() / name) {
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

GameData sampleData() {
    GameData d;
    d.items.push_back({"lantern", "Lantern", "It smells of oil.", vec3(0.9f, 0.7f, 0.2f), vec3(1.0f, 0.5f, 0.1f), "icons/lantern.png"});
    d.items.push_back({"can_empty", "Empty can", "", vec3(0.5f), vec3(0.0f), ""});

    NpcDef wick;
    wick.id = "wick";
    wick.name = "WICK";
    wick.color = {0.9f, 0.8f, 0.1f};
    wick.blip = "blip_low";
    wick.charsPerSecond = 32.5f;
    DialogueNode greet = node("wick_greet", {"Evening.", "Mind the \"step\"."}, "!met_wick", NodeMode::Once);
    greet.actions.push_back(action(ActionType::SetFlag, "met_wick", 1));
    wick.talk.push_back(greet);
    wick.talk.push_back(node("wick_idle", {"Hm.", "Still here?", "..."}, "", NodeMode::Cycle));
    ShowRule rule;
    rule.items = {"lantern"};
    rule.node = node("wick_lantern", {"Keep it lit."}, "seq >= 2");
    rule.node.actions.push_back(action(ActionType::Give, "can_empty", 0, 0.5f));
    wick.show.push_back(rule);
    wick.fallback = "Not interested.";
    wick.fallbackId = "wick_no";
    d.npcs.push_back(wick);

    NpcDef ada;
    ada.id = "ada";
    ada.name = "ADA";
    d.npcs.push_back(ada);

    Sequence intro;
    intro.id = "intro";
    intro.notes = "Plays once at the start.";
    intro.actions.push_back(action(ActionType::SetFlag, "seq", 1));
    Action glow = action(ActionType::TweenEmissive, "row_flame_0", 0, 2.0f);
    glow.color = vec4(1.5f, 0.2f, 0.1f, 0.0f);
    glow.duration = 0.8f;
    intro.actions.push_back(glow);
    d.sequences.push_back(intro);
    return d;
}

std::string dataText(const GameData& d) {
    nlohmann::ordered_json j;
    d.toJson(j);
    return j.dump();
}

} // namespace

// --- GameState ------------------------------------------------------------------------

TEST_CASE("game state: flags and inventory") {
    GameState s(3);
    CHECK(s.get("seq") == 0);
    s.set("seq", 3);
    s.add("seq", 2);
    CHECK(s.get("seq") == 5);

    CHECK(s.give("a"));
    CHECK(s.give("b"));
    CHECK(s.give("c"));
    CHECK_FALSE(s.give("d")); // full
    CHECK_FALSE(s.give(""));
    CHECK(s.has("b"));
    CHECK_FALSE(s.has(""));

    s.select(1);
    CHECK(s.selectedItem() == "b");
    s.swap("b", "b2");
    CHECK(s.selected() == 1);
    CHECK(s.selectedItem() == "b2");
    s.take("b2");
    CHECK(s.selected() == -1);
    CHECK(s.selectedItem().empty());
    CHECK(s.slots()[1].empty());
    CHECK(s.give("d"));
    CHECK(s.slots()[1] == "d"); // first free slot
    s.select(7);
    CHECK(s.selected() == -1);
}

TEST_CASE("game state: JSON round trip") {
    GameState s;
    s.set("seq", 4);
    s.set("_once.wick.greet", 1);
    s.give("lantern");
    s.give("papers");
    s.select(1);
    nlohmann::ordered_json j;
    s.toJson(j);
    CHECK(j["flags"]["seq"] == 4);
    CHECK(j["slots"].size() == 4);
    CHECK(j["selected"] == 1);

    GameState t;
    t.set("stale", 9);
    t.fromJson(j);
    CHECK(t.get("stale") == 0);
    CHECK(t.get("seq") == 4);
    CHECK(t.get("_once.wick.greet") == 1);
    CHECK(t.slots() == s.slots());
    CHECK(t.selectedItem() == "papers");

    nlohmann::ordered_json again;
    t.toJson(again);
    CHECK(again.dump() == j.dump());

    t.clear();
    CHECK(t.flags().empty());
    CHECK_FALSE(t.has("lantern"));
}

// --- Condition ------------------------------------------------------------------------

TEST_CASE("condition: empty is always true") {
    GameState s;
    CHECK(Condition().eval(s));
    CHECK(Condition("").eval(s));
    CHECK(Condition("  \t").eval(s));
    CHECK(Condition("  ").empty());
    CHECK(Condition("  ").valid());
    CHECK_FALSE(Condition("a").empty());
}

TEST_CASE("condition: flags, comparisons and arithmetic") {
    GameState s;
    s.set("seq", 3);
    s.set("clock_min", 350);
    s.set("room:cellar.visits", 2);
    CHECK(Condition("seq").eval(s));
    CHECK_FALSE(Condition("missing").eval(s));
    CHECK(Condition("seq >= 3").eval(s));
    CHECK_FALSE(Condition("seq > 3").eval(s));
    CHECK(Condition("seq<4").eval(s));
    CHECK(Condition("seq <= 3").eval(s));
    CHECK(Condition("seq == 3").eval(s));
    CHECK(Condition("seq != 4").eval(s));
    CHECK(Condition("seq + 1 == 4").eval(s));
    CHECK(Condition("seq - 1 - 1 == 1").eval(s)); // left associative
    CHECK(Condition("-seq == -3").eval(s));
    CHECK(Condition("- -seq == 3").eval(s));
    CHECK(Condition("seq - -1 == 4").eval(s));
    CHECK(Condition("clock_min + 10 >= 360").eval(s));
    CHECK(Condition("room:cellar.visits == 2").eval(s));
    CHECK(Condition("true").eval(s));
    CHECK_FALSE(Condition("false").eval(s));
    CHECK(Condition("true + true == 2").eval(s));
    CHECK(Condition("2147483647 + 1 < 0").eval(s)); // wraps, never undefined
}

TEST_CASE("condition: precedence") {
    GameState s;
    s.set("a", 1);
    // && binds tighter than ||
    CHECK(Condition("a || b && c").eval(s));
    CHECK_FALSE(Condition("(a || b) && c").eval(s));
    CHECK(Condition("b && c || a").eval(s));
    // comparison binds tighter than && / ||
    CHECK(Condition("a == 1 && b == 0").eval(s));
    CHECK(Condition("b == 1 || a == 1").eval(s));
    // arithmetic binds tighter than comparison
    CHECK(Condition("a + 1 == 1 + a").eval(s));
    // '!' covers the whole comparison that follows (not := '!' not | cmp)
    CHECK(Condition("!a == 2").eval(s)); // !(a == 2), not (!a) == 2
    CHECK_FALSE(Condition("!a == 1").eval(s));
    CHECK(Condition("!!a").eval(s));
    CHECK(Condition("!b && a").eval(s));
    CHECK(Condition("!(a && b)").eval(s));
    s.set("seq", 9);
    s.set("clock_min", 100);
    CHECK(Condition("(seq == 9 || rung_out) && clock_min < 360").eval(s));
}

TEST_CASE("condition: has and selected") {
    GameState s;
    s.give("papers");
    s.give("lantern_lit");
    CHECK(Condition("has(papers)").eval(s));
    CHECK(Condition("has( papers )").eval(s));
    CHECK_FALSE(Condition("has(can)").eval(s));
    CHECK(Condition("selected()").eval(s));
    CHECK_FALSE(Condition("selected(lantern_lit)").eval(s));
    s.select(1);
    CHECK(Condition("selected(lantern_lit)").eval(s));
    CHECK_FALSE(Condition("selected()").eval(s));
    CHECK(Condition("has(papers) || selected(nothing)").eval(s));
    CHECK(Condition("has(papers) + has(lantern_lit) == 2").eval(s));
    // "has" without a call is an ordinary flag name
    s.set("has", 5);
    CHECK(Condition("has == 5").eval(s));
}

TEST_CASE("condition: errors name the column and evaluate to false") {
    GameState s;
    s.set("a", 1);
    auto error = [&](const char* text) {
        Condition c(text);
        CHECK_FALSE(c.valid());
        CHECK_FALSE(c.eval(s));
        CHECK(c.source() == text); // the text is kept so the author can fix it
        return c.error();
    };
    CHECK(error("(a") == "col 3: expected ')'");
    CHECK(error("a &&") == "col 5: expected a value, found end of input");
    CHECK(error("a & b") == "col 3: expected '&&'");
    CHECK(error("a | b") == "col 3: expected '||'");
    CHECK(error("a = 1") == "col 3: expected '=='");
    CHECK(error("a b") == "col 3: unexpected 'b'");
    CHECK(error("a)") == "col 2: unexpected ')'");
    CHECK(error("a == ") == "col 6: expected a value, found end of input");
    CHECK(error("&& a") == "col 1: expected a value, found '&'");
    CHECK(error("has()") == "col 5: expected an item name");
    CHECK(error("has(papers") == "col 11: expected ')'");
    CHECK(error("count(x)") == "col 1: unknown function 'count' (use has(item) or selected(item))");
    CHECK(error("3x") == "col 2: unexpected 'x' after a number");
    CHECK(error("99999999999") == "col 1: number is too large");
    CHECK(error("1 < a < 3") == "col 7: comparisons can't be chained; use '&&'");
    CHECK(error("a $ b") == "col 3: unexpected '$'");
    CHECK_FALSE(Condition(std::string(5000, '(')).valid()); // no stack overflow
    CHECK_FALSE(Condition(std::string(5000, '!')).valid());
    CHECK(Condition(std::string(20, '(') + "a" + std::string(20, ')')).eval(s));

    Condition c("a &&");
    c = "a";
    CHECK(c.valid());
    CHECK(c.eval(s));
}

TEST_CASE("condition: flags and items used; copies share the tree") {
    Condition c("seq >= 3 && (has(papers) || selected(lantern)) && !door_barred && seq < 9 && has(papers) && selected()");
    REQUIRE(c.valid());
    CHECK(c.flagsUsed() == std::vector<std::string>{"seq", "door_barred"});
    CHECK(c.itemsUsed() == std::vector<std::string>{"papers", "lantern"});
    CHECK(Condition("true && 3").flagsUsed().empty());
    CHECK(Condition("a &&").flagsUsed().empty());

    Condition copy = c;
    c = "";
    GameState s;
    s.set("seq", 3);
    s.give("papers");
    CHECK(copy.eval(s));
    CHECK(copy.source().rfind("seq >= 3", 0) == 0);
}

// --- Actions --------------------------------------------------------------------------

TEST_CASE("action: type names") {
    const auto& names = actionTypeNames();
    REQUIRE(names.size() == static_cast<size_t>(ActionType::Hook) + 1);
    for (size_t i = 0; i < names.size(); ++i) {
        ActionType t;
        REQUIRE(actionTypeFromName(names[i], t));
        CHECK(static_cast<size_t>(t) == i);
        CHECK(names[i] == actionTypeName(t));
    }
    ActionType t = ActionType::Hook;
    CHECK_FALSE(actionTypeFromName("Explode", t));
    CHECK_FALSE(actionTypeFromName("setflag", t));
}

TEST_CASE("action: only the keys a type uses are written") {
    nlohmann::ordered_json j;
    Action a = action(ActionType::SetFlag, "seq", 4, 2.0f);
    a.text = "ignored";
    a.lines = {"ignored"};
    toJson(a, j);
    CHECK(j.dump() == R"({"type":"SetFlag","target":"seq","value":4,"at":2})");

    toJson(action(ActionType::Give, "can_empty"), j);
    CHECK(j.dump() == R"({"type":"Give","target":"can_empty"})");

    a = action(ActionType::TweenEmissive, "row_flame_0");
    a.color = vec4(1.5f, 0.2f, 0.1f, 0.0f);
    a.duration = 0.8f;
    toJson(a, j);
    CHECK(j.dump() == R"({"type":"TweenEmissive","target":"row_flame_0","color":[1.5,0.2,0.1],"duration":0.8})");

    toJson(action(ActionType::Hook, "endA"), j);
    CHECK(j.dump() == R"({"type":"Hook","target":"endA"})");

    a = action(ActionType::Look);
    a.text = "A bed.";
    toJson(a, j);
    CHECK(j.dump() == R"({"type":"Look","text":"A bed."})");

    a = action(ActionType::TweenLight, "lamp");
    a.amount = 0.0f;
    toJson(a, j);
    CHECK(j.dump() == R"({"type":"TweenLight","target":"lamp","amount":0})");
}

TEST_CASE("action: JSON round trip for every type") {
    ActionList list;
    for (size_t i = 0; i < actionTypeNames().size(); ++i) {
        Action a;
        a.type = static_cast<ActionType>(i);
        a.at = 0.25f * static_cast<float>(i);
        a.duration = 1.5f;
        a.target = "target" + std::to_string(i);
        a.text = "text";
        a.value = 7;
        a.amount = 2.5f;
        a.vec = {1, 2, 3};
        a.color = {0.1f, 0.2f, 0.3f, 1.0f};
        a.lines = {"one", "two"};
        list.push_back(a);
    }
    nlohmann::ordered_json j;
    toJson(list, j);
    ActionList back;
    std::string error;
    REQUIRE(fromJson(j, back, &error));
    CHECK(error.empty());
    REQUIRE(back.size() == list.size());
    nlohmann::ordered_json again;
    toJson(back, again);
    CHECK(again.dump() == j.dump());

    for (size_t i = 0; i < back.size(); ++i) {
        CHECK(back[i].type == list[i].type);
        CHECK(back[i].at == list[i].at);
        CHECK(back[i].duration == list[i].duration);
    }
    const Action& say = back[static_cast<size_t>(ActionType::Say)];
    CHECK(say.target == "target6");
    CHECK(say.text == "text");
    CHECK(say.lines == std::vector<std::string>{"one", "two"});
    const Action& move = back[static_cast<size_t>(ActionType::Move)];
    CHECK(move.vec == vec3(1, 2, 3));
    CHECK(move.text.empty()); // not a Move field: not written
    const Action& light = back[static_cast<size_t>(ActionType::TweenLight)];
    CHECK(light.amount == 2.5f);
    CHECK(light.color == vec4(0.1f, 0.2f, 0.3f, 1.0f));
    const Action& hook = back[static_cast<size_t>(ActionType::Hook)];
    CHECK(hook.value == 7);
    CHECK(hook.vec == vec3(1, 2, 3));
    CHECK(listDuration(back) == doctest::Approx(0.25f * 18 + 1.5f));
    CHECK(listDuration({}) == 0.0f);
}

TEST_CASE("action: missing keys load as defaults, bad ones are errors") {
    Action a;
    std::string error;
    REQUIRE(fromJson(nlohmann::ordered_json::parse(R"({"type":"Sound","target":"creak"})"), a, &error));
    CHECK(a.type == ActionType::Sound);
    CHECK(a.amount == 1.0f);
    CHECK(a.value == 0);
    CHECK(a.at == 0.0f);

    // A three-number colour on a light still tweens the colour.
    REQUIRE(fromJson(nlohmann::ordered_json::parse(R"({"type":"TweenLight","target":"l","color":[1,0,0]})"), a));
    CHECK(a.color == vec4(1, 0, 0, 1));

    Action keep = action(ActionType::Give, "kept");
    CHECK_FALSE(fromJson(nlohmann::ordered_json::parse(R"({"type":"Explode","target":"x"})"), keep, &error));
    CHECK(error == "unknown action type 'Explode'");
    CHECK(keep.target == "kept");
    error.clear();
    CHECK_FALSE(fromJson(nlohmann::ordered_json::parse(R"({"target":"x"})"), keep, &error));
    CHECK(error.find("type") != std::string::npos);
    CHECK_FALSE(fromJson(nlohmann::ordered_json::parse(R"({"type":"SetFlag","target":"x","value":"three"})"), keep));
    CHECK_FALSE(fromJson(nlohmann::ordered_json::parse(R"({"type":"Move","target":"x","vec":[1,2]})"), keep));
    CHECK_FALSE(fromJson(nlohmann::ordered_json::parse(R"([1])"), keep));
    CHECK_FALSE(fromJson(nlohmann::ordered_json(), keep)); // null, without an error string

    // A list keeps what parses and names the entry that didn't.
    ActionList list;
    error.clear();
    CHECK_FALSE(fromJson(nlohmann::ordered_json::parse(R"([{"type":"Give","target":"a"},{"type":"Nope"},{"type":"Take","target":"a"}])"),
                         list, &error));
    CHECK(list.size() == 2);
    CHECK(error == "action 2: unknown action type 'Nope'");
    CHECK_FALSE(fromJson(nlohmann::ordered_json::parse("{}"), list));
}

// --- GameData -------------------------------------------------------------------------

TEST_CASE("game data: whole-data JSON round trip") {
    GameData d = sampleData();
    nlohmann::ordered_json j;
    d.toJson(j);
    GameData back;
    std::vector<std::string> errors;
    REQUIRE(back.fromJson(j, &errors));
    CHECK(errors.empty());
    CHECK(dataText(back) == dataText(d));

    const NpcDef* wick = back.findNpc("wick");
    REQUIRE(wick);
    CHECK(wick->name == "WICK");
    CHECK(wick->charsPerSecond == 32.5f);
    REQUIRE(wick->talk.size() == 2);
    CHECK(wick->talk[0].mode == NodeMode::Once);
    CHECK(wick->talk[0].when.source() == "!met_wick");
    CHECK(wick->talk[0].lines[1] == "Mind the \"step\".");
    CHECK(wick->talk[0].actions.size() == 1);
    CHECK(wick->talk[1].mode == NodeMode::Cycle);
    REQUIRE(wick->show.size() == 1);
    CHECK(wick->show[0].items == std::vector<std::string>{"lantern"});
    CHECK(wick->show[0].node.id == "wick_lantern");
    CHECK(wick->fallbackId == "wick_no");
    CHECK(back.findItem("lantern")->dot == vec3(1.0f, 0.5f, 0.1f));
    CHECK(back.findItem("lantern")->icon == "icons/lantern.png");
    CHECK(back.findItem("nope") == nullptr);
    CHECK(back.findSequence("intro")->notes == "Plays once at the start.");
    CHECK(back.findSequence("nope") == nullptr);
    CHECK(back.findNpc("nope") == nullptr);
}

TEST_CASE("game data: save and load in a folder, stale files removed") {
    TempDir dir("sd_test_gamedata");
    GameData d = sampleData();
    REQUIRE(d.save(dir.path));
    CHECK(fs::exists(dir.path / "data" / "items.json"));
    CHECK(fs::exists(dir.path / "data" / "npcs" / "wick.json"));
    CHECK(fs::exists(dir.path / "data" / "npcs" / "ada.json"));
    CHECK(fs::exists(dir.path / "data" / "sequences" / "intro.json"));
    CHECK_FALSE(fs::exists(dir.path / "data" / "npcs" / "wick.json.tmp"));

    // Pretty: two-space indent, one field per line.
    std::ifstream file(dir.path / "data" / "npcs" / "wick.json");
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    file.close();
    CHECK(text.rfind("{\n  \"id\": \"wick\",\n  \"name\": \"WICK\",\n  \"color\": [0.9, 0.8, 0.1],\n", 0) == 0);
    CHECK(text.find("{\"type\": \"SetFlag\", \"target\": \"met_wick\", \"value\": 1}") != std::string::npos);
    CHECK(text.back() == '\n');
    CHECK(nlohmann::ordered_json::parse(text)["talk"][0]["lines"][1] == "Mind the \"step\".");

    GameData back;
    std::vector<std::string> errors;
    REQUIRE(back.load(dir.path, &errors));
    CHECK(errors.empty());
    REQUIRE(back.items.size() == 2);
    CHECK(back.items[0].id == "lantern"); // items keep their order
    CHECK(back.items[1].id == "can_empty");
    REQUIRE(back.npcs.size() == 2);
    CHECK(back.npcs[0].id == "ada"); // npcs and sequences come back sorted by id
    CHECK(back.npcs[1].id == "wick");
    std::swap(back.npcs[0], back.npcs[1]);
    CHECK(dataText(back) == dataText(d));

    // Saving again writes the same bytes.
    REQUIRE(back.save(dir.path));
    std::ifstream again(dir.path / "data" / "npcs" / "wick.json");
    std::string text2((std::istreambuf_iterator<char>(again)), std::istreambuf_iterator<char>());
    again.close();
    CHECK(text2 == text);

    // Remove an npc and a sequence: their files go, other files in the folder stay.
    { std::ofstream(dir.path / "data" / "npcs" / "notes.txt") << "keep me"; }
    d.npcs.erase(d.npcs.begin() + 1); // ada
    d.sequences.clear();
    REQUIRE(d.save(dir.path));
    CHECK(fs::exists(dir.path / "data" / "npcs" / "wick.json"));
    CHECK_FALSE(fs::exists(dir.path / "data" / "npcs" / "ada.json"));
    CHECK_FALSE(fs::exists(dir.path / "data" / "sequences" / "intro.json"));
    CHECK(fs::exists(dir.path / "data" / "npcs" / "notes.txt"));
    REQUIRE(back.load(dir.path));
    CHECK(back.npcs.size() == 1);
    CHECK(back.sequences.empty());
}

TEST_CASE("game data: missing folders are empty data; broken files are reported and the rest kept") {
    TempDir dir("sd_test_gamedata_bad");
    GameData d = sampleData();
    std::vector<std::string> errors;
    CHECK(d.load(dir.path / "nowhere", &errors));
    CHECK(errors.empty());
    CHECK(d.items.empty());
    CHECK(d.npcs.empty());

    REQUIRE(sampleData().save(dir.path));
    { std::ofstream(dir.path / "data" / "npcs" / "broken.json") << "{ not json"; }
    { std::ofstream(dir.path / "data" / "sequences" / "odd.json")
          << R"({"actions":[{"type":"SetFlag","target":"a","value":1},{"type":"Explode"}]})"; }
    { std::ofstream(dir.path / "data" / "npcs" / "typo.json")
          << R"({"id":"other_name","name":"T","talk":[{"id":"t1","when":"a &&","lines":["x"]}]})"; }

    CHECK_FALSE(d.load(dir.path, &errors));
    REQUIRE(errors.size() == 3);
    CHECK(errors[0].rfind("data/npcs/broken.json: invalid JSON", 0) == 0);
    CHECK(errors[1] == "data/sequences/odd.json: action 2: unknown action type 'Explode'");
    CHECK(errors[2] == "npc 'typo' talk 't1': condition \"a &&\": col 5: expected a value, found end of input");
    CHECK(d.findNpc("wick"));
    CHECK(d.findNpc("broken") == nullptr);
    REQUIRE(d.findNpc("typo")); // the file name is the id
    CHECK(d.findNpc("typo")->talk[0].when.source() == "a &&");
    REQUIRE(d.findSequence("odd"));
    CHECK(d.findSequence("odd")->actions.size() == 1);
    CHECK_FALSE(d.load(dir.path)); // no error list is fine too

    // A condition that doesn't parse is reported but is not a failed load.
    fs::remove(dir.path / "data" / "npcs" / "broken.json");
    fs::remove(dir.path / "data" / "sequences" / "odd.json");
    errors.clear();
    CHECK(d.load(dir.path, &errors));
    CHECK(errors.size() == 1);

    // Ids that can't be file names are refused instead of escaping the folder.
    GameData evil;
    evil.npcs.push_back({});
    evil.npcs[0].id = "../../escape";
    CHECK_FALSE(evil.save(dir.path));
    CHECK_FALSE(fs::exists(dir.path / "escape.json"));
    CHECK_FALSE(fs::exists(dir.path.parent_path() / "escape.json"));
}

TEST_CASE("game data: saving never loses a file that could not be read") {
    TempDir dir("sd_test_gamedata_unread");
    const fs::path data = dir.path / "data";
    auto textOf = [](const fs::path& p) {
        std::ifstream file(p, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    };
    REQUIRE(sampleData().save(dir.path));
    // A typo made by hand in each kind of file.
    { std::ofstream(data / "items.json") << "[{\"id\": \"lantern\",}]"; }
    { std::ofstream(data / "npcs" / "ada.json") << "{\"id\": \"ada\" \"name\": \"ADA\"}"; }
    { std::ofstream(data / "npcs" / "wick.json") << "{ also broken"; }

    GameData d;
    CHECK_FALSE(d.load(dir.path));
    CHECK(d.items.empty());
    CHECK(d.npcs.empty());

    // Something else is edited and saved: the npcs that didn't load are still there, and the
    // files that had to be written again left a copy behind.
    d.items.push_back(sampleData().items[0]);
    d.npcs.push_back({});
    d.npcs[0].id = "wick";
    REQUIRE(d.save(dir.path));
    CHECK(textOf(data / "npcs" / "ada.json") == "{\"id\": \"ada\" \"name\": \"ADA\"}");
    CHECK(textOf(data / "npcs" / "wick.json.bak") == "{ also broken");
    CHECK(textOf(data / "items.json.bak") == "[{\"id\": \"lantern\",}]");
    GameData back;
    CHECK_FALSE(back.load(dir.path)); // ada is still broken
    CHECK(back.items.size() == 1);
    CHECK(back.findNpc("wick"));
}

TEST_CASE("game data: lint") {
    GameData d = sampleData();
    CHECK(d.lint().empty());

    d.items.push_back(d.items[0]);                                                 // duplicate item
    d.npcs.push_back(d.npcs[1]);                                                   // duplicate npc
    d.sequences.push_back({"", "", {}});                                           // no id
    d.npcs[0].talk[0].when = "met_wick &&";                                        // doesn't parse
    d.npcs[0].talk[1].when = "has(ghost_item)";                                    // unknown item in a condition
    d.npcs[0].talk[1].actions.push_back(action(ActionType::Give, "nothing"));      // unknown item
    d.npcs[0].talk[1].actions.push_back(action(ActionType::Talk, "nobody"));       // unknown npc
    d.npcs[0].show[0].items.push_back("mystery");                                  // unknown item
    d.npcs[0].show[0].node.id = "wick_greet";                                      // duplicate node id
    d.sequences[0].actions.push_back(action(ActionType::PlaySequence, "outro"));   // unknown sequence
    Action swap = action(ActionType::Swap, "lantern");
    swap.text = "lantern_lit";
    d.sequences[0].actions.push_back(swap);                                        // unknown replacement

    std::vector<std::string> lint = d.lint();
    auto has = [&](const std::string& text) {
        bool found = std::find(lint.begin(), lint.end(), text) != lint.end();
        if (!found) {
            std::string all;
            for (const std::string& l : lint) all += "\n  " + l;
            FAIL_CHECK("missing lint: " << text << "\ngot:" << all);
        }
    };
    has("duplicate item id 'lantern'");
    has("duplicate npc id 'ada'");
    has("sequence without an id");
    has("npc 'wick' talk 'wick_greet': condition \"met_wick &&\": col 12: expected a value, found end of input");
    has("npc 'wick' talk 'wick_idle': condition: unknown item 'ghost_item'");
    has("npc 'wick' talk 'wick_idle': action 1 (Give): unknown item 'nothing'");
    has("npc 'wick' talk 'wick_idle': action 2 (Talk): unknown npc 'nobody'");
    has("npc 'wick' show 'wick_greet': unknown item 'mystery'");
    has("npc 'wick': duplicate node id 'wick_greet'");
    has("sequence 'intro': action 3 (PlaySequence): unknown sequence 'outro'");
    has("sequence 'intro': action 4 (Swap): unknown item 'lantern_lit'");
    CHECK(lint.size() == 11);
}

// --- Dialogue -------------------------------------------------------------------------

TEST_CASE("dialogue: first node whose condition holds; Once nodes play once") {
    Rig r;
    r.data = sampleData();
    r.begin();
    const NpcDef& wick = *r.data.findNpc("wick");

    CHECK(r.play.pickTalkNode(wick) == &wick.talk[0]);
    r.host.autoFinish = false;
    r.play.talk("wick");
    REQUIRE(r.host.said.size() == 1);
    CHECK(r.host.said[0].npc == "wick");
    CHECK(r.host.said[0].id == "wick_greet");
    CHECK(r.host.said[0].lines.size() == 2); // Once plays every line
    CHECK(r.play.busy());
    CHECK(r.play.state().get("met_wick") == 0); // actions wait for the last line
    CHECK(r.play.state().get("_once.wick.wick_greet") == 1);
    r.host.finish();
    CHECK_FALSE(r.play.busy());
    CHECK(r.play.state().get("met_wick") == 1);

    // Even with its condition true again, a played Once node is skipped.
    r.play.state().set("met_wick", 0);
    CHECK(r.play.pickTalkNode(wick) == &wick.talk[1]);

    // The flag is the whole memory: a restored save game behaves the same.
    nlohmann::ordered_json save;
    r.play.state().toJson(save);
    r.play.state().clear();
    CHECK(r.play.pickTalkNode(wick) == &wick.talk[0]);
    r.play.state().fromJson(save);
    CHECK(r.play.pickTalkNode(wick) == &wick.talk[1]);
}

TEST_CASE("dialogue: Cycle nodes play one line per visit and wrap") {
    Rig r;
    r.data = sampleData();
    r.begin();
    r.play.state().set("met_wick", 1);
    for (int i = 0; i < 5; ++i) r.play.talk("wick");
    REQUIRE(r.host.said.size() == 5);
    const char* expected[] = {"Hm.", "Still here?", "...", "Hm.", "Still here?"};
    for (size_t i = 0; i < 5; ++i) {
        CHECK(r.host.said[i].id == "wick_idle");
        REQUIRE(r.host.said[i].lines.size() == 1);
        CHECK(r.host.said[i].lines[0] == expected[i]);
        CHECK(r.host.said[i].voiceOffset == static_cast<int>(i % 3)); // voice/wick_idle_<offset+1>.wav
    }
    CHECK(r.play.state().get("_cycle.wick.wick_idle") == 2);

    // Restoring the flag restores the position.
    r.play.state().set("_cycle.wick.wick_idle", 0);
    r.play.talk("wick");
    CHECK(r.host.said.back().lines[0] == "Hm.");

    // No node at all: nothing is said.
    r.play.talk("ada");
    CHECK(r.host.said.size() == 6);
    CHECK(r.host.nothing == 1);
    r.play.talk("nobody");
    CHECK(r.host.said.size() == 6);
}

TEST_CASE("dialogue: show rules and the fallback line") {
    Rig r;
    r.data = sampleData();
    NpcDef& wick = *r.data.findNpc("wick");
    ShowRule any; // no items: any item
    any.node = node("wick_any", {"What's that?"}, "curious");
    wick.show.push_back(any);
    r.begin();

    // The rule's condition fails: fallback, as a temporary node.
    const DialogueNode* n = r.play.pickShowNode(wick, "lantern");
    REQUIRE(n);
    CHECK(n->id == "wick_no");
    CHECK(n->lines == std::vector<std::string>{"Not interested."});

    r.play.state().set("seq", 2);
    CHECK(r.play.pickShowNode(wick, "lantern") == &wick.show[0].node);
    CHECK(r.play.pickShowNode(wick, "can_empty")->id == "wick_no"); // not in the rule's items
    r.play.state().set("curious", 1);
    CHECK(r.play.pickShowNode(wick, "can_empty") == &wick.show[1].node);
    CHECK(r.play.pickShowNode(wick, "lantern") == &wick.show[0].node); // first match wins
    CHECK(r.play.pickShowNode(*r.data.findNpc("ada"), "lantern") == nullptr); // no rules, no fallback

    // Clicking the npc's body (or a child of it) with the item selected.
    Entity body = r.world.create("WickBody");
    r.world.add<NpcSpawn>(body, NpcSpawn{"wick"});
    Entity hat = r.world.create("Hat");
    r.world.setParent(hat, body, false);
    r.play.state().give("lantern");
    r.play.state().select(0);
    CHECK(r.play.clickable(hat) == body);
    CHECK(r.play.prompt(body) == "WICK");
    REQUIRE(r.play.interact(hat));
    REQUIRE(r.host.said.size() == 1);
    CHECK(r.host.said[0].id == "wick_lantern");
    CHECK_FALSE(r.play.state().has("can_empty")); // Give is scheduled at 0.5 s
    r.advance(0.6f);
    CHECK(r.play.state().has("can_empty"));

    // Empty hands: the talk nodes.
    r.play.state().select(-1);
    REQUIRE(r.play.interact(body));
    CHECK(r.host.said.back().id == "wick_greet");

    // An item nobody cares about, on an npc without a fallback.
    Entity ada = r.world.create("Ada");
    r.world.add<NpcSpawn>(ada, NpcSpawn{"ada"});
    r.play.state().select(0);
    size_t before = r.host.said.size();
    CHECK(r.play.interact(ada));
    CHECK(r.host.said.size() == before);
    CHECK(r.host.nothing == 1);
}

// --- Interactables --------------------------------------------------------------------

TEST_CASE("interact: rule matching by item and condition") {
    Rig r;
    r.data = sampleData();
    r.begin();
    Entity door = r.world.create("Door");
    Entity handle = r.world.create("Handle");
    Entity knob = r.world.create("Knob");
    r.world.setParent(handle, door, false);
    r.world.setParent(knob, handle, false);
    Entity wall = r.world.create("Wall");

    Interactable it;
    it.prompt = "Door";
    it.look = "A heavy door.";
    UseRule open; // empty hands, only when unlocked
    open.when = "unlocked";
    open.actions.push_back(action(ActionType::SetFlag, "opened", 1));
    UseRule key;
    key.items = {"key", "master_key"};
    key.actions.push_back(action(ActionType::SetFlag, "unlocked", 1));
    UseRule crowbar;
    crowbar.items = {"crowbar"};
    crowbar.when = "false";
    UseRule anything;
    anything.items = {"*"};
    anything.actions.push_back(action(ActionType::AddFlag, "pokes", 1));
    it.rules = {open, key, crowbar, anything};
    r.world.add<Interactable>(door, it);

    GameState& s = r.play.state();
    s.give("key");
    s.give("crowbar");
    s.give("master_key");

    // Not clickable at all.
    CHECK_FALSE(r.play.interact(wall));
    CHECK_FALSE(r.play.interact(kNullEntity));
    CHECK(r.play.clickable(wall) == kNullEntity);

    // Resolved up the parent chain.
    CHECK(r.play.clickable(knob) == door);
    CHECK(r.play.prompt(door) == "Door");

    // Empty hands, no rule holds: the look text.
    CHECK(r.play.interact(knob));
    CHECK(r.host.looks == std::vector<std::string>{"A heavy door."});
    CHECK(s.get("opened") == 0);

    // An item with a failing condition falls through to "*".
    s.select(1); // crowbar
    CHECK(r.play.interact(door));
    CHECK(s.get("pokes") == 1);
    CHECK(s.get("unlocked") == 0);

    // The key: first matching rule only.
    s.select(0);
    CHECK(r.play.interact(door));
    CHECK(s.get("unlocked") == 1);
    CHECK(s.get("pokes") == 1);
    s.set("unlocked", 0);
    s.select(2); // master_key is in the same rule
    CHECK(r.play.interact(door));
    CHECK(s.get("unlocked") == 1);

    // Empty hands now match the first rule; "*" never matches empty hands.
    s.select(-1);
    CHECK(r.play.interact(door));
    CHECK(s.get("opened") == 1);
    CHECK(s.get("pokes") == 1);
    CHECK(r.host.looks.size() == 1);

    // An item no rule accepts.
    r.world.get<Interactable>(door).rules.pop_back();
    s.select(1);
    CHECK(r.play.interact(door));
    CHECK(r.host.nothing == 1);
    CHECK(r.host.looks.size() == 1); // look is for empty hands only

    // Empty hands, no rule, no look text.
    s.select(-1);
    s.set("unlocked", 0);
    r.world.get<Interactable>(door).look.clear();
    CHECK(r.play.interact(door));
    CHECK(r.host.nothing == 2);

    // Disabled: ignored, and the click falls through to an ancestor if there is one.
    Interactable inner;
    inner.prompt = "Handle";
    inner.look = "Brass.";
    r.world.add<Interactable>(handle, inner);
    CHECK(r.play.clickable(knob) == handle);
    r.world.get<Interactable>(handle).enabled = false;
    CHECK(r.play.clickable(knob) == door);
    r.world.get<Interactable>(door).enabled = false;
    CHECK(r.play.clickable(knob) == kNullEntity);
    CHECK_FALSE(r.play.interact(knob));
    CHECK(r.play.prompt(door).empty());
}

// --- Actions at run time --------------------------------------------------------------

TEST_CASE("run: immediate actions are synchronous, later ones wait for the tweens") {
    Rig r;
    r.data = sampleData();
    r.begin();
    ActionList list;
    list.push_back(action(ActionType::SetFlag, "late", 1, 1.0f));
    list.push_back(action(ActionType::SetFlag, "now", 1));
    list.push_back(action(ActionType::AddFlag, "now", 2));
    list.push_back(action(ActionType::SetFlag, "later", 1, 2.0f));
    r.play.run(list);
    GameState& s = r.play.state();
    CHECK(s.get("now") == 3);
    CHECK(s.get("late") == 0);
    r.advance(0.9f);
    CHECK(s.get("late") == 0);
    r.advance(0.2f);
    CHECK(s.get("late") == 1);
    CHECK(s.get("later") == 0);
    r.advance(1.0f);
    CHECK(s.get("later") == 1);
    CHECK(r.tweens.size() == 0);
}

TEST_CASE("run: end() cancels what is still scheduled") {
    Rig r;
    r.begin();
    ActionList list;
    list.push_back(action(ActionType::SetFlag, "late", 1, 1.0f));
    list.push_back(action(ActionType::Hook, "boom", 0, 0.5f));
    Entity box = r.world.create("Box");
    Action move = action(ActionType::Move, "Box");
    move.vec = {10, 0, 0};
    move.duration = 2.0f;
    list.push_back(move);
    r.play.run(list);
    r.advance(0.25f);
    float x = r.world.get<Transform>(box).position.x;
    CHECK(x > 0.0f);
    CHECK(r.tweens.size() == 3);
    r.play.end();
    CHECK(r.tweens.size() == 0);
    r.advance(3.0f);
    CHECK(r.host.hooks.empty());
    CHECK(r.world.get<Transform>(box).position.x == x);
    r.play.run(list); // outside begin / end: ignored
    CHECK(r.tweens.size() == 0);

    // A dialogue that finishes after end() must not run its actions.
    r.data = sampleData();
    r.begin();
    r.host.autoFinish = false;
    r.play.talk("wick");
    CHECK(r.play.busy());
    r.play.end();
    CHECK_FALSE(r.play.busy());
    r.begin();
    r.host.finish();
    CHECK(r.play.state().get("met_wick") == 0);
}

TEST_CASE("run: state, feedback and flow actions") {
    Rig r;
    r.data = sampleData();
    r.play.state() = GameState(2);
    r.begin();
    GameState& s = r.play.state();

    ActionList list;
    list.push_back(action(ActionType::Give, "lantern"));
    list.push_back(action(ActionType::Give, "can_empty"));
    list.push_back(action(ActionType::Give, "papers")); // full
    r.play.run(list);
    CHECK(s.has("lantern"));
    CHECK(r.host.full == std::vector<std::string>{"papers"});

    Action swap = action(ActionType::Swap, "can_empty");
    swap.text = "can_full";
    s.select(1);
    r.play.run({swap, action(ActionType::Take, "lantern")});
    CHECK(s.selectedItem() == "can_full");
    CHECK_FALSE(s.has("lantern"));

    Action look = action(ActionType::Look);
    look.text = "Dusty.";
    Action sound = action(ActionType::Sound, "creak", 150);
    sound.amount = 0.5f;
    r.play.run({look, sound, action(ActionType::Hook, "endA"), action(ActionType::Hook, "unknown")});
    CHECK(r.host.looks == std::vector<std::string>{"Dusty."});
    CHECK(r.host.lastSound == "creak");
    CHECK(r.host.lastVolume == 0.5f);
    CHECK(r.host.lastPitch == doctest::Approx(1.5f));
    CHECK(r.host.hooks == std::vector<std::string>{"endA", "unknown"});
    r.play.run({action(ActionType::Sound, "tick")});
    CHECK(r.host.lastPitch == 1.0f); // value 0 = 100 %
    CHECK(r.host.lastVolume == 1.0f);

    // Say: a synthetic node, id from text or "<npc>_say".
    Action say = action(ActionType::Say, "wick");
    say.lines = {"Psst.", "Over here."};
    Action named = say;
    named.text = "wick_psst";
    r.host.autoFinish = false;
    r.play.run({say, named, action(ActionType::Say, "nobody")});
    REQUIRE(r.host.said.size() == 2);
    CHECK(r.host.said[0].id == "wick_say");
    CHECK(r.host.said[0].lines.size() == 2);
    CHECK(r.host.said[1].id == "wick_psst");
    CHECK(r.play.busy());
    r.host.pending[0](); // the older line ending doesn't end the newer one
    CHECK(r.play.busy());
    r.host.pending[1]();
    CHECK_FALSE(r.play.busy());
    r.host.pending.clear();
    r.host.autoFinish = true;

    // Talk picks a node like a click would.
    r.play.run({action(ActionType::Talk, "wick")});
    CHECK(r.host.said.back().id == "wick_greet");
    CHECK(s.get("met_wick") == 1);

    // PlaySequence runs the sequence's timeline.
    CHECK_FALSE(r.play.playSequence("nope"));
    r.play.run({action(ActionType::PlaySequence, "intro"), action(ActionType::PlaySequence, "nope")});
    CHECK(s.get("seq") == 1);

    // A sequence that plays itself straight away is stopped, not a stack overflow.
    Sequence loop;
    loop.id = "loop";
    loop.actions = {action(ActionType::AddFlag, "loops", 1), action(ActionType::PlaySequence, "loop")};
    r.data.sequences.push_back(loop);
    CHECK(r.play.playSequence("loop"));
    CHECK(s.get("loops") > 1);
    CHECK(s.get("loops") < 100);
}

TEST_CASE("run: world actions find entities by name or Interactable id") {
    Rig r;
    r.begin();
    Entity lamp = r.world.create("Lamp");
    r.world.add<PointLightComponent>(lamp).intensity = 1.0f;
    r.world.add<MeshRenderer>(lamp);
    Entity shade = r.world.create("Shade");
    r.world.add<MeshRenderer>(shade);
    r.world.add<ModelRenderer>(shade);
    r.world.setParent(shade, lamp, false);
    Entity lever = r.world.create("Lever Mesh");
    Interactable it;
    it.id = "lever";
    r.world.add<Interactable>(lever, it);
    r.world.add<Trigger>(lever);

    CHECK(r.play.findEntity("Lamp") == lamp);
    CHECK(r.play.findEntity("lever") == lever);
    CHECK(r.play.findEntity("Lever Mesh") == lever);
    CHECK(r.play.findEntity("nope") == kNullEntity);
    CHECK(r.play.findEntity("") == kNullEntity);

    // Hide / Show: the entity and its children, through the renderers' visible flag.
    r.play.run({action(ActionType::Hide, "Lamp")});
    CHECK_FALSE(r.world.get<MeshRenderer>(lamp).visible);
    CHECK_FALSE(r.world.get<MeshRenderer>(shade).visible);
    CHECK_FALSE(r.world.get<ModelRenderer>(shade).visible);
    CHECK(r.world.get<PointLightComponent>(lamp).enabled); // lights are Enable / Disable
    r.play.run({action(ActionType::Show, "Lamp")});
    CHECK(r.world.get<MeshRenderer>(lamp).visible);
    CHECK(r.world.get<ModelRenderer>(shade).visible);

    // Enable / Disable.
    r.play.run({action(ActionType::Disable, "lever"), action(ActionType::Disable, "Lamp"), action(ActionType::Disable, "nope")});
    CHECK_FALSE(r.world.get<Interactable>(lever).enabled);
    CHECK_FALSE(r.world.get<Trigger>(lever).enabled);
    CHECK_FALSE(r.world.get<PointLightComponent>(lamp).enabled);
    CHECK(r.world.get<MeshRenderer>(lamp).visible);
    r.play.run({action(ActionType::Enable, "lever"), action(ActionType::Enable, "Lamp")});
    CHECK(r.world.get<Interactable>(lever).enabled);
    CHECK(r.world.get<Trigger>(lever).enabled);
    CHECK(r.world.get<PointLightComponent>(lamp).enabled);

    // Instant move / rotate.
    Action move = action(ActionType::Move, "Lamp");
    move.vec = {1, 2, 3};
    Action rotate = action(ActionType::Rotate, "Lamp");
    rotate.vec = {0, 90, 0};
    r.play.run({move, rotate});
    CHECK(r.world.get<Transform>(lamp).position == vec3(1, 2, 3));
    vec3 forward = r.world.get<Transform>(lamp).rotation * vec3(0, 0, -1);
    CHECK(forward.x == doctest::Approx(-1.0f));
    CHECK(forward.z == doctest::Approx(0.0f).epsilon(0.001));

    // Tweened: light, emissive, position. Entities are created meanwhile (storage moves).
    Action light = action(ActionType::TweenLight, "Lamp");
    light.amount = 5.0f;
    light.color = {1, 0, 0, 1};
    light.duration = 1.0f;
    Action glow = action(ActionType::TweenEmissive, "Lamp");
    glow.color = {2, 4, 6, 0};
    glow.amount = 0.5f;
    glow.duration = 1.0f;
    move.vec = {5, 2, 3};
    move.duration = 1.0f;
    move.at = 0.5f;
    r.play.run({light, glow, move});
    r.advance(0.5f);
    for (int i = 0; i < 200; ++i) r.world.add<PointLightComponent>(r.world.create());
    float mid = r.world.get<PointLightComponent>(lamp).intensity;
    CHECK(mid > 1.0f);
    CHECK(mid < 5.0f);
    CHECK(r.world.get<Transform>(lamp).position.x == 1.0f); // its Move hasn't started
    r.advance(0.6f);
    CHECK(r.world.get<PointLightComponent>(lamp).intensity == doctest::Approx(5.0f));
    CHECK(r.world.get<PointLightComponent>(lamp).color == vec3(1, 0, 0));
    CHECK(r.world.get<MeshRenderer>(lamp).material.emissive.z == doctest::Approx(3.0f));
    float x = r.world.get<Transform>(lamp).position.x;
    CHECK(x > 1.0f);
    CHECK(x < 5.0f);
    r.advance(1.0f);
    CHECK(r.world.get<Transform>(lamp).position.x == doctest::Approx(5.0f));

    // A light colour with alpha 0 leaves the colour alone.
    light.color = {0, 1, 0, 0};
    light.amount = 2.0f;
    light.duration = 0.0f;
    r.play.run({light});
    CHECK(r.world.get<PointLightComponent>(lamp).intensity == 2.0f);
    CHECK(r.world.get<PointLightComponent>(lamp).color == vec3(1, 0, 0));

    // The target dying mid-tween is harmless.
    move.at = 0.0f;
    move.vec = {9, 9, 9};
    r.play.run({move});
    r.advance(0.2f);
    r.world.destroyImmediate(lamp);
    r.advance(1.0f);
    CHECK_FALSE(r.world.valid(lamp));
}

// --- Triggers, areas, flicker ---------------------------------------------------------

TEST_CASE("trigger: fires on entering, once") {
    Rig r;
    r.begin();
    Entity e = r.world.create(Transform{{10, 0, 0}}, "Tripwire");
    Trigger t;
    t.size = {2, 2, 2};
    t.actions.push_back(action(ActionType::AddFlag, "tripped", 1));
    r.world.add<Trigger>(e, t);
    GameState& s = r.play.state();

    r.play.update(0.016f, {0, 0, 0});
    CHECK(s.get("tripped") == 0);
    r.play.update(0.016f, {10.5f, 0.5f, -0.5f});
    CHECK(s.get("tripped") == 1);
    CHECK_FALSE(r.world.get<Trigger>(e).enabled); // once
    r.play.update(0.016f, {10.5f, 0.5f, -0.5f});
    r.play.update(0.016f, {0, 0, 0});
    r.play.update(0.016f, {10, 0, 0});
    CHECK(s.get("tripped") == 1);
}

TEST_CASE("trigger: repeating, conditional, rotated and scaled") {
    Rig r;
    r.begin();
    GameState& s = r.play.state();

    Entity e = r.world.create(Transform{{10, 0, 0}}, "Mat");
    Trigger t;
    t.size = {2, 2, 2};
    t.once = false;
    t.when = "armed";
    t.actions.push_back(action(ActionType::AddFlag, "steps", 1));
    r.world.add<Trigger>(e, t);

    // Inside, but the condition doesn't hold.
    r.play.update(0.016f, {10, 0, 0});
    CHECK(s.get("steps") == 0);
    // The condition coming true while standing inside fires it, once per visit.
    s.set("armed", 1);
    r.play.update(0.016f, {10, 0, 0});
    r.play.update(0.016f, {10, 0.2f, 0});
    CHECK(s.get("steps") == 1);
    r.play.update(0.016f, {0, 0, 0});
    r.play.update(0.016f, {10, 0, 0});
    CHECK(s.get("steps") == 2);
    CHECK(r.world.get<Trigger>(e).enabled);

    // Disabled triggers don't fire; re-enabled while inside, they do.
    r.play.update(0.016f, {0, 0, 0});
    r.world.get<Trigger>(e).enabled = false;
    r.play.update(0.016f, {10, 0, 0});
    CHECK(s.get("steps") == 2);
    r.world.get<Trigger>(e).enabled = true;
    r.play.update(0.016f, {10, 0, 0});
    CHECK(s.get("steps") == 3);

    // A long thin box turned 45 degrees under a scaled parent: an oriented test, not an AABB.
    Entity parent = r.world.create(Transform{{0, 0, 20}, quat(1, 0, 0, 0), vec3(2.0f)}, "Parent");
    Entity beam = r.world.create(Transform{{0, 0, 0}, glm::angleAxis(glm::radians(45.0f), vec3(0, 1, 0)), vec3(1.0f)}, "Beam");
    r.world.setParent(beam, parent, false);
    Trigger b;
    b.size = {10, 1, 0.5f}; // world: 20 long, 1 wide, along the diagonal
    b.once = false;
    b.actions.push_back(action(ActionType::AddFlag, "beam", 1));
    r.world.add<Trigger>(beam, b);
    vec3 along = glm::angleAxis(glm::radians(45.0f), vec3(0, 1, 0)) * vec3(1, 0, 0);
    r.play.update(0.016f, vec3(0, 0, 20) + along * 9.0f); // far along the beam
    CHECK(s.get("beam") == 1);
    r.play.update(0.016f, vec3(6.0f, 0, 20)); // inside the AABB of the beam, outside the beam
    r.play.update(0.016f, vec3(0, 0, 20) + along * 11.0f); // past its end
    CHECK(s.get("beam") == 1);
    r.play.update(0.016f, vec3(0, 0.9f, 20));
    CHECK(s.get("beam") == 2);
}

TEST_CASE("area: the innermost box wins and changes are reported") {
    Rig r;
    r.begin();
    auto addArea = [&](const char* id, vec3 pos, vec3 size, float fogEnd) {
        Entity e = r.world.create(Transform{pos}, id);
        Area a;
        a.id = id;
        a.size = size;
        a.fogEnd = fogEnd;
        a.ambient = vec3(fogEnd * 0.01f);
        a.music = 0.5f;
        r.world.add<Area>(e, a);
        return e;
    };
    Entity house = addArea("house", {0, 0, 0}, {20, 6, 20}, 40.0f);
    addArea("cellar", {5, 0, 0}, {4, 6, 4}, 8.0f);
    // Small size but scaled up by its transform: the volume that counts is the world one.
    Entity yard = addArea("yard", {0, 0, 0}, {1, 1, 1}, 100.0f);
    r.world.get<Transform>(yard).scale = vec3(60.0f);

    r.play.update(0.016f, {100, 0, 0});
    CHECK(r.host.areas.empty()); // outside everything from the start: no change

    r.play.update(0.016f, {25, 0, 0});
    r.play.update(0.016f, {26, 0, 0});
    CHECK(r.host.areas == std::vector<std::string>{"yard"});
    r.play.update(0.016f, {-5, 0, 0});
    CHECK(r.host.areas.back() == "house");
    CHECK(r.host.targets.back().fogEnd == 40.0f);
    CHECK(r.host.targets.back().music == 0.5f);
    CHECK(r.host.targets.back().ambient.y == doctest::Approx(0.4f));
    r.play.update(0.016f, {5, 1, 1});
    CHECK(r.host.areas.back() == "cellar");
    r.play.update(0.016f, {5.5f, 1, 1});
    CHECK(r.host.areas.size() == 3);
    r.play.update(0.016f, {-5, 0, 0});
    CHECK(r.host.areas.back() == "house");

    // The area going away counts as leaving it.
    r.world.destroyImmediate(house);
    r.play.update(0.016f, {-5, 0, 0});
    CHECK(r.host.areas.back() == "yard");
    r.play.update(0.016f, {500, 0, 0});
    CHECK(r.host.areas.back() == "<none>");
    CHECK(r.host.areas.size() == 6);
}

TEST_CASE("light flicker: smooth, bounded and repeatable") {
    auto sample = [](float phase) {
        Rig r;
        r.begin();
        Entity e = r.world.create("Candle");
        r.world.add<PointLightComponent>(e).intensity = 99.0f;
        LightFlicker f;
        f.base = 4.0f;
        f.flicker = 0.25f;
        f.hz = 3.0f;
        f.phase = phase;
        r.world.add<LightFlicker>(e, f);
        std::vector<float> out;
        for (int i = 0; i < 240; ++i) {
            r.play.update(1.0f / 120.0f, {0, 0, 0});
            out.push_back(r.world.get<PointLightComponent>(e).intensity);
        }
        return out;
    };
    std::vector<float> a = sample(0.0f), b = sample(0.0f), c = sample(0.37f);
    CHECK(a == b);
    CHECK(a != c);
    float lo = a[0], hi = a[0], jump = 0.0f;
    for (size_t i = 0; i < a.size(); ++i) {
        lo = std::min(lo, a[i]);
        hi = std::max(hi, a[i]);
        if (i) jump = std::max(jump, std::abs(a[i] - a[i - 1]));
    }
    CHECK(lo >= 3.0f);
    CHECK(hi <= 5.0f);
    CHECK(hi - lo > 0.5f); // it does move
    CHECK(jump < 0.3f);    // without popping

    // TweenLight on a flickering light moves the base it flickers around.
    Rig r;
    r.begin();
    Entity e = r.world.create("Candle");
    r.world.add<PointLightComponent>(e);
    r.world.add<LightFlicker>(e, LightFlicker{4.0f, 0.0f, 1.0f, 0.0f});
    Action dim = action(ActionType::TweenLight, "Candle");
    dim.amount = 0.0f;
    r.play.run({dim});
    r.play.update(0.016f, {0, 0, 0});
    CHECK(r.world.get<LightFlicker>(e).base == 0.0f);
    CHECK(r.world.get<PointLightComponent>(e).intensity == 0.0f);
}

// --- Reflection and scene files -------------------------------------------------------

TEST_CASE("gameplay components are reflected once, under Gameplay") {
    registerGameplayComponents();
    size_t count = components().size();
    registerGameplayComponents();
    CHECK(components().size() == count);
    for (const char* name : {"Interactable", "Trigger", "Area", "LightFlicker", "NpcSpawn", "PlayerStart"}) {
        const ComponentInfo* info = components().find(name);
        REQUIRE_MESSAGE(info, name);
        CHECK(info->category == "Gameplay");
        CHECK(info->saved);
        CHECK(info->inAddMenu);
    }
    CHECK(components().find<Interactable>()->findField("Prompt"));
    CHECK(components().find<Interactable>()->findField("Enabled"));
    CHECK(components().find<Trigger>()->findField("Size"));
    CHECK(components().find<Area>()->fields.size() == 9);
    CHECK(components().find<PlayerStart>()->findField("Yaw"));
}

TEST_CASE("gameplay components survive a scene save / load") {
    registerGameplayComponents();
    World world;
    Entity door = world.create("Door");
    Interactable it;
    it.id = "door_main";
    it.prompt = "Door";
    it.look = "A heavy \"oak\" door.\nLocked.";
    it.enabled = false;
    UseRule key;
    key.items = {"key", "*"};
    key.when = "seq >= 3 && !door_barred";
    Action say = action(ActionType::Say, "wick", 0, 1.5f);
    say.lines = {"It's open.", "Go on."};
    key.actions = {action(ActionType::SetFlag, "unlocked", 1), say};
    UseRule broken; // an unfinished condition is kept as typed
    broken.when = "seq >=";
    it.rules = {key, broken};
    world.add<Interactable>(door, it);

    Entity wire = world.create("Tripwire");
    Trigger trigger;
    trigger.size = {2, 3, 0.5f};
    trigger.when = "has(lantern)";
    trigger.once = false;
    trigger.enabled = false;
    Action glow = action(ActionType::TweenEmissive, "row_flame_0");
    glow.color = {1.5f, 0.2f, 0.1f, 0.0f};
    glow.duration = 0.8f;
    trigger.actions = {glow, action(ActionType::Hook, "endA", 0, 2.0f)};
    world.add<Trigger>(wire, trigger);

    Entity room = world.create("Cellar");
    Area area;
    area.id = "cellar";
    area.size = {4, 3, 5};
    area.ambient = {0.01f, 0.02f, 0.03f};
    area.fogColor = {0.1f, 0.2f, 0.3f};
    area.fogStart = 1.0f;
    area.fogEnd = 9.0f;
    area.music = 0.25f;
    area.ambience = "drip";
    area.blendSeconds = 3.0f;
    world.add<Area>(room, area);
    world.add<LightFlicker>(room, LightFlicker{2.0f, 0.3f, 5.0f, 0.7f});
    world.add<NpcSpawn>(room, NpcSpawn{"wick"});
    world.add<PlayerStart>(room, PlayerStart{90.0f, -10.0f});

    std::string text = sceneToString(world);
    CHECK(text.find("\"When\": \"has(lantern)\"") != std::string::npos);
    CHECK(text.find("TriggerArmed") == std::string::npos);

    World loaded;
    SceneResult result = sceneFromString(text, loaded);
    REQUIRE_MESSAGE(result.ok(), result.error);
    CHECK(sceneToString(loaded) == text);

    REQUIRE(loaded.has<Interactable>(door)); // empty world: same ids
    const Interactable& li = loaded.get<Interactable>(door);
    CHECK(li.id == "door_main");
    CHECK(li.prompt == "Door");
    CHECK(li.look == it.look);
    CHECK_FALSE(li.enabled);
    REQUIRE(li.rules.size() == 2);
    CHECK(li.rules[0].items == std::vector<std::string>{"key", "*"});
    CHECK(li.rules[0].when.source() == "seq >= 3 && !door_barred");
    CHECK(li.rules[0].when.valid());
    REQUIRE(li.rules[0].actions.size() == 2);
    CHECK(li.rules[0].actions[0].type == ActionType::SetFlag);
    CHECK(li.rules[0].actions[0].value == 1);
    CHECK(li.rules[0].actions[1].type == ActionType::Say);
    CHECK(li.rules[0].actions[1].at == 1.5f);
    CHECK(li.rules[0].actions[1].lines == say.lines);
    CHECK(li.rules[1].when.source() == "seq >=");
    CHECK_FALSE(li.rules[1].when.valid());
    CHECK(li.rules[1].items.empty());

    const Trigger& lt = loaded.get<Trigger>(wire);
    CHECK(lt.size == vec3(2, 3, 0.5f));
    CHECK(lt.when.source() == "has(lantern)");
    CHECK_FALSE(lt.once);
    CHECK_FALSE(lt.enabled);
    REQUIRE(lt.actions.size() == 2);
    CHECK(lt.actions[0].color == vec4(1.5f, 0.2f, 0.1f, 0.0f));
    CHECK(lt.actions[0].duration == 0.8f);
    CHECK(lt.actions[1].target == "endA");
    CHECK(lt.actions[1].at == 2.0f);

    const Area& la = loaded.get<Area>(room);
    CHECK(la.id == "cellar");
    CHECK(la.size == vec3(4, 3, 5));
    CHECK(la.ambient == area.ambient);
    CHECK(la.fogColor == area.fogColor);
    CHECK(la.fogStart == 1.0f);
    CHECK(la.fogEnd == 9.0f);
    CHECK(la.music == 0.25f);
    CHECK(la.ambience == "drip");
    CHECK(la.blendSeconds == 3.0f);
    CHECK(loaded.get<LightFlicker>(room).base == 2.0f);
    CHECK(loaded.get<LightFlicker>(room).flicker == 0.3f);
    CHECK(loaded.get<LightFlicker>(room).hz == 5.0f);
    CHECK(loaded.get<LightFlicker>(room).phase == 0.7f);
    CHECK(loaded.get<NpcSpawn>(room).npc == "wick");
    CHECK(loaded.get<PlayerStart>(room).yaw == 90.0f);
    CHECK(loaded.get<PlayerStart>(room).pitch == -10.0f);

    // Duplicate (the editor's Ctrl+D) keeps the rules too, and the loaded scene plays.
    SceneResult copy = instantiateFromString(loaded, entitiesToString(loaded, {door}));
    REQUIRE(copy.ok());
    REQUIRE(copy.roots.size() == 1);
    CHECK(loaded.get<Interactable>(copy.roots[0]).rules.size() == 2);
    const ComponentInfo* info = components().find<Interactable>();
    Entity pasted = loaded.create("Pasted");
    info->copy(loaded, door, pasted);
    CHECK(loaded.get<Interactable>(pasted).rules[0].when.source() == "seq >= 3 && !door_barred");

    FakeHost host;
    Tweens tweens;
    GameData data;
    GameplaySystem play(host);
    play.begin(loaded, tweens, data);
    loaded.get<Interactable>(door).enabled = true;
    play.state().give("key");
    play.state().select(0);
    play.state().set("seq", 3);
    CHECK(play.interact(door));
    CHECK(play.state().get("unlocked") == 1);
}

TEST_CASE("activeGameplay: set by begin, cleared by end and the destructor") {
    CHECK(activeGameplay() == nullptr);
    {
        Rig r;
        CHECK(activeGameplay() == nullptr);
        r.begin();
        CHECK(activeGameplay() == &r.play);
        r.play.end();
        CHECK(activeGameplay() == nullptr);
        r.begin();
        {
            Rig other;
            other.begin();
            CHECK(activeGameplay() == &other.play);
        }
        CHECK(activeGameplay() == nullptr); // the newer one was destroyed
        r.begin();
        CHECK(activeGameplay() == &r.play);
    }
    CHECK(activeGameplay() == nullptr);
}
