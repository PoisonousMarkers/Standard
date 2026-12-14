#include "gameplay/GameState.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace sd {

int GameState::get(const std::string& flag) const {
    auto it = m_flags.find(flag);
    return it == m_flags.end() ? 0 : it->second;
}

void GameState::set(const std::string& flag, int value) {
    if (flag.empty()) return;
    m_flags[flag] = value;
}

bool GameState::has(const std::string& item) const {
    if (item.empty()) return false;
    return std::find(m_slots.begin(), m_slots.end(), item) != m_slots.end();
}

bool GameState::give(const std::string& item) {
    if (item.empty()) return false;
    for (std::string& slot : m_slots) {
        if (slot.empty()) {
            slot = item;
            return true;
        }
    }
    return false;
}

void GameState::take(const std::string& item) {
    if (item.empty()) return;
    for (size_t i = 0; i < m_slots.size(); ++i) {
        if (m_slots[i] != item) continue;
        m_slots[i].clear();
        if (m_selected == static_cast<int>(i)) m_selected = -1;
    }
}

void GameState::swap(const std::string& from, const std::string& to) {
    if (from.empty()) return;
    for (size_t i = 0; i < m_slots.size(); ++i) {
        if (m_slots[i] != from) continue;
        m_slots[i] = to;
        // An item swapped for nothing leaves an empty slot, which can't stay selected.
        if (to.empty() && m_selected == static_cast<int>(i)) m_selected = -1;
    }
}

void GameState::select(int slot) {
    m_selected = (slot >= 0 && slot < static_cast<int>(m_slots.size())) ? slot : -1;
}

std::string GameState::selectedItem() const {
    if (m_selected < 0 || m_selected >= static_cast<int>(m_slots.size())) return {};
    return m_slots[static_cast<size_t>(m_selected)];
}

void GameState::clear() {
    m_flags.clear();
    for (std::string& slot : m_slots) slot.clear();
    m_selected = -1;
}

void GameState::toJson(nlohmann::ordered_json& out) const {
    out = nlohmann::ordered_json::object();
    // Sorted, so two saves of the same state are the same text.
    std::vector<std::pair<std::string, int>> flags(m_flags.begin(), m_flags.end());
    std::sort(flags.begin(), flags.end());
    nlohmann::ordered_json f = nlohmann::ordered_json::object();
    for (const auto& [name, value] : flags) f[name] = value;
    out["flags"] = std::move(f);
    out["slots"] = m_slots;
    out["selected"] = m_selected;
}

void GameState::fromJson(const nlohmann::ordered_json& in) {
    clear();
    if (!in.is_object()) return;
    if (auto it = in.find("flags"); it != in.end() && it->is_object()) {
        for (auto f = it->begin(); f != it->end(); ++f)
            if (f.value().is_number()) m_flags[f.key()] = f.value().get<int>();
    }
    if (auto it = in.find("slots"); it != in.end() && it->is_array()) {
        // The slot count belongs to the game, not the file: a longer saved list grows
        // the inventory rather than dropping items, a shorter one leaves the rest free.
        if (it->size() > m_slots.size()) m_slots.resize(it->size());
        size_t i = 0;
        for (const auto& s : *it) {
            if (s.is_string()) m_slots[i] = s.get<std::string>();
            ++i;
        }
    }
    if (auto it = in.find("selected"); it != in.end() && it->is_number_integer()) select(it->get<int>());
}

} // namespace sd
