#pragma once
// The pack on the screen: 20 slots, the dry pouch, and the case you have open. The game goes on behind it.
// Mouse (drag, click, right click), arrow keys with Enter, and a gamepad all work.
#include "FieldMaking.h"
#include "GunSheet.h"
#include "Loot.h"
#include <functional>
#include <memory>

namespace wl {

class PackScreen {
public:
    // `loot` must outlive the screen. `closed` runs when the player closes it.
    void build(Scene& scene, Loot& loot, std::function<void()> closed);

    // The parts of the guns you carry can be changed here. Without this, as in the yard, they can't.
    struct Parts {
        Renderer* renderer = nullptr;
        std::shared_ptr<GunArt> art;
        std::function<FitAnswer(int gun, GunSlot slot, const std::string& id, std::string* why)> fit; // it takes its time
        std::function<const PartChange&()> change;
        std::function<float()> share; // of that time, 0 to 1
    };
    void useParts(Parts parts); // after build
    bool hasParts() const;
    void openParts(int gun);    // the page with the parts of that gun, which has to be in one of the two places. What closes one closes both
    GunSheet* parts();          // null without useParts

    // Making something out of the pack, in a raid (FieldMaking.h): a row under what you wear. Without this there is none.
    struct Making {
        const FieldMaking* state = nullptr;                                   // null: nothing can be made
        std::function<bool(const std::string& item, std::string* why)> start; // it takes its time
        std::function<void()> stop;
        std::function<std::string()> said;                                    // what there is to say about it since the last call
    };
    void useMaking(Making making); // after build

    void open(int caseIndex = -1); // -1: only what you carry
    void close();                  // puts back what was in the hand; does not run `closed`
    bool visible() const;
    int openCase() const;          // or -1
    // Says whether the window has just been left (Alt+Tab): the mouse button that comes up then
    // is nobody letting go, so what is held goes back.
    void setLeft(std::function<bool()> left);

    // What the body makes of the weight, for the line under the slots.
    struct Load {
        float total = 0.0f;  // kg, guns included
        float speed = 1.0f;  // PlayerMotor::loadFactor
    };
    // Every frame while the game runs: keys, the held stack, and what the slots show.
    // Closes the case's side when you have walked away from it.
    void update(Input& input, const Load& load, float dt);

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

// The three small things on the screen while playing: what the use key would do, how far a case is
// open, and the weight ("21 of 45 kg").
struct LootHudState {
    std::string prompt;     // empty: none
    float progress = 0.0f;  // 0..1 of opening a case; 0: not opening
    float kg = 0.0f, mostKg = 45.0f;
    bool visible = true;
};
class LootHud {
public:
    void build(Scene& scene);
    void update(const LootHudState& s);

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
