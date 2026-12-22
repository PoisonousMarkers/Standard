// The save file: the calendar, every tree's simulation state, the player and the almanac,
// as JSON in the user's preferences folder. Sleeping saves (board 03a: sleep turns the
// page), and so does quitting. The hill itself is rebuilt from code on start, so only
// what changes is stored.
#include "Orchard.h"
#include <SDL3/SDL.h>
#include <fstream>
#include <nlohmann/json.hpp>

namespace ho {

using nlohmann::json;

namespace {
constexpr int kSaveVersion = 1;

json limbToJson(const Limb& l) {
    return json::array({l.parent, l.at, l.dir.x, l.dir.y, l.dir.z, l.length, l.order, l.woodAge, l.damaged ? 1 : 0});
}

Limb limbFromJson(const json& j) {
    Limb l;
    l.parent = j.at(0).get<int>();
    l.at = j.at(1).get<float>();
    l.dir = {j.at(2).get<float>(), j.at(3).get<float>(), j.at(4).get<float>()};
    l.length = j.at(5).get<float>();
    l.order = j.at(6).get<int>();
    l.woodAge = j.at(7).get<int>();
    l.damaged = j.at(8).get<int>() != 0;
    return l;
}
} // namespace

std::string OrchardScene::savePath() const {
    char* pref = SDL_GetPrefPath("Standard", m_opt.selftest ? "HollowOrchard-selftest" : "HollowOrchard");
    std::string path = pref ? std::string(pref) + "orchard.json" : std::string("orchard.json");
    SDL_free(pref);
    return path;
}

std::string OrchardScene::settingsPath() const {
    const std::string save = savePath();
    return save.substr(0, save.size() - std::string("orchard.json").size()) + "settings.json";
}

bool OrchardScene::saveGame() {
    json j;
    j["format"] = "hollow-orchard.save";
    j["version"] = kSaveVersion;
    j["day"] = m_cal.day;
    j["seconds"] = m_cal.seconds;
    j["flags"] = m_flags;
    j["rng"] = m_rng.state;
    const vec3 feet = m_body ? m_body->feet() : vec3(0.0f);
    j["player"] = {{"feet", {feet.x, feet.y, feet.z}}, {"yaw", m_yaw}, {"pitch", m_pitch}, {"tool", static_cast<int>(m_tool)},
                   {"shears", m_hasShears}, {"can", m_hasCan}, {"canWater", m_canWater}, {"basket", m_basket}, {"crates", m_crates},
                   {"picked", m_picked}};
    j["burr"] = {m_burrPos.x, m_burrPos.y, m_burrPos.z};
    json trees = json::array();
    for (const TreeSlot& s : m_trees) {
        const Tree& t = s.tree;
        json limbs = json::array();
        for (const Limb& l : t.limbs) limbs.push_back(limbToJson(l));
        json fruit = json::array();
        for (const Fruit& f : t.fruit) fruit.push_back(json::array({f.limb, f.t, f.angle, f.picked ? 1 : 0}));
        trees.push_back({{"variety", t.variety}, {"age", t.age}, {"health", t.health}, {"water", t.water}, {"vigour", t.vigour},
                         {"buds", t.buds}, {"soil", t.soil}, {"seed", t.seed}, {"fruitSize", t.fruitSize}, {"cut", t.cutThisYear},
                         {"woodStart", t.woodAtYearStart}, {"resting", t.resting}, {"limbs", limbs}, {"fruit", fruit}});
    }
    j["trees"] = trees;
    json almanac = json::array();
    for (const AlmanacEntry& e : m_almanac) almanac.push_back({{"day", e.day}, {"text", e.text}, {"sketch", e.sketch}});
    j["almanac"] = almanac;
    const std::string path = savePath(), tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            SD_WARN("Hollow Orchard: could not write {}", tmp);
            return false;
        }
        out << j.dump();
        if (!out) return false;
    }
    std::remove(path.c_str());
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        SD_WARN("Hollow Orchard: could not replace {}", path);
        return false;
    }
    return true;
}

bool OrchardScene::loadGame() {
    std::ifstream in(savePath(), std::ios::binary);
    if (!in) return false;
    json j = json::parse(in, nullptr, false);
    if (j.is_discarded() || j.value("format", "") != "hollow-orchard.save" || j.value("version", 0) > kSaveVersion) {
        SD_WARN("Hollow Orchard: the save at {} can't be read; starting a new game", savePath());
        return false;
    }
    try {
        const json& trees = j.at("trees");
        if (trees.size() != m_trees.size()) {
            SD_WARN("Hollow Orchard: the save has {} trees, the hill has {}; starting a new game", trees.size(), m_trees.size());
            return false;
        }
        m_cal.day = j.at("day").get<int>();
        m_cal.seconds = j.at("seconds").get<float>();
        m_flags = j.at("flags").get<std::vector<std::string>>();
        m_rng.state = j.value("rng", m_rng.state);
        const json& p = j.at("player");
        const json& feet = p.at("feet");
        if (m_body) m_body->setFeet({feet.at(0).get<float>(), feet.at(1).get<float>() + 0.05f, feet.at(2).get<float>()});
        m_yaw = p.at("yaw").get<float>();
        m_pitch = p.at("pitch").get<float>();
        m_tool = static_cast<Tool>(p.at("tool").get<int>());
        m_hasShears = p.at("shears").get<bool>();
        m_hasCan = p.at("can").get<bool>();
        m_canWater = p.at("canWater").get<float>();
        m_basket = p.at("basket").get<int>();
        m_crates = p.at("crates").get<int>();
        m_picked = p.at("picked").get<std::array<int, 3>>();
        const json& b = j.at("burr");
        m_burrPos = {b.at(0).get<float>(), b.at(1).get<float>(), b.at(2).get<float>()};
        for (size_t i = 0; i < trees.size(); ++i) {
            const json& tj = trees[i];
            Tree& t = m_trees[i].tree;
            t.variety = tj.at("variety").get<int>();
            t.age = tj.at("age").get<float>();
            t.health = tj.at("health").get<float>();
            t.water = tj.at("water").get<float>();
            t.vigour = tj.at("vigour").get<float>();
            t.buds = tj.at("buds").get<int>();
            t.soil = tj.at("soil").get<int>();
            t.seed = tj.at("seed").get<uint32_t>();
            t.fruitSize = tj.at("fruitSize").get<float>();
            t.cutThisYear = tj.at("cut").get<float>();
            t.woodAtYearStart = tj.at("woodStart").get<float>();
            t.resting = tj.at("resting").get<bool>();
            t.limbs.clear();
            for (const json& l : tj.at("limbs")) t.limbs.push_back(limbFromJson(l));
            t.fruit.clear();
            for (const json& f : tj.at("fruit")) t.fruit.push_back({f.at(0).get<int>(), f.at(1).get<float>(), f.at(2).get<float>(), f.at(3).get<int>() != 0});
            updateGeometry(t);
            t.structure = evaluateStructure(t).score;
            m_trees[i].meshDirty = true;
        }
        m_almanac.clear();
        for (const json& e : j.at("almanac")) m_almanac.push_back({e.at("day").get<int>(), e.at("text").get<std::string>(), e.at("sketch").get<bool>()});
    } catch (const std::exception& e) {
        SD_WARN("Hollow Orchard: the save is damaged ({}); starting a new game", e.what());
        return false;
    }
    if (m_hasShears) setShown(m_doorShears, false);
    return true;
}

} // namespace ho
