#pragma once
// The page for the parts of a gun: a large picture of it, its slots, and for the slot you look at the
// parts that go there, each with what it is good and bad for. The old part is seen coming off and
// the new one going on. Away from the bench the game goes on behind it.
#include "Sim.h"

namespace wl {

struct GunBenchActions {
    std::function<Sim::FitAnswer(int gun, GunSlot slot, const std::string& id, std::string* why)> fit;
    std::function<void()> close; // the scene hides it and lets the game go on
    std::function<bool(int gun, const std::string& part)> has; // "": the gun itself. Empty: every gun and part there is.
};

class GunBench {
public:
    void build(Scene& scene, GunBenchActions actions, std::shared_ptr<const GunArt> art);
    // Reads the loadout again after every change, so it must outlive the page.
    void show(const GunLoadout& loadout, int gun, bool atBench);
    void refresh(const std::string& message, bool mistake); // a number file was read again: shows it, if the page is open
    void choose(const GunMod& mod); // as if its card was clicked
    void hide();
    bool visible() const;
    bool atBench() const; // as show() was told
    // Every frame. share: 0..1 of the change away from the bench, 1 when there is none.
    void update(const PartChange& change, float share, float dt);
    // The bar over the game while a part is changed with the page closed. share: 1 hides it.
    void progress(const PartChange& change, const GunLoadout& loadout, float share);

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
