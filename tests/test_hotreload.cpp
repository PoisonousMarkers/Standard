#include <doctest/doctest.h>
#include "assets/AssetWatcher.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

using namespace sd;
namespace fs = std::filesystem;

namespace {
// A fresh temp folder per test, removed afterwards.
struct TempDir {
    fs::path dir;
    TempDir() {
        static int counter = 0;
        dir = fs::temp_directory_path() /
              ("sd_hotreload_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
               std::to_string(counter++));
        fs::create_directories(dir);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    std::string write(const std::string& name, const std::string& text) const {
        fs::path p = dir / name;
        std::ofstream(p, std::ios::binary) << text;
        return p.string();
    }
};

// Bump the modification time explicitly: file systems with coarse timestamps
// would otherwise see no change for a quick rewrite.
void touch(const std::string& file, int seconds = 2) {
    fs::last_write_time(file, fs::last_write_time(file) + std::chrono::seconds(seconds));
}
} // namespace

TEST_SUITE("hotreload") {

TEST_CASE("AssetWatcher fires once after a file changes and the interval passes") {
    TempDir tmp;
    std::string file = tmp.write("level.txt", "v1");
    AssetWatcher watcher;
    int calls = 0;
    watcher.watch(file, [&] { calls++; });
    CHECK(watcher.size() == 1);

    watcher.update(1.0);
    CHECK(calls == 0); // unchanged

    touch(file);
    watcher.update(0.1);
    CHECK(calls == 0); // interval (0.5 s) not reached yet
    watcher.update(0.5);
    CHECK(calls == 1);
    watcher.update(0.6);
    watcher.update(0.6);
    CHECK(calls == 1); // no further change: no more calls

    touch(file);
    watcher.poll();
    CHECK(calls == 2);
}

TEST_CASE("AssetWatcher survives a deleted file and fires when it comes back") {
    TempDir tmp;
    std::string file = tmp.write("dialogue.json", "{}");
    AssetWatcher watcher;
    int calls = 0;
    watcher.watch(file, [&] { calls++; });

    fs::remove(file);
    watcher.poll();
    watcher.poll();
    CHECK(calls == 0);

    tmp.write("dialogue.json", "{\"a\": 1}");
    watcher.poll();
    CHECK(calls == 1);
    watcher.poll();
    CHECK(calls == 1);
}

TEST_CASE("AssetWatcher watches a file that does not exist yet") {
    TempDir tmp;
    AssetWatcher watcher;
    int calls = 0;
    watcher.watch((tmp.dir / "later.txt").string(), [&] { calls++; });
    watcher.poll();
    CHECK(calls == 0);
    tmp.write("later.txt", "hi");
    watcher.poll();
    CHECK(calls == 1);
}

TEST_CASE("AssetWatcher: unwatch, several watches per file, and unwatching from a callback") {
    TempDir tmp;
    std::string file = tmp.write("a.txt", "a");
    AssetWatcher watcher;
    int first = 0, second = 0, third = 0;
    WatchId a = watcher.watch(file, [&] { first++; });
    WatchId b = kNullWatch;
    b = watcher.watch(file, [&] {
        second++;
        watcher.unwatch(b);                          // once only
        watcher.watch(file, [&] { third++; });       // added during a poll: fires from the next change
    });
    CHECK(a != b);
    touch(file);
    watcher.poll();
    CHECK(first == 1);
    CHECK(second == 1);
    CHECK(third == 0);
    CHECK(watcher.size() == 2);

    watcher.unwatch(a);
    watcher.unwatch(12345); // unknown: ignored
    touch(file);
    watcher.poll();
    CHECK(first == 1);
    CHECK(second == 1);
    CHECK(third == 1);
}

TEST_CASE("AssetWatcher drops watches whose owner expired") {
    TempDir tmp;
    std::string file = tmp.write("tex.png", "x");
    AssetWatcher watcher;
    int calls = 0;
    auto owner = std::make_shared<int>(1);
    watcher.watch(file, [&] { calls++; }, owner);
    CHECK(watcher.size() == 1);
    owner.reset();
    CHECK(watcher.size() == 0);
    touch(file);
    watcher.poll();
    CHECK(calls == 0);
}

TEST_CASE("AssetWatcher does nothing in update() while disabled, then catches up") {
    TempDir tmp;
    std::string file = tmp.write("b.txt", "b");
    AssetWatcher watcher;
    int calls = 0;
    watcher.watch(file, [&] { calls++; });
    watcher.setEnabled(false);
    touch(file);
    watcher.update(10.0);
    CHECK(calls == 0);
    watcher.setEnabled(true);
    watcher.update(watcher.interval());
    CHECK(calls == 1);
}

TEST_CASE("AssetWatcher resolves relative paths against the assets folder") {
    fs::path p = AssetWatcher::resolve("levels/cave.txt");
    CHECK(p.is_absolute());
    CHECK(p.generic_string().ends_with("assets/levels/cave.txt"));
    TempDir tmp;
    CHECK(AssetWatcher::resolve((tmp.dir / "x.txt").string()) == (tmp.dir / "x.txt").lexically_normal());
}

} // TEST_SUITE
