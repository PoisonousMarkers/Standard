#include "HuntTest.h"
#include "Fittings.h"
#include "HomeScene.h"
#include "RaidScene.h"
#include "YardScene.h"
#include "ui/UiWidgets.h"
#include <SDL3/SDL.h>
#include <coroutine>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <map>
#include <random>
#include <set>

namespace wl {

namespace {

// --- A script that waits for frames in the middle of it ---
struct Play {
    struct promise_type {
        std::coroutine_handle<> then;
        std::exception_ptr wrong;
        Play get_return_object() { return Play{std::coroutine_handle<promise_type>::from_promise(*this)}; }
        std::suspend_always initial_suspend() noexcept { return {}; }
        struct Back {
            bool await_ready() noexcept { return false; }
            std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> h) noexcept { return h.promise().then ? h.promise().then : std::noop_coroutine(); }
            void await_resume() noexcept {}
        };
        Back final_suspend() noexcept { return {}; }
        void return_void() {}
        void unhandled_exception() { wrong = std::current_exception(); }
    };
    explicit Play(std::coroutine_handle<promise_type> handle) : h(handle) {}
    Play(Play&& o) noexcept : h(std::exchange(o.h, {})) {}
    Play& operator=(Play&& o) noexcept {
        std::swap(h, o.h);
        return *this;
    }
    ~Play() {
        if (h) h.destroy();
    }
    bool await_ready() const { return false; }
    std::coroutine_handle<> await_suspend(std::coroutine_handle<> from) {
        h.promise().then = from;
        return h;
    }
    void await_resume() {
        if (h.promise().wrong) std::rethrow_exception(h.promise().wrong);
    }
    std::coroutine_handle<promise_type> h;
};

// --- What it did last, for a crash too ---
constexpr size_t kKept = 60, kLine = 120;
char g_did[kKept][kLine];
size_t g_didAt = 0;
char g_seed[64] = "";

void tellLast() {
    std::fprintf(stderr, "hunt: %s; the last it did, oldest first:\n", g_seed);
    for (size_t i = g_didAt > kKept ? g_didAt - kKept : 0; i < g_didAt; ++i) std::fprintf(stderr, "    %s\n", g_did[i % kKept]);
    std::fflush(stderr);
}
void crashed(int signal) {
    std::signal(signal, SIG_DFL);
    std::fprintf(stderr, "hunt: CRASHED, signal %d\n", signal);
    tellLast();
    std::raise(signal);
}

enum class At { Nothing, Menu, Town, GoOut, TownReport, Start, Arrive, Play, Pause, Ending, End, Yard, YardPause };
const char* name(At a) {
    static constexpr const char* k[] = {"nothing", "the main menu", "the town", "the page before a raid", "the test town's report", "the test raid's start page", "the arrive page", "a raid", "the pause page", "the end of a raid", "the report", "the yard", "the yard's pause page"};
    return k[static_cast<int>(a)];
}

enum class Do { Ok, Back, Up, Down, Left, Right, Pause, Pack, Use, GoOut, PageLeft, PageRight, Parts, Most, Send };
struct Bound {
    SDL_Scancode key;
    SDL_GamepadButton button;
    SDL_GamepadAxis trigger = SDL_GAMEPAD_AXIS_INVALID;
};
Bound bound(Do d) {
    switch (d) {
    case Do::Ok: return {SDL_SCANCODE_RETURN, SDL_GAMEPAD_BUTTON_SOUTH};
    case Do::Back: return {SDL_SCANCODE_ESCAPE, SDL_GAMEPAD_BUTTON_EAST};
    case Do::Up: return {SDL_SCANCODE_UP, SDL_GAMEPAD_BUTTON_DPAD_UP};
    case Do::Down: return {SDL_SCANCODE_DOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN};
    case Do::Left: return {SDL_SCANCODE_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT};
    case Do::Right: return {SDL_SCANCODE_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT};
    case Do::Pause: return {SDL_SCANCODE_ESCAPE, SDL_GAMEPAD_BUTTON_START};
    case Do::Pack: return {SDL_SCANCODE_TAB, SDL_GAMEPAD_BUTTON_BACK};
    case Do::Use: return {SDL_SCANCODE_E, SDL_GAMEPAD_BUTTON_WEST};
    case Do::GoOut: return {SDL_SCANCODE_G, SDL_GAMEPAD_BUTTON_BACK};
    case Do::PageLeft: return {SDL_SCANCODE_Q, SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_AXIS_LEFT_TRIGGER};
    case Do::PageRight: return {SDL_SCANCODE_W, SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER};
    case Do::Parts: return {SDL_SCANCODE_G, SDL_GAMEPAD_BUTTON_DPAD_LEFT};
    case Do::Most: return {SDL_SCANCODE_F, SDL_GAMEPAD_BUTTON_NORTH};
    case Do::Send: return {SDL_SCANCODE_E, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER};
    }
    return {};
}

void words(const UiNode& n, std::string& out) {
    if (!n.shown() || n.removed()) return;
    if (!n.text().empty()) out += (out.empty() ? "" : " | ") + n.text();
    for (const auto& c : n.children()) words(*c, out);
}
std::string words(const UiNode& n) {
    std::string out;
    words(n, out);
    return out;
}

} // namespace

struct HuntTest::Impl {
    explicit Impl(HuntOptions o) : how(std::move(o)) {}

    HuntOptions how;
    Application* app = nullptr;
    std::optional<Play> script;
    std::coroutine_handle<> now;
    int frame = 0, until = 0;
    bool through = false;
    int failures = 0, checks = 0, starts = 0;
    std::map<std::string, int> wrong;
    bool monkey = false;
    std::mt19937_64 dice;
    std::shared_ptr<Campaign> reader; // what the file says
    bool ok = false; // of the last wait()

    // --- Telling ---
    template <typename... A> void did(const char* format, A... a) {
        char* line = g_did[g_didAt++ % kKept];
        const int n = std::snprintf(line, kLine, "frame %d, %s: ", frame, name(at()));
        std::snprintf(line + n, kLine - static_cast<size_t>(n), format, a...);
    }
    bool check(bool good, const std::string& what) {
        ++checks;
        if (good) {
            if (!monkey) SD_INFO("hunt: ok      {}", what);
            return true;
        }
        ++failures;
        if (++wrong[what] > 1) return false; // said once
        SD_ERROR("hunt: FAILED  {} (frame {}, {})", what, frame, name(at()));
        if (monkey) tellLast();
        return false;
    }

    // --- Where it is ---
    HomeScene* town() const { return dynamic_cast<HomeScene*>(app->scene()); }
    RaidScene* raid() const { return dynamic_cast<RaidScene*>(app->scene()); }
    YardScene* yard() const { return dynamic_cast<YardScene*>(app->scene()); } // a raid too
    UiContext& ui() const { return app->scene()->ui(); }
    At at() const {
        if (const RaidScene* r = raid()) return r->starting() ? At::Start : r->arriving() ? At::Arrive : r->playing() ? At::Play : r->paused() ? At::Pause : r->ending() ? At::Ending : At::End;
        if (const YardScene* y = yard()) return y->atMainMenu() ? At::Menu : y->waiting() ? At::YardPause : At::Yard;
        if (const HomeScene* h = town()) return h->goingOut() ? At::GoOut : h->screen().visible() ? At::Town : At::TownReport;
        return At::Nothing;
    }
    bool playing() const { return at() == At::Play || at() == At::Yard; }
    Campaign* game() const {
        if (RaidScene* r = raid()) return r->campaign();
        if (HomeScene* h = town()) return h->campaign();
        if (YardScene* y = yard()) return y->menuGame();
        return nullptr;
    }
    Campaign* disk() {
        if (!reader) {
            Campaign::Data data;
            std::string error;
            if (!data.load(&error)) throw std::runtime_error(error);
            reader = std::make_shared<Campaign>(app->saves(), std::move(data));
        }
        std::string error;
        if (reader->open(&error) != Campaign::File::Read) {
            check(false, "the file can be read: " + error);
            return nullptr;
        }
        return reader.get();
    }
    // The file and the game: the same things, and the same raid where that was just saved.
    void compare(const std::string& when, bool theRaid) {
        const Campaign* g = game();
        const Campaign* d = g ? disk() : nullptr;
        if (!d) return;
        check(d->home.save() == g->home.save(), when + ": the file has the same things at home as the game");
        check(d->town.save() == g->town.save(), when + ": and the same town");
        check(d->out() == g->out() && d->profile.inRaid() == g->profile.inRaid(), when + ": and agrees on being out");
        if (theRaid && raid() && g->out()) check(d->profile.raid == raid()->game().checkpoint(), when + ": and the raid as it is");
    }

    // --- Devices ---
    std::set<int> keys, buttons, clicks;
    std::map<int, float> axes;
    static constexpr SDL_JoystickID kPad = 77;
    void key(int k, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = static_cast<SDL_Scancode>(k);
        e.key.down = down;
        SDL_PushEvent(&e);
        down ? (void)keys.insert(k) : (void)keys.erase(k);
        did("%s %s", SDL_GetScancodeName(e.key.scancode), down ? "down" : "up");
    }
    void button(int b, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
        e.gbutton.which = kPad;
        e.gbutton.button = static_cast<Uint8>(b);
        e.gbutton.down = down;
        SDL_PushEvent(&e);
        down ? (void)buttons.insert(b) : (void)buttons.erase(b);
        did("pad %s %s", SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(b)), down ? "down" : "up");
    }
    void axis(int a, float v) {
        SDL_Event e{};
        e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
        e.gaxis.which = kPad;
        e.gaxis.axis = static_cast<Uint8>(a);
        e.gaxis.value = static_cast<Sint16>(v * 32767.0f);
        SDL_PushEvent(&e);
        axes[a] = v;
        did("pad %s %.2f", SDL_GetGamepadStringForAxis(static_cast<SDL_GamepadAxis>(a)), static_cast<double>(v));
    }
    void unplug() {
        SDL_Event e{};
        e.type = SDL_EVENT_GAMEPAD_REMOVED;
        e.gdevice.which = kPad;
        SDL_PushEvent(&e);
        buttons.clear();
        axes.clear();
        did("%s", "pad unplugged");
    }
    void mouseTo(vec2 p) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_MOTION;
        const vec2 was = app->input().mousePosition();
        e.motion.x = p.x, e.motion.y = p.y;
        e.motion.xrel = p.x - was.x, e.motion.yrel = p.y - was.y;
        SDL_PushEvent(&e);
        did("mouse to %.0f %.0f", static_cast<double>(p.x), static_cast<double>(p.y));
    }
    void click(int b, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.button = static_cast<Uint8>(b);
        e.button.down = down;
        SDL_PushEvent(&e);
        down ? (void)clicks.insert(b) : (void)clicks.erase(b);
        did("mouse button %d %s", b, down ? "down" : "up");
    }
    void wheel(float dy) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.y = dy;
        SDL_PushEvent(&e);
        did("wheel %.0f", static_cast<double>(dy));
    }
    void letGo() {
        for (const int k : std::set<int>(keys)) key(k, false);
        for (const int b : std::set<int>(buttons)) button(b, false);
        for (const int b : std::set<int>(clicks)) click(b, false);
        for (const auto& [a, v] : std::map<int, float>(axes))
            if (v != 0.0f) axis(a, 0.0f);
    }
    void closeWindow() {
        SDL_Event e{};
        e.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&e);
        did("%s", "the window is closed");
    }
    // Another window takes the focus, or gives it back.
    SDL_Window* other = nullptr;
    bool focused() const { return (SDL_GetWindowFlags(app->window().handle()) & SDL_WINDOW_INPUT_FOCUS) != 0; }
    void focus(bool here) {
        did("%s", here ? "back to the window" : "to another window");
        if (here) {
            if (other) SDL_HideWindow(other);
            SDL_RaiseWindow(app->window().handle());
            return;
        }
        if (!other) other = SDL_CreateWindow("another", 60, 40, 0);
        SDL_ShowWindow(other);
        SDL_RaiseWindow(other);
    }

    // --- Waiting ---
    struct Frames {
        Impl& m;
        int n;
        bool await_ready() const { return false; }
        void await_suspend(std::coroutine_handle<> h) {
            m.now = h;
            m.until = m.frame + n;
        }
        void await_resume() const {}
    };
    Frames frames(int n) { return {*this, n}; }
    Play wait(std::function<bool()> what, double seconds) {
        const double from = app->timing().timeSeconds;
        ok = true;
        while (!what()) {
            if (app->timing().timeSeconds - from > seconds) {
                ok = false;
                co_return;
            }
            co_await frames(1);
        }
    }

    bool step() { // false: it is through
        if (frame < until) return true;
        std::exchange(now, {}).resume();
        if (!script->h.done()) return true;
        if (script->h.promise().wrong) std::rethrow_exception(script->h.promise().wrong);
        return false;
    }

    // --- With one device ---
    bool pad = false;
    void act(Do d, bool down) {
        const Bound b = bound(d);
        if (!pad) key(b.key, down);
        else if (b.trigger != SDL_GAMEPAD_AXIS_INVALID) axis(b.trigger, down ? 1.0f : 0.0f);
        else button(b.button, down);
    }
    Play tap(Do d, int held = 3) {
        act(d, true);
        co_await frames(held);
        act(d, false);
        co_await frames(3);
    }

    // --- What can be chosen, and the way there ---
    struct Way {
        UiNode* node;
        int from;
        Do by;
    };
    std::vector<Way> ways() const { // from where the focus is, as the arrows go
        UiContext& u = ui();
        std::vector<Way> out;
        UiNode* const start = u.focused();
        if (!start) return out;
        out.push_back({start, -1, Do::Ok});
        for (size_t i = 0; i < out.size(); ++i)
            for (const Do d : {Do::Up, Do::Down, Do::Left, Do::Right}) {
                const int dx = d == Do::Left ? -1 : d == Do::Right ? 1 : 0, dy = d == Do::Up ? -1 : d == Do::Down ? 1 : 0;
                if (dx != 0 && dynamic_cast<UiSlider*>(out[i].node)) continue; // that turns it
                u.setFocus(out[i].node);
                if (!u.navigate(dx, dy)) continue;
                UiNode* const n = u.focused();
                if (std::none_of(out.begin(), out.end(), [n](const Way& w) { return w.node == n; })) out.push_back({n, static_cast<int>(i), d});
            }
        u.setFocus(start);
        return out;
    }
    UiNode* seek(const std::string& what) const { // by its id, or by words on it
        const auto all = ui().focusableNodes();
        for (UiNode* n : all)
            if (n->id() == what) return n;
        for (UiNode* n : all)
            if (words(*n).find(what) != std::string::npos) return n;
        return nullptr;
    }
    static std::string call(const UiNode& n) { return n.id().empty() ? "\"" + words(n).substr(0, 40) + "\"" : n.id(); }
    Play goTo(std::string what) {
        ok = false;
        UiNode* goal = seek(what);
        if (!goal) {
            check(false, std::string(name(at())) + " has \"" + what + "\"");
            co_return;
        }
        const u32 is = goal->handle();
        for (int tries = 0; tries < 3 && ui().focused() != ui().byHandle(is); ++tries) {
            const auto all = ways();
            auto it = std::find_if(all.begin(), all.end(), [is](const Way& w) { return w.node->handle() == is; });
            if (it == all.end()) break;
            std::vector<Do> path;
            for (int i = static_cast<int>(it - all.begin()); all[static_cast<size_t>(i)].from >= 0; i = all[static_cast<size_t>(i)].from) path.push_back(all[static_cast<size_t>(i)].by);
            for (size_t i = path.size(); i-- > 0;) co_await tap(path[i], 2);
        }
        ok = ui().focused() && ui().focused() == ui().byHandle(is);
        check(ok, std::string(pad ? "the pad" : "the arrows") + " get to \"" + what + "\" on " + name(at()));
    }
    Play choose(std::string what) {
        co_await goTo(what);
        if (ok) co_await tap(Do::Ok);
    }
    void hintsOf(const UiNode& n, std::string& out) const {
        if (!n.shown() || n.removed()) return;
        if (dynamic_cast<const KeyHints*>(&n)) out += n.text() + "\n";
        for (const auto& c : n.children()) hintsOf(*c, out);
    }
    // Everything on the page can be reached, what has the focus is there to be seen, and the hints are for this device.
    void page(const std::string& what) {
        UiContext& u = ui();
        UiNode* f = u.focused();
        check(f && f->enabled(), what + ": something has the focus");
        if (!f) return;
        const auto can = u.focusableNodes();
        check(std::find(can.begin(), can.end(), f) != can.end(), what + ": and it can be chosen");
        check(u.focusVisible(), what + ": and it is seen that it has it");
        const auto all = ways();
        std::string lost;
        for (UiNode* n : can)
            if (std::none_of(all.begin(), all.end(), [n](const Way& w) { return w.node == n; })) lost += " " + call(*n);
        check(lost.empty(), what + ": all " + std::to_string(can.size()) + " can be reached" + (lost.empty() ? "" : ", but not" + lost.substr(0, 300)));
        std::string hints;
        hintsOf(u.root(), hints);
        const std::vector<const char*> others = pad ? std::vector<const char*>{"Enter  ", "Esc  ", "E  ", "G  ", "Tab ", "click"} : std::vector<const char*>{"A  ", "B  ", "RB  ", "LB  ", "View  ", "stick"};
        for (const char* no : others)
            for (size_t i = hints.find(no); i != std::string::npos; i = hints.find(no, i + 1))
                if (i == 0 || hints[i - 1] == ' ' || hints[i - 1] == '\n') {
                    check(false, what + ": the hints are for this device, not \"" + no + "\": " + hints);
                    break;
                }
    }
    std::string focus() const { return ui().focused() ? call(*ui().focused()) + " " + words(*ui().focused()) : "nothing"; }

    // --- The body, for what must not happen ---
    struct Calm {
        int weapon, ammo, bandages, stims, cycle;
        bool lower;
        Json pack;
    };
    Calm calm() const {
        Sim& s = *yard()->sim();
        Calm c{s.guns().current(), s.guns().ammo(), s.bandages(), s.stims(), static_cast<int>(s.gadgets().chosen()), s.motor().crouched(), nullptr};
        if (raid()) c.pack = toJson(raid()->game().loot().pack.all());
        return c;
    }
    // What was pressed on the page is still down: nothing of it may reach the game, not when it comes up either.
    Play quiet(std::string after) {
        const Calm was = calm();
        std::string what;
        const auto say = [&](bool bad, const char* text) {
            if (bad && what.find(text) == std::string::npos) what += std::string(what.empty() ? "" : ", ") + text;
        };
        for (int i = 0; i < 50; ++i) {
            if (i == 14) letGo();
            co_await frames(1);
            if (!playing()) {
                say(true, "it did not stay in the game");
                break;
            }
            const Sim& s = *yard()->sim();
            say((s.motor().state() == MoveState::Air && s.motor().velocity().y > 1.0f) || s.motor().state() == MoveState::Climb, "jumps");
            say(s.motor().state() == MoveState::Roll, "rolls");
            say(s.motor().crouched() != was.lower, "crouches");
            say(s.guns().reloading(), "reloads");
            say(s.guns().ammo() != was.ammo, "fires");
            say(s.guns().current() != was.weapon, "changes the gun");
            say(s.bandaging() || s.bandages() != was.bandages || s.stims() != was.stims, "uses a bandage");
            say(s.gadgets().aiming() || static_cast<int>(s.gadgets().chosen()) != was.cycle, "has a gadget");
            say(yard()->partsOpen() || (raid() && raid()->searching()), "opens another page");
        }
        if (playing() && raid()) say(toJson(raid()->game().loot().pack.all()) != was.pack && what.find("fires") == std::string::npos, "moves things");
        letGo();
        check(what.empty(), after + ": the press stays on the page" + (what.empty() ? "" : ", but it " + what));
        co_await frames(3);
    }

    // --- Ways through the game, for the scripts ---
    Play until_(At to, double seconds, std::string what) {
        co_await wait([this, to] { return at() == to; }, seconds);
        check(ok, what + ": " + name(to) + (ok ? "" : std::string(", but it is ") + name(at())));
        co_await frames(8);
    }
    void riches() { // enough of everything to try each page
        Campaign& g = *game();
        g.town.earn(90000);
        for (const ItemDef& d : g.data.items.items)
            if (d.id != "small_pack") g.home.add(d.id, d.kind == ItemKind::Gun || d.stack <= 1 ? 2 : d.stack * 3);
    }
    void toExit() { // before the gate at the start
        RaidGame& g = raid()->game();
        const ExitPlace& gate = g.map().exits.front();
        g.sim().motor().teleport(gate.at - yawForward(gate.yaw) * 4.0f + vec3(0.0f, 0.05f, 0.0f));
        g.sim().setLook(gate.yaw, 0.0f);
    }
    int toCase() { // before a supply case that is shut and has room before it
        RaidGame& g = raid()->game();
        for (size_t i = 0; i < g.loot().cases().size(); ++i) {
            const Loot::Case& c = g.loot().cases()[i];
            if (!c.sealed || !c.machine.empty() || c.piece != "loot_case") continue;
            const vec3 front = glm::angleAxis(c.spot.yaw, math::kUp) * vec3(0, 0, -1);
            g.sim().motor().teleport(c.spot.position + front * 1.3f + vec3(0, 0.05f, 0));
            g.sim().setLook(std::atan2(front.x, front.z), -0.3f);
            return static_cast<int>(i);
        }
        return -1;
    }
    Play walk(std::string when) { // the game is there, and hears
        const vec3 from = yard()->sim()->motor().feet();
        if (pad) axis(SDL_GAMEPAD_AXIS_LEFTY, 1.0f); // back: the way ahead may be shut
        else key(SDL_SCANCODE_S, true);
        co_await frames(25);
        if (yard()) check(glm::length(yard()->sim()->motor().feet() - from) > 0.3f, when + ": you can walk");
        letGo();
        co_await frames(20);
        if (yard()) check(yard()->sim()->motor().horizontalSpeed() < 0.2f, when + ": and stop");
    }

    Play turnTo(std::string to) {
        for (int i = 0; i < 8 && town() && town()->screen().page() != to; ++i) co_await tap(Do::PageRight);
        check(town() && town()->screen().page() == to, "to the page " + to);
        co_await frames(4);
    }

    // A whole round with one device.
    Play round(bool withPad) {
        pad = withPad;
        co_await until_(At::Menu, 60, "it opens on");
        co_await tap(Do::Up);
        co_await frames(4);
        page("the main menu");
        co_await choose("Controls");
        co_await frames(10);
        page("with the controls beside it");
        co_await choose("menu/settings");
        co_await frames(10);
        page("the settings");
        co_await tap(Do::Back);
        co_await frames(10);
        check(focus().find("menu/settings") != std::string::npos, "back from the settings to their button, not " + focus());
        co_await tap(Do::Back);
        co_await choose("Graphics");
        co_await frames(10);
        page("the graphics");
        co_await tap(Do::Back);
        page("the main menu again");
        co_await choose("menu_tests");
        page("the test areas");
        co_await tap(Do::Back);
        co_await choose("menu_new");
        co_await until_(At::Town, 90, "a new game");
        page("the empty storage");
        riches();
        co_await frames(4);
        const std::string first = town()->screen().page();
        for (int i = 0; i < 6; ++i) {
            page("the page " + town()->screen().page());
            co_await tap(Do::PageRight);
            co_await frames(4);
        }
        check(town()->screen().page() == first, "six pages, and then the first again, not " + town()->screen().page());

        // Trade: one thing, then the most, and nothing twice
        co_await turnTo("Trade");
        i64 money = game()->town.money();
        co_await tap(Do::Ok);
        check(game()->town.money() == money, "choosing a thing buys nothing yet: " + focus());
        co_await tap(Do::Ok, 40);
        check(game()->town.money() < money, "the second press buys");
        const i64 once = money - game()->town.money();
        co_await tap(Do::Ok);
        check(money - game()->town.money() <= 2 * once + 2, "and holding it down bought only one");
        compare("after a purchase", false);
        co_await tap(Do::Back);
        co_await tap(Do::Back);
        check(at() == At::Town || at() == At::Menu, "back from the trade");
        if (at() == At::Menu) co_await tap(Do::Ok), co_await until_(At::Town, 60, "on again");

        co_await turnTo("Contracts");
        co_await turnTo("Workshops");
        const Json was = game()->town.save();
        co_await tap(Do::Right);
        co_await tap(Do::Ok);
        check(game()->town.save() != was, "a workshop is built: " + focus());
        compare("after a workshop", false);
        for (const Workshop& w : game()->data.market.workshops)
            while (game()->town.next(w.id) && game()->town.upgrade(w.id)) game()->town.earn(5000);
        riches();
        co_await turnTo("Build");
        page("the page Build, with all that can be built");
        const Json before = game()->home.save();
        co_await tap(Do::Ok);
        co_await tap(Do::Ok);
        check(game()->home.save() != before || focus().find("no") != std::string::npos, "something is built: " + focus());
        if (focus().find("home_no") != std::string::npos) co_await tap(Do::Back); // it asked whether to use the drawing up
        co_await turnTo("Upgrades");
        page("the upgrade table before it is there");
        co_await tap(Do::Ok);
        co_await tap(Do::Ok);
        check(game()->town.hasTable(), "the table is bought: " + focus());
        co_await frames(5);
        page("the upgrade table");
        const Json guns = game()->home.save();
        co_await tap(Do::Ok);
        co_await tap(Do::Ok);
        check(game()->home.save() != guns, "a gun is raised: " + focus());
        compare("after raising a gun", false);

        // Out
        co_await turnTo("Storage");
        page("the storage, full");
        co_await tap(Do::Ok);
        co_await tap(Do::Right);
        page("the storage, with something in the hand");
        co_await tap(Do::Back);
        check(at() == At::Town, "back puts it down and stays");
        co_await tap(Do::Send);
        check(!game()->home.pack.empty(), "a thing is packed: " + focus());
        co_await tap(Do::GoOut);
        co_await tap(Do::Ok);
        co_await until_(At::GoOut, 30, "go out");
        page("the page before a raid");
        co_await choose("out_difficulty_0");
        co_await frames(5);
        check(game()->profile.difficulty == Difficulty::Calm && focus().find("out_difficulty_0") != std::string::npos, "the difficulty is chosen and the focus stays: " + focus());
        co_await tap(Do::Back);
        co_await until_(At::Town, 5, "back leads to");
        co_await tap(Do::GoOut);
        co_await tap(Do::Ok);
        co_await until_(At::GoOut, 5, "and again");
        co_await goTo("out_go");
        act(Do::Ok, true); // and holds it
        co_await wait([this] { return at() == At::Play; }, 240);
        check(at() == At::Play, std::string("the raid begins, not ") + name(at()));
        co_await quiet("going out");
        co_await inRaid();

        co_await tap(Do::Ok); // the report
        co_await until_(At::Town, 60, "the report leads to");
        compare("home again", false);
        page("the storage after a raid");
        co_await tap(Do::Back);
        co_await until_(At::Menu, 60, "back leads to");
        page("the main menu with a game");
        co_await choose("menu_new");
        page("the question before a new game");
        check(focus().find("menu_keep") != std::string::npos, "keeping it has the focus");
        co_await tap(Do::Back);
        check(at() == At::Menu, "back from the question");
        co_await choose("menu_continue");
        co_await until_(At::Town, 60, "on with the game");
        co_await tap(Do::GoOut);
        co_await tap(Do::Ok);
        co_await until_(At::GoOut, 30, "a second raid");
        co_await tap(Do::Ok);
        co_await until_(At::Play, 240, "and into it");
        raid()->game().hurt(500.0f, vec3(0.0f, 3.0f, -60.0f));
        act(Do::Ok, true);
        co_await until_(At::Ending, 5, "going down");
        act(Do::Ok, false);
        co_await until_(At::End, 6, "then");
        page("the report after going down");
        co_await tap(Do::Ok);
        co_await until_(At::Town, 60, "and");
        co_await tap(Do::Back);
        co_await until_(At::Menu, 60, "and back in");
        co_await choose("Quit");
        co_await frames(20);
        check(false, "Quit closes the game");
    }

    Play inRaid() {
        co_await frames(30);
        co_await walk("in the raid");

        // The pack
        co_await tap(Do::Pack);
        check(raid()->searching(), "the pack opens");
        co_await frames(5);
        page("the pack");
        co_await tap(Do::Ok);
        co_await tap(Do::Right);
        co_await tap(Do::Back);
        check(raid()->searching(), "back puts a thing down, and the pack stays open");
        act(Do::Pack, true);
        co_await frames(3);
        check(!raid()->searching(), "the same key closes it");
        co_await quiet("closing the pack with its key");
        co_await tap(Do::Pack);
        co_await frames(5);
        act(Do::Back, true);
        co_await frames(2);
        check(!raid()->searching() && at() == At::Play, "back closes it too");
        co_await quiet("closing the pack with back");

        // The parts of a gun
        co_await tap(Do::Parts, pad ? 40 : 3);
        check(raid()->partsOpen(), "the page of the gun's parts opens");
        if (raid()->partsOpen()) {
            co_await frames(5);
            page("the gun's parts");
            act(Do::Back, true);
            co_await frames(2);
            check(!raid()->partsOpen() && at() == At::Play, "and closes again");
            co_await quiet("closing the gun's parts");
        }

        // The pause page, the settings and the graphics over it
        co_await tap(Do::Pause);
        co_await until_(At::Pause, 2, "a pause:");
        page("the pause page");
        const double clock = raid()->game().raid()->seconds();
        compare("paused", true);
        co_await choose("Settings");
        co_await frames(10);
        page("the settings in a raid");
        co_await choose("settings/Inverted look");
        co_await tap(Do::Back);
        co_await frames(10);
        check(at() == At::Pause && focus().find("Settings") != std::string::npos, "back to the pause page: " + focus());
        co_await choose("Graphics");
        co_await frames(10);
        page("the graphics in a raid");
        co_await choose("Go on"); // back would do too
        co_await frames(1);
        co_await until_(At::Play, 2, "on again:");
        co_await tap(Do::Pause);
        co_await until_(At::Pause, 2, "and a pause again:");
        check(raid()->game().raid()->seconds() - clock < 1.0, "the clock stood still");
        co_await goTo("Go on");
        act(Do::Ok, true);
        co_await frames(2);
        check(at() == At::Play, "going on");
        co_await quiet("going on");
        co_await tap(Do::Pause);
        co_await until_(At::Pause, 2, "once more:");
        act(Do::Back, true);
        co_await frames(2);
        check(at() == At::Play, "back goes on too");
        co_await quiet("going on with back");
        co_await tap(Do::Pause);
        co_await until_(At::Pause, 2, "and once more:");
        co_await tap(Do::Pause);
        check(at() == At::Play, "the key that pauses goes on again");
        if (at() != At::Play) co_await tap(Do::Back);
        co_await frames(20);

        // A case, to the last thing in it
        if (const int c = toCase(); c >= 0) {
            co_await frames(20);
            std::string prompt;
            for (UiNode* n : {&ui().root()}) prompt = words(*n);
            check(prompt.find(pad ? "X   Open" : "E   Open") != std::string::npos, "the case says which button: " + prompt.substr(0, 200));
            co_await tap(Do::Use);
            co_await wait([this] { return raid()->searching(); }, 6);
            check(ok, "the case opens");
            if (ok) {
                co_await frames(200);
                page("a case");
                const int had = static_cast<int>(raid()->game().loot().pack.all().size());
                co_await choose("pack_take_all");
                co_await frames(10);
                check(static_cast<int>(raid()->game().loot().pack.all().size()) >= had, "all of it is taken");
                act(Do::Back, true);
                co_await frames(2);
                check(!raid()->searching(), "and the case is left");
                co_await quiet("leaving a case");
            }
        }

        // Out by the gate
        toExit();
        if (pad) axis(SDL_GAMEPAD_AXIS_LEFTY, -1.0f);
        else key(SDL_SCANCODE_W, true);
        co_await until_(At::End, 20, "out by the gate:");
        co_await frames(30);
        check(at() == At::End, "a stick or key that is still held doesn't leave the report");
        letGo();
        co_await frames(5);
        page("the report");
        compare("out", false);
    }

    // The mouse, where a page offers it.
    Play clickOn(std::string what, int times = 1) {
        ok = false;
        UiNode* n = nullptr;
        const std::function<void(UiNode&)> look = [&](UiNode& at) {
            if (!at.shown() || at.removed()) return;
            if (at.id() == what || (at.interactive() && !at.blocksInput() && words(at).find(what) != std::string::npos)) n = &at;
            else if (dynamic_cast<UiButton*>(&at) && words(at).find(what) != std::string::npos) n = &at;
            for (const auto& c : at.children()) look(*c);
        };
        look(ui().root());
        if (!n) {
            check(false, std::string(name(at())) + " has \"" + what + "\" to click");
            co_return;
        }
        const u32 is = n->handle();
        const vec2 p = n->clipRect().center();
        mouseTo(p + vec2(1.0f, 0.0f));
        co_await frames(1);
        mouseTo(p);
        co_await frames(2);
        ok = ui().byHandle(is) && ui().hovered() == ui().byHandle(is);
        check(ok, "the mouse gets to \"" + what + "\" on " + name(at()) + (ok ? "" : ", not to " + (ui().hovered() ? call(*ui().hovered()) + " " + words(*ui().hovered()).substr(0, 60) : std::string("nothing"))));
        check(!app->window().relativeMouse(), "and there is a pointer");
        for (int i = 0; i < times; ++i) {
            click(SDL_BUTTON_LEFT, true);
            co_await frames(2);
            click(SDL_BUTTON_LEFT, false);
            co_await frames(2);
        }
    }
    Play mouseRound() {
        co_await until_(At::Menu, 60, "it opens on");
        co_await clickOn("Controls");
        co_await clickOn("menu/settings");
        co_await frames(10);
        co_await clickOn("settings/Inverted look");
        co_await clickOn("settings/Inverted look");
        co_await clickOn("settings/done", 2);
        co_await frames(10);
        check(at() == At::Menu, "a double click on Done does nothing else");
        co_await clickOn("Graphics");
        co_await clickOn("menu_tests");
        co_await clickOn("menu_back");
        co_await clickOn("menu_new", 2);
        co_await until_(At::Town, 90, "a double click on New game");
        if (!town()) co_return;
        riches();
        co_await frames(4);
        for (const char* tab : {"Trade", "Contracts", "Workshops", "Build", "Upgrades", "Storage"}) {
            co_await clickOn(tab);
            check(town() && town()->screen().page() == tab, std::string("the tab ") + tab);
        }
        check(ui().focused() != nullptr, "the storage has the focus somewhere");
        co_await clickOn("home_out", 2);
        co_await until_(At::GoOut, 30, "a double click on Go out");
        co_await clickOn("out_back", 2);
        co_await until_(At::Town, 5, "Not yet");
        co_await clickOn("home_out");
        co_await until_(At::GoOut, 5, "out");
        co_await clickOn("out_go", 2);
        co_await until_(At::Play, 240, "and into a raid");
        check(app->window().relativeMouse(), "which has the mouse");
        co_await quiet("the click that goes out");
        co_await frames(20);
        key(SDL_SCANCODE_ESCAPE, true), key(SDL_SCANCODE_ESCAPE, false);
        co_await frames(4);
        key(SDL_SCANCODE_ESCAPE, true);
        co_await frames(3);
        key(SDL_SCANCODE_ESCAPE, false);
        co_await frames(3);
        if (at() != At::Pause) check(false, "Esc in one frame and once more is a pause and on: " + std::string(name(at()))), key(SDL_SCANCODE_ESCAPE, true), co_await frames(3), key(SDL_SCANCODE_ESCAPE, false);
        co_await until_(At::Pause, 3, "a pause:");
        co_await clickOn("Go on");
        co_await until_(At::Play, 2, "a click on Go on");
        co_await quiet("the click that goes on");
        toExit();
        key(SDL_SCANCODE_W, true);
        co_await until_(At::End, 20, "out by the gate:");
        letGo();
        co_await clickOn("To High Staithe", 2);
        co_await until_(At::Town, 60, "home");
        co_await clickOn("home_close", 2);
        co_await until_(At::Menu, 60, "to the main menu");
        check(ui().focused() != nullptr, "the main menu is there");
        co_await clickOn("menu_continue");
        co_await until_(At::Town, 60, "and on");
    }

    // --- Closing the window everywhere ---
    At stoppedAt = At::Nothing;
    Json stopped; // home, town and profile, as the game had them when it was over
    Json contents() const {
        const Campaign* g = game();
        return g ? Json{g->home.save(), g->town.save(), g->profile.toJson()} : Json();
    }
    void over() { // the app has closed; the scene is still there
        stoppedAt = at();
        stopped = Json();
        const bool there = app->saves().exists(Campaign::kSlot);
        if (!game() || stoppedAt == At::Menu || !there) return;
        if (raid() && game()->out()) game()->keep(raid()->game()); // as it is, whatever was saved
        stopped = contents();
        if (Campaign* d = blocked ? nullptr : disk()) {
            const Json has{d->home.save(), d->town.save(), d->profile.toJson()};
            check(has == stopped, std::string("closed on ") + name(stoppedAt) + ": all of it is in the file" + (has == stopped ? "" : ": " + Json::diff(has, stopped).dump().substr(0, 400)));
        }
    }
    bool blocked = false;
    void block(bool on) { // nothing can be saved
        const std::string temp = app->saves().pathOf(Campaign::kSlot) + ".tmp";
        std::error_code ec;
        if (on) std::filesystem::create_directories(temp + "/x", ec);
        else std::filesystem::remove_all(temp, ec);
        blocked = on;
        did("%s", on ? "the disk is full" : "there is room on the disk");
    }
    // Then a new start, and on with the game.
    Play stop(std::string where, int times = 1) {
        const int was = starts;
        for (int i = 0; i < times; ++i) closeWindow();
        co_await wait([this, was] { return starts > was; }, 10);
        check(ok, where + ": closing the window ends it");
        letGo();
        co_await goOnFrom(where);
    }
    Play goOnFrom(std::string where) {
        co_await until_(At::Menu, 60, where + ": a new start opens");
        if (stopped.is_null()) co_return;
        const Json was = stopped;
        const bool out = was[2].contains("raid") && !was[2]["raid"].is_null();
        co_await choose("menu_continue");
        co_await wait([this] { return at() == At::Town || at() == At::Play; }, 240);
        check(at() == (out ? At::Play : At::Town), where + ": Continue leads to " + name(at()));
        if (!out) {
            const Json now_ = contents();
            check(now_ == was, where + ": with the same things" + (now_ == was ? "" : ": " + Json::diff(was, now_).dump().substr(0, 400)));
        } else if (raid()) {
            const Json now_ = raid()->game().checkpoint();
            const Json &a = was[2]["raid"], &b = now_;
            check(std::abs(a["raid"]["seconds"].get<double>() - b["raid"]["seconds"].get<double>()) < 1.0, where + ": at the same time of the raid");
            for (const auto& [key, value] : a.items())
                if (key.find("pack") != std::string::npos || key.find("carr") != std::string::npos || key == "loot") check(value == b.value(key, Json()), where + ": with the same " + key);
            check(contents()[0] == was[0] && contents()[1] == was[1], where + ": and the same at home");
        }
        co_await frames(6);
    }
    Play toTown(std::string how_) { // from wherever
        if (at() == At::Menu) {
            co_await choose(seek("menu_continue") ? "menu_continue" : "menu_new");
            co_await wait([this] { return at() == At::Town || at() == At::Play; }, 240);
        }
        if (at() == At::Play) {
            raid()->game().hurt(500.0f, vec3(0.0f, 3.0f, -60.0f));
            co_await until_(At::End, 10, how_ + ": down");
        }
        if (at() == At::End) co_await tap(Do::Ok);
        if (at() == At::GoOut) co_await tap(Do::Back);
        co_await until_(At::Town, 60, how_);
    }
    Play toRaid(std::string how_) {
        if (at() == At::Play) co_return;
        co_await toTown(how_);
        co_await tap(Do::GoOut);
        co_await tap(Do::Ok);
        co_await until_(At::GoOut, 30, how_);
        co_await tap(Do::Ok);
        co_await until_(At::Play, 240, how_);
        co_await frames(30);
    }
    Play stops() {
        pad = false;
        co_await until_(At::Menu, 60, "it opens on");
        co_await stop("the main menu without a game");
        check(seek("menu_continue") == nullptr, "there is still no game");
        co_await toTown("a new game");
        riches();
        game()->save();
        co_await stop("the storage");
        co_await tap(Do::Ok);
        co_await stop("a thing in the hand", 2);
        co_await tap(Do::Send);
        co_await stop("after packing");
        co_await turnTo("Trade");
        co_await tap(Do::Ok);
        co_await stop("how many to buy");
        co_await turnTo("Trade");
        co_await tap(Do::Ok);
        key(SDL_SCANCODE_RETURN, true);
        co_await stop("in the frame of a purchase");
        co_await turnTo("Trade");
        co_await tap(Do::Ok);
        key(SDL_SCANCODE_RETURN, true);
        co_await frames(1);
        co_await stop("one frame after it");
        co_await turnTo("Upgrades");
        co_await tap(Do::Ok);
        key(SDL_SCANCODE_RETURN, true);
        co_await frames(1);
        co_await stop("the upgrade table");
        co_await tap(Do::GoOut);
        co_await tap(Do::Ok);
        co_await until_(At::GoOut, 30, "go out");
        co_await stop("the page before a raid");
        co_await tap(Do::GoOut);
        co_await tap(Do::Ok);
        co_await until_(At::GoOut, 30, "go out");
        key(SDL_SCANCODE_RETURN, true);
        co_await stop("in the frame of going out");
        for (int i = 0; i < 3; ++i) { // in the first frames of a raid
            if (at() == At::Play) co_await toTown("home once more");
            co_await tap(Do::GoOut);
            co_await tap(Do::Ok);
            co_await until_(At::GoOut, 30, "go out");
            key(SDL_SCANCODE_RETURN, true);
            co_await frames(1 + i);
            check(at() == At::Arrive || at() == At::Play || at() == At::GoOut, std::string("then it is ") + name(at()));
            co_await stop(std::to_string(1 + i) + " frames after going out", 1 + i);
        }
        co_await toRaid("into a raid");
        co_await stop("a raid");
        co_await tap(Do::Pack);
        co_await tap(Do::Ok);
        co_await stop("the pack open and a thing in the hand");
        if (toCase() >= 0) {
            co_await frames(20);
            co_await tap(Do::Use);
            co_await frames(20);
            co_await stop("a case half open");
            co_await frames(20);
            co_await tap(Do::Use);
            co_await wait([this] { return raid()->searching(); }, 5);
            co_await frames(70);
            co_await stop("a case half searched");
        }
        co_await tap(Do::Parts);
        co_await stop("the parts of a gun");
        co_await tap(Do::Pause);
        co_await stop("the pause page", 2);
        co_await tap(Do::Pause);
        co_await choose("Settings");
        co_await frames(5);
        co_await stop("the settings over it");
        co_await tap(Do::Pause);
        int was = starts;
        co_await choose("Save and quit");
        co_await wait([this, was] { return starts > was; }, 10);
        check(ok, "Save and quit ends it");
        co_await goOnFrom("Save and quit");
        co_await tap(Do::Pause);
        co_await choose("Save and go to the main menu");
        co_await until_(At::Menu, 30, "the main menu out of a raid");
        was = starts;
        co_await choose("Quit");
        co_await wait([this, was] { return starts > was; }, 10);
        check(ok, "Quit ends it");
        co_await until_(At::Menu, 30, "and a new start");
        co_await toRaid("back in the raid");
        raid()->game().hurt(500.0f, vec3(0.0f, 3.0f, -60.0f));
        co_await until_(At::Ending, 5, "going down");
        co_await frames(30);
        co_await stop("the two seconds after going down");
        co_await toRaid("another");
        raid()->game().loot().pack.bag.add(raid()->game().loot().data(), "copper_cable", 3);
        toExit();
        key(SDL_SCANCODE_W, true);
        co_await until_(At::End, 20, "out by the gate");
        co_await stop("the report", 2);
        co_await tap(Do::Back);
        co_await until_(At::Menu, 30, "the main menu");
        co_await choose("menu_new");
        const Json old = Json{disk()->home.save(), disk()->town.save()};
        co_await stop("the question before a new game");
        check(Json({disk()->home.save(), disk()->town.save()}) == old, "asking changed nothing");
        co_await choose("menu_new");
        co_await choose("menu_sure");
        co_await until_(At::Town, 60, "a new game over the old one");
        check(game()->town.raids() == 0 && game()->home.storage.empty(), "which starts from nothing");
        co_await stop("a new game");
        co_await fullDisk();
    }
    std::string said() const { return words(ui().root()); }
    Play fullDisk() {
        co_await toTown("with a full disk");
        riches();
        game()->save();
        block(true);
        co_await turnTo("Trade");
        const i64 money = game()->town.money();
        co_await tap(Do::Ok);
        co_await tap(Do::Ok);
        check(game()->town.money() < money && said().find("Not saved") != std::string::npos, "a purchase that can't be saved is told");
        co_await tap(Do::Back);
        co_await tap(Do::Back);
        co_await frames(5);
        check(at() == At::Town && said().find("saved") != std::string::npos, "leaving says so first");
        for (int i = 0; i < 4 && at() == At::Town; ++i) co_await tap(Do::Back), co_await frames(8);
        check(at() == At::Menu, "and then lets you go");
        block(false);
        co_await toTown("with room again");
        riches();
        game()->save();
        co_await toRaid("a raid with a full disk");
        block(true);
        raid()->game().loot().pack.bag.add(raid()->game().loot().data(), "copper_cable", 3);
        co_await tap(Do::Pause);
        check(said().find("Not saved") != std::string::npos, "the pause page says that it can't be saved");
        co_await choose("Save and go to the main menu");
        co_await frames(5);
        check(at() == At::Pause, "it doesn't leave the raid behind unsaved at once");
        co_await goTo("Go on");
        co_await tap(Do::Ok);
        toExit();
        key(SDL_SCANCODE_W, true);
        co_await until_(At::End, 20, "out by the gate");
        letGo();
        check(said().find("Not saved") != std::string::npos, "and the report says so");
        co_await tap(Do::Ok);
        co_await until_(At::Town, 60, "home with a full disk");
        const Json have = contents();
        co_await tap(Do::Back);
        co_await frames(10);
        check(at() == At::Town, "the main menu is not reached without a word: what came home is nowhere but here");
        check(said().find("saved") != std::string::npos, "it says why");
        block(false);
        if (at() == At::Town) {
            co_await stop("home with a full disk, and then with room");
            check(contents() == have, "and nothing is lost");
        }
        co_await toRaid("one more");
        block(true);
        co_await tap(Do::Pause);
        const int was = starts;
        co_await choose("Save and quit");
        co_await wait([this, was] { return starts > was; }, 5);
        if (!ok) co_await choose("Save and quit"), co_await wait([this, was] { return starts > was; }, 5);
        check(ok, "with a full disk the game can still be left");
        block(false);
    }

    // --- The settings ---
    Play set(std::string what, int right) { // so many steps to the right, or a toggle
        co_await tap(Do::Pause);
        co_await choose("Settings");
        co_await frames(8);
        co_await goTo("settings/" + what);
        if (right == 0) co_await tap(Do::Ok);
        for (int i = 0; i < std::abs(right); ++i) co_await tap(right < 0 ? Do::Left : Do::Right, 2);
        co_await tap(Do::Back);
        co_await frames(8);
        co_await tap(Do::Back);
        co_await frames(8);
    }
    vec2 looked{0.0f};
    Play look(vec2 mouse, vec2 stick) { // how far, in degrees
        Sim& s = *yard()->sim();
        s.setLook(0.0f, 0.0f);
        if (stick != vec2(0.0f)) {
            axis(SDL_GAMEPAD_AXIS_RIGHTX, stick.x), axis(SDL_GAMEPAD_AXIS_RIGHTY, stick.y);
            co_await frames(20);
            axis(SDL_GAMEPAD_AXIS_RIGHTX, 0.0f), axis(SDL_GAMEPAD_AXIS_RIGHTY, 0.0f);
        } else {
            mouseTo(app->input().mousePosition() + mouse);
        }
        co_await frames(4);
        looked = {math::degrees(-yard()->sim()->yaw()), math::degrees(yard()->sim()->pitch())};
    }
    std::string settingsFile() const { return settingsPath(*app); }
    void writeFile(const std::string& path, const std::string& text) { SDL_SaveFile(path.c_str(), text.data(), text.size()); }
    std::string readFile(const std::string& path) {
        size_t n = 0;
        char* data = static_cast<char*>(SDL_LoadFile(path.c_str(), &n));
        std::string out = data ? std::string(data, n) : std::string();
        SDL_free(data);
        return out;
    }
    const ControlSettings& controls() { return yard()->sim()->tuning().controls; }
    static bool near(float a, float b, float by) { return std::abs(a - b) <= by * std::max(std::abs(b), 0.01f); }
    Play settings() {
        pad = false;
        SDL_RemovePath(settingsFile().c_str());
        co_await until_(At::Menu, 60, "it opens on");
        co_await toRaid("into a raid");
        raid()->game().sim().setHealth(100.0f);
        const auto calmly = [this] { raid()->game().sim().setHealth(100.0f); };

        co_await look({100, 0}, {0, 0});
        const float mouse1 = looked.x;
        check(mouse1 > 0.5f, "the mouse turns right to the right");
        co_await look({0, 60}, {0, 0});
        const float down = looked.y;
        check(down < -0.3f, "and down looks down");
        co_await look({0, 0}, {1, 0});
        const float stick1 = looked.x;
        check(stick1 > 1.0f, "the stick turns right");
        co_await look({0, 0}, {0, 0.6f});
        const float stickDown = looked.y;
        check(stickDown < -0.3f, "and down with it looks down");

        const float before = controls().sensitivity;
        co_await set("Look speed", 10);
        co_await look({100, 0}, {0, 0});
        check(near(looked.x / mouse1, controls().sensitivity / before, 0.05f) && controls().sensitivity > before + 0.4f, "Look speed: " + std::to_string(looked.x / mouse1));
        co_await look({0, 0}, {1, 0});
        check(near(looked.x, stick1, 0.05f), "and leaves the stick alone");
        const float stickBefore = controls().stickSpeed;
        co_await set("Stick speed", 8);
        co_await look({0, 0}, {1, 0});
        check(near(looked.x / stick1, controls().stickSpeed / stickBefore, 0.05f), "Stick speed: " + std::to_string(looked.x / stick1));
        co_await set("Inverted look", 0);
        co_await look({0, 60}, {0, 0});
        check(looked.y > 0.3f, "Inverted look: with the mouse");
        co_await look({0, 0}, {0, 0.6f});
        check(looked.y > 0.3f, "and with the stick");
        calmly();
        const float aimBefore = controls().aimSensitivity;
        const auto aimed = [this]() -> Play {
            click(SDL_BUTTON_RIGHT, true);
            co_await frames(40);
            co_await look({100, 0}, {0, 0});
            click(SDL_BUTTON_RIGHT, false);
            co_await frames(20);
        };
        co_await aimed();
        const float aim1 = looked.x;
        co_await set("Aiming speed", 6);
        co_await aimed();
        check(near(looked.x / aim1, controls().aimSensitivity / aimBefore, 0.05f), "Aiming speed: " + std::to_string(looked.x / aim1));
        const float fov = app->scene()->camera.fovY;
        co_await set("Field of view", 5);
        check(app->scene()->camera.fovY > fov + 0.05f, "Field of view");
        co_await set("Volume", -5);
        co_await set("Camera shake", 0);

        // Pressed once
        const Sim& s = *yard()->sim();
        const bool sprintWas = controls().sprintToggle, aimWas = controls().aimToggle, crouchWas = controls().crouchHold;
        if (!sprintWas) co_await set("Press once to sprint", 0);
        if (!aimWas) co_await set("Press once to aim", 0);
        calmly();
        raid()->game().sim().setLook(math::kPi, 0.0f);
        key(SDL_SCANCODE_W, true);
        co_await frames(10);
        key(SDL_SCANCODE_LSHIFT, true);
        co_await frames(3);
        key(SDL_SCANCODE_LSHIFT, false);
        co_await frames(15);
        check(yard()->devices().sprint, "Press once to sprint: it stays on");
        co_await tap(Do::Pause);
        co_await tap(Do::Back);
        co_await frames(10);
        check(!yard()->devices().sprint, "and ends with a page");
        key(SDL_SCANCODE_W, false);
        co_await frames(10);
        click(SDL_BUTTON_RIGHT, true);
        co_await frames(3);
        click(SDL_BUTTON_RIGHT, false);
        co_await frames(30);
        check(s.guns().aimBlend() > 0.9f, "Press once to aim: it stays on");
        co_await tap(Do::Pack);
        co_await tap(Do::Pack);
        co_await frames(30);
        check(s.guns().aimBlend() < 0.1f, "and ends with the pack");
        click(SDL_BUTTON_RIGHT, true);
        co_await frames(20);
        co_await tap(Do::Pause);
        click(SDL_BUTTON_RIGHT, false);
        co_await frames(3);
        co_await tap(Do::Back);
        co_await frames(20);
        check(s.guns().aimBlend() < 0.1f, "let go on the pause page: it stays off");
        click(SDL_BUTTON_RIGHT, true);
        co_await frames(3);
        click(SDL_BUTTON_RIGHT, false);
        co_await frames(20);
        check(s.guns().aimBlend() > 0.9f, "and the next press is one again");
        click(SDL_BUTTON_RIGHT, true);
        co_await frames(3);
        click(SDL_BUTTON_RIGHT, false);
        co_await frames(20);
        for (const bool hold : {false, true}) {
            if (controls().crouchHold != hold) co_await set("Press once to crouch", 0);
            key(SDL_SCANCODE_C, true);
            co_await frames(20);
            check(s.motor().crouched(), "crouch");
            key(SDL_SCANCODE_C, false);
            co_await frames(20);
            check(s.motor().crouched() == !hold, hold ? "Off: letting go stands up" : "Press once to crouch: it stays");
            if (!hold) co_await tap(Do::Pause), co_await tap(Do::Back), co_await frames(10), check(s.motor().crouched(), "over a page too"), key(SDL_SCANCODE_C, true), co_await frames(3), key(SDL_SCANCODE_C, false), co_await frames(20);
        }
        // Aiming and sprinting pressed once, and then down: the next raid begins without them
        click(SDL_BUTTON_RIGHT, true);
        co_await frames(3);
        click(SDL_BUTTON_RIGHT, false);
        co_await toTown("down with the sight up");
        co_await toRaid("the next raid");
        check(yard()->sim()->guns().aimBlend() < 0.1f && !yard()->devices().aim && !yard()->devices().sprint, "the next raid begins with nothing on");
        check(controls().aimToggle && controls().sprintToggle && controls().invertY, "and with the settings");

        // Kept, and a damaged file
        const std::string good = readFile(settingsFile());
        const Tuning mine = yard()->sim()->tuning();
        co_await stop("with settings");
        co_await toRaid("after a new start");
        check(yard()->sim()->tuning().controls.sensitivity == mine.controls.sensitivity && controls().aimToggle && near(yard()->sim()->tuning().camera.fov, mine.camera.fov, 0.01f) && near(controls().volume, mine.controls.volume, 0.01f), "a new start has the settings");
        Json one = Json::parse(good);
        one["Controls"]["Volume"] = "loud";
        Json far = Json::parse(good);
        far["Controls"]["Stick Speed"] = 1.0e9;
        const std::pair<const char*, std::string> bad[] = {{"half of it", good.substr(0, good.size() / 2)}, {"nothing in it", ""}, {"a list", "[1,2]"}, {"one word where a number belongs", one.dump()}, {"a number that is far too large", far.dump()}, {"bytes", std::string("\xff\xfe\x00\x01", 4)}};
        for (const auto& [what, text] : bad) {
            writeFile(settingsFile(), text);
            co_await stop(std::string("settings.json with ") + what);
            co_await toRaid("with that file");
            check(std::isfinite(controls().stickSpeed) && controls().stickSpeed < 2000.0f && controls().volume >= 0.0f && controls().volume <= 1.0f, std::string(what) + ": the numbers are usable");
            if (text == one.dump() || text == far.dump()) check(controls().aimToggle && controls().invertY, std::string(what) + ": the other settings are still yours");
            co_await set("Volume", 1);
            check(!Json::parse(readFile(settingsFile()), nullptr, false).is_discarded(), std::string(what) + ": the next change writes a good file");
        }
    }

    // --- The monkey ---
    int pageFrames = 0, stillFrames = 0;
    At pageWas = At::Nothing;
    double clockWas = 0.0;
    const void* sceneWas = nullptr;
    void always() { // after every frame
        const At a = at();
        if (app->scene() != sceneWas || a != pageWas) pageFrames = stillFrames = 0;
        ++pageFrames;
        const RaidScene* r = raid();
        const double clock = r && raid()->game().raid() ? raid()->game().raid()->seconds() : 0.0;
        if (pageFrames > 1 && r) {
            if (a == At::Pause || a == At::End || a == At::Arrive || a == At::Ending) check(clock == clockWas, std::string("the raid's clock stands still on ") + name(a));
            if (a == At::Play) check((stillFrames = clock > clockWas ? 0 : stillFrames + 1) < 5, "a raid goes on while you play");
        }
        clockWas = clock, pageWas = a, sceneWas = app->scene();
        if (a == At::Ending) check(pageFrames < 180, "the end of a raid ends");
        const bool page_ = !playing() && a != At::Ending;
        if (pageFrames > 1 && a != At::Ending) {
            const bool mouse = playing() && !yard()->partsOpen() && !(raid() && raid()->searching());
            check(app->window().relativeMouse() == mouse, mouse ? std::string(name(a)) + " has the mouse" : std::string("there is a pointer on ") + name(a));
        }
        if (yard()) check((app->timeScale() == 0.0f) == page_, std::string("time ") + (page_ ? "stands still on " : "goes on in ") + name(a));
        if (page_ && a != At::Arrive && pageFrames > 3) check(ui().focused() != nullptr, std::string("something has the focus on ") + name(a));
        if (yard()) {
            const Sim& s = *yard()->sim();
            const vec3 at_ = s.motor().feet();
            check(std::isfinite(at_.x + at_.y + at_.z + s.health() + s.yaw() + s.pitch()), "every number is one");
        }
    }
    int roll(int n) { return static_cast<int>(dice() % static_cast<u64>(n)); }
    float unit() { return static_cast<float>(dice() % 10001) / 10000.0f; }
    void anything() {
        static constexpr SDL_Scancode kKeys[] = {SDL_SCANCODE_W, SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_SPACE, SDL_SCANCODE_LCTRL, SDL_SCANCODE_C, SDL_SCANCODE_LALT, SDL_SCANCODE_R, SDL_SCANCODE_H, SDL_SCANCODE_J, SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3,
                                               SDL_SCANCODE_4, SDL_SCANCODE_5, SDL_SCANCODE_6, SDL_SCANCODE_Q, SDL_SCANCODE_E, SDL_SCANCODE_F, SDL_SCANCODE_G, SDL_SCANCODE_X, SDL_SCANCODE_V, SDL_SCANCODE_T, SDL_SCANCODE_K, SDL_SCANCODE_TAB, SDL_SCANCODE_RETURN, SDL_SCANCODE_RETURN, SDL_SCANCODE_ESCAPE,
                                               SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_PAGEDOWN, SDL_SCANCODE_PAGEUP, SDL_SCANCODE_F1, SDL_SCANCODE_F2, SDL_SCANCODE_F3, SDL_SCANCODE_F4, SDL_SCANCODE_F5, SDL_SCANCODE_F6, SDL_SCANCODE_F8, SDL_SCANCODE_F9, SDL_SCANCODE_F10};
        const int what = roll(1000);
        if (what < 330) {
            const int k = roll(20) == 0 ? 4 + roll(280) : kKeys[roll(static_cast<int>(std::size(kKeys)))];
            key(k, keys.count(k) == 0 || roll(6) == 0); // down again while it is down: as a second keyboard would
        } else if (what < 360) {
            const int k = kKeys[roll(static_cast<int>(std::size(kKeys)))]; // within one frame
            key(k, true), key(k, false);
        } else if (what < 560) {
            const int b = roll(SDL_GAMEPAD_BUTTON_COUNT);
            button(b, buttons.count(b) == 0);
        } else if (what < 680) {
            const int a = roll(SDL_GAMEPAD_AXIS_COUNT);
            const float v = std::array{0.0f, 1.0f, -1.0f, unit(), -unit()}[static_cast<size_t>(roll(5))];
            axis(a, a >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? std::abs(v) : v);
        } else if (what < 800) {
            const vec2 size(static_cast<float>(app->window().width()), static_cast<float>(app->window().height()));
            const auto can = ui().focusableNodes();
            if (!can.empty() && roll(3) > 0) mouseTo(can[static_cast<size_t>(roll(static_cast<int>(can.size())))]->clipRect().center());
            else mouseTo(size * vec2(unit() * 1.2f - 0.1f, unit() * 1.2f - 0.1f));
        } else if (what < 920) {
            const int b = roll(8) == 0 ? 1 + roll(5) : roll(3) == 0 ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
            click(b, clicks.count(b) == 0);
        } else if (what < 940) wheel(static_cast<float>(roll(7) - 3));
        else if (what < 950) letGo();
        else if (what < 956) unplug();
        else if (what < 964) focus(false);
        else if (what < 978) focus(true);
        else if (what < 984) {
            static constexpr int kSizes[][2] = {{320, 180}, {1, 1}, {40, 700}, {1400, 30}, {1280, 720}, {2560, 1440}, {200, 200}, {320, 180}};
            const auto& to = kSizes[roll(static_cast<int>(std::size(kSizes)))];
            SDL_SetWindowSize(app->window().handle(), to[0], to[1]);
            did("the window is %d by %d", to[0], to[1]);
        } else if (what < 987) SDL_MinimizeWindow(app->window().handle()), did("%s", "minimised");
        else if (what < 990) SDL_RestoreWindow(app->window().handle()), did("%s", "restored");
        else if (what < 991) closeWindow();
        else fate();
    }
    void fate() { // what would take a monkey too long
        if (town() && town()->campaign() && at() == At::Town && roll(4) == 0) {
            did("%s", "riches");
            riches();
            game()->save();
        }
        RaidScene* r = raid();
        if (!r || at() != At::Play || !r->game().running()) return;
        RaidGame& g = r->game();
        switch (roll(8)) {
        case 0: did("%s", "down"), g.hurt(500.0f, vec3(0.0f, 3.0f, -60.0f)); break;
        case 1: did("%s", "before the gate"), toExit(); break;
        case 2: case 3: did("%s", "before a case"), toCase(); break;
        case 4: did("%s", "a hit"), g.hurt(20.0f, vec3(0.0f, 3.0f, -60.0f)); break;
        case 5: {
            const auto& exits = g.map().exits;
            const ExitPlace& e = exits[static_cast<size_t>(roll(static_cast<int>(exits.size())))];
            did("at %s", e.name.c_str());
            g.sim().motor().teleport(e.at + vec3(1.0f, 0.3f, 1.0f));
            break;
        }
        case 6: did("%s", "two minutes on"), g.skipAhead(120.0f); break;
        default: {
            const auto& items = g.loot().data().items;
            const ItemDef& d = items[static_cast<size_t>(roll(static_cast<int>(items.size())))];
            did("finds %s", d.id.c_str());
            g.loot().pack.bag.add(g.loot().data(), d.id, 1 + roll(5));
        }
        }
    }
    // All is let go: can every page be left, is nothing stuck, and does the file agree?
    Play calmDown() {
        did("%s", "calming down");
        letGo();
        SDL_RestoreWindow(app->window().handle());
        SDL_SetWindowSize(app->window().handle(), 320, 180);
        focus(true);
        co_await frames(12);
        pad = roll(2) == 0;
        for (int i = 0; i < 12; ++i) {
            const At a = at();
            did("calm, %d", i);
            if (a == At::Arrive) {
                co_await wait([this] { return at() != At::Arrive; }, 200);
                check(ok, "the arrive page ends");
            } else if (a == At::Ending) co_await wait([this] { return at() != At::Ending; }, 5);
            else if (a == At::Start) co_await choose("To the test yard");
            else if (a == At::Menu) break;
            else if (a == At::Play || a == At::Yard) {
                if (yard()->partsOpen() || (raid() && raid()->searching())) co_await tap(Do::Back);
                if (yard()->partsOpen() || (raid() && raid()->searching())) co_await tap(Do::Back); // something was in the hand
                if (!playing()) continue;
                co_await frames(4);
                if (!playing()) continue;
                const PlayerInput& in = yard()->devices();
                check(in.move == vec2(0.0f) && !in.sprint && !in.jumpHeld && !in.fireHeld && !in.crouchHeld && (!in.aim || yard()->sim()->tuning().controls.aimToggle), "nothing is stuck when all is let go");
                if (raid() && raid()->campaign() && roll(2) == 0) {
                    co_await tap(Do::Pause);
                    if (at() == At::Pause) compare("paused", true);
                    if (at() != At::Pause) continue;
                    co_await tap(Do::Back);
                    co_await frames(3);
                    check(at() == At::Play || at() == At::Ending, "back leads out of the pause page");
                    break;
                }
                break;
            } else {
                if (game() && !dynamic_cast<YardScene*>(app->scene())) compare(name(a), false);
                if (game() && a == At::End) compare(name(a), false);
                const UiNode* was = ui().focused();
                co_await tap(a == At::End || a == At::TownReport ? Do::Ok : a == At::YardPause || a == At::Pause ? Do::Back : roll(3) == 0 ? Do::Ok : Do::Back);
                co_await frames(6);
                (void)was;
                if (at() == At::Town && i > 6) break;
            }
        }
        did("%s", "and calm");
        check(at() == At::Menu || at() == At::Town || at() == At::Play || at() == At::Yard || at() == At::GoOut || at() == At::Ending || at() == At::Arrive, std::string("every page can be left, not ") + name(at()));
        if (at() == At::Menu) {
            page("the main menu, calm");
            co_await choose(seek("menu_continue") ? "menu_continue" : roll(8) == 0 ? "menu_tests" : "menu_new");
            co_await frames(10);
        } else if (at() == At::Town && roll(2) == 0) {
            co_await tap(Do::GoOut);
            co_await tap(Do::Ok);
            co_await frames(10);
            if (at() == At::GoOut) co_await choose("out_go");
        }
    }
    Play apes() {
        co_await until_(At::Menu, 60, "it opens on");
        const double end = app->timing().timeSeconds + how.seconds;
        int rounds = 0;
        while (app->timing().timeSeconds < end) {
            const int long_ = 60 + roll(500), busy = 1 + roll(5);
            for (int i = 0; i < long_; ++i) {
                for (int k = roll(busy + 1); k > 0; --k) anything();
                co_await frames(1);
                if (i % 40 == 39 && roll(3) == 0) letGo();
            }
            co_await calmDown();
            if (++rounds % 10 == 0) SD_INFO("hunt: {} rounds, frame {}, {} starts, {} checks, now {}", rounds, frame, starts, checks, name(at()));
        }
    }
};

HuntTest::HuntTest(HuntOptions o) : m(std::make_unique<Impl>(std::move(o))) {}
HuntTest::~HuntTest() = default;

void HuntTest::onAttach(Application& app) {
    m->app = &app;
    std::snprintf(g_seed, sizeof(g_seed), "--hunt %s", m->how.what.c_str());
    for (const int s : {SIGSEGV, SIGABRT, SIGFPE, SIGILL}) std::signal(s, crashed);
    app.saves().remove(Campaign::kSlot);
    char* end = nullptr;
    const u64 seed = std::strtoull(m->how.what.c_str(), &end, 10);
    if (m->how.what == "pad") m->script = m->round(true);
    else if (m->how.what == "keys") m->script = m->round(false);
    else if (m->how.what == "mouse") m->script = m->mouseRound();
    else if (m->how.what == "stops") m->script = m->stops();
    else if (m->how.what == "settings") m->script = m->settings();
    else if (end && *end == 0 && end != m->how.what.c_str()) {
        m->monkey = true;
        m->dice.seed(seed);
        m->script = m->apes();
    } else throw std::runtime_error("--hunt: '" + m->how.what + "' is not pad, keys, mouse, stops, settings or a number");
    m->now = m->script->h;
}

void HuntTest::onFrame(float) {
    ++m->frame;
    if (m->through) return;
    if (m->monkey) m->always();
    if (m->step()) return;
    m->through = true;
    m->app->quit();
}

bool HuntTest::again() {
    if (m->through) return false;
    if (++m->starts; !m->monkey && (m->how.what == "pad" || m->how.what == "keys")) return false; // Quit was the last thing to try
    m->over();
    m->app->setScene(std::make_unique<YardScene>(Options{.gadgets = true, .seed = 1}));
    return true;
}

int HuntTest::finish() {
    if (m->monkey) SD_INFO("hunt: {} frames, {} starts, {} checks", m->frame, m->starts, m->checks);
    for (const auto& [what, n] : m->wrong) SD_ERROR("hunt: {} times: {}", n, what);
    SD_INFO("hunt: {}", m->failures ? "FAILED" : "all passed");
    std::fflush(stdout);
    return m->failures ? 1 : 0;
}

} // namespace wl
