// The story: what stands in its files, the pages as they come home, the acts, the last sheet, what the town says,
// and the page that shows it.
#include "LedgerScreen.h"
#include "HomeScreen.h"
#include "Sheet.h"
#include "TownFiles.h"
#include <doctest/doctest.h>
#include <filesystem>
#include <functional>

using namespace wl;

namespace {

// The shipped town and story, with a storage that never fills up.
struct Tale {
    TownFiles files = shippedTown();
    StoryData data;
    Home home{files.items};
    HomeHoldings holdings{home};
    Town town{files.data, files.items, holdings};
    Story story{data, town, holdings};

    Tale() {
        std::string error;
        REQUIRE_MESSAGE(data.parse(dataText("story.json"), dataText("townspeople.json"), files.data, &error), error);
        REQUIRE(home.load(Json()));
        town.start(1);
        story.start();
    }
    Tale(const Tale&) = delete;
    void find(int pages) { REQUIRE(home.add(Story::kPage, pages) == pages); }
    void readAll() {
        // Reading brings new notes, and those can bring others.
        for (int i = 0; i < 40 && (story.unread() > 0 || story.collect() > 0); ++i)
            for (const std::string& id : std::vector<std::string>(story.sheets())) story.read(id);
    }
    void deliver(const char* id) {
        const Contract* c = files.data.contract(id);
        REQUIRE(c);
        for (const Amount& a : c->wants) REQUIRE(home.add(a.item, a.count) == a.count);
        const Can can = town.deliver(id);
        REQUIRE_MESSAGE(can, can.why);
        story.collect();
    }
    bool up(const char* id) const { return std::count(town.contracts().begin(), town.contracts().end(), id) > 0; }
    bool has(const char* id) const { return std::count(story.sheets().begin(), story.sheets().end(), id) > 0; }
    void toTheEnd() {
        for (const auto& [pages, contract] : {std::pair(8, "better_ear"), std::pair(8, "fetch_ames"), std::pair(8, "seal")}) {
            find(pages);
            story.collect();
            readAll();
            deliver(contract);
        }
        readAll();
    }
};

std::string refusal(const std::string& story, const std::string& people = dataText("townspeople.json")) {
    static const TownFiles town = shippedTown();
    StoryData d;
    std::string error;
    CHECK_FALSE(d.parse(story, people, town.data, &error));
    CHECK(d.pages.empty());
    return error;
}
std::string with(std::string text, const std::string& from, const std::string& to) {
    const size_t at = text.find(from, text.find("\n{")); // not in what the file says about itself
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}
bool in(const std::string& all, const char* part) { return all.find(part) != std::string::npos; }

} // namespace

TEST_CASE("story: conditions") {
    Tale t;
    const auto holds = [&](const char* text) {
        When w;
        std::string error;
        REQUIRE_MESSAGE(w.parse(text, &error), error);
        return w.holds(t.story);
    };
    CHECK(holds(""));
    CHECK(holds("act 1"));
    CHECK_FALSE(holds("act 2"));
    CHECK(holds("not act 2"));
    CHECK_FALSE(holds("raids 1"));
    t.town.raidOver();
    CHECK(holds("raids 1, act 1"));
    CHECK_FALSE(holds("raids 1, act 2"));
    CHECK_FALSE(holds("read front"));
    t.find(1);
    t.story.collect();
    CHECK(holds("pages 1"));
    CHECK_FALSE(holds("read front")); // it lies there, but you have not read it
    t.story.read("front");
    CHECK(holds("read front, not read stock"));
    CHECK(holds("not signed nil"));

    for (const char* bad : {"act", "act x", "act 0", "act -1", "read", "not", ",", "act 1,,act 2", "act 99999999999"}) {
        CAPTURE(bad);
        When w;
        std::string error;
        CHECK_FALSE(w.parse(bad, &error));
        CHECK_FALSE(error.empty());
    }
}

TEST_CASE("story: each page found becomes the next one, and those of an act that isn't open wait in the storage") {
    Tale t;
    CHECK(t.story.sheets() == std::vector<std::string>{"welcome"});
    CHECK(t.story.unread("welcome"));
    CHECK(t.story.act() == 1);

    t.find(3);
    CHECK(t.story.collect() == 3);
    CHECK(t.story.sheets() == std::vector<std::string>{"welcome", "front", "stock", "counts"});
    CHECK(t.home.count(Story::kPage) == 0);
    CHECK_FALSE(t.up("better_ear"));
    CHECK(t.story.collect() == 0);

    t.find(10);
    t.story.collect();
    CHECK(t.story.pages() == 8);
    CHECK(t.home.count(Story::kPage) == 5);
    CHECK(t.story.waiting() == 5);
    CHECK(t.up("better_ear"));
    CHECK(t.town.contracts().front() == "better_ear");
    CHECK(t.town.contracts().size() == 1 + static_cast<size_t>(t.files.data.rules.contractsOpen)); // beside the others

    t.deliver("better_ear");
    CHECK(t.story.act() == 2);
    CHECK_FALSE(t.up("better_ear"));
    CHECK(t.story.pages() == 13); // the five that waited
    CHECK(t.story.waiting() == 0);
    CHECK(t.has("listening"));
}

TEST_CASE("story: notes come when their time is, and only once") {
    Tale t;
    t.find(4);
    t.story.collect();
    CHECK_FALSE(t.has("galley"));
    t.story.read("stove");
    CHECK(t.story.collect() == 1);
    CHECK(t.has("galley"));
    CHECK(t.story.collect() == 0);
}

TEST_CASE("story: from the first page to the last sheet, with every ending") {
    Tale t;
    for (const char* e : {"nil", "town", "owner"}) CHECK_FALSE(t.story.sign(e));
    t.toTheEnd();
    CHECK(t.story.act() == 4);
    CHECK(t.story.canSign());
    CHECK(t.story.pages() == static_cast<int>(t.data.pages.size()));
    CHECK(t.story.unread() == 0);
    // Everything that was written has been read: there is no note that never comes.
    CHECK(t.story.sheets().size() == t.data.pages.size() + t.data.notes.size());
    CHECK_FALSE(t.story.sign("nothing of the kind"));
    CHECK(t.story.signedAs().empty());
    for (const StoryEnding& e : t.data.endings) {
        REQUIRE(t.story.sign(e.id));
        CHECK(t.story.signedAs() == e.id); // the count is posted in the morning, and that has not come
        CHECK(t.story.seen(e.id));
        const std::vector<std::string> steps = t.story.steps(e);
        CHECK(steps.size() >= 5);
        CHECK(steps.size() <= e.steps.size());
    }
    // Afterwards pages are worth something to the clerk.
    t.town.raidOver();
    const Contract* copies = t.files.data.contract("fair_copy");
    REQUIRE(copies);
    CHECK(t.town.met(copies->needs));
    CHECK(t.story.waiting() == 0);
    t.find(2);
    CHECK(t.story.collect() == 0);
    CHECK(t.home.count(Story::kPage) == 2);
}

TEST_CASE("story: what every ending tells can also be told by a poor town") {
    Tale t;
    for (const StoryEnding& e : t.data.endings) {
        const std::vector<std::string> steps = t.story.steps(e);
        CHECK(steps.size() < e.steps.size()); // each has something more for those who did more
        CHECK(steps.size() >= 5);
    }
}

TEST_CASE("story: saving, and a game from before there was one") {
    Tale t;
    t.find(6);
    t.story.collect();
    t.story.read("front");
    const Json saved = t.story.save();

    Tale u;
    std::string error;
    REQUIRE_MESSAGE(u.story.load(Json::parse(saved.dump()), &error), error);
    CHECK(u.story.save() == saved);
    CHECK(u.story.sheets() == t.story.sheets());
    CHECK(u.story.hasRead("front"));
    CHECK(u.story.unread("stock"));

    // What can't be, changes nothing.
    for (const char* bad : {R"({})", R"({"version":2,"sheets":[],"unread":[],"signed":"","seen":[]})", R"({"version":1,"sheets":["front","front"],"unread":[],"signed":"","seen":[]})",
                            R"({"version":1,"sheets":["front"],"unread":["stock"],"signed":"","seen":[]})", R"({"version":1,"sheets":"front","unread":[],"signed":"","seen":[]})"}) {
        CAPTURE(bad);
        error.clear();
        CHECK_FALSE(u.story.load(Json::parse(bad), &error));
        CHECK_FALSE(error.empty());
        CHECK(u.story.save() == saved);
    }

    // Pages that a player had before there was a story are read as if they came home now.
    Tale old;
    old.find(5);
    REQUIRE(old.story.load(Json(), &error));
    CHECK(old.story.pages() == 5);
    CHECK(old.home.count(Story::kPage) == 0);

    // A page that has left the file is gone, and nothing else is.
    std::erase_if(u.data.pages, [](const StorySheet& s) { return s.id == "stock"; });
    u.story.fit();
    CHECK(u.story.pages() == 5);
    CHECK_FALSE(u.has("stock"));
}

TEST_CASE("story: what the town says changes with it, and everybody always has something to say") {
    Tale t;
    const auto everyone = [&] {
        for (const Townsperson& p : t.data.people) {
            CAPTURE(p.id);
            const std::vector<std::string> now = t.story.lines(p.id);
            if (p.id == "ames" && t.story.act() < 3) { // he isn't there yet
                CHECK(now.empty());
                continue;
            }
            CHECK_FALSE(now.empty());
            // The newest first, then the others, then from the start again.
            for (size_t i = 0; i < 2 * now.size(); ++i) CHECK(t.story.say(p.id) == now[now.size() - 1 - i % now.size()]);
            for (const std::string& line : now) CHECK(line.size() < 100); // it stands over the town in one go
        }
    };
    everyone();
    const std::vector<std::string> first = t.story.lines("operator");
    t.toTheEnd();
    everyone();
    CHECK(t.story.lines("operator") != first);
    for (const StoryEnding& e : t.data.endings) {
        t.story.sign(e.id);
        everyone();
    }
    CHECK(t.story.say("nobody").empty());
}

TEST_CASE("story: the files are refused as a whole when something in them can't be") {
    const std::string story = dataText("story.json"), people = dataText("townspeople.json");
    CHECK(in(refusal("{"), "story.json"));
    CHECK(in(refusal(with(story, "\"when\": \"read stove\"", "\"when\": \"read stovr\"")), "stovr"));
    CHECK(in(refusal(with(story, "\"when\": \"act 2\"", "\"when\": \"act two\"")), "act two"));
    CHECK(in(refusal(with(story, "\"id\": \"stock\"", "\"id\": \"front\"")), "id of its own"));
    CHECK(in(refusal(with(story, "\"by\": \"mags\"", "\"by\": \"nobody\"")), "nobody"));
    CHECK(in(refusal(with(story, "\"paper\": \"register\"", "\"paper\": \"napkin\"")), "paper"));
    CHECK(in(refusal(with(story, "Front tyre slow", "{tyre}")), "curly"));
    CHECK(in(refusal(with(story, "\"act\": 1", "\"act\": 7")), "act 7"));
    CHECK(in(refusal(story, with(people, "\"operator\"", "\"operato\"")), "operator")); // who has contracts to give
    CHECK(in(refusal(story, with(people, "\"since\"", "\"sinse\"")), "sinse"));

    // The town's own file: an act begins with a contract of the story, and one that can be reached.
    TownFiles town = shippedTown();
    std::string error;
    StoryData d;
    std::erase_if(town.data.contracts, [](const Contract& c) { return c.id == "fetch_ames"; });
    CHECK_FALSE(d.parse(story, people, town.data, &error));
    CHECK(in(error, "act 3"));
    TownFiles late = shippedTown();
    for (Contract& c : late.data.contracts)
        if (c.id == "better_ear") c.needs.pages = 9;
    CHECK_FALSE(d.parse(story, people, late.data, &error));
    CHECK(in(error, "act 2"));
}

TEST_CASE("story: every hand has its font, and every ending its picture") {
    Tale t;
    namespace fs = std::filesystem;
    const fs::path assets = fs::path(WL_DATA_DIR) / "..";
    for (const StoryHand& h : t.data.hands) {
        CAPTURE(h.font);
        const FontRef f = Font::fromFile((assets / "fonts" / h.font).string());
        REQUIRE(f);
        // No box where a letter should be.
        const auto check = [&](const std::string& text) {
            for (const char c : text) {
                CAPTURE(text);
                CHECK(static_cast<unsigned char>(c) < 128);
                CHECK((c == '\n' || f->hasGlyph(static_cast<u32>(c))));
            }
        };
        for (const auto* sheets : {&t.data.pages, &t.data.notes})
            for (const StorySheet& s : *sheets)
                for (const StoryPart& b : s.body)
                    if (b.by == h.id || (s.by == h.id && b.is == StoryPart::Is::Text)) check(b.text);
        if (h.id == "you")
            for (const StoryEnding& e : t.data.endings) check(e.line);
    }
    for (const StoryEnding& e : t.data.endings) {
        CAPTURE(e.picture);
        CHECK(fs::exists(assets / "ui" / e.picture));
    }
}

// --- On the screen ---------------------------------------------------------------------------

namespace {
struct TaleBench : Tale {
    Scene scene;
    HomeScreen screen;
    LedgerScreen ledger;
    Input in;
    vec2 size{1920.0f, 1080.0f};
    int changed = 0;

    TaleBench() {
        assets::setRoot(WL_DATA_DIR "/../"); // the sheets look for their hands there
        UiTheme theme = scene.ui().theme();
        theme.font = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-Medium.ttf");
        theme.bold = Font::fromFile(WL_DATA_DIR "/../fonts/Barlow-SemiBold.ttf");
        scene.ui().setTheme(theme);
        in.onMouseMove({960, 5}, {0, 0});
        screen.addPage({"Ledger", [this](UiNode& parent) { ledger.build(scene, story, parent); }, [this](bool shown) { ledger.show(shown); }, [this](Input& i, float dt) { ledger.update(i, dt); }, true});
        ledger.changed = [this] { ++changed, story.collect(); };
        screen.build(scene, town, {.goOut = [] {}, .closed = [] {}, .changed = [this] { story.collect(); }});
    }
    ~TaleBench() { assets::setRoot(""); }
    void frame(int n = 1) {
        for (int i = 0; i < n; ++i) {
            scene.ui().update(in, size, 1.0f / 60.0f);
            if (ledger.telling()) ledger.update(in, 1.0f / 60.0f);
            else screen.update(in, 1.0f / 60.0f);
            in.beginFrame();
        }
    }
    void key(Key k, int then = 1) {
        in.onKey(k, true);
        frame();
        in.onKey(k, false);
        frame(then);
    }
    template <typename T> T* node() {
        T* found = nullptr;
        const std::function<void(UiNode&)> walk = [&](UiNode& n) {
            if (!n.visible()) return;
            if (T* t = dynamic_cast<T*>(&n)) found = found ? found : t;
            for (const auto& c : n.children()) walk(*c);
        };
        walk(scene.ui().root());
        return found;
    }
    bool reads(const std::string& t) {
        bool found = false;
        const std::function<void(UiNode&)> walk = [&](UiNode& n) {
            if (!n.visible()) return;
            found = found || n.text().find(t) != std::string::npos;
            for (const auto& c : n.children()) walk(*c);
        };
        walk(scene.ui().root());
        return found;
    }
};
} // namespace

TEST_CASE("ledger page: with the keys alone, from the first note through all pages, the last sheet and an ending") {
    TaleBench b;
    b.screen.open("Ledger");
    b.frame(12);
    CHECK(b.ledger.reading() == "welcome");
    CHECK(in(b.node<SheetView>()->words(), "Morning. This table's yours"));
    CHECK(b.story.unread("welcome"));
    b.frame(40);
    CHECK_FALSE(b.story.unread("welcome")); // it was in front of you for a while
    CHECK(b.changed == 1);

    b.find(8);
    b.story.collect();
    b.frame(2);
    CHECK(b.ledger.reading() == "welcome"); // nobody turns the page for you
    for (const char* id : {"front", "stock", "counts", "stove"}) {
        b.key(SDL_SCANCODE_RETURN);
        CHECK(b.ledger.reading() == id);
        CHECK(b.story.unread(id));
    }
    b.key(SDL_SCANCODE_UP);
    CHECK(b.ledger.reading() == "counts");
    CHECK_FALSE(b.reads("choice"));

    b.toTheEnd();
    b.frame(2);
    b.ledger.read("form");
    b.frame(2);
    CHECK(b.ledger.reading() == "form");
    CHECK(b.node<SheetView>()->line.empty());
    b.key(SDL_SCANCODE_RETURN); // to the first choice
    CHECK(b.node<SheetView>()->line == "Nothing held.");
    b.key(SDL_SCANCODE_RIGHT);
    CHECK(b.node<SheetView>()->line == b.data.endings[1].line);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.story.signedAs().empty()); // once is not enough
    CHECK(b.reads("Rhoda signs it"));
    b.key(SDL_SCANCODE_ESCAPE); // no
    CHECK(b.screen.visible());
    CHECK_FALSE(b.reads("Rhoda signs it"));
    b.key(SDL_SCANCODE_RETURN);
    b.key(SDL_SCANCODE_RETURN);
    CHECK(b.story.signedAs() == "town");
    REQUIRE(b.ledger.telling());
    b.frame(30);

    const StoryEnding& e = b.data.endings[1];
    const std::vector<std::string> steps = b.story.steps(e);
    for (const std::string& s : steps) {
        CHECK(b.reads(s));
        b.key(SDL_SCANCODE_RETURN);
        b.key(SDL_SCANCODE_RETURN); // straight after: not one for the next
        b.frame(30);
    }
    std::string foot; // of the register, with the line this ending adds
    const std::function<void(UiNode&)> look = [&](UiNode& n) {
        if (const auto* s = dynamic_cast<SheetView*>(&n); s && s->ending) {
            foot = s->words();
            CHECK(s->overhang() == 0.0f);
        }
        for (const auto& c : n.children()) look(*c);
    };
    look(b.scene.ui().root());
    for (const std::string& w : e.last) CHECK(foot.find(w) != std::string::npos);
    b.key(SDL_SCANCODE_RETURN);
    CHECK_FALSE(b.ledger.telling());
    b.frame(40);
    CHECK(b.screen.visible());
    CHECK(b.ledger.reading() == "form");
    CHECK(b.node<SheetView>()->isSigned);
}

TEST_CASE("ledger page: every sheet fits its paper at every size, and nothing runs over its edge") {
    TaleBench b;
    b.toTheEnd();
    b.screen.open("Ledger");
    for (const vec2 size : {vec2{1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1080}}) {
        b.size = size;
        b.frame(3);
        for (const std::string& id : b.story.sheets()) {
            CAPTURE(size.x);
            CAPTURE(id);
            b.ledger.read(id);
            b.frame(3);
            const SheetView* s = b.node<SheetView>();
            REQUIRE(s);
            CHECK(s->rect().size.x > 500.0f);
            const float over = s->overhang();
            CHECK(over <= 0.0f);
        }
    }
}
