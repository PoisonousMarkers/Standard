#pragma once
// Pictures of things as they are: taken from the model you find lying on the ground, a gun with the parts that are on
// it. Models are read in the background and one picture is taken each frame, so a full storage never holds the
// game up; until a picture is there, or where a thing has no model, the drawn one of assets/ui/items is shown.
#include "GunArt.h"
#include "Pack.h"

namespace wl {

struct ShotPart {
    MeshRef mesh;
    Material material;
    mat4 at{1.0f};
};

class ItemShots {
public:
    explicit ItemShots(Renderer& r);
    // Cut to its outline, so its shape is that of the thing. Null: not yet, or there is no model.
    TextureRef of(const std::string& item, const std::vector<std::string>& mods = {});
    void frame() { m_left = kEachFrame; } // once a frame

    enum class Read { Coming, There, None };
    Read read(const std::string& item, const std::vector<std::string>& mods, std::vector<ShotPart>& out);
    // One to be turned: always the same size, from `yaw` radians beside where the others are taken. `high`: see ItemTurner.
    TextureRef hold(const std::string& item, const std::vector<ShotPart>& parts, float yaw, u32 size, float& high) const;

private:
    Image take(const std::string& item, const std::vector<ShotPart>& parts, float yaw, u32 size, bool cut) const; // cut: to its outline
    static constexpr int kEachFrame = 1;
    struct Kept {
        TextureRef image;
        bool done = false;
    };
    ModelRef model(const std::string& file);
    Renderer* m_r;
    std::shared_ptr<GunArt> m_guns;
    GunModCatalog m_catalog;
    std::map<std::string, Kept> m_kept;       // by item and what is on it
    std::map<std::string, ModelRef> m_models; // by file
    int m_left = kEachFrame;
};

// One thing in the hand: it swings round when it is taken up, and turns when you turn it.
class ItemTurner {
public:
    void show(ItemShots* shots, const std::string& item, const std::vector<std::string>& mods);
    void turn(float radians) { m_goal += radians; }
    void update(float dt); // each frame while it is seen
    const TextureRef& picture() const { return m_picture; } // square, on nothing; null: no model, or not yet
    float high() const { return m_high; }                    // the share of its height that has something in it

private:
    ItemShots* m_shots = nullptr;
    std::string m_item;
    std::vector<std::string> m_mods;
    std::vector<ShotPart> m_parts;
    bool m_there = false, m_sharp = false;
    float m_yaw = 0.0f, m_goal = 0.0f, m_taken = 0.0f, m_high = 1.0f, m_wait = 0.0f;
    TextureRef m_picture;
};

} // namespace wl
