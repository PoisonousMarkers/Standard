#pragma once
// The yard's scene with a pack: its page on its key, the use key for what lies about, and what you can't do with
// your hands full. For the yard with loot (LootScene.h) and for a raid (RaidScene.h), which step the loot.
#include "HudWords.h"
#include "PackCues.h"
#include "PackScreen.h"
#include "PadUse.h"
#include "TownData.h"
#include "YardScene.h"

namespace wl {

class PackScene : public YardScene {
public:
    explicit PackScene(Options o) : YardScene(o) {}
    bool wantsMouse() const override { return YardScene::wantsMouse() && !covered(); }

protected:
    void buildPack(Loot& loot); // it must outlive the scene's last frame
    bool keysTaken() const override { return covered(); } // G drops a stack there
    bool partsShown() const override { return m_screen.visible() && const_cast<PackScreen&>(m_screen).parts() && const_cast<PackScreen&>(m_screen).parts()->visible(); }
    bool handsFull() const override { return covered(); }
    virtual bool covered() const { return m_screen.visible(); } // the pack, or what else you hold in front of you
    virtual void uncover() {}                                   // puts that away, for the pack
    virtual bool viewHolds() const { return false; }            // View held is for something else: only a tap is the pack
    void dressPose(PlayerPose& p, float alpha) override { if (m_loot) p.search = searchView(*m_loot, m_screen.openCase(), alpha); }
    void read();      // once a frame: what the pack changes about the devices
    bool tapOpens() const; // a tap of X is enough for the case ahead
    void busyHands(); // before each step: what you can't do with the pack open or a hand on a case
    void openParts() override; // of the gun in your hands, in the pack
    void openPack(int caseIndex);
    void closePack(); // and back to the game
    void handsBack(); // the second half of that
    void lootEvents();         // after a step of the loot: sounds, and a case that is open
    void reportFinds();        // include moves since the last step, then show the total once the pack closes
    void updatePack(float dt); // every frame
    void fillHud(HudState& s) override; // the weight, and what lies ahead
    bool useTaken() const override { return m_loot && m_loot->target().type != Loot::Target::Type::None; }
    virtual const TownData& prices(); // what things are worth

    Loot* m_loot = nullptr;
    PackScreen m_screen;
    PackCues m_cues;

    u64 m_readFrame = ~u64(0);
    bool m_use = false, m_useHeld = false, m_useWas = false; // the use key, or X on the pad
    static constexpr float kViewHold = 0.30f;               // s
    float m_viewHeld = 0.0f;                                 // so long already
    bool m_packWas = false;                                  // Tab or View was down
    bool m_padUsed = false;                                  // this hold of X was a use, not a reload
    bool m_padWait = false;                                  // X was down when the pack closed: it has to come up first
    PadUse m_padUse;
    bool m_stagedUse = false;
    std::vector<Stack> m_came; // since the pack was opened: the display says it once the page is closed
    std::unique_ptr<TownData> m_prices;
};

} // namespace wl
