#include "TownSounds.h"
#include <algorithm>
#include <utility>

namespace wl {

namespace {
// PLACEHOLDERS, both by ear.
constexpr float kRoomFade = 1.5f;  // s, from one room into the next
constexpr float kRoomWait = 0.25f; // s on a page before its room is heard, so leafing through them starts nothing
constexpr float kDoorLeast = 12.0f, kDoorMost = 35.0f; // s from one to the next
constexpr float kLeaveFade = 0.5f; // s
} // namespace

void TownSounds::load() {
    if (SoundBank* bank = uiBank())
        bank->prepare({"amb_town", "amb_workshop", "amb_net_loft", "amb_radio_room", "amb_winch_room", "town_door", "room_wakes", "coins", "craft_done", "workshop_upgrade", "ledger_page"});
}

const char* TownSounds::roomFor(const std::string& page, bool goingOut) {
    if (goingOut || page.empty()) return "amb_winch_room"; // the way down to the flats and up again
    if (page == "Storage") return "amb_net_loft"; // "Everything you wear and carry."
    if (page == "Contracts") return "amb_radio_room"; // where what the town asks for comes in
    if (page == "Workshops" || page == "Build") return "amb_workshop";
    return "amb_town"; // the main hall: trade, and any page still to come
}

const char* TownSounds::detailFor(const std::string& room) {
    if (room == "amb_town" || room == "amb_winch_room") return "town_door";
    if (room == "amb_workshop" || room == "amb_net_loft") return "room_wakes";
    return nullptr;
}

void TownSounds::update(Audio& audio, const std::string& page, bool goingOut, float volume, float dt) {
    SoundBank* bank = uiBank();
    if (!bank) return;
    if (const std::string before = std::exchange(m_page, page); m_started && before != page && page == "Contracts" && !before.empty()) uiCue("ledger_page");

    const std::string want = roomFor(page, goingOut);
    m_waited = want == m_want ? m_waited + dt : 0.0f;
    m_want = want;
    if (want != m_room && (!std::exchange(m_started, true) || m_waited >= kRoomWait)) {
        audio.stop(std::exchange(m_voice, kNoVoice), kRoomFade);
        m_room = want;
        m_level = -1.0f;
    }
    const SoundSpec* s = bank->find(m_room);
    const float level = s ? s->volume * std::max(volume, 0.0f) : 0.0f;
    if (m_voice == kNoVoice) {
        if (level <= 0.0f) return;
        PlayParams p;
        p.volume = level;
        p.bus = Bus::Ambience;
        p.loop = true;
        p.priority = 200;
        p.fadeIn = kRoomFade;
        m_voice = audio.play(bank->first(m_room), p);
        m_level = level;
    } else if (level != m_level) {
        audio.setVoiceVolume(m_voice, level);
        m_level = level;
    }
    const char* detail = detailFor(m_room);
    if (!detail || (m_doorIn -= dt) > 0.0f) return;
    m_doorIn = std::uniform_real_distribution<float>(kDoorLeast, kDoorMost)(m_rng);
    if (const SoundSpec* d = bank->find(detail); d && volume > 0.0f) {
        PlayParams p;
        p.volume = d->volume * volume * 0.5f; // some way off
        p.minDistance = 20.0f;
        p.dopplerFactor = 0.0f;
        p.bus = Bus::Ambience;
        p.priority = 90;
        audio.play3D(bank->group(detail), audio.listenerPosition() + vec3(std::uniform_real_distribution<float>(-9.0f, 9.0f)(m_rng), 1.0f, -6.0f), p);
    }
}

void TownSounds::stop(Audio& audio) {
    audio.stop(m_voice, kLeaveFade);
    *this = {};
}

void townCue(const TownNews& news) {
    switch (news.type) {
    case TownNews::Type::Level: return uiCue("workshop_upgrade");
    case TownNews::Type::Contract:
    case TownNews::Type::Learned: return uiCue("ledger_page");
    default: return; // what is built and morale come with something that is heard already
    }
}

} // namespace wl
