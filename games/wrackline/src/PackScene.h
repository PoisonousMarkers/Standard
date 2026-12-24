#pragma once
// The yard's scene with a pack: its page on its key, the use key for what lies about, and what you can't do with
// your hands full. For the yard with loot (LootScene.h) and for a raid (RaidScene.h), which step the loot.
#include "PackCues.h"
#include "PackScreen.h"
#include "PadUse.h"
#include "YardScene.h"

namespace wl {

class PackScene : public YardScene {
public:
    explicit PackScene(Options o) : YardScene(o) {}
    bool wantsMouse() const override { return YardScene::wantsMouse() && !m_screen.visible(); }

protected:
    void buildPack(Loot& loot); // it must outlive the scene's last frame
    bool keysTaken() const override { return m_screen.visible(); } // G drops a stack there
    bool partsShown() const override { return m_screen.visible() && const_cast<PackScreen&>(m_screen).parts() && const_cast<PackScreen&>(m_screen).parts()->visible(); }
    bool handsFull() const override { return m_screen.visible(); }
    void dressPose(PlayerPose& p, float alpha) override { if (m_loot) p.search = searchView(*m_loot, m_screen.openCase(), alpha); }
    void read();      // once a frame: what the pack changes about the devices
    bool tapOpens() const; // a tap of X is enough for the case ahead
    void busyHands(); // before each step: what you can't do with the pack open or a hand on a case
    void openParts() override; // of the gun in your hands, in the pack
    void openPack(int caseIndex);
    void closePack(); // and back to the game
    void lootEvents();         // after a step of the loot: sounds, and a case that is open
    void updatePack(float dt); // every frame
    void lootHud(bool other = false); // other: the use key does something else here

    Loot* m_loot = nullptr;
    PackScreen m_screen;
    LootHud m_lootHud;
    PackCues m_cues;

    u64 m_readFrame = ~u64(0);
    bool m_use = false, m_useHeld = false, m_useWas = false; // the use key, or X on the pad
    bool m_packWas = false;                                  // Tab or View was down
    bool m_padUsed = false;                                  // this hold of X was a use, not a reload
    bool m_padWait = false;                                  // X was down when the pack closed: it has to come up first
    PadUse m_padUse;
    bool m_stagedUse = false;
};

} // namespace wl
