#pragma once
// The gun bench on the screen: a gun's slots, what each part gains and costs, and all of the gun's
// numbers. Away from the bench the same page offers only what can be changed there.
#include "Sim.h"

namespace wl {

struct GunBenchActions {
    std::function<Sim::FitAnswer(int gun, GunSlot slot, const std::string& id, std::string* why)> fit;
    std::function<void()> close; // the scene hides it and lets the game go on
    std::function<bool(int gun, const std::string& part)> has; // "": the gun itself. Empty: every gun and part there is.
};

class GunBench {
public:
    void build(Scene& scene, GunBenchActions actions);
    // Reads the loadout again after every change, so it must outlive the screen.
    void show(const GunLoadout& loadout, int gun, bool atBench);
    void refresh(const std::string& message, bool mistake); // a number file was read again: shows it, if the page is open
    void hide();
    bool visible() const;
    void update(); // keyboard and pad focus
    // The bar over the game while a part is changed away from the bench. share: 0..1, 1 hides it.
    void progress(const PartChange& change, const GunLoadout& loadout, float share);

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

} // namespace wl
