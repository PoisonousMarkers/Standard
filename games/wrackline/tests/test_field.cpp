// Making something out of the pack: what it takes and gives, what stops it, and that nothing is lost or doubled.
#include "FieldMaking.h"
#include "LootFiles.h"
#include <map>
#include <nlohmann/json.hpp>

using namespace wl;

namespace {
constexpr float kDt = 1.0f / 60.0f;

struct Bench {
    LootData data = shippedLoot();
    Pack pack;
    FieldMaking making{data, pack};
    FieldMaking::Now now;

    Bench() {
        pack.worn = true;
        pack.kit.slots[Pack::kPack] = {"pack", 1};
        pack.fit(data);
    }
    void run(float seconds) {
        for (float t = 0.0f; t < seconds - 0.5f * kDt; t += kDt) making.step(now, kDt);
    }
    int count(FieldEvent::What w) const {
        return static_cast<int>(std::count_if(making.events.begin(), making.events.end(), [&](const FieldEvent& e) { return e.what == w; }));
    }
    std::map<std::string, int> all() const {
        std::map<std::string, int> n;
        for (const Thing& t : pack.all()) n[t.stack.item] += t.stack.count;
        return n;
    }
    const FieldRecipe& recipe(const std::string& item) const {
        for (const FieldRecipe& r : making.recipes())
            if (r.item == item) return r;
        FAIL("no recipe for " << item);
        return making.recipes().front();
    }
    void give(const FieldRecipe& r, int times = 1) {
        for (const auto& n : r.from) CHECK(pack.bag.add(data, n.item, n.count * times) == n.count * times);
    }
};
} // namespace

TEST_CASE("field: a bandage, a decoy bell and a fog pot, and nothing else") {
    Bench b;
    std::vector<std::string> makes;
    for (const FieldRecipe& r : b.making.recipes()) makes.push_back(r.item);
    CHECK(makes == std::vector<std::string>{"bandage", "decoy_bell", "fog_pot"}); // no hatch keys, no rounds, no limpets
    CHECK(b.data.field.seconds == 4.0f);
}

TEST_CASE("field: the same things as at home, and always for more of them") {
    Bench b;
    const Json workshop = Json::parse(dataText("workshop.json"), nullptr, true, true);
    const Json* list = nullptr;
    const std::function<void(const Json&)> look = [&](const Json& j) {
        if (j.is_array() && !j.empty() && j[0].is_object() && j[0].contains("makes")) list = &j;
        else if (j.is_structured()) for (const Json& k : j) look(k);
    };
    look(workshop);
    REQUIRE(list);
    for (const FieldRecipe& r : b.making.recipes()) {
        CAPTURE(r.item);
        const auto home = std::find_if(list->begin(), list->end(), [&](const Json& j) { return j["makes"] == r.item; });
        REQUIRE(home != list->end());
        const Json& cost = (*home)["cost"];
        const float gives = static_cast<float>(home->value("count", 1));
        float here = 0.0f, there = 0.0f;
        CHECK(r.from.size() == cost.size());
        for (const auto& n : r.from) {
            REQUIRE(cost.contains(n.item));
            here += static_cast<float>(n.count) / static_cast<float>(r.count);
            there += cost[n.item].get<float>() / gives;
        }
        CHECK(here > there);
    }
}

TEST_CASE("field: it takes its time, then what is used is gone and what is made is there, once") {
    for (const char* item : {"bandage", "decoy_bell", "fog_pot"}) {
        CAPTURE(std::string(item));
        Bench b;
        const FieldRecipe r = b.recipe(item);
        b.give(r, 2);
        b.pack.bag.add(b.data, "bolts", 3);
        const auto before = b.all();
        std::string why;
        REQUIRE_MESSAGE(b.making.start(item, vec3(0.0f), &why), why);
        CHECK(b.making.active());
        CHECK_FALSE(b.making.start(item, vec3(0.0f), &why)); // one at a time
        b.run(3.9f);
        CHECK(b.all() == before); // not before the end
        CHECK(b.making.share() == doctest::Approx(3.9f / 4.0f).epsilon(0.01));
        b.run(0.2f);
        CHECK_FALSE(b.making.active());
        CHECK(b.count(FieldEvent::Made) == 1);
        auto want = before;
        for (const auto& n : r.from) want[n.item] -= n.count;
        want[r.item] += r.count;
        CHECK(b.all() == want);
        b.run(10.0f);
        CHECK(b.all() == want);
        CHECK(b.making.start(item, vec3(0.0f))); // for the second one there is enough
        b.run(4.1f);
        CHECK_FALSE(b.making.can(item, &why));
        CHECK(why.rfind("Needs ", 0) == 0);
        CHECK(b.all().at("bolts") == 3);
    }
}

TEST_CASE("field: moving off, a hit, other work for the hands or closing the pack stops it, and nothing is lost") {
    for (int how = 0; how < 5; ++how) {
        CAPTURE(how);
        Bench b;
        b.give(b.recipe("fog_pot"));
        const auto before = b.all();
        REQUIRE(b.making.start("fog_pot", {5, 0, 5}));
        b.now.at = {5.3f, 0, 5}; // a shuffle is nothing
        b.run(3.0f);
        CHECK(b.making.active());
        if (how == 0) b.now.at = {5.6f, 0, 5};
        if (how == 1) b.now.hit = true;
        if (how == 2) b.now.steady = false;
        if (how == 3) b.now.looks = false;
        if (how == 4) b.making.stop();
        b.run(kDt);
        CHECK_FALSE(b.making.active());
        CHECK(b.count(FieldEvent::Stopped) == 1);
        CHECK(b.making.notice == "Stopped: nothing is used up");
        b.now = {.at = {5, 0, 5}};
        b.run(10.0f);
        CHECK(b.count(FieldEvent::Made) == 0);
        CHECK(b.all() == before);
        CHECK(b.making.start("fog_pot", {5, 0, 5})); // from the start again
        CHECK(b.making.share() == 0.0f);
    }
}

TEST_CASE("field: things that went or came while it ran are counted at the end") {
    Bench b;
    b.give(b.recipe("bandage"));
    REQUIRE(b.making.start("bandage", vec3(0.0f)));
    b.run(2.0f);
    b.pack.useUp("medicine");
    b.run(3.0f);
    CHECK(b.count(FieldEvent::Made) == 0);
    CHECK(b.making.notice == "Needs 1 more: Medicine");
    CHECK(b.all().count("bandage") == 0);
}

TEST_CASE("field: with no room for it nothing is used") {
    Bench b;
    b.give(b.recipe("bandage"), 2); // a stack of two: one of them leaves no slot free
    for (Stack& s : b.pack.bag.slots)
        if (s.empty()) s = {"camera_glass", 1};
    for (Stack& s : b.pack.pouch.slots) s = {"camera_glass", 1};
    for (int i = 0; i < Pack::kKitSlots; ++i)
        if (b.pack.kit.use(i) == Takes::Quick) b.pack.kit.slots[static_cast<size_t>(i)] = {"stim", 1};
    const auto before = b.all();
    std::string why;
    CHECK_FALSE(b.making.start("bandage", vec3(0.0f), &why));
    CHECK(why == "No room in the pack for it");
    CHECK(b.all() == before);
}

TEST_CASE("field: whose it is") {
    const auto make = [](Stack medicine) {
        Bench b;
        b.pack.bag.slots[0] = medicine;
        REQUIRE(b.making.start("bandage", vec3(0.0f)));
        b.run(4.1f);
        for (const Thing& t : b.pack.all())
            if (t.stack.item == "bandage") return t.stack;
        return Stack{};
    };
    CHECK(make({"medicine", 1, 1}) == Stack{"bandage", 1, 1});       // out of your own: yours
    CHECK(make({"medicine", 1}) == Stack{"bandage", 1});             // out of what you found: found
    CHECK(make({"medicine", 1, 0, 1}) == Stack{"bandage", 1, 0, 1}); // out of the free kit's: handed back like the rest
}

TEST_CASE("field: it goes onto more of the same, in a quick slot too") {
    Bench b;
    b.give(b.recipe("bandage"));
    b.pack.kit.slots[Pack::kQuick] = {"bandage", 2};
    REQUIRE(b.pack.kit.use(Pack::kQuick) == Takes::Quick);
    REQUIRE(b.making.start("bandage", vec3(0.0f)));
    b.run(4.1f);
    CHECK(b.pack.kit.count("bandage") == 3);
}

TEST_CASE("field: a damaged file only loses what is damaged") {
    LootData d = shippedLoot();
    d.parseField("no json");
    CHECK(d.field.recipes.empty());
    d.parseField("[]");
    CHECK(d.field.recipes.empty());
    d.parseField(R"({"seconds": -3, "strays": "x", "makes": []})");
    CHECK(d.field.seconds == 4.0f);
    d.parseField(R"({"seconds": 6, "makes": [{"item": "bandage", "from": {"medicine": 1}}, {"item": "nothing", "from": {"medicine": 1}}, {"item": "fog_pot", "from": {}},
                     {"item": "fog_pot", "from": {"battery": 0}}, 7, {"item": "decoy_bell", "from": {"moon": 1}}]})");
    REQUIRE(d.field.recipes.size() == 1);
    CHECK(d.field.recipes[0].item == "bandage");
    CHECK(d.field.recipes[0].count == 1);
    CHECK(d.field.seconds == 6.0f);
}
