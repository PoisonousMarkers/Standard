#pragma once
// Trading over a counter. Their goods stand on the left, yours on the right, each with a price on it, and between them is
// a table: what you want and what you give for it are put there, piece by piece, and changed hands in one go.
// The rules are in Town (Counter, Exchange); this shows them.
#include "Compare.h"
#include "Home.h"
#include "ItemCard.h"
#include "Town.h"
#include <functional>
#include <memory>

namespace sd {
class Input;
}

namespace wl {

// What the card of a thing needs to say more than the town knows. All of it may be left out.
struct TradeGear {
    const Tuning* tuning = nullptr;    // the numbers of guns
    const GunLevels* levels = nullptr;
    const Home* home = nullptr;        // what you have with you, to hold things against
};

class TradePage {
public:
    struct Host {
        std::function<void(const std::string&)> say;                    // a line that stays a few seconds
        std::function<void()> acted;                                    // the town has changed
        std::function<std::string(const std::string&)> wantedFor;       // who still asks for a thing, a line each
        std::function<void(UiNode*)> focus;                             // once the layout knows where it is
    };
    void build(UiContext& ui, UiNode& body, Town& town, const TradeGear& gear, Host host);
    void show(bool shown);
    void refresh();                                     // each frame while it is shown
    void update(Input& input, float dt, bool ready);    // its keys; not `ready`: they do nothing
    UiNode* start();                                    // where the focus begins
    std::string hints(bool pad) const;

    std::string trader() const;                         // by id
    void turnTo(const std::string& trader);
    const Counter& counter() const;                     // what lies on the table
    std::string ours() const;                           // the thing of yours that the card shows; "" when it is none of yours

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
