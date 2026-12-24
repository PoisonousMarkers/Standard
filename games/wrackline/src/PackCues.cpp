#include "PackCues.h"
#include "UiSounds.h" // which things are soft
#include <algorithm>

namespace wl {

namespace {
constexpr float kHands = 0.6f;    // things going into the pack, against the rest of the game. A placeholder.
constexpr float kCaseFade = 0.12f; // s: leaving a case half open
constexpr float kSame = 0.5f;     // m: an item falls or rolls this far in a step at most

// Each kind of container can have recordings of its own, by its "sound" in containers.json: open_wood and end_wood.
// Until there are any it sounds like the case.
std::string ownOr(SoundBank& bank, const Loot& loot, int index, const char* which, const char* other) {
    const Container* kind = loot.kindOf(loot.cases()[static_cast<size_t>(index)]);
    const std::string own = kind ? which + kind->sound : "";
    return kind && bank.find(own) && !bank.group(own).empty() ? own : other;
}
std::string opens(SoundBank& bank, const Loot& loot, int index) {
    return loot.cases()[static_cast<size_t>(index)].machine.empty() ? ownOr(bank, loot, index, "open_", "case_open") : "wreck_open";
}
std::string ends(SoundBank& bank, const Loot& loot, int index) { return ownOr(bank, loot, index, "end_", "case_lid"); }
} // namespace

void PackCues::prepare(SoundBank& bank) {
    bank.prepare({"pickup", "item_metal", "item_soft", "item_drop", "case_open", "case_lid", "case_light", "ui_deny", "wreck_open", "item_found", "core_found"});
    std::vector<std::string> own; // the containers' own, as many as there are
    for (const std::string& name : bank.names())
        if (name.starts_with("open_") || name.starts_with("end_")) own.push_back(name);
    bank.prepare(own);
}

void PackCues::before(const Loot& loot) {
    m_lay.clear();
    for (const Loot::Item& i : loot.ground()) m_lay.push_back({loot.position(i), i.stack.item});
}

std::string PackCues::lay(const vec3& at) const {
    const Thing* best = nullptr;
    for (const Thing& t : m_lay)
        if (const float d = glm::length(t.at - at); d <= (best ? glm::length(best->at - at) : kSame)) best = &t;
    return best ? best->item : "";
}

VoiceId PackCues::play(Audio& audio, SoundBank& bank, const char* name, const vec3& at, float volume) {
    const SoundSpec* spec = bank.find(name);
    const SoundGroup& g = bank.group(name);
    if (!spec || g.empty() || volume <= 0.0f) return kNoVoice;
    played.push_back(name);
    PlayParams p;
    p.volume = spec->volume * volume;
    p.pitchVariation = 0.03f;
    p.minDistance = spec->nearest;
    p.maxDistance = spec->farthest;
    p.priority = 170;
    p.dopplerFactor = 0.0f;
    return audio.play3D(g, at, p);
}

void PackCues::tell(Audio& audio, SoundBank& bank, const Loot& loot, float volume, bool inPack) {
    for (const LootEvent& e : loot.events) {
        switch (e.type) {
        case LootEvent::Type::PickedUp: {
            const ItemDef* d = loot.data().find(lay(e.at));
            play(audio, bank, d ? moveSound(d->kind) : "pickup", e.at, kHands * volume);
            break;
        }
        case LootEvent::Type::Dropped:
            if (!inPack) play(audio, bank, "item_drop", e.at, kHands * volume);
            break;
        case LootEvent::Type::NoRoom:
            if (!inPack) play(audio, bank, "ui_deny", e.at, kHands * volume);
            break;
        case LootEvent::Type::CaseStarted:
            audio.stop(m_opening, kCaseFade);
            m_opening = play(audio, bank, opens(bank, loot, e.index).c_str(), loot.middle(e.index), volume);
            break;
        case LootEvent::Type::CaseStopped:
            audio.stop(m_opening, kCaseFade);
            m_opening = kNoVoice;
            break;
        case LootEvent::Type::CaseOpened:
            audio.stop(m_opening, kCaseFade);
            m_opening = kNoVoice;
            if (loot.cases()[static_cast<size_t>(e.index)].machine.empty()) play(audio, bank, ends(bank, loot, e.index).c_str(), loot.middle(e.index), volume);
            break;
        case LootEvent::Type::ItemFound: {
            const ItemDef* d = loot.data().find(e.item);
            play(audio, bank, d && d->kind == ItemKind::Core ? "core_found" : "item_found", e.at, volume);
            break;
        }
        case LootEvent::Type::CaseLooked: break; // it stands open
        }
    }
}

void PackCues::update(Audio& audio, SoundBank& bank, const Loot& loot, const vec3& eye, float volume, bool playing) {
    if (!playing) {
        audio.stop(m_opening, kCaseFade);
        m_opening = kNoVoice;
        return;
    }
    if (m_seed != loot.seed() || m_lit.size() > loot.cases().size()) { // another raid
        m_seed = loot.seed();
        m_lit.clear();
    }
    m_lit.resize(loot.cases().size(), false);
    for (size_t i = 0; i < m_lit.size(); ++i) {
        const Loot::Case& c = loot.cases()[i];
        const float far = glm::length(c.spot.position - eye);
        if (m_lit[i] && far > kLightAgain) m_lit[i] = false;
        if (m_lit[i] || c.piece != kSealedCase || !c.sealed || far > kLightHeard) continue;
        m_lit[i] = true;
        if (static_cast<int>(i) != loot.opening()) play(audio, bank, "case_light", c.spot.position, volume);
    }
}

const char* fitSound(GunSlot slot, int weapon) {
    switch (slot) {
    case GunSlot::Magazine: return weapon == kScupper ? "scupper_mag_in" : weapon == kBodkin ? "bodkin_mag_in" : "halyard_mag_in";
    case GunSlot::Barrel: return "mod_barrel";
    case GunSlot::Stock: return "mod_stock";
    case GunSlot::Sight:
    case GunSlot::Count: break;
    }
    return "gun_mod_fit";
}

} // namespace wl
