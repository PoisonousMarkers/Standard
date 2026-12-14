#pragma once
// World streaming showcase (SD_SANDBOX_SCENE=stream, or key 9 from the showcase).
//
// At start a 6 x 6 grid of 32 m cells (terrain tiles, rocks, crates, lamps, stones)
// is generated as one scene, split into cell files with the grid splitter
// (streaming/SceneSplitter.h) in a temp folder, and streamed around the camera by a
// WorldStreamer: cell files are read and parsed on job workers, crate models load
// asynchronously, entities are created within a per-frame budget.
//
// The camera flies a tour over the level (T toggles it; WASD + mouse fly by hand,
// Shift faster). F2 draws the cell bounds (green loaded, yellow loading, grey
// unloaded). K kicks the crates near the camera: fly away and back and they stay
// where they landed (changed cells are kept as snapshots). F5 quicksaves, F9 loads.
// The HUD shows cells, entities, pending jobs, upload budget use and frame times.
#include <Standard.h>
#include <array>
#include <functional>
#include <memory>
#include <string>

namespace sd::sandbox {

class StreamScene : public Scene {
public:
    void onEnter() override;
    void onExit() override;
    void update(float dt) override;
    void render(Renderer& renderer, float alpha) override;
    void renderOverlay(Renderer& renderer) override;
    void onSave(SaveData& data) override;
    void onLoad(const SaveData& data) override;

    // Key 1 switches to the scene this makes (the showcase lives in main.cpp).
    std::function<std::unique_ptr<Scene>()> makeShowcase;

    static constexpr int kGrid = 6;
    static constexpr float kCellSize = 32.0f;

private:
    // Writes the level's cell files and manifest; returns the manifest path ("" on failure).
    std::string generateLevel();
    void kickCrates();

    std::unique_ptr<WorldStreamer> m_streamer;
    u32 m_source = 0;
    FreeCameraController m_fly;
    bool m_tour = true;
    float m_tourTime = 0.0f;
    float m_tourSpeed = 1.0f;
    float m_worstStreamMs = 0.0f; // WorldStreamer::update, since the scene started
    float m_worstUploadMs = 0.0f;
    float m_worstInstantiateMs = 0.0f;
    float m_worstUnloadMs = 0.0f;
    bool m_showBounds = false;
    std::array<float, 240> m_frameMs{};
    size_t m_frameIndex = 0;
    std::string m_status;
    float m_statusTime = 0.0f;
};

} // namespace sd::sandbox
