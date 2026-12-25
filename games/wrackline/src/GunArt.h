#pragma once
// The guns taken apart, for parts that can be swapped: each gun's model is cut into its body, the
// piece that moves with a shot and one standard part for every slot (assets/data/gun_pieces.json),
// and every gun mod has a model of its own (assets/models/gun-parts/<id>.glb). Also how a part
// moves while it is swapped, and pictures of guns and parts for the screen.
#include "GunMods.h"
#include <Standard.h>
#include <map>

namespace wl {

// --- Taking a gun apart (no GPU) ---

struct GunPlace {
    vec3 at{0.0f};              // the slot, in the gun file's space: where the origin of a part goes
    std::vector<AABB> standard; // a connected piece whose middle lies in one of these is the standard part
    std::map<std::string, std::string> models; // of a family of parts that has a model of its own for this gun: what follows the @ in its file's name
};
using GunPlaces = std::array<std::array<GunPlace, kSlotCount>, kWeaponCount>;
// The model of a part on a gun: "halyard_barrel_long_1@longshore". gun -1: lying about, on none.
std::string partModel(const GunPlaces& places, int gun, const GunMod& mod);
bool parseGunPlaces(GunPlaces& out, const std::string& text, std::string* error = nullptr);

inline constexpr size_t kGunBody = kSlotCount, kGunAction = kSlotCount + 1, kGunCuts = kSlotCount + 2; // after the slots
using GunCuts = std::array<MeshData, kGunCuts>;
// Which of kGunCuts each triangle of a gun belongs to. action: the bone of the bolt or slide.
std::vector<size_t> cutGun(const MeshData& gun, const std::array<GunPlace, kSlotCount>& places, int action, int magazine = -1);
// The same for one mesh of a gun's file, which it gives at rest. A file whose meshes are called after the slots, and "bolt"
// or "slide", comes in pieces already ("foretip" is the end of the body, which goes with a short barrel); one that
// is a single mesh is cut by the boxes. magazine: its bone, for a gun
// without places; -1: only the places count.
std::vector<size_t> cutMesh(const ModelData& gun, size_t part, const std::array<GunPlace, kSlotCount>& places, MeshData& whole, int magazine = -1);
// A model part as it stands in its file, without bones.
MeshData atRest(const ModelData& model, size_t part);

// --- How a part comes off and the next one goes on ---

struct PartSwap {
    bool fresh = false; // the new part, else the old one
    float out = 0.0f;   // 0 seated .. 1 pulled clear of its slot
    float away = 0.0f;  // 0 at the gun .. 1 in the pouch, out of sight
    float hand = 0.0f;  // how much the free hand is at the part, not on the gun
};
PartSwap partSwap(float share); // 0..1 of the time it takes; 1: done
vec3 partSlides(GunSlot slot);  // metres it moves to come clear of the gun, in the gun's space

// --- Meshes ---

struct GunPiece {
    MeshRef mesh;
    Material material;
    bool tip = false; // of the body, round the standard barrel: a shorter one leaves it nothing to sit on
};
using GunPieces = std::vector<GunPiece>;

struct GunArt {
    GunPlaces places;
    std::array<std::array<GunPieces, kGunCuts>, kWeaponCount> guns; // in the gun file's space

    // What is drawn in a slot, and where in the gun file's space. A mod without a model shows the standard part.
    // The model of a mod is read the first time somebody asks for it: only what is seen takes memory.
    const GunPieces& part(int gun, GunSlot slot, const GunMod* mod);
    mat4 at(int gun, GunSlot slot, const GunMod* mod);
    const GunPieces* loose(const GunMod& mod); // lying about; null: it has no model
    // The body without what a shorter barrel takes away.
    static bool keepsTip(int gun, const GunMod* barrel) { return !barrel || barrel->muzzle[static_cast<size_t>(gun)] > -0.05f; }
    bool load(int gun, const ModelRef& model); // cuts it up; false: there is no such file
    // For a menu, so that it never stands still: these read in the background, and what is needed before it is there is waited for.
    bool soon(int gun); // true: the gun is there
    bool soon(int gun, const GunMod& mod);
    void need(int gun);                        // the same from its file, unless it is there: for a menu, which has no guns loaded

    Renderer* renderer = nullptr;   // null: nothing can be read later
    std::map<std::string, GunPieces> models; // of parts, by partModel(); empty pieces: there is no such file. The origin is the slot

private:
    std::map<std::string, ModelRef> m_coming; // by file
    const GunPieces& model(const std::string& name);
};
// A gun without a model has the pieces of the one it is like.
std::shared_ptr<GunArt> loadGunArt(Renderer& r, const std::array<ModelRef, kWeaponCount>& guns);
std::shared_ptr<GunArt> emptyGunArt(Renderer& r); // only the places; every gun is read when it is needed

// A gun or a part from the front and a little above, muzzle to the left, on nothing.
class GunPictures {
public:
    void build(Renderer& r, std::shared_ptr<GunArt> art) { m_r = &r, m_art = std::move(art); }
    // Metres before the standard muzzle, for its longest barrel, and below the place of the magazine, for the longest one.
    void leaveRoom(int gun, float ahead, float below) { m_ahead[static_cast<size_t>(gun)] = ahead, m_below[static_cast<size_t>(gun)] = below; }
    bool ready() const { return m_r && m_art; }
    // The whole gun; `without` leaves a slot empty. All pictures of one gun lie on top of each other.
    TextureRef gun(const GunLoadout& loadout, int gun, std::optional<GunSlot> without = {});
    TextureRef onGun(int gun, GunSlot slot, const GunMod* mod); // that part alone, where it sits in gun()
    vec2 moved(int gun, GunSlot slot, float out) const;         // what `out` of PartSwap is in gun(), in shares of the picture
    vec2 where(int gun, GunSlot slot, const GunMod* mod);       // the middle of that part in gun(), in shares of the picture from its middle
    bool has(int gun, GunSlot slot, const GunMod* mod) const; // whether that one was taken before
    TextureRef part(int gun, GunSlot slot, const GunMod* mod);  // filling the picture; kept
    static constexpr float kBand = 0.42f; // of a gun picture's height that has anything in it, about the middle

private:
    struct Shot { const GunPieces* pieces; mat4 at; };
    Camera camera(int gun) const;
    std::array<float, kWeaponCount> m_ahead{}, m_below{};
    TextureRef take(const std::vector<Shot>& shots, const Camera& camera, u32 size, float light = 1.0f);
    Renderer* m_r = nullptr;
    std::shared_ptr<GunArt> m_art;
    std::string keyOf(int gun, GunSlot slot, const GunMod* mod) const;
    std::map<std::string, TextureRef> m_kept;
};

} // namespace wl
