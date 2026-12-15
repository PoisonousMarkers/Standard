#include <doctest/doctest.h>
#include "assets/Assets.h"
#include "audio/Audio.h"
#include "cinematic/Cutscene.h"
#include "cinematic/Timeline.h"
#include "physics/PhysicsWorld.h"
#include "render/Camera.h"
#include "scene/Components.h"
#include "scene/Reflection.h"
#include "scene/SceneFile.h"
#include "scene/World.h"
#include "scripting/ScriptEngine.h"
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>

using namespace sd;
namespace fs = std::filesystem;

namespace {

constexpr float kDt = 1.0f / 60.0f;

struct TempAssets {
    fs::path dir;
    TempAssets() {
        static int counter = 0;
        dir = fs::temp_directory_path() / ("sd_timeline_" +
                                           std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
                                           "_" + std::to_string(counter++));
        fs::create_directories(dir / "cutscenes");
        fs::create_directories(dir / "scripts");
        fs::create_directories(dir / "sounds");
        assets::setRoot(dir.string());
    }
    ~TempAssets() {
        assets::setRoot("");
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    void write(const std::string& rel, const std::string& text) const { std::ofstream(dir / rel, std::ios::binary) << text; }
};

void writeWav(const fs::path& path, float seconds) {
    const int rate = 22050;
    const int n = static_cast<int>(seconds * rate);
    std::ofstream f(path, std::ios::binary);
    auto u32le = [&](u32 v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16le = [&](u16 v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    f.write("RIFF", 4);
    u32le(36 + static_cast<u32>(n) * 2);
    f.write("WAVEfmt ", 8);
    u32le(16);
    u16le(1);
    u16le(1);
    u32le(rate);
    u32le(rate * 2);
    u16le(2);
    u16le(16);
    f.write("data", 4);
    u32le(static_cast<u32>(n) * 2);
    for (int i = 0; i < n; ++i) {
        const auto s = static_cast<int16_t>(4000.0f * std::sin(static_cast<float>(i) * 0.1f));
        f.write(reinterpret_cast<const char*>(&s), 2);
    }
}

TimelineTrack transformTrack(const std::string& target) {
    TimelineTrack t;
    t.type = TrackType::Transform;
    t.target = target;
    TransformKey a, b;
    a.time = 0.0f;
    a.position = {0, 0, 0};
    a.interp = KeyInterp::Linear;
    b.time = 2.0f;
    b.position = {4, 0, 0};
    b.rotation = {0, 90, 0};
    t.keys = {a, b};
    return t;
}

void run(World& w, float seconds, Camera* cam = nullptr, Audio* audio = nullptr, ScriptEngine* scripts = nullptr) {
    const int frames = static_cast<int>(std::round(seconds / kDt));
    for (int i = 0; i < frames; ++i) updateCutscenes(w, kDt, cam, audio, scripts);
}

} // namespace

TEST_CASE("Timeline: JSON round trip keeps every track kind") {
    Timeline t;
    t.duration = 12.5f;
    t.frameRate = 24.0f;
    t.notes = "intro";
    t.tracks.push_back(transformTrack("Crate"));
    t.tracks[0].keys[1].interp = KeyInterp::Step;
    t.tracks[0].keys[1].scale = {2, 2, 2};

    TimelineTrack anim;
    anim.type = TrackType::Animation;
    anim.target = "Hero";
    anim.clips.push_back({.start = 1, .duration = 3, .name = "wave", .speed = 1.5f, .offset = 0.25f, .blendIn = 0.3f, .loop = true});
    t.tracks.push_back(anim);

    TimelineTrack audio;
    audio.type = TrackType::Audio;
    audio.bus = Bus::Voice;
    audio.spatial = true;
    audio.target = "Hero";
    audio.clips.push_back({.start = 2, .duration = 1, .name = "sounds/hi.wav", .speed = 0.9f, .volume = 0.5f, .blendOut = 0.2f});
    t.tracks.push_back(audio);

    TimelineTrack cam;
    cam.type = TrackType::Camera;
    cam.clips.push_back({.start = 0, .duration = 5, .name = "ShotA", .fov = 40});
    cam.clips.push_back({.start = 5, .duration = 5, .name = "ShotB", .blendIn = 1, .fov = 70});
    t.tracks.push_back(cam);

    TimelineTrack ev;
    ev.type = TrackType::Event;
    ev.target = "Door";
    ev.muted = true;
    ev.events.push_back({.time = 3, .function = "open", .arg = "fast"});
    t.tracks.push_back(ev);

    TimelineTrack act;
    act.type = TrackType::Activation;
    act.target = "Ghost";
    act.locked = true;
    act.clips.push_back({.start = 4, .duration = 2, .name = "Visible"});
    t.tracks.push_back(act);

    TempAssets tmp;
    const fs::path file = tmp.dir / "cutscenes" / "round.timeline.json";
    REQUIRE(t.save(file));
    Timeline back;
    std::string error;
    REQUIRE(back.load(file, &error));
    CHECK(error.empty());

    nlohmann::ordered_json a, b;
    toJson(t, a);
    toJson(back, b);
    CHECK(a == b);
    CHECK(back.tracks.size() == 6);
    CHECK(back.tracks[0].keys[1].interp == KeyInterp::Step);
    CHECK(back.tracks[1].clips[0].loop);
    CHECK(back.tracks[2].bus == Bus::Voice);
    CHECK(back.tracks[2].clips[0].speed == doctest::Approx(0.9f));
    CHECK(back.tracks[3].clips[1].fov == doctest::Approx(70.0f));
    CHECK(back.tracks[4].events[0].arg == "fast");
    CHECK(back.tracks[4].muted);
    CHECK(back.tracks[5].locked);
    CHECK(back.duration == doctest::Approx(12.5f));
}

TEST_CASE("Timeline: bad tracks are reported and the rest kept") {
    nlohmann::ordered_json j = nlohmann::ordered_json::parse(R"({"duration": 3, "tracks": [
        {"type": "Wobble"},
        {"type": "Event", "events": [{"time": 2, "function": "b"}, {"time": 1, "function": "a"}]}]})");
    Timeline t;
    std::string error;
    CHECK_FALSE(fromJson(j, t, &error));
    CHECK(error.find("Wobble") != std::string::npos);
    REQUIRE(t.tracks.size() == 1);
    CHECK(t.tracks[0].events[0].function == "a"); // sorted on load
}

TEST_CASE("Timeline: transform sampling") {
    std::vector<TransformKey> keys = transformTrack("x").keys;
    SampledTransform s;
    REQUIRE(sampleTransform(keys, -1.0f, s));
    CHECK(s.position.x == doctest::Approx(0.0f));
    REQUIRE(sampleTransform(keys, 1.0f, s));
    CHECK(s.position.x == doctest::Approx(2.0f)); // linear
    CHECK(s.eulerDegrees.y == doctest::Approx(45.0f));
    REQUIRE(sampleTransform(keys, 5.0f, s));
    CHECK(s.position.x == doctest::Approx(4.0f)); // held after the last key

    keys[0].interp = KeyInterp::Step;
    sampleTransform(keys, 1.9f, s);
    CHECK(s.position.x == doctest::Approx(0.0f));

    keys[0].interp = KeyInterp::EaseInOut;
    sampleTransform(keys, 0.5f, s);
    CHECK(s.position.x < 1.0f); // slow start
    sampleTransform(keys, 1.0f, s);
    CHECK(s.position.x == doctest::Approx(2.0f));

    // Smooth passes through the keys, and through the middle one without stopping.
    std::vector<TransformKey> three(3);
    three[0].time = 0, three[1].time = 1, three[2].time = 2;
    three[0].position = {0, 0, 0}, three[1].position = {1, 1, 0}, three[2].position = {2, 0, 0};
    sampleTransform(three, 1.0f, s);
    CHECK(s.position.x == doctest::Approx(1.0f));
    CHECK(s.position.y == doctest::Approx(1.0f));
    SampledTransform before, after;
    sampleTransform(three, 0.99f, before);
    sampleTransform(three, 1.01f, after);
    CHECK((after.position.x - before.position.x) / 0.02f == doctest::Approx(1.0f).epsilon(0.05));

    CHECK_FALSE(sampleTransform({}, 0.0f, s));
}

TEST_CASE("Timeline: clips, clip time and events in range") {
    std::vector<TimelineClip> clips = {{.start = 0, .duration = 2}, {.start = 1, .duration = 2}, {.start = 5, .duration = 1}};
    CHECK(clipAt(clips, 0.5f) == 0);
    CHECK(clipAt(clips, 1.5f) == 1); // the later start wins on overlap
    CHECK(clipAt(clips, 4.0f) == -1);
    CHECK(clipAt(clips, 5.0f) == 2);
    CHECK(clipAt(clips, 6.0f) == -1); // end is exclusive

    TimelineClip c{.start = 2, .duration = 4, .speed = 2, .offset = 0.5f};
    CHECK(animationClipTime(c, 3.0f, 10.0f) == doctest::Approx(2.5f));
    CHECK(animationClipTime(c, 9.0f, 3.0f) == doctest::Approx(3.0f)); // clamped
    c.loop = true;
    CHECK(animationClipTime(c, 3.0f, 2.0f) == doctest::Approx(0.5f));

    std::vector<TimelineEvent> events = {{.time = 0}, {.time = 1}, {.time = 2}};
    std::vector<int> out;
    eventsInRange(events, 0.0f, 1.0f, out);
    CHECK(out == std::vector<int>{0});
    eventsInRange(events, 1.0f, 2.5f, out);
    CHECK(out == std::vector<int>{1, 2});
}

TEST_CASE("CutscenePlayer: moves its target and stops at the end") {
    TempAssets tmp;
    Timeline t;
    t.duration = 2.0f;
    t.tracks.push_back(transformTrack("Crate"));
    REQUIRE(t.save(tmp.dir / "cutscenes" / "move.timeline.json"));

    World w;
    Entity crate = w.create("Crate");
    Entity director = w.create("Director");
    CutscenePlayer& p = w.add<CutscenePlayer>(director);
    p.timeline = "cutscenes/move.timeline.json";
    p.playOnStart = true;

    run(w, 1.0f);
    CHECK(w.get<CutscenePlayer>(director).playing());
    CHECK(w.get<Transform>(crate).position.x == doctest::Approx(2.0f).epsilon(0.02));
    CHECK(cutsceneActive(w));
    run(w, 1.5f);
    CHECK_FALSE(w.get<CutscenePlayer>(director).playing());
    CHECK(w.get<Transform>(crate).position.x == doctest::Approx(4.0f));
    CHECK_FALSE(cutsceneActive(w));

    // Seek while paused applies at once.
    CutscenePlayer& q = w.get<CutscenePlayer>(director);
    q.play();
    run(w, kDt);
    q.pause(true);
    q.setTime(0.5f);
    run(w, kDt);
    CHECK(q.time() == doctest::Approx(0.5f));
    CHECK(w.get<Transform>(crate).position.x == doctest::Approx(1.0f));
    run(w, 1.0f);
    CHECK(q.time() == doctest::Approx(0.5f)); // still paused
}

TEST_CASE("CutscenePlayer: loop and hold") {
    auto t = std::make_shared<Timeline>();
    t->duration = 1.0f;
    TimelineTrack ev;
    ev.type = TrackType::Event;
    ev.events.push_back({.time = 0.0f, .function = "start"});
    ev.events.push_back({.time = 1.0f, .function = "end"}); // exactly at the end
    t->tracks.push_back(ev);

    World w;
    Entity director = w.create("Director");
    CutscenePlayer& p = w.add<CutscenePlayer>(director);
    p.setData(t);
    p.wrap = CutsceneWrap::Loop;
    int starts = 0, ends = 0;
    p.onEvent = [&](const TimelineEvent& e, const TimelineTrack&) {
        if (e.function == "start") starts++;
        if (e.function == "end") ends++;
    };
    p.play();
    run(w, 3.5f);
    CHECK(starts == 4); // 0, 1, 2, 3
    CHECK(ends == 3);
    CHECK(w.get<CutscenePlayer>(director).playing());

    CutscenePlayer& h = w.get<CutscenePlayer>(director);
    h.wrap = CutsceneWrap::Hold;
    h.play();
    starts = ends = 0;
    run(w, 3.0f);
    CHECK(starts == 1);
    CHECK(ends == 1);
    CHECK(h.playing());
    CHECK(h.time() == doctest::Approx(1.0f));
    h.stop();
    run(w, kDt);
    CHECK_FALSE(h.playing());
}

TEST_CASE("CutscenePlayer: camera shots blend and activation hides") {
    auto t = std::make_shared<Timeline>();
    t->duration = 4.0f;
    TimelineTrack cam;
    cam.type = TrackType::Camera;
    cam.clips.push_back({.start = 0, .duration = 2, .name = "ShotA", .fov = 40});
    cam.clips.push_back({.start = 2, .duration = 2, .name = "ShotB", .blendIn = 1, .fov = 80});
    t->tracks.push_back(cam);
    TimelineTrack act;
    act.type = TrackType::Activation;
    act.target = "Ghost";
    act.clips.push_back({.start = 1, .duration = 1});
    t->tracks.push_back(act);

    World w;
    w.create(Transform{{0, 0, 0}}, "ShotA");
    w.create(Transform{{10, 0, 0}}, "ShotB");
    Entity ghost = w.create("Ghost");
    w.add<MeshRenderer>(ghost);
    Entity director = w.create("Director");
    CutscenePlayer& p = w.add<CutscenePlayer>(director);
    p.setData(t);
    p.play();

    Camera camera;
    run(w, 0.5f, &camera);
    CHECK(camera.position.x == doctest::Approx(0.0f));
    CHECK(glm::degrees(camera.fovY) == doctest::Approx(40.0f));
    CHECK_FALSE(w.get<MeshRenderer>(ghost).visible);
    run(w, 1.0f, &camera); // 1.5
    CHECK(w.get<MeshRenderer>(ghost).visible);
    run(w, 1.0f, &camera); // 2.5: halfway through the blend
    CHECK(camera.position.x == doctest::Approx(5.0f).epsilon(0.05));
    CHECK(glm::degrees(camera.fovY) == doctest::Approx(60.0f).epsilon(0.05));
    CHECK_FALSE(w.get<MeshRenderer>(ghost).visible);
    run(w, 1.0f, &camera); // 3.5
    CHECK(camera.position.x == doctest::Approx(10.0f));

    // Without control of the camera, the camera is left alone.
    camera.position = vec3(-3.0f);
    CutscenePlayer& q = w.get<CutscenePlayer>(director);
    q.controlCamera = false;
    q.play();
    run(w, 0.5f, &camera);
    CHECK(camera.position.x == doctest::Approx(-3.0f));
}

TEST_CASE("CutscenePlayer: events call the target's script; Luau controls players") {
    TempAssets tmp;
    tmp.write("scripts/door.luau", R"(
local Door = {}
function Door.start(self) self.opened = "" end
function Door.open(self, arg) self.opened = self.opened .. arg end
function Door.update(self, dt) self.entity:setPosition(vec3(#self.opened, 0, 0)) end
return Door
)");
    tmp.write("scripts/director.luau", R"(
local D = {}
function D.start(self) cutscene.play(self.entity) end
function D.update(self, dt)
    self.duration = cutscene.duration(self.entity)
    if cutscene.playing(self.entity) then self.entity:setPosition(vec3(1, 0, 0)) else self.entity:setPosition(vec3(2, 0, 0)) end
end
return D
)");
    auto t = std::make_shared<Timeline>();
    t->duration = 1.0f;
    TimelineTrack ev;
    ev.type = TrackType::Event;
    ev.target = "Door";
    ev.events.push_back({.time = 0.25f, .function = "open", .arg = "ab"});
    ev.events.push_back({.time = 0.5f, .function = "missing"});
    t->tracks.push_back(ev);

    World w;
    PhysicsWorld physics(w);
    ScriptEngine scripts(w, physics);
    Entity door = w.create("Door");
    w.add<Script>(door, Script{"scripts/door.luau"});
    Entity director = w.create("Director");
    w.add<Script>(director, Script{"scripts/director.luau"});
    w.add<CutscenePlayer>(director).setData(t);

    for (int i = 0; i < 30; ++i) {
        scripts.update(kDt);
        updateCutscenes(w, kDt, nullptr, nullptr, &scripts);
    }
    CHECK(w.get<CutscenePlayer>(director).playing());
    CHECK(w.get<Transform>(director).position.x == doctest::Approx(1.0f));
    scripts.update(kDt);
    CHECK(w.get<Transform>(door).position.x == doctest::Approx(2.0f)); // "ab" once
    for (int i = 0; i < 60; ++i) {
        scripts.update(kDt);
        updateCutscenes(w, kDt, nullptr, nullptr, &scripts);
    }
    scripts.update(kDt);
    CHECK_FALSE(w.get<CutscenePlayer>(director).playing());
    CHECK(w.get<Transform>(director).position.x == doctest::Approx(2.0f));
    CHECK(w.get<Transform>(door).position.x == doctest::Approx(2.0f)); // fired once only
    CHECK(scripts.errorCount() == 0); // a missing function is a warning, not a script error
}

TEST_CASE("CutscenePlayer: audio clips start and stop voices") {
    TempAssets tmp;
    writeWav(tmp.dir / "sounds" / "line.wav", 3.0f);
    AudioConfig cfg;
    cfg.device = false;
    Audio audio(cfg);

    auto t = std::make_shared<Timeline>();
    t->duration = 3.0f;
    TimelineTrack track;
    track.type = TrackType::Audio;
    track.bus = Bus::Voice;
    track.clips.push_back({.start = 0.5f, .duration = 1.0f, .name = "sounds/line.wav"});
    t->tracks.push_back(track);

    World w;
    Entity director = w.create("Director");
    CutscenePlayer& p = w.add<CutscenePlayer>(director);
    p.setData(t);
    p.play();

    run(w, 0.25f, nullptr, &audio);
    audio.update(kDt);
    CHECK(audio.stats().voices == 0);
    run(w, 0.5f, nullptr, &audio); // 0.75
    audio.update(kDt);
    CHECK(audio.stats().voices == 1);
    run(w, 1.0f, nullptr, &audio); // 1.75: the clip ended
    audio.update(kDt);
    CHECK(audio.stats().voices == 0);

    // Stopping the player stops its voices.
    w.get<CutscenePlayer>(director).play();
    run(w, 0.75f, nullptr, &audio);
    audio.update(kDt);
    CHECK(audio.stats().voices == 1);
    w.get<CutscenePlayer>(director).stop();
    run(w, kDt, nullptr, &audio);
    for (int i = 0; i < 20; ++i) audio.update(kDt); // past the short fade
    CHECK(audio.stats().voices == 0);
}

TEST_CASE("CutscenePlayer: saved with the scene") {
    registerBuiltinComponents();
    const ComponentInfo* info = components().find("CutscenePlayer");
    REQUIRE(info != nullptr);
    CutscenePlayer p;
    p.timeline = "cutscenes/a.timeline.json";
    p.wrap = CutsceneWrap::Hold;
    p.speed = 0.5f;
    Json j;
    SerializeContext ctx;
    info->toJson(&p, j, ctx);
    World w2;
    Entity e2 = w2.create("Director");
    info->fromJson(info->add(w2, e2), j, ctx);
    CHECK(w2.get<CutscenePlayer>(e2).timeline == "cutscenes/a.timeline.json");
    CHECK(w2.get<CutscenePlayer>(e2).wrap == CutsceneWrap::Hold);
    CHECK(w2.get<CutscenePlayer>(e2).speed == doctest::Approx(0.5f));
}
