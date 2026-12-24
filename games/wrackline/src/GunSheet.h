#pragma once
// The parts of a gun, as a panel beside what you own: a large picture of the gun, a place for each part under it with a
// line to where it sits, and below those the parts you have for the place you look at. The old part is seen coming off
// and the new one going on. The storage (StorageScreen.h) and the pack in a raid (PackScreen.h) each have one, and so has
// the yard, where there is nothing to own (PartsPage). It asks what is on the guns every frame and keeps nothing itself.
#include "GunArt.h"
#include "Tuning.h"

namespace sd {
class Scene;
}

namespace wl {

struct Bar;
struct LootData;

// A gun whose parts can be looked at. `key` is for whoever shows the sheet: which of their guns it is.
struct SheetGun {
    int key = 0, gun = kHalyard, level = 1;
    std::vector<std::string> mods;
    std::string fixed; // why nothing on it can be changed now; empty: it can
    friend bool operator==(const SheetGun&, const SheetGun&) = default;
};

struct GunSheetActions {
    std::function<std::vector<SheetGun>()> guns;
    std::function<int(const std::string& part)> count; // how many you have; -1: there is no end of them
    std::function<FitAnswer(int key, GunSlot slot, const std::string& id, std::string* why)> fit; // "": the standard part
    std::function<void()> close;
    std::function<void()> given; // what was in the hand has been let go on the sheet
    std::string where = "with you"; // "No other sight with you"
    bool takesTime = false;         // some seconds of standing still, else at once
};

class GunSheet {
public:
    // `data` must outlive it. No renderer, as in the tests: no pictures.
    void build(UiNode& parent, const LootData& data, Renderer* renderer, std::shared_ptr<GunArt> art, GunSheetActions actions);
    void setCatalog(GunModCatalog catalog); // else it reads gun_mods.json
    UiNode& panel() const;                  // to place it; the picture takes what height the rest leaves

    void show(int key);
    void hide();
    bool visible() const;
    int key() const; // of the gun it shows, or -1
    void look(GunSlot slot);
    void choose(const std::string& part); // puts it on, as if its tile was pressed

    // --- With a part in the hand ---
    void hold(const std::string& part);              // every frame, "" for none: lights the place it goes to
    bool takes(const std::string& part) const;       // whether the gun it shows has a place for it
    bool owns(const UiNode* node) const;             // it is the panel or something in it
    bool offRight(const UiNode* node);               // a right click there: takes that part off. False: not one of its places
    bool offFocused();                               // the same with the key

    void say(const std::string& text, bool mistake);
    // Every frame while it is there. share: 0..1 of the change that is going on, 1 when there is none.
    void update(const PartChange& change, float share, float dt);

private:
    struct Impl;
    std::shared_ptr<Impl> m;
};

// The sheet as a page of its own over the game, with every part there is: for the yard, where nothing is owned.
class PartsPage {
public:
    void build(Scene& scene, std::shared_ptr<GunArt> art, GunSheetActions actions);
    void show(int gun);
    void hide();
    bool visible() const { return m_sheet.visible(); }
    GunSheet& sheet() { return m_sheet; }
    void update(const PartChange& change, float share, float dt);

private:
    UiContext* m_ui = nullptr;
    UiNode* m_page = nullptr;
    GunSheet m_sheet;
};

// The bar over the game while a part is changed and no page is open.
class PartBar {
public:
    void build(UiContext& ui);
    // share: 1 hides it. It is also heard here when the part is on.
    void update(const PartChange& change, const GunLoadout& loadout, float share, bool hidden);

private:
    UiNode* m_box = nullptr;
    UiLabel* m_text = nullptr;
    Bar* m_fill = nullptr;
    struct { int gun = -1; GunSlot slot = GunSlot::Barrel; std::string id; } m_was;
};

} // namespace wl
