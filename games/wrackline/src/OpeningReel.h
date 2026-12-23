#pragma once
// Films how the player opens and searches things, the same every time: cases from the front, from the side and
// from behind, wrecks, a bag, and breaking off half way. The real rules run; only the hands on the keys are a script.
//   wrackline --reel <folder> --openings [--side] [--every N] [--part N] [--old] [--size W H]
//   --side  from beside the player, else through the game's own camera; without the page, which would lie over it
#include "GunParts.h"
#include "Loot.h"
#include "PlayerModel.h"
#include "ReelScene.h"

namespace wl {

class OpeningReel : public Scene {
public:
    OpeningReel(std::string folder, const ReelScene::Options& o) : m_folder(std::move(folder)), m_how(o) {}
    void onEnter() override;
    void fixedUpdate(float dt) override;
    void render(Renderer& renderer, float alpha) override;
    void renderOverlay(Renderer& renderer) override;

private:
    void begin(size_t part);
    void build(const struct ContainerKind* kind, const Spot& where); // out of plain boxes; null: takes it away
    struct Board {
        Entity entity = kNullEntity;
        int part = -1;
        mat4 rest{1.0f};
    };
    std::vector<Board> m_boards;
    const struct ContainerKind* m_kind = nullptr;
    mat4 m_root{1.0f};

    std::string m_folder;
    ReelScene::Options m_how;
    Tuning m_tuning;
    Art m_art, m_bare; // bare: for a loot that draws nothing
    LootData m_data;
    std::unique_ptr<Sim> m_sim;
    std::unique_ptr<Loot> m_loot;
    PlayerModel m_player;
    GunParts m_parts;
    PlayerInput m_input;
    size_t m_part = 0;
    int m_step = 0, m_settle = 0, m_frames = 0, m_pictures = 0;
    int m_case = 0, m_looking = -1; // the one it is about; whose page would be open
    vec3 m_eye{0.0f}, m_look{0.0f}; // of --side
    bool m_done = false;
};

} // namespace wl
