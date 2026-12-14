#include "Commands.h"
#include <algorithm>
#include <cctype>

namespace sd::editor {

void CommandRegistry::add(Command command) {
    for (Command& c : m_commands) {
        if (c.id == command.id) {
            c = std::move(command);
            return;
        }
    }
    m_commands.push_back(std::move(command));
}

const Command* CommandRegistry::find(const std::string& id) const {
    for (const Command& c : m_commands)
        if (c.id == id) return &c;
    return nullptr;
}

bool CommandRegistry::run(Editor& ed, const std::string& id) const {
    const Command* c = find(id);
    if (!c || !c->run || !isEnabled(ed, *c)) return false;
    // Copy: the command may add or replace commands while it runs.
    std::function<void(Editor&)> fn = c->run;
    fn(ed);
    return true;
}

int fuzzyScore(const std::string& pattern, const std::string& text, std::vector<int>* positions) {
    if (positions) positions->clear();
    if (pattern.empty()) return 0;
    auto low = [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); };
    auto isWordStart = [&](size_t i) {
        if (i == 0) return true;
        const unsigned char prev = static_cast<unsigned char>(text[i - 1]);
        const unsigned char cur = static_cast<unsigned char>(text[i]);
        return !std::isalnum(prev) || (std::islower(prev) && std::isupper(cur));
    };
    int score = 0;
    size_t ti = 0;
    int run = 0;
    size_t first = std::string::npos;
    for (char pc : pattern) {
        if (pc == ' ') continue; // spaces in the query separate words but must not match
        const char want = low(pc);
        // Prefer the next word start that matches; else the next plain match.
        size_t found = std::string::npos;
        for (size_t i = ti; i < text.size(); ++i) {
            if (low(text[i]) != want) continue;
            if (found == std::string::npos) found = i;
            if (run > 0 && i == ti) { found = i; break; } // keep a run going
            if (isWordStart(i)) { found = i; break; }
        }
        if (found == std::string::npos) return -1;
        if (first == std::string::npos) first = found;
        if (found == ti && ti > 0 && run > 0) {
            ++run;
            score += 5 * run;
        } else {
            run = 1;
            score += 1;
        }
        if (isWordStart(found)) score += 8;
        if (text[found] == pc) score += 1; // same case
        score -= static_cast<int>(std::min<size_t>(found - ti, 10)); // gaps cost a little
        if (positions) positions->push_back(static_cast<int>(found));
        ti = found + 1;
    }
    if (first == 0) score += 6;
    score -= static_cast<int>(text.size() / 8); // shorter wins ties
    return std::max(score, 0);
}

} // namespace sd::editor
