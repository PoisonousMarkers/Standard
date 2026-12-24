#pragma once
// High Staithe on the screen, between raids: trading, contracts, workshops, and building with drawings.
// The rules are in Town; this shows them and passes on what you choose. Mouse, keyboard and gamepad each do
// everything alone.
#include "Town.h"
#include "TradePage.h"
#include <functional>
#include <memory>

namespace wl {

class HomeScreen {
public:
    struct Actions {
        std::function<void()> goOut;   // to the next raid; the screen stays open until close()
        std::function<void()> closed;  // the player left it, and it is shut already
        std::function<void()> changed; // after anything that alters the town, so the scene can save
        std::string leave = "Close";    // the button for the mouse that does the same as Esc
        // With a place behind the pages (StaitheView.h): they leave the left of the picture free for it, and Esc only
        // shuts them, which this hears. The button `leave` still leaves.
        std::function<void()> back = {};
        std::function<std::string(const std::string& id)> nameOf = {}; // of who asks for a contract; without it nobody is named
        TradeGear gear = {}; // for the traders' page: what things can do, beside what you carry
    };
    // A page that somebody else fills, such as the storage. `parent` is a column as large as the page.
    // Q, W, LT and RT change the page and are not for `update`; it is asked before G and View (the way to
    // "Go out"), so it can use those itself with Input::consumePress. Esc asks its nodes' onBack first.
    struct Page {
        std::string name;
        std::function<void(UiNode& parent)> build;
        std::function<void(bool shown)> show;
        std::function<void(Input&, float)> update;
        bool last = false; // after the pages of this screen
        std::function<bool()> ownBack; // Esc is the page's own at the moment, and it says so itself
    };
    void addPage(Page page); // before build; these come first among the tabs, unless they are to be last

    // `town` must outlive the screen.
    void build(Scene& scene, Town& town, Actions actions);

    void open(const std::string& page = {}); // by name, such as "Trade"; empty or unknown: the first
    void close();                            // does not run `closed`
    bool visible() const;
    const std::string& page() const;
    bool has(const std::string& page) const;
    bool goingOut() const; // "Go out" is chosen, and by the player
    float free() const;    // the share of the picture, from the left, that the pages don't cover; 1 when they are shut
    // What the page is about: the trader whose goods it shows, or the workshop, by its id; "": nothing in particular.
    std::string about() const;
    const TradePage& trade() const;
    void turnTo(const std::string& id); // on the page that is open: this trader, or this workshop

    void update(Input& input, float dt); // each frame, after the UI had its turn
    void say(const std::string& text);   // a line that stays a few seconds

    // Of a thing: who still asks for it, and what the traders pay, a line each.
    std::string wantedFor(const std::string& item) const;
    std::vector<std::string> worthOf(const std::string& item) const;

    // What happened in the town since the last call. The screen takes it out of Town::news to show it.
    std::vector<TownNews> takeNews();

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
