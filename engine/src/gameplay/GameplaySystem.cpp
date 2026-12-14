#include "gameplay/GameplaySystem.h"
#include "core/Log.h"
#include "gameplay/GameplayComponents.h"
#include <algorithm>
#include <cmath>

namespace sd {

namespace {

// Runtime mark on a Trigger entity: the player was inside (and `when` held) last update.
// Not reflected, so it never reaches a scene file.
struct TriggerArmed {};

const int kMaxSequenceDepth = 32;

std::string onceFlag(const NpcDef& npc, const DialogueNode& node) { return "_once." + npc.id + "." + node.id; }
std::string cycleFlag(const NpcDef& npc, const DialogueNode& node) { return "_cycle." + npc.id + "." + node.id; }

// Is `point` (world space) inside the box of `size` centred on a world matrix?
bool insideBox(const mat4& world, const vec3& size, const vec3& point) {
    float det = glm::determinant(world);
    if (!std::isfinite(det) || std::abs(det) < 1e-12f) return false; // squashed flat: nothing fits
    vec3 local = vec3(glm::inverse(world) * vec4(point, 1.0f));
    vec3 half = glm::abs(size) * 0.5f;
    return std::abs(local.x) <= half.x && std::abs(local.y) <= half.y && std::abs(local.z) <= half.z;
}

float boxVolume(const mat4& world, const vec3& size) {
    vec3 scale(glm::length(vec3(world[0])), glm::length(vec3(world[1])), glm::length(vec3(world[2])));
    vec3 s = glm::abs(size) * scale;
    return s.x * s.y * s.z;
}

// Smooth, repeatable, in [-1, 1]: three sines that never line up.
float flickerNoise(float x) {
    const float tau = 6.28318530718f;
    return (std::sin(tau * x) + 0.5f * std::sin(tau * x * 2.31f + 1.7f) + 0.25f * std::sin(tau * x * 4.73f + 0.3f)) / 1.75f;
}

bool ruleMatches(const UseRule& rule, const std::string& item, const GameState& state) {
    bool itemOk;
    if (rule.items.empty()) {
        itemOk = item.empty();
    } else if (item.empty()) {
        itemOk = false;
    } else {
        itemOk = std::find(rule.items.begin(), rule.items.end(), item) != rule.items.end() ||
                 std::find(rule.items.begin(), rule.items.end(), "*") != rule.items.end();
    }
    return itemOk && rule.when.eval(state);
}

GameplaySystem* g_active = nullptr;

} // namespace

GameplaySystem* activeGameplay() { return g_active; }

GameplaySystem::~GameplaySystem() {
    if (g_active == this) g_active = nullptr;
}

void GameplaySystem::begin(World& world, Tweens& tweens, const GameData& data) {
    if (m_world) end();
    m_world = &world;
    m_tweens = &tweens;
    m_data = &data;
    ++m_session;
    m_talking = false;
    m_time = 0.0f;
    m_depth = 0;
    m_area = nullptr;
    m_areaEntity = kNullEntity;
    world.registry().clear<TriggerArmed>();
    g_active = this;
}

void GameplaySystem::end() {
    if (g_active == this) g_active = nullptr;
    if (m_tweens)
        for (TweenId id : m_scheduled) m_tweens->cancel(id);
    m_scheduled.clear();
    ++m_session;
    m_world = nullptr;
    m_tweens = nullptr;
    m_data = nullptr;
    m_area = nullptr;
    m_areaEntity = kNullEntity;
    m_talking = false;
    m_depth = 0;
}

bool GameplaySystem::busy() const { return m_talking; }

// --- Per frame ----------------------------------------------------------------------

void GameplaySystem::update(float dt, vec3 playerFeet) {
    if (!m_world) return;
    World& world = *m_world;
    entt::registry& reg = world.registry();
    m_time += dt;

    // Light flicker.
    for (auto [e, flicker, light] : reg.view<LightFlicker, PointLightComponent>().each()) {
        float n = flickerNoise(m_time * flicker.hz + flicker.phase);
        light.intensity = std::max(0.0f, flicker.base * (1.0f + flicker.flicker * n));
    }

    // Triggers. Actions can do anything (hooks included), so they run after the loop.
    std::vector<ActionList> fired;
    for (auto [e, trigger] : reg.view<Trigger>().each()) {
        if (world.pendingDestroy(e)) continue;
        bool armed = trigger.enabled && insideBox(world.worldMatrix(e), trigger.size, playerFeet) && trigger.when.eval(m_state);
        bool was = reg.all_of<TriggerArmed>(e);
        if (armed == was) continue;
        if (!armed) {
            reg.remove<TriggerArmed>(e);
            continue;
        }
        reg.emplace<TriggerArmed>(e);
        if (trigger.once) trigger.enabled = false;
        fired.push_back(trigger.actions);
    }
    for (const ActionList& actions : fired) {
        if (!m_world) return; // an action ended the system
        run(actions);
    }
    if (!m_world) return;

    // Areas: the smallest box around the player.
    Entity best = kNullEntity;
    float bestVolume = 0.0f;
    for (auto [e, area] : reg.view<Area>().each()) {
        if (world.pendingDestroy(e)) continue;
        mat4 m = world.worldMatrix(e);
        if (!insideBox(m, area.size, playerFeet)) continue;
        float volume = boxVolume(m, area.size);
        // Equal boxes: the lower id, so the choice doesn't depend on storage order.
        if (best == kNullEntity || volume < bestVolume || (volume == bestVolume && e < best)) {
            best = e;
            bestVolume = volume;
        }
    }
    m_area = best != kNullEntity ? reg.try_get<Area>(best) : nullptr; // storage can move: refreshed every frame
    if (best != m_areaEntity) {
        m_areaEntity = best;
        EnvTarget target;
        if (m_area) {
            target.ambient = m_area->ambient;
            target.fogColor = m_area->fogColor;
            target.fogStart = m_area->fogStart;
            target.fogEnd = m_area->fogEnd;
            target.music = m_area->music;
        }
        m_host.areaChanged(m_area, target);
    }
}

// --- Clicking -----------------------------------------------------------------------

Entity GameplaySystem::clickable(Entity hit) const {
    if (!m_world) return kNullEntity;
    const entt::registry& reg = m_world->registry();
    // The depth limit only matters for a broken hierarchy (World::setParent refuses cycles).
    for (int depth = 0; depth < 256 && hit != kNullEntity && m_world->valid(hit); ++depth) {
        if (!m_world->pendingDestroy(hit)) {
            if (const Interactable* it = reg.try_get<Interactable>(hit); it && it->enabled) return hit;
            if (reg.all_of<NpcSpawn>(hit)) return hit;
        }
        hit = m_world->parent(hit);
    }
    return kNullEntity;
}

std::string GameplaySystem::prompt(Entity clickable) const {
    if (!m_world || !m_world->valid(clickable)) return {};
    const entt::registry& reg = m_world->registry();
    if (const Interactable* it = reg.try_get<Interactable>(clickable); it && it->enabled) return it->prompt;
    if (const NpcSpawn* spawn = reg.try_get<NpcSpawn>(clickable)) {
        if (const NpcDef* npc = m_data->findNpc(spawn->npc)) return npc->name;
    }
    return {};
}

bool GameplaySystem::interact(Entity hit) {
    Entity target = clickable(hit);
    if (target == kNullEntity) return false;
    entt::registry& reg = m_world->registry();
    const std::string item = m_state.selectedItem();

    if (const Interactable* it = reg.try_get<Interactable>(target); it && it->enabled) {
        for (const UseRule& rule : it->rules) {
            if (!ruleMatches(rule, item, m_state)) continue;
            ActionList actions = rule.actions; // the actions may change the component
            run(actions);
            return true;
        }
        if (item.empty() && !it->look.empty()) {
            std::string look = it->look;
            m_host.look(look);
        } else {
            m_host.nothingHappens();
        }
        return true;
    }

    const NpcSpawn& spawn = reg.get<NpcSpawn>(target);
    const NpcDef* npc = m_data->findNpc(spawn.npc);
    if (!npc) {
        SD_WARN("Gameplay: NpcSpawn names an unknown npc '{}'", spawn.npc);
        m_host.nothingHappens();
        return true;
    }
    if (item.empty()) {
        talk(npc->id);
    } else if (const DialogueNode* node = pickShowNode(*npc, item)) {
        playNode(*npc, *node);
    } else {
        m_host.nothingHappens();
    }
    return true;
}

// --- Dialogue -----------------------------------------------------------------------

bool GameplaySystem::exhausted(const NpcDef& npc, const DialogueNode& node) const {
    return node.mode == NodeMode::Once && m_state.get(onceFlag(npc, node)) != 0;
}

const DialogueNode* GameplaySystem::pickTalkNode(const NpcDef& npc) const {
    for (const DialogueNode& node : npc.talk)
        if (!exhausted(npc, node) && node.when.eval(m_state)) return &node;
    return nullptr;
}

const DialogueNode* GameplaySystem::pickShowNode(const NpcDef& npc, const std::string& item) const {
    if (item.empty()) return nullptr;
    for (const ShowRule& rule : npc.show) {
        if (!rule.items.empty() && std::find(rule.items.begin(), rule.items.end(), item) == rule.items.end()) continue;
        if (exhausted(npc, rule.node) || !rule.node.when.eval(m_state)) continue;
        return &rule.node;
    }
    if (npc.fallback.empty()) return nullptr;
    m_fallbackNode = DialogueNode{};
    m_fallbackNode.id = npc.fallbackId;
    m_fallbackNode.lines = {npc.fallback};
    return &m_fallbackNode;
}

void GameplaySystem::talk(const std::string& npcId) {
    if (!m_data) return;
    const NpcDef* npc = m_data->findNpc(npcId);
    if (!npc) {
        SD_WARN("Gameplay: unknown npc '{}'", npcId);
        return;
    }
    if (const DialogueNode* node = pickTalkNode(*npc)) playNode(*npc, *node);
    else m_host.nothingHappens();
}

void GameplaySystem::playNode(const NpcDef& npc, const DialogueNode& node) {
    DialogueNode play = node; // the host gets its own copy: `node` may be edited or freed meanwhile
    if (node.mode == NodeMode::Once && !node.id.empty()) {
        m_state.set(onceFlag(npc, node), 1);
    } else if (node.mode == NodeMode::Cycle && !node.lines.empty()) {
        // One line per visit. The index lives in a flag so a save game restores it.
        const int count = static_cast<int>(node.lines.size());
        int index = m_state.get(cycleFlag(npc, node)) % count;
        if (index < 0) index += count;
        m_state.set(cycleFlag(npc, node), (index + 1) % count);
        play.lines = {node.lines[static_cast<size_t>(index)]};
        play.voiceOffset = index;
    }
    ActionList then = std::move(play.actions);
    play.actions = then;
    say(npc, play, std::move(then));
}

void GameplaySystem::say(const NpcDef& npc, const DialogueNode& node, ActionList then) {
    if (node.lines.empty()) { // nothing to read: straight to the actions
        run(then);
        return;
    }
    m_talking = true;
    const u64 session = m_session;
    const u64 id = ++m_sayId;
    m_host.say(npc, node, [this, session, id, then = std::move(then)] {
        if (session != m_session) return; // the scene this belonged to is gone
        if (id == m_sayId) m_talking = false;
        run(then);
    });
}

// --- Actions ------------------------------------------------------------------------

Entity GameplaySystem::findEntity(const std::string& name) const {
    if (!m_world || name.empty()) return kNullEntity;
    if (Entity e = m_world->findByName(name); e != kNullEntity) return e;
    for (auto [e, it] : m_world->registry().view<Interactable>().each())
        if (it.id == name) return e;
    return kNullEntity;
}

bool GameplaySystem::playSequence(const std::string& id) {
    if (!m_data) return false;
    const Sequence* sequence = m_data->findSequence(id);
    if (!sequence) return false;
    ActionList actions = sequence->actions;
    run(actions);
    return true;
}

void GameplaySystem::run(const ActionList& actions) {
    if (!m_world || !m_tweens) {
        SD_WARN("Gameplay: run() called outside begin() / end()");
        return;
    }
    // Forget timers that have fired, so the list doesn't grow for the whole scene.
    std::erase_if(m_scheduled, [this](TweenId id) { return !m_tweens->active(id); });

    // Later entries first: an immediate action below may end the system or cancel things,
    // and a list is one timeline, so everything is on the clock before anything runs.
    const u64 session = m_session;
    for (const Action& a : actions) {
        if (a.at <= 0.0f) continue;
        m_scheduled.push_back(m_tweens->after(a.at, [this, session, a] {
            if (session == m_session) runAction(a);
        }));
    }
    for (const Action& a : actions) {
        if (a.at > 0.0f) continue;
        if (session != m_session) return;
        runAction(a);
    }
}

void GameplaySystem::runAction(const Action& a) {
    if (!m_world || !m_tweens || !m_data) return;
    World* world = m_world;

    auto entity = [&]() -> Entity {
        Entity e = findEntity(a.target);
        if (e == kNullEntity) SD_WARN("Gameplay: {} names an unknown entity '{}'", actionTypeName(a.type), a.target);
        return e;
    };
    // Tweens look the entity up every frame: component storage moves, entities die.
    auto tween = [&](std::function<void(float)> apply) {
        if (a.duration <= 0.0f) {
            apply(1.0f);
            return;
        }
        m_scheduled.push_back(m_tweens->custom(a.duration, std::move(apply)));
    };

    switch (a.type) {
    case ActionType::SetFlag:
        m_state.set(a.target, a.value);
        break;
    case ActionType::AddFlag:
        m_state.add(a.target, a.value);
        break;
    case ActionType::Give:
        if (!m_state.give(a.target)) m_host.inventoryFull(a.target);
        break;
    case ActionType::Take:
        m_state.take(a.target);
        break;
    case ActionType::Swap:
        m_state.swap(a.target, a.text);
        break;

    case ActionType::Look:
        m_host.look(a.text);
        break;
    case ActionType::Say: {
        const NpcDef* npc = m_data->findNpc(a.target);
        if (!npc) {
            SD_WARN("Gameplay: Say names an unknown npc '{}'", a.target);
            break;
        }
        DialogueNode node;
        node.id = !a.text.empty() ? a.text : a.target + "_say";
        node.lines = a.lines;
        say(*npc, node, {});
        break;
    }
    case ActionType::Talk:
        talk(a.target);
        break;
    case ActionType::Sound:
        m_host.sound(a.target, a.amount, a.value == 0 ? 1.0f : static_cast<float>(a.value) / 100.0f);
        break;

    case ActionType::Show:
    case ActionType::Hide: {
        Entity e = entity();
        if (e == kNullEntity) break;
        const bool visible = a.type == ActionType::Show;
        // The entity and everything under it, so a named group can be shown as one.
        std::vector<Entity> stack{e};
        while (!stack.empty()) {
            Entity cur = stack.back();
            stack.pop_back();
            if (auto* mr = world->tryGet<MeshRenderer>(cur)) mr->visible = visible;
            if (auto* model = world->tryGet<ModelRenderer>(cur)) model->visible = visible;
            for (Entity child : world->children(cur)) stack.push_back(child);
        }
        break;
    }
    case ActionType::Enable:
    case ActionType::Disable: {
        Entity e = entity();
        if (e == kNullEntity) break;
        const bool on = a.type == ActionType::Enable;
        if (auto* it = world->tryGet<Interactable>(e)) it->enabled = on;
        if (auto* trigger = world->tryGet<Trigger>(e)) trigger->enabled = on;
        if (auto* light = world->tryGet<PointLightComponent>(e)) light->enabled = on;
        break;
    }
    case ActionType::Move: {
        Entity e = entity();
        if (e == kNullEntity) break;
        const vec3 from = world->get<Transform>(e).position, to = a.vec;
        if (a.duration <= 0.0f) {
            Transform t = world->get<Transform>(e);
            t.position = to;
            world->setTransformImmediate(e, t); // a teleport: no smear between fixed steps
            break;
        }
        tween([world, e, from, to](float t) {
            if (!world->valid(e)) return;
            if (auto* tr = world->tryGet<Transform>(e)) tr->position = glm::mix(from, to, t);
        });
        break;
    }
    case ActionType::Rotate: {
        Entity e = entity();
        if (e == kNullEntity) break;
        const quat from = world->get<Transform>(e).rotation, to = quat(glm::radians(a.vec));
        if (a.duration <= 0.0f) {
            Transform t = world->get<Transform>(e);
            t.rotation = to;
            world->setTransformImmediate(e, t);
            break;
        }
        tween([world, e, from, to](float t) {
            if (!world->valid(e)) return;
            if (auto* tr = world->tryGet<Transform>(e)) tr->rotation = glm::slerp(from, to, t);
        });
        break;
    }
    case ActionType::TweenLight: {
        Entity e = entity();
        if (e == kNullEntity) break;
        const auto* light = world->tryGet<PointLightComponent>(e);
        if (!light) {
            SD_WARN("Gameplay: TweenLight: '{}' has no PointLight", a.target);
            break;
        }
        // A flickering light's intensity is rewritten every frame from LightFlicker::base,
        // so that is the value to animate.
        const auto* flicker = world->tryGet<LightFlicker>(e);
        const float fromIntensity = flicker ? flicker->base : light->intensity, toIntensity = a.amount;
        const vec3 fromColor = light->color, toColor = vec3(a.color);
        const bool withColor = a.color.a > 0.0f;
        tween([world, e, fromIntensity, toIntensity, fromColor, toColor, withColor](float t) {
            if (!world->valid(e)) return;
            auto* l = world->tryGet<PointLightComponent>(e);
            if (!l) return;
            float intensity = glm::mix(fromIntensity, toIntensity, t);
            if (auto* f = world->tryGet<LightFlicker>(e)) f->base = intensity;
            else l->intensity = intensity;
            if (withColor) l->color = glm::mix(fromColor, toColor, t);
        });
        break;
    }
    case ActionType::TweenEmissive: {
        Entity e = entity();
        if (e == kNullEntity) break;
        const auto* mr = world->tryGet<MeshRenderer>(e);
        if (!mr) {
            SD_WARN("Gameplay: TweenEmissive: '{}' has no MeshRenderer", a.target);
            break;
        }
        const vec3 from = mr->material.emissive, to = vec3(a.color) * a.amount;
        tween([world, e, from, to](float t) {
            if (!world->valid(e)) return;
            if (auto* m = world->tryGet<MeshRenderer>(e)) m->material.emissive = glm::mix(from, to, t);
        });
        break;
    }

    case ActionType::PlaySequence:
        if (m_depth >= kMaxSequenceDepth) {
            SD_WARN("Gameplay: PlaySequence '{}' nests too deeply (a sequence that plays itself?)", a.target);
            break;
        }
        ++m_depth;
        if (!playSequence(a.target)) SD_WARN("Gameplay: unknown sequence '{}'", a.target);
        if (m_depth > 0) --m_depth;
        break;
    case ActionType::Hook:
        if (!m_host.hook(a.target, a)) SD_WARN("Gameplay: unknown hook '{}'", a.target);
        break;
    }
}

} // namespace sd
