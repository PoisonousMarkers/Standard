#pragma once
// The model viewer: an AppLayer (like the editor) that shows one model at a time in the
// engine's renderer, with a model list, a clip player and view options around it.
#include "Looks.h"
#include "ModelFiles.h"
#include <Standard.h>
#include <mutex>
#include <string>
#include <vector>

struct ImGuiContext;

namespace viewer {

struct Options {
    std::string folder; // empty: the last one, else the first project found
    std::string model;  // part of a path; the first match opens
    std::string clip;
    float time = -1.0f; // >= 0: hold the clip at this many seconds
    Look look = Look::Painted;
    Season season = Season::Spring;
    float hour = 10.0f;
    bool bones = false;
    bool remember = true; // read and write the last folder and model
    bool selfTest = false;
};

class Viewer : public sd::AppLayer {
public:
    explicit Viewer(Options options) : m_opt(std::move(options)) {}

    void onAttach(sd::Application& app) override;
    void onDetach() override;
    bool onEvent(SDL_Event& event) override;
    void onFrame(float dt) override;
    bool onRender(sd::Renderer& renderer, float alpha) override;

    bool failed() const { return m_failed; } // the self-test

private:
    // Models
    void openFolder(const std::string& folder, const std::string& select = {});
    void openDropped(const std::string& path); // a folder, or a model file
    void select(int index);
    void selectNext(int step);                 // through the filtered list
    void followReload();
    void clearModel();
    void showModel(const sd::ModelRef& model);
    bool listed(const ModelFile& file) const;  // passes the search box and the Animated filter
    void placeScenery();                       // ground height, scale figure
    void frameModel();
    void savePrefs() const;

    // Playback
    sd::Animator* animator();
    void playClip(const std::string& name);
    void togglePlay();
    void setLoop(bool loop);
    void scrub(float seconds);  // pauses there
    void stepFrame(int frames); // pauses
    void stepClip(int step);    // the next / previous clip
    void updatePlayback(float dt);

    // Interface (ViewerPanels.cpp)
    void handleKeys();
    void drawModelList(float width, float height);
    void drawView(float x, float width, float height);
    void drawPlayer(float x, float y, float width, float height);
    void drawDetails(float x, float width, float height);
    void drawBones(float x, float y, float width, float height);
    void askForFolder();

    sd::Camera camera() const;
    void drawGrid(sd::Renderer& renderer) const;
    void runSelfTest();

    Options m_opt;
    bool m_failed = false;
    sd::Application* m_app = nullptr;
    ImGuiContext* m_imgui = nullptr;
    float m_scale = 1.0f; // of the interface: the display's content scale
    std::string m_prefsPath;

    std::vector<Project> m_projects;
    std::string m_folder;
    std::vector<ModelFile> m_files;
    int m_selected = -1;
    std::string m_search;
    bool m_animatedOnly = false;
    bool m_scrollToSelected = false;
    std::mutex m_pickedMutex; // the folder dialog may answer on another thread
    std::string m_picked;

    sd::ModelRef m_model;   // on screen
    sd::u32 m_revision = 0; // of m_model, to notice a hot reload
    std::string m_problem;  // why the selected model isn't shown
    sd::Entity m_entity = sd::kNullEntity;
    sd::Entity m_ground = sd::kNullEntity;
    sd::Entity m_person = sd::kNullEntity;

    bool m_playing = true;
    bool m_loop = true;
    float m_speed = 1.0f;
    float m_blend = 0.25f; // seconds of cross-fade between clips, as the game does
    bool m_scrubbing = false, m_resumeAfterScrub = false;

    // Orbit camera
    sd::vec3 m_target{0.0f};
    float m_distance = 3.0f, m_yaw = 0.6f, m_pitch = -0.25f;
    float m_modelRadius = 1.0f;
    sd::ivec2 m_viewSize{64, 64};

    bool m_turntable = false, m_showGround = true, m_showGrid = false, m_showBones = false, m_showPerson = false;
    int m_shading = 0;
    int m_frame = 0;
};

} // namespace viewer
