#include "Goals.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>

namespace wl {

namespace {
constexpr std::array<std::pair<Goal::Kind, const char*>, 3> kKinds{{{Goal::Kind::Level, "level"}, {Goal::Kind::Recipe, "build"}, {Goal::Kind::Contract, "contract"}}};

std::string nameOf(const Town& town, const std::string& item) {
    const ItemDef* d = town.items().find(item);
    return d ? d->name : item;
}
} // namespace

void Goals::toggle(Goal g) {
    m_goal = g == m_goal ? Goal{} : std::move(g);
    m_built = false;
}

void Goals::built(const std::string& recipe) {
    if (m_goal.kind == Goal::Kind::Recipe && m_goal.id == recipe) m_built = true;
}

std::string Goals::fit(const Town& town) {
    if (!m_goal) return {};
    const TownData& data = town.data();
    const std::string was = name(town);
    bool done = false, gone = false;
    if (m_goal.kind == Goal::Kind::Level) {
        const Workshop* w = data.workshop(m_goal.id);
        gone = !w || m_goal.level < 1 || m_goal.level > static_cast<int>(w->levels.size());
        done = !gone && town.level(m_goal.id) >= m_goal.level;
    } else if (m_goal.kind == Goal::Kind::Recipe) {
        gone = !data.recipe(m_goal.id);
        done = m_built;
    } else {
        gone = !data.contract(m_goal.id);
        // It leaves the list only by being delivered.
        done = !gone && std::find(town.contracts().begin(), town.contracts().end(), m_goal.id) == town.contracts().end();
    }
    if (!done && !gone) return {};
    toggle(m_goal);
    return done ? "Goal reached: " + was : "Your goal is no longer there";
}

std::string Goals::name(const Town& town) const {
    const TownData& data = town.data();
    if (m_goal.kind == Goal::Kind::Level)
        if (const Workshop* w = data.workshop(m_goal.id)) return w->name + " level " + std::to_string(m_goal.level);
    if (m_goal.kind == Goal::Kind::Recipe)
        if (const Recipe* r = data.recipe(m_goal.id)) return nameOf(town, r->makes.item);
    if (m_goal.kind == Goal::Kind::Contract)
        if (const Contract* c = data.contract(m_goal.id)) return c->name;
    return m_goal ? m_goal.id : std::string();
}

Bill Goals::bill(const Town& town) const {
    const TownData& data = town.data();
    if (m_goal.kind == Goal::Kind::Level) {
        const Workshop* w = data.workshop(m_goal.id);
        if (w && m_goal.level >= 1 && m_goal.level <= static_cast<int>(w->levels.size())) return w->levels[static_cast<size_t>(m_goal.level - 1)].cost;
    } else if (m_goal.kind == Goal::Kind::Recipe) {
        if (const Recipe* r = data.recipe(m_goal.id)) {
            Bill b = r->cost;
            if (town.knows(*r)) return b;
            const auto same = std::find_if(b.begin(), b.end(), [&](const Amount& a) { return a.item == r->drawing; });
            if (same != b.end()) ++same->count;
            else b.push_back({r->drawing, 1});
            return b;
        }
    } else if (m_goal.kind == Goal::Kind::Contract) {
        if (const Contract* c = data.contract(m_goal.id)) return c->wants;
    }
    return {};
}

int Goals::needs(const Town& town, const std::string& item) const {
    if (!m_goal) return 0;
    for (const Amount& a : bill(town))
        if (a.item == item) return a.count;
    return 0;
}

std::string Goals::missing(const Town& town) const {
    if (!m_goal) return {};
    std::vector<std::string> list;
    for (const Amount& a : bill(town))
        if (const int left = a.count - town.holdings().count(a.item); left > 0) list.push_back(std::to_string(left) + " " + nameOf(town, a.item));
    int money = 0;
    Can can;
    if (m_goal.kind == Goal::Kind::Level) {
        const Workshop* w = town.data().workshop(m_goal.id);
        if (w && m_goal.level >= 1 && m_goal.level <= static_cast<int>(w->levels.size())) money = w->levels[static_cast<size_t>(m_goal.level - 1)].money;
        can = town.canUpgrade(m_goal.id);
    } else if (m_goal.kind == Goal::Kind::Recipe) {
        if (const Recipe* r = town.data().recipe(m_goal.id)) money = r->money;
        can = town.canBuild(m_goal.id);
    } else {
        can = town.canDeliver(m_goal.id);
    }
    if (town.money() < money) list.push_back(town.coins(money - town.money()));
    if (list.empty()) return can ? "You have everything for it." : can.why + "."; // a bench that is too low, say
    std::string text = "Still needs ";
    for (size_t i = 0; i < list.size(); ++i) text += (i == 0 ? "" : i + 1 == list.size() ? " and " : ", ") + list[i];
    return text + ".";
}

// --- The file ----------------------------------------------------------------------------------

// A list, so that there can be more than one some day.
Json Goals::save() const {
    Json all = Json::array();
    for (const auto& [kind, key] : kKinds)
        if (kind == m_goal.kind) all.push_back({{"kind", key}, {"id", m_goal.id}, {"level", m_goal.level}});
    return {{"goals", all}};
}

void Goals::load(const Json& j) {
    m_goal = {};
    m_built = false;
    if (!j.is_object() || !j.contains("goals") || !j["goals"].is_array() || j["goals"].empty()) return;
    const Json& g = j["goals"].front();
    if (!g.is_object() || !g.contains("kind") || !g["kind"].is_string() || !g.contains("id") || !g["id"].is_string()) return;
    const std::string kind = g["kind"].get<std::string>();
    for (const auto& [k, key] : kKinds)
        if (kind == key) m_goal = {k, g["id"].get<std::string>(), 0};
    if (m_goal.kind != Goal::Kind::Level) return;
    if (!g.contains("level") || !g["level"].is_number_integer() || g["level"] < 1 || g["level"] > 99) m_goal = {};
    else m_goal.level = g["level"].get<int>();
}

HomeFile::Section goalsSection(Goals& goals) {
    return {"goals", [&goals] { return goals.save(); }, [&goals](const Json& j, std::string*) { goals.load(j); return true; }};
}

} // namespace wl
