#pragma once
// The map on the screen: the printed sheet unfolded in your hands (Chart.h), and on it what is so now: the water and
// where it will be in five minutes, you, the ways out, your lost pack and your own marks. Beside it an instrument with
// the tide, which can be turned ahead, and the ways out under it on the same scale of time. In a raid the game goes on
// behind it. In High Staithe it is there to plan with, and knows as much as your Radio room.
#include "Chart.h"

namespace sd {
class Input;
class Renderer;
class Scene;
}

namespace wl {

struct ChartState {
    bool raid = false;               // you are in one; else the page is for planning
    std::string head, line;          // "17:02 left"; "Slack water, the sea is at its lowest"
    vec2 you{0.0f};                  // x, z. Not in a raid: where one starts
    float yaw = 0.0f;                // radians, as of a body: 0 is to the north, more is to the left
    double seconds = 0.0, length = 1500.0; // of the raid
    double slackFrom = 0.0, floodFrom = 0.0;
    const RaidTide* tide = nullptr;  // none: a ground without a sea
    bool times = true;               // you know when things happen
    struct Security {
        bool archive = false, relay = false;
    };
    std::optional<Security> security;
    std::string untimed;             // else: why not
    struct Way {
        std::string name, status;
        ExitKind kind = ExitKind::Gate;
        vec2 at{0.0f};
        double from = 0.0, to = kNever; // seconds of the raid
        bool open = false, now = false, used = false; // now: on its way, or here
    };
    std::vector<Way> ways;
    struct Site {
        std::string name;
        float height = 0.0f;
    };
    std::vector<Site> sites;         // in the order of their numbers on the sheet
    std::optional<vec2> pack;
    struct Machine {
        std::string name;
        vec2 at{0.0f};
        bool heard = false;          // about there: you hear it
    };
    std::vector<Machine> machines;   // those you know about
    struct News {                    // what happens now or soon
        std::string name, line;
        std::optional<vec2> at;      // where it is, or will be
        std::vector<vec2> way;       // where it goes along
        bool on = false;
    };
    std::vector<News> news;
};

class ChartPage {
public:
    // closed: called when the player puts it away. changed: a mark was made or rubbed out.
    void build(Scene& scene, ChartNotes& notes, std::function<void()> closed, std::function<void()> changed);
    void prepare(std::shared_ptr<const ChartSheet> sheet, Renderer& renderer); // its pictures come in meanwhile
    void show(std::shared_ptr<const ChartSheet> sheet); // without them, for tests
    bool ready() const;              // there is a sheet
    void open(bool atOnce = false);  // atOnce: unfolded already
    void close();
    bool visible() const;
    void update(Input& input, const ChartState& s, float dt); // every frame while it is open

    // For pictures and tests.
    ChartView& view();
    const std::shared_ptr<const ChartSheet>& sheet() const;
    void preview(std::optional<double> seconds); // the water at another time
    std::optional<double> previewed() const;
    void point(vec2 pixel);          // as if the mouse were there
    UiRect timeline() const;         // where the tide's scale is, pixels

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
