#pragma once
// Game UI demo for the sandbox (SD_SANDBOX_SCENE=ui, or key 0 from the showcase):
// a main menu (Play, Settings, Quit), a settings screen (volume sliders on the audio
// buses, fullscreen toggle, resolution dropdown, controls list), an in-game HUD
// (health bar, minimap placeholder, objective), a dialogue box with choices and an
// inventory grid with tooltips. Everything works with the mouse, the keyboard
// (arrows, Enter, Esc) and a gamepad (d-pad / stick, A, B).
#include <Standard.h>
#include <functional>
#include <memory>

namespace sd::sandbox {

class UiScene : public Scene {
public:
    void onEnter() override;
    void fixedUpdate(float dt) override;
    void update(float dt) override;

    // Key 1 switches to the scene this makes (the showcase lives in main.cpp).
    std::function<std::unique_ptr<Scene>()> makeShowcase;

private:
    enum class Screen { Menu, Settings, Game };
    void buildMenu();
    void buildSettings();
    void buildHud();
    void buildInventory();
    void showScreen(Screen s);
    void startDialogue();
    void dialogueStep(int choice);
    void setHealth(float h);
    void toggleInventory();

    Screen m_screen = Screen::Menu;
    UiNode* m_menu = nullptr;
    UiNode* m_settings = nullptr;
    UiNode* m_hud = nullptr;
    UiNode* m_inventory = nullptr;
    UiDialogueBox* m_dialogue = nullptr;
    UiProgressBar* m_health = nullptr;
    UiLabel* m_healthText = nullptr;
    UiLabel* m_objective = nullptr;
    UiLabel* m_status = nullptr;
    UiNode* m_minimapDot = nullptr;
    int m_dialogueLine = 0;
    float m_healthValue = 0.8f;
    float m_time = 0.0f;
    std::vector<Entity> m_spinners;
    MeshRef m_cube;
};

} // namespace sd::sandbox
