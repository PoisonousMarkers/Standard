#include "TideScene.h"
#include "Hud.h"
#include "YardScene.h" // g_exitCode
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cstdio>
#include <utility>

namespace wl {

using Json = nlohmann::ordered_json;

namespace {

const vec4 kWhite = color::hex(0xf2f4f5, 1.0f), kSoft = color::hex(0xb9c2c6, 1.0f), kAmber = color::hex(0xffa326, 1.0f), kSea = color::hex(0x6fc3e0, 1.0f);
const vec4 kBack = vec4(0.035f, 0.045f, 0.05f, 0.68f);
constexpr const char* kSlot = "tide-test";

template <typename... Args> std::string text(const char* format, Args... args) {
    char b[160];
    std::snprintf(b, sizeof(b), format, args...);
    return b;
}
std::string clockText(double seconds) {
    const int s = static_cast<int>(std::max(seconds, 0.0) + 1.0e-3);
    return text("%d:%02d", s / 60, s % 60);
}
TextureRef metreGrid(Renderer& r) {
    constexpr u32 n = 128;
    Image img;
    img.width = img.height = n;
    img.pixels.resize(static_cast<size_t>(n) * n * 4, 255);
    for (u32 y = 0; y < n; ++y)
        for (u32 x = 0; x < n; ++x)
            for (size_t c = 0; c < 3; ++c) img.pixels[(static_cast<size_t>(y) * n + x) * 4 + c] = x < 2 || y < 2 ? 140 : 215;
    return r.createTexture(img, true);
}

} // namespace

// --- Text over the picture ------------------------------------------------------------------

struct TideScene::Hud : UiNode {
    struct Site {
        std::string name, state;
        vec4 colour{1.0f};
        std::optional<vec2> at; // on the screen, pixels
    };
    TideChart chart;
    double time = 0.0;
    std::string clock, phase, water, machines, where, notice, keys;
    bool paused = false;
    std::vector<Site> sites;

    Hud() {
        layout.absolute = true;
        setSize(percent(100), percent(100));
    }
    const char* typeName() const override { return "wrackline_tide_hud"; }

    void draw(UiContext& c, UiDrawList& l, const UiPaint& paint) override {
        const float k = std::max(c.scale(), 1.0e-3f);
        const vec2 size = paint.rect.size / k;
        const auto words = [&](const std::string& t, vec2 at, float points, const vec4& colour, bool bold = false, bool right = false) {
            TextFormat f;
            f.font = bold ? c.boldFont() : c.font();
            f.bold = c.boldFont();
            f.size = points;
            f.color = colour;
            f.rich = false;
            const TextLayout laid = layoutText(t, f, 0.0f);
            if (right) at.x -= laid.size.x;
            l.text(laid, glm::round(at * k), paint.opacity, static_cast<size_t>(-1), k);
            return laid.size;
        };
        const auto length = [&](const std::string& t, float points) {
            TextFormat f;
            f.font = c.boldFont();
            f.size = points;
            f.rich = false;
            return layoutText(t, f, 0.0f).size.x;
        };
        const auto panel = [&](vec2 at, vec2 extent) { l.rect(at * k, extent * k, kBack, 8.0f * k); };

        const float left = 30.0f, wide = 520.0f, inside = left + 18.0f, right = left + wide - 18.0f, tall = 268.0f + 27.0f * static_cast<float>(sites.size());
        // Names over the gauges, where the panel leaves room.
        for (const Site& s : sites) {
            if (!s.at) continue;
            const vec2 at = *s.at / k;
            if (at.x < left + wide + 90.0f && at.y < 30.0f + tall + 40.0f) continue;
            const float wide = 14.0f + length(s.name, 17.0f);
            panel({at.x - 0.5f * wide, at.y - 32.0f}, {wide, 28.0f});
            words(s.name, {at.x - 0.5f * wide + 7.0f, at.y - 29.0f}, 17.0f, s.colour, true);
        }

        panel({left, 30.0f}, {wide, tall});
        words(clock, {inside, 38.0f}, 44.0f, paused ? kAmber : kWhite, true);
        words(phase, {right, 46.0f}, 20.0f, paused ? kAmber : kSoft, false, true);
        words(water, {right, 71.0f}, 20.0f, kSea, false, true);

        // The whole raid's tide, and where it is now.
        const vec2 corner(inside, 112.0f), extent(right - inside, 88.0f);
        const auto point = [&](double t) {
            return (corner + vec2(static_cast<float>(t) / chart.length(), 1.0f - (chart.height(t) - TideChart::kLow) / (TideChart::kHigh - TideChart::kLow)) * extent) * k;
        };
        l.rect(corner * k, extent * k, vec4(1.0f, 1.0f, 1.0f, 0.06f));
        constexpr int kPieces = 100;
        for (int i = 0; i < kPieces; ++i) l.line(point(chart.length() * i / kPieces), point(chart.length() * (i + 1) / kPieces), kSea, 2.0f * k);
        const vec2 now = point(std::min(time, static_cast<double>(chart.length())));
        l.line({now.x, corner.y * k}, {now.x, (corner.y + extent.y) * k}, vec4(1.0f, 1.0f, 1.0f, 0.35f), 1.5f * k);
        l.rect(now - vec2(5.0f * k), vec2(10.0f * k), kWhite, 5.0f * k);

        float y = 212.0f;
        for (const Site& s : sites) {
            words(s.name, {inside, y}, 19.0f, kWhite);
            words(s.state, {right, y}, 19.0f, s.colour, false, true);
            y += 27.0f;
        }
        y += 8.0f;
        words(where, {inside, y}, 19.0f, kSoft);
        words(machines, {inside, y + 27.0f}, 19.0f, kSoft);

        panel({left, size.y - 88.0f}, {size.x - 2.0f * left, 58.0f});
        const size_t cut = keys.find('\n');
        words(keys.substr(0, cut), {inside, size.y - 83.0f}, 18.0f, kSoft);
        words(keys.substr(cut + 1), {inside, size.y - 58.0f}, 18.0f, kSoft);
        if (!notice.empty()) {
            const float w = 40.0f + length(notice, 22.0f);
            panel({0.5f * (size.x - w), 60.0f}, {w, 44.0f});
            words(notice, {0.5f * (size.x - w) + 20.0f, 68.0f}, 22.0f, kAmber, true);
        }
    }
};

// --- Setting up -----------------------------------------------------------------------------

void TideScene::look() {
    camera.nearPlane = 0.1f;
    camera.farPlane = 1600.0f;
    camera.fovY = math::radians(55.0f);
    Environment& e = environment;
    e.sky = e.sun = e.sunShadows = true;
    e.sunDirection = glm::normalize(vec3(-0.45f, -0.55f, 0.42f));
    e.sunColor = vec3(1.0f, 0.94f, 0.84f);
    e.sunIntensity = 2.4f;
    e.ambient = vec3(0.52f, 0.58f, 0.66f);
    e.skyHaze = 2.0f;
    e.fog = true;
    e.fogColor = vec3(0.62f, 0.66f, 0.70f);
    e.fogStart = 250.0f;
    e.fogEnd = 4500.0f;
    e.fogNoise = 0.0f;
    e.shadowDistance = 120.0f;
    e.probeFollowsCamera = false;
    e.probePosition = vec3(0.0f, 20.0f, 0.0f);
    PostProcess& p = e.post;
    p.tonemapper = Tonemapper::AgX;
    p.exposure = 1.3f;
    p.bloomIntensity = 0.05f;
    p.vignette = p.filmGrain = p.chromaticAberration = 0.0f;
}

void TideScene::onEnter() {
    app().setDebugOverlayVisible(false);
    Renderer& r = app().renderer();
    r.settings().motionBlur = false;
    look();
    loadTuning(m_tuning);
    m_art.make = [&r](const MeshData& d) { return r.createMesh(d); };
    m_art.grid = metreGrid(r);
    m_art.cube = r.createMesh(primitives::cube());

    TideDrill::Options o;
    o.creeks = m_options.creeksFirst ? kCreeksFirst : kCreeksToday;
    if (!m_drill.build(world(), physics(), navigation(), m_art, m_tuning.robots, o)) SD_ERROR("the tide ground has no navmesh");

    m_player = world().create("Player");
    m_figure = world().create(Transform{{0, 0, 0}, quat(1, 0, 0, 0), {0.5f, 1.8f, 0.32f}}, "Figure");
    Material m;
    m.color = vec4(0.16f, 0.22f, 0.27f, 1.0f);
    m.roughness = 0.8f;
    world().add<MeshRenderer>(m_figure, m_art.cube, m);

    applyUiLook(ui(), "fonts");
    m_hud = &ui().root().add<Hud>();
    walkTo(TideGround::home(), math::kPi); // looking out to sea
    setTime(0.0f);
    m_phase = m_options.selftestPhase;
    if (!m_options.resume.is_null()) resume(m_options.resume);
    if (m_options.shot > 0) stage();
    if (m_options.measure) {
        setTime(20.0f);
        r.setGpuTiming(true);
    }
    app().window().setRelativeMouse(!m_options.selftest && !m_options.measure && m_options.shot < 0);
}

void TideScene::onExit() {
    app().setTimeScale(1.0f);
    app().renderer().setGpuTiming(false);
    app().window().setRelativeMouse(false);
}

void TideScene::walkTo(const vec3& feet, float yaw) {
    m_motor = std::make_unique<PlayerMotor>(physics(), feet + vec3(0.0f, 0.1f, 0.0f), m_player, m_tuning.move);
    m_rig.snap();
    m_yaw = yaw;
    m_fly = false;
}

void TideScene::setTime(float minutes) { m_drill.set(m_drill.clock().chart().at(math::clamp(minutes, 0.0f, 25.0f))); }

void TideScene::pause(bool on) {
    m_paused = on;
    app().setTimeScale(on ? 0.0f : 1.0f);
}

// --- Saving ---------------------------------------------------------------------------------

Json TideScene::state() const {
    const vec3 p = m_motor->feet();
    return {{"drill", m_drill.save()}, {"feet", {p.x, p.y, p.z}}, {"look", {m_yaw, m_pitch}}, {"fly", m_fly}, {"eye", {m_eye.x, m_eye.y, m_eye.z}}, {"speed", m_speed}, {"navmesh", m_mesh}};
}

void TideScene::resume(const Json& s) {
    try {
        const auto place = [&](const char* key) { return vec3(s.at(key).at(0).get<float>(), s.at(key).at(1).get<float>(), s.at(key).at(2).get<float>()); };
        const vec3 feet = place("feet"), eye = place("eye");
        const float yaw = s.at("look").at(0).get<float>(), pitch = s.at("look").at(1).get<float>();
        const bool fly = s.at("fly").get<bool>(), mesh = s.at("navmesh").get<bool>();
        const int speed = s.at("speed").get<int>();
        // The machines' places are of the ground they were saved on: on the other one only the clock carries over.
        TideClock clock;
        if (!m_drill.load(s.at("drill")) && clock.load(s.at("drill").at("tide"))) {
            if (clock.chart().raidLength() != m_drill.clock().chart().raidLength()) m_drill.setRaid(clock.chart().raidLength());
            m_drill.set(clock.time());
        }
        walkTo({feet.x, std::max(feet.y, m_drill.ground().ground(feet.x, feet.z)), feet.z}, yaw);
        m_pitch = pitch;
        m_eye = eye;
        m_fly = fly;
        m_mesh = mesh;
        m_speed = std::clamp(speed, 1, 60);
    } catch (const nlohmann::json::exception& e) {
        SD_WARN("tide: not a save of this scene: {}", e.what());
        m_notice = "That save can't be read";
        m_noticeTime = 4.0f;
    }
}

void TideScene::onSave(SaveData& data) { data.game["tide"] = state(); }

void TideScene::onLoad(const SaveData& data) {
    if (!data.game.contains("tide")) return;
    const Json& s = data.game["tide"];
    const Json& drill = s.is_object() && s.contains("drill") ? s["drill"] : Json();
    if (drill.is_object() && drill.contains("creeks") && drill["creeks"] != state()["drill"]["creeks"]) toOtherCreeks(s);
    else resume(s);
}

void TideScene::toOtherCreeks(Json carry) {
    TideOptions o = m_options;
    o.creeksFirst = !o.creeksFirst;
    o.resume = std::move(carry);
    o.selftestPhase = m_phase;
    app().setScene(std::make_unique<TideScene>(std::move(o)));
}

// --- Playing --------------------------------------------------------------------------------

void TideScene::keys() {
    Input& in = app().input();
    const auto say = [this](std::string s) {
        m_notice = std::move(s);
        m_noticeTime = 2.5f;
    };
    if (in.pressed(SDL_SCANCODE_P) || in.pressed(SDL_SCANCODE_ESCAPE)) pause(!m_paused);
    if (in.pressed(SDL_SCANCODE_T)) m_speed = m_speed == 1 ? 10 : m_speed == 10 ? 60 : 1;
    constexpr std::array<std::pair<float, const char*>, 5> moments{{{0.0f, "The raid starts"}, {4.0f, "Low water"}, {13.0f, "The flood starts"}, {20.0f, "The last skips have gone"}, {24.0f, "Last water"}}};
    for (size_t i = 0; i < moments.size(); ++i)
        if (in.pressed(static_cast<Key>(SDL_SCANCODE_1 + static_cast<int>(i)))) setTime(moments[i].first), say(moments[i].second);
    const double minute = in.pressed(SDL_SCANCODE_RIGHTBRACKET) ? 60.0 : in.pressed(SDL_SCANCODE_LEFTBRACKET) ? -60.0 : 0.0;
    if (minute != 0.0) m_drill.set(math::clamp(m_drill.clock().time() + minute, 0.0, static_cast<double>(m_drill.clock().chart().length())));
    if (in.pressed(SDL_SCANCODE_L)) {
        const auto now = static_cast<size_t>(m_drill.clock().chart().raidLength());
        m_drill.setRaid(kRaidLengths[(now + 1) % kRaidLengths.size()]);
        say(raidLengthName(m_drill.clock().chart().raidLength()));
    }
    if (in.pressed(SDL_SCANCODE_N)) m_mesh = !m_mesh;
    if (in.pressed(SDL_SCANCODE_O)) {
        m_sea = !m_sea;
        world().get<WaterVolume>(m_drill.water().entity()).visible = m_sea;
    }
    if (in.pressed(SDL_SCANCODE_F)) {
        m_fly = !m_fly;
        m_eye = camera.position;
    }
    if (in.pressed(SDL_SCANCODE_G)) {
        const vec3 post = TideGround::post(m_visit);
        const float yaw = math::kPi;
        walkTo(post + vec3(0.0f, 0.0f, -14.0f), yaw);
        say(kTideSites[m_visit].name);
        m_visit = (m_visit + 1) % kTideSites.size();
    }
    if (in.pressed(SDL_SCANCODE_H)) walkTo(TideGround::home(), math::kPi);
    if (in.pressed(SDL_SCANCODE_K)) toOtherCreeks(state());
    if (in.pressed(SDL_SCANCODE_F5)) {
        const SaveResult r = app().saves().write(kSlot, captureSceneData(*this));
        say(r ? "Saved. F9 brings this moment back" : "Not saved: " + r.error);
    }
    if (in.pressed(SDL_SCANCODE_F9)) {
        SaveData data;
        SaveResult r = app().saves().read(kSlot, data);
        if (r) r = restoreSceneData(*this, data);
        if (m_noticeTime <= 0.0f || !r) say(r ? "Back to the saved moment" : "Nothing to load: " + r.error);
    }
}

void TideScene::fixedUpdate(float dt) {
    ++m_phaseSteps;
    if (!m_motor) return;
    for (int i = 1; i < m_speed && !m_drill.clock().over(); ++i) {
        m_drill.step(dt);
        navigation().step(dt);
    }
    if (!m_drill.clock().over()) m_drill.step(dt);

    PlayerInput move;
    Input& in = app().input();
    if (!m_fly) {
        move.move = {in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D), in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W)};
        if (glm::length(move.move) > 1.0f) move.move = glm::normalize(move.move);
        move.sprint = in.held(SDL_SCANCODE_LSHIFT);
        move.jumpHeld = in.held(SDL_SCANCODE_SPACE);
        move.jumpPressed = in.pressedSinceLastStep(SDL_SCANCODE_SPACE);
        move.crouchPressed = in.pressedSinceLastStep(SDL_SCANCODE_C);
    }
    move.yaw = m_yaw;
    move.pitch = m_pitch;
    const MotorEvents ev = m_motor->step(move, Footing{m_drill.clock().water(), false}, 0.0f, false, dt);
    if (ev.landed) m_rig.landed(ev.landSpeed, m_tuning.camera);
    m_rig.step(physics(), *m_motor, 0.0f, m_yaw, m_pitch, m_tuning, dt);
    if (m_motor->feet().y < TideChart::kLow - 5.0f) walkTo(TideGround::home(), math::kPi); // over the edge of the map
}

void TideScene::update(float) {
    const float real = math::clamp(static_cast<float>(app().timing().frameSeconds), 0.0f, 0.1f);
    Input& in = app().input();
    keys();
    if (!m_options.selftest && !m_options.measure && m_options.shot < 0) {
        const vec2 turn = in.mouseDelta() * math::radians(0.05f * m_tuning.controls.sensitivity);
        m_yaw -= turn.x;
        m_pitch = math::clamp(m_pitch - turn.y, math::radians(-85.0f), math::radians(80.0f));
    }
    if (m_fly) {
        const vec3 way = lookDirection(m_yaw, m_pitch) * in.axis(SDL_SCANCODE_S, SDL_SCANCODE_W) + yawRight(m_yaw) * in.axis(SDL_SCANCODE_A, SDL_SCANCODE_D) +
                         math::kUp * in.axis(SDL_SCANCODE_Q, SDL_SCANCODE_E);
        m_eye += way * ((in.held(SDL_SCANCODE_LSHIFT) ? 120.0f : 25.0f) * real);
    }
    m_noticeTime -= real;
    if (m_noticeTime <= 0.0f) m_notice.clear();
    ++m_phaseFrames;
    if (m_options.selftest) selftest();
    if (m_options.measure) measure();
}

// --- Drawing --------------------------------------------------------------------------------

void TideScene::render(Renderer& renderer, float alpha) {
    const CameraPose c = m_rig.pose(physics(), *m_motor, 0.0f, m_yaw, m_pitch, m_tuning.camera, alpha);
    camera.fovY = math::radians(m_fly ? 55.0f : c.fov);
    camera.position = m_fly ? m_eye : c.eye;
    camera.rotation = glm::angleAxis(m_yaw, math::kUp) * glm::angleAxis(m_pitch, math::kRight);

    Transform& figure = world().get<Transform>(m_figure);
    const float tall = m_motor->state() == MoveState::Swim ? 1.8f : math::lerp(1.8f, 1.2f, m_motor->crouchBlend(alpha));
    figure.scale.y = tall;
    figure.position = m_motor->feet(alpha) + vec3(0.0f, 0.5f * tall, 0.0f);
    figure.rotation = glm::angleAxis(m_yaw, math::kUp);
    world().setTransformImmediate(m_figure, figure);

    updateHud();
    Scene::render(renderer, alpha);
    if (m_mesh) {
        std::vector<DebugLine> lines;
        navigation().debugLines(lines);
        for (const StandIn& m : m_drill.machines())
            if (m.rule().state() == TideRetreat::State::Leaving) lines.push_back({m.position(world()) + vec3(0, 2, 0), m.rule().goal() + vec3(0, 0.5f, 0), vec4(1.0f, 0.6f, 0.1f, 1.0f)});
        // What lies behind the camera, or partly, would be drawn across the picture.
        const vec3 ahead = camera.rotation * vec3(0.0f, 0.0f, -1.0f);
        constexpr float kNear = 10.0f;
        std::vector<DebugLine> seen;
        for (DebugLine l : lines) {
            const float a = glm::dot(l.a - camera.position, ahead) - kNear, b = glm::dot(l.b - camera.position, ahead) - kNear;
            if (a <= 0.0f && b <= 0.0f) continue;
            if (a < 0.0f) l.a = math::lerp(l.a, l.b, a / (a - b));
            if (b < 0.0f) l.b = math::lerp(l.b, l.a, b / (b - a));
            seen.push_back(l);
        }
        if (!seen.empty()) renderer.drawLines(seen);
    }
}

void TideScene::updateHud() {
    const TideClock& tide = m_drill.clock();
    const TideChart& chart = tide.chart();
    const float water = tide.water();
    Hud& h = *m_hud;
    h.chart = chart;
    h.time = tide.time();
    h.paused = m_paused;
    h.clock = clockText(tide.time());
    h.phase = text("%s, %s%s", raidLengthName(chart.raidLength()), tidePhaseName(tide.phase()), m_paused ? ", paused" : m_speed > 1 ? text(", %dx", m_speed).c_str() : "");
    const float change = tide.over() ? 0.0f : chart.height(tide.time() + 1.0) * 60.0f - water * 60.0f;
    h.water = text("Water %+.1f m", static_cast<double>(water)) + (std::abs(change) < 0.05f ? ", still" : text(", %+.1f a minute", static_cast<double>(change)));

    h.sites.clear();
    const vec2 screen(static_cast<float>(app().window().width()), static_cast<float>(app().window().height()));
    const mat4 view = camera.projection(screen.x / std::max(screen.y, 1.0f)) * camera.view();
    for (size_t i = 0; i < kTideSites.size(); ++i) {
        const TideSite& s = kTideSites[i];
        Hud::Site line{.name = s.name};
        const float left = tide.untilFlooded(s.ground);
        if (water > s.ground) {
            const float dry = tide.untilDry(s.ground);
            line.state = text("%.1f m under", static_cast<double>(water - s.ground)) + (dry < TideChart::kNever ? ", dry in " + clockText(dry) : "");
            line.colour = kSea;
        } else {
            line.state = left < TideChart::kNever ? "floods in " + clockText(left) : "stays dry";
            line.colour = left < 60.0f ? kAmber : kWhite;
        }
        const vec4 c = view * vec4(TideGround::post(i).x, TideChart::kHigh + 3.0f, TideGround::post(i).z, 1.0f);
        if (c.w > 1.0f) {
            const vec2 at((c.x / c.w * 0.5f + 0.5f) * screen.x, (0.5f - c.y / c.w * 0.5f) * screen.y);
            if (at.x > 0.0f && at.x < screen.x && at.y > 0.0f && at.y < screen.y) line.at = at;
        }
        h.sites.push_back(std::move(line));
    }

    std::array<int, 4> states{};
    for (const StandIn& m : m_drill.machines()) ++states[static_cast<size_t>(m.rule().state())];
    h.machines = "Machines:";
    for (size_t i = 0; i < states.size(); ++i)
        if (states[i] > 0) h.machines += text("%s %d %s", h.machines.back() == ':' ? "" : ",", states[i], retreatName(static_cast<TideRetreat::State>(i)));
    const vec3 feet = m_motor->feet();
    h.where = text("You: ground %+.1f m, %s", static_cast<double>(feet.y),
                   m_motor->state() == MoveState::Swim ? "swimming" : water > feet.y ? text("%.1f m of water", static_cast<double>(water - feet.y)).c_str() : "dry");
    h.notice = m_notice;
    h.keys = text("Creeks: %.1f m deep (%s), K swaps    WASD Shift Space C move    F fly (Q E down, up)    G next site    H home    P pause    F5 F9 save, load",
                  static_cast<double>(m_drill.ground().creeks().depth), m_options.creeksFirst ? "they fill first" : "as laid out");
    h.keys += "\nTime: T 1x 10x 60x    [ ] a minute back, on    1 start  2 low water  3 flood starts  4 20:00  5 24:00    L raid length    N navmesh    O hide the sea    F3 engine stats";
}

// --- Screenshots ----------------------------------------------------------------------------

void TideScene::stage() {
    struct Stage {
        float minutes;
        vec3 eye, at; // the layout's metres
        bool mesh;
    };
    const Stage stages[] = {
        {8.0f, {450, 230, 60}, {450, -6, 470}, false},      // 1 most of it at low water, from high over the Causeway
        {15.3f, {450, 230, 60}, {450, -6, 470}, false},     // 2 the same, as the creeks fill
        {18.5f, {450, 230, 60}, {450, -6, 470}, false},     // 3 the same, half flooded
        {23.5f, {450, 230, 60}, {450, -6, 470}, false},     // 4 the same, last water
        {17.6f, {330, 22, 420}, {280, -4, 520}, false},     // 5 Cable Halls as the water comes in
        {17.9f, {400, 60, 330}, {330, -4, 520}, true},      // 6 what is left of the navmesh there
        {15.0f, {372, 6, 640}, {400, -8, 700}, false},      // 7 the road to the Outfall where it crosses the creek
        {21.6f, {640, 16, 90}, {690, 3, 200}, false},       // 8 machines on the high side of Marigold
    };
    const Stage& s = stages[std::clamp(m_options.shot, 1, static_cast<int>(std::size(stages))) - 1];
    // Two minutes of it first, so that the machines are where they would be.
    setTime(s.minutes - std::min(2.0f, s.minutes));
    const double until = m_drill.clock().chart().at(s.minutes);
    while (m_drill.clock().time() < until) {
        m_drill.step(1.0f / 60.0f);
        navigation().step(1.0f / 60.0f);
    }
    m_fly = true;
    m_mesh = s.mesh;
    m_eye = mapPoint(s.eye.x, s.eye.z, s.eye.y);
    const vec3 way = glm::normalize(mapPoint(s.at.x, s.at.z, s.at.y) - m_eye);
    m_yaw = std::atan2(-way.x, -way.z);
    m_pitch = std::asin(way.y);
}

// --- Self-test ------------------------------------------------------------------------------

void TideScene::selftest() {
    // Through SDL's own queue, so they arrive like any other key: on the next frame.
    const auto press = [](SDL_Scancode key, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = key;
        e.key.down = down;
        SDL_PushEvent(&e);
    };
    // Down for one frame.
    if (m_tapped != SDL_SCANCODE_UNKNOWN) press(std::exchange(m_tapped, SDL_SCANCODE_UNKNOWN), false);
    const auto tap = [&](SDL_Scancode key) { press(key, true), m_tapped = key; };
    const auto check = [this](bool ok, const char* what) {
        if (ok) SD_INFO("selftest: ok      {}", what);
        else SD_ERROR("selftest: FAILED  {}", what);
        if (!ok) ++m_failures;
    };
    const auto next = [this] {
        ++m_phase;
        m_phaseFrames = m_phaseSteps = 0;
    };
    const auto machines = [this] {
        std::vector<vec3> out;
        for (const StandIn& m : m_drill.machines()) out.push_back(m.position(world()));
        return out;
    };
    const auto farthest = [&] {
        float d = 0.0f;
        const auto now = machines();
        for (size_t i = 0; i < now.size(); ++i) d = std::max(d, glm::length(now[i] - m_were[i]));
        return d;
    };
    const double time = m_drill.clock().time();
    const float sea = world().get<Transform>(m_drill.water().entity()).position.y;
    switch (m_phase) {
    case 0: // walking
        if (m_phaseFrames == 2) m_wasAt = m_motor->feet(), m_before = time, press(SDL_SCANCODE_W, true);
        if (m_phaseSteps < 100) break;
        press(SDL_SCANCODE_W, false);
        check(m_motor->feet().z > m_wasAt.z + 3.0f, "W walks out onto the flats");
        check(time > m_before + 1.0, "the clock runs");
        check(std::abs(sea - m_drill.clock().water()) < 1.0e-4f, "and the sea stands where it says");
        tap(SDL_SCANCODE_T);
        next();
        break;
    case 1:
        if (m_phaseFrames == 3) m_before = time, m_phaseSteps = 0, check(m_speed == 10, "T speeds it up");
        if (m_phaseFrames <= 3 || m_phaseSteps < 60) break;
        check(std::abs(time - m_before - 10.0 * m_phaseSteps / 60.0) < 0.1, "ten times");
        tap(SDL_SCANCODE_P);
        next();
        break;
    case 2: // a real pause: the Application makes no steps
        if (m_phaseFrames == 3) m_before = time, m_were = machines(), m_phaseSteps = 0;
        if (m_phaseFrames < 30) break;
        check(m_paused && m_phaseSteps == 0 && time == m_before, "P stops the clock");
        check(farthest() == 0.0f && sea == m_drill.clock().water(), "and the machines and the sea");
        tap(SDL_SCANCODE_P);
        next();
        break;
    case 3:
        if (m_phaseFrames == 3) check(!m_paused, "and lets them go on"), tap(SDL_SCANCODE_3);
        if (m_phaseFrames < 6 || m_phaseSteps < 120) break;
        check(time > 13.0 * 60.0 && time < 14.5 * 60.0, "3 jumps to the flood");
        tap(SDL_SCANCODE_F5);
        m_before = time;
        m_were = machines();
        next();
        break;
    case 4:
        if (m_phaseSteps < 240) break;
        check(time > m_before + 30.0 && farthest() > 1.0f, "it goes on after a save");
        tap(SDL_SCANCODE_F9);
        next();
        break;
    case 5:
        if (m_phaseFrames < 3) break;
        check(std::abs(time - m_before) < 5.0 && farthest() < 8.0f, "F9 brings the saved moment back");
        m_drill.set(17.0 * 60.0);
        m_speed = 60;
        next();
        break;
    case 6: { // Cable Halls floods at 17:28
        if (time < 19.0 * 60.0) break;
        const vec3 post = TideGround::post(4);
        check(std::abs(fluids().waterDepth(post + vec3(2.0f, 0.0f, 0.0f)) - (m_drill.clock().water() - post.y)) < 0.4f, "the sea is over Cable Halls");
        bool away = true;
        for (const StandIn& m : m_drill.machines()) {
            const float deep = m_drill.clock().water() - m.position(world()).y;
            if (m.site() != 4) continue;
            SD_INFO("selftest:         {} {}, {:.2f} m of water", m.kind().name, retreatName(m.rule().state()), std::max(deep, 0.0f));
            // The Bulwark may be too slow to get out (test_tide_ground.cpp).
            if (m.kind().hull < kBulwarkHull) away = away && m.rule().state() != TideRetreat::State::Working && deep < m.kind().hull + 0.3f;
        }
        check(away, "and its Drover and Picker have left for higher ground");
        check(!navigation().nearestPoint(post + vec3(3.0f, 0.0f, 0.0f), vec3(1.0f)), "which is no ground to them any more");
        SD_INFO("selftest: now the other creeks");
        if (m_failures) g_exitCode = 1;
        m_speed = 1;
        ++m_phase;
        tap(SDL_SCANCODE_K); // a new scene, which goes on from here
        break;
    }
    case 7:
        if (m_phaseFrames < 5 || !m_options.creeksFirst) break;
        check(m_drill.ground().creeks() == kCreeksFirst, "K swaps the creeks");
        check(time > 19.0 * 60.0 && time < 20.0 * 60.0, "at the same moment of the raid");
        if (m_failures) g_exitCode = 1;
        SD_INFO("selftest: {}", g_exitCode ? "FAILED" : "all passed");
        app().quit(g_exitCode);
        next();
        break;
    default: break;
    }
}

// --- What the sea costs ---------------------------------------------------------------------

// The same view three times: with the sea, with it there but not drawn, and without any.
void TideScene::measure() {
    constexpr int kSettle = 20, kFrames = 100;
    constexpr std::array<const char*, 3> kNames{"sea", "sea, not drawn", "no sea"};
    if (m_phase >= 3) return;
    m_fly = true;
    m_eye = mapPoint(450.0f, 140.0f, 14.0f);
    m_yaw = math::kPi;
    m_pitch = -0.08f;
    const Entity sea = m_drill.water().entity();
    if (m_phaseFrames == 1) {
        if (m_phase == 1) world().get<WaterVolume>(sea).visible = false;
        if (m_phase == 2) world().remove<WaterVolume>(sea);
    }
    if (m_phaseFrames <= kSettle) return;
    Cost& c = m_costs[static_cast<size_t>(m_phase)];
    c.frame += app().timing().frameSeconds * 1000.0;
    c.fluid += static_cast<double>(fluids().lastStepMs());
    ++c.frames;
    const GpuFrameTiming& gpu = app().renderer().gpuFrameTiming();
    if (gpu.frame != 0 && gpu.frame != c.lastGpu) {
        c.lastGpu = gpu.frame;
        c.gpu += static_cast<double>(gpu.gpuMs);
        ++c.gpuFrames;
        for (const GpuPassTime& p : gpu.passes) {
            const auto it = std::find_if(c.passes.begin(), c.passes.end(), [&](const auto& have) { return have.first == p.name; });
            if (it == c.passes.end()) c.passes.emplace_back(p.name, p.gpuMs);
            else it->second += static_cast<double>(p.gpuMs);
        }
    }
    if (m_phaseFrames < kSettle + kFrames) return;
    ++m_phase;
    m_phaseFrames = 0;
    if (m_phase < 3) return;
    SD_INFO("measure: averages over {} frames at {}x{}, 20:00 of the raid", kFrames, app().window().width(), app().window().height());
    for (size_t i = 0; i < m_costs.size(); ++i) {
        const Cost& k = m_costs[i];
        SD_INFO("measure: {:15} frame {:7.2f} ms, water step (CPU) {:6.3f} ms, GPU {:7.2f} ms", kNames[i], k.frame / k.frames, k.fluid / k.frames, k.gpu / std::max(k.gpuFrames, 1));
        for (const auto& [name, ms] : k.passes) SD_INFO("measure:     {:28} {:7.3f} ms", name, ms / std::max(k.gpuFrames, 1));
    }
    app().quit(0);
}

} // namespace wl
