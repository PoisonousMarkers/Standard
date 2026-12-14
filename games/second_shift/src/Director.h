#pragma once
// The director: between visits it reads what the player did and rewrites the house to
// unsettle that player in particular, without ever making the shift impossible.
//
//   telemetry + current plan
//        |
//   planner: Claude (Messages API, structured output) or the offline rules
//        |  a list of Edits in a small fixed vocabulary, each with a reason
//   validate each edit: known op, real rooms / spots / props, text limits, and the
//        house's invariants (front door open, Lamp and oil can reachable, a way out after
//        the Lamp); refused edits are logged with the reason
//        |
//   bots: play the whole shift headless on the result (see Bot.h); if they fail, edits
//        are dropped until they pass, and the player only ever gets a finishable house
//        |
//   the next visit's plan + a Revision log (what changed, why, what was refused)
//
// The planner never touches the world directly, only Plans, so a bad answer can at worst
// be ignored.
#include "Bot.h"
#include "Telemetry.h"
#include <functional>

namespace shift {

// One change. Which fields matter depends on `op` (see opHelp()).
struct Edit {
    std::string op;
    std::string target; // a door (edge id), prop id or note id
    std::string room, spot;
    std::string text;   // a prop kind (add_prop), a look line, the keeper's facing
    std::vector<std::string> lines;
    std::string color;  // "#RRGGBB"
    float value = 0.0f; // intensity (set_mood) or yaw degrees (move_prop / add_prop)
    float flicker = 0.0f;
    std::string facing;
    std::string phase = "arrival"; // or "after_lamp": happens behind the player once the Lamp is fed
    std::string why;
};

void toJson(const Edit& e, Json& out);
bool fromJson(const Json& in, Edit& out);
std::string describe(const Edit& e);

// The vocabulary, as the planner is told it.
const std::vector<std::string>& opNames();
std::string opHelp();

// Applies one edit to `plan` if it is allowed and keeps the house's invariants. On refusal
// returns false with the reason and leaves `plan` unchanged.
bool applyEdit(Plan& plan, const Edit& e, std::string& reason);
// The invariants alone ("" if they hold).
std::string checkInvariants(const Plan& plan);

struct Revision {
    int fromVisit = 1, toVisit = 2;
    std::string planner;         // "claude (<model>)" or "rules"
    std::string plannerNote;     // why Claude was not used, or its error
    std::string intent;          // the planner's one-line plan for this player
    std::vector<Edit> proposed;
    std::vector<std::pair<Edit, std::string>> refused; // with the reason
    std::vector<Edit> applied;
    std::vector<std::string> botLog;
    int botRuns = 0;
    bool botOk = false;
    Plan plan;                   // the next visit's house
    float seconds = 0.0f;        // wall time spent
};
void toJson(const Revision& r, Json& out);
std::string describe(const Revision& r);

struct DirectorOptions {
    bool useClaude = true;     // needs ANTHROPIC_API_KEY (or ANTHROPIC_AUTH_TOKEN) and curl
    std::string model;         // "" = SHIFT_MODEL or claude-opus-5-5
    std::string apiUrl;        // "" = SHIFT_API_URL or https://api.anthropic.com/v1/messages
    std::string workDir;       // where request / response files go (a temp folder)
    std::function<void(const std::string&)> progress; // status lines for the interlude screen
};

// history: every visit's telemetry so far (the last one is the visit just played).
// previous: earlier revisions (so the planner can escalate rather than repeat).
Revision revise(const Plan& current, const std::vector<Telemetry>& history, const std::vector<Revision>& previous,
                const DirectorOptions& options);

// The offline planner on its own (also the fallback when Claude is unavailable).
std::vector<Edit> rulePlan(const Plan& current, const std::vector<Telemetry>& history, std::string& intent);

// The Claude planner on its own. False with `error` set if it could not get an answer.
bool claudePlan(const Plan& current, const std::vector<Telemetry>& history, const std::vector<Revision>& previous,
                const DirectorOptions& options, std::vector<Edit>& edits, std::string& intent, std::string& error,
                std::string* modelUsed = nullptr);

// The prompt pieces, exposed for logging and tests.
std::string directorSystemPrompt();
std::string directorUserPrompt(const Plan& current, const std::vector<Telemetry>& history, const std::vector<Revision>& previous);
Json editSchema();

} // namespace shift
