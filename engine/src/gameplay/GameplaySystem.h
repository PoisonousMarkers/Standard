#pragma once
// Runs authored gameplay inside a Scene: clicks on Interactables and NPCs, Triggers,
// Areas, LightFlicker, action lists and sequences. The game supplies the parts only it
// knows about (how a line of dialogue or a look appears, what a Hook does, where the
// player is) through GameplayHost.
//
//   class MyScene : public Scene, public GameplayHost {
//       GameplaySystem m_play{*this};
//       void onEnter() override { m_play.begin(world(), tweens(), m_data); }
//       void update(float dt) override { m_play.update(dt, playerFeet()); }
//       void onClick(Entity hit) { m_play.interact(hit); }
//       // GameplayHost:
//       void look(const std::string& text) override { ... }
//       void say(const NpcDef& npc, const DialogueNode& node, std::function<void()> done) override { ... }
//       ...
//   };
#include "core/Tween.h"
#include "gameplay/Action.h"
#include "gameplay/GameData.h"
#include "gameplay/GameState.h"
#include "gameplay/GameplayComponents.h"
#include "scene/World.h"
#include <functional>
#include <string>

namespace sd {

struct EnvTarget {           // what an Area asks for; the game applies it
    vec3 ambient{0.0f};
    vec3 fogColor{0.0f};
    float fogStart = 0.0f;
    float fogEnd = 0.0f;
    float music = 1.0f;
};

class GameplayHost {
public:
    virtual ~GameplayHost() = default;

    // Show a description line.
    virtual void look(const std::string& text) = 0;
    // Play dialogue lines for `npc`. `node.id` names the voice files. Call `done` when the
    // player has read the last line (the system then runs node.actions).
    virtual void say(const NpcDef& npc, const DialogueNode& node, std::function<void()> done) = 0;
    virtual void sound(const std::string& id, float volume, float pitch) = 0;
    // A Hook action. Return false if the hook is unknown (logged as a warning).
    virtual bool hook(const std::string& name, const Action& action) = 0;
    // Called when the player's area changes (nullptr = outside every area).
    virtual void areaChanged(const Area* area, const EnvTarget& target) { (void)area; (void)target; }
    // Empty hands used on an Interactable with no matching rule and no look text.
    virtual void nothingHappens() {}
    // A Give found the inventory full.
    virtual void inventoryFull(const std::string& item) { (void)item; }
};

class GameplaySystem {
public:
    explicit GameplaySystem(GameplayHost& host) : m_host(host) {}
    ~GameplaySystem();
    GameplaySystem(const GameplaySystem&) = delete;
    GameplaySystem& operator=(const GameplaySystem&) = delete;

    // Attach to a scene's world and tweens. `data` must outlive the system.
    void begin(World& world, Tweens& tweens, const GameData& data);
    void end();

    GameState& state() { return m_state; }
    const GameState& state() const { return m_state; }
    const GameData& data() const { return *m_data; }

    // Per frame: triggers, areas, light flicker. `playerFeet` in world space.
    void update(float dt, vec3 playerFeet);

    // The player clicked `hit` (an entity with Interactable or NpcSpawn, or a child of one)
    // with the currently selected item. Returns false if nothing there is clickable.
    bool interact(Entity hit);
    // The entity under the cursor that interact() would accept (itself or its nearest
    // ancestor), or kNullEntity. For hover prompts.
    Entity clickable(Entity hit) const;
    std::string prompt(Entity clickable) const;

    void talk(const std::string& npcId);          // as if the npc was clicked with empty hands
    void run(const ActionList& actions);          // schedule a list now
    bool playSequence(const std::string& id);     // false if unknown
    bool busy() const;                            // a dialogue is playing

    // The node talk() would pick right now (for the editor's dialogue preview).
    const DialogueNode* pickTalkNode(const NpcDef& npc) const;
    // When no show rule matches, this is a temporary node holding the npc's fallback line
    // (id = fallbackId); it stays valid until the next pickShowNode call. nullptr if the
    // npc has no fallback either.
    const DialogueNode* pickShowNode(const NpcDef& npc, const std::string& item) const;

    Entity findEntity(const std::string& name) const; // Name component, or Interactable id

private:
    void runAction(const Action& a);
    void playNode(const NpcDef& npc, const DialogueNode& node);
    void say(const NpcDef& npc, const DialogueNode& node, ActionList then);
    bool exhausted(const NpcDef& npc, const DialogueNode& node) const;

    GameplayHost& m_host;
    World* m_world = nullptr;
    Tweens* m_tweens = nullptr;
    const GameData* m_data = nullptr;
    GameState m_state;
    std::vector<TweenId> m_scheduled;
    const Area* m_area = nullptr;
    Entity m_areaEntity = kNullEntity;
    bool m_talking = false;
    float m_time = 0.0f;
    mutable DialogueNode m_fallbackNode; // what pickShowNode returns for NpcDef::fallback
    u64 m_session = 0;   // bumped by begin() / end(): callbacks from an older session do nothing
    u64 m_sayId = 0;     // the latest GameplayHost::say; only its `done` ends busy()
    int m_depth = 0;     // nested PlaySequence guard
};

// The system that last called begin() and hasn't ended or been destroyed since, or
// nullptr. For editor tools (live flags, dialogue preview) that need the running game's.
GameplaySystem* activeGameplay();

} // namespace sd
