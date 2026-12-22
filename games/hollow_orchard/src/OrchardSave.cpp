// The save file: the calendar, every tree's simulation state, the player and the almanac,
// as JSON in the user's preferences folder. Sleeping saves (board 03a: sleep turns the
// page), and so does quitting. The hill itself is rebuilt from code on start, so only
// what changes is stored.
#include "Orchard.h"
#include <SDL3/SDL.h>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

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

// Fills in a tree from the save. Throws if anything in it would index out of range later.
void treeFromJson(const json& j, Tree& t) {
    t.variety = j.at("variety").get<int>();
    if (t.variety < 0 || t.variety >= static_cast<int>(kVarieties.size())) throw std::runtime_error("a tree of no known variety");
    t.age = j.at("age").get<float>();
    t.health = j.at("health").get<float>();
    t.water = j.at("water").get<float>();
    t.vigour = j.at("vigour").get<float>();
    t.buds = j.at("buds").get<int>();
    t.soil = j.at("soil").get<int>();
    t.seed = j.at("seed").get<uint32_t>();
    t.fruitSize = j.at("fruitSize").get<float>();
    t.cutThisYear = j.at("cut").get<float>();
    t.woodAtYearStart = j.at("woodStart").get<float>();
    t.resting = j.at("resting").get<bool>();
    t.limbs.clear();
    for (const json& lj : j.at("limbs")) {
        const Limb l = limbFromJson(lj);
        // -1 for the trunk, and parents always come before their children.
        if (l.parent < -1 || l.parent >= static_cast<int>(t.limbs.size())) throw std::runtime_error("a limb with no parent");
        if (l.order < 0) throw std::runtime_error("a limb of no order");
        t.limbs.push_back(l);
    }
    if (t.limbs.empty()) throw std::runtime_error("a tree with no trunk");
    t.fruit.clear();
    for (const json& f : j.at("fruit")) {
        t.fruit.push_back({f.at(0).get<int>(), f.at(1).get<float>(), f.at(2).get<float>(), f.at(3).get<int>() != 0});
        if (t.fruit.back().limb < 0 || t.fruit.back().limb >= static_cast<int>(t.limbs.size())) throw std::runtime_error("a fruit on no limb");
    }
    updateGeometry(t);
    t.structure = evaluateStructure(t).score;
}

// SDL's paths are UTF-8; a plain std::string would be read as the ANSI code page on Windows.
std::filesystem::path fsPath(const std::string& utf8) { return std::u8string(utf8.begin(), utf8.end()); }

// Keeps a save that can't be read, because the new game will save over it. Never
// replaces one kept earlier.
void keepUnreadable(const std::string& path) {
    std::string kept = path + ".unreadable";
    std::error_code ec;
    for (int i = 2; std::filesystem::exists(fsPath(kept), ec); ++i) kept = path + ".unreadable" + std::to_string(i);
    std::filesystem::copy_file(fsPath(path), fsPath(kept), ec);
    if (ec) std::filesystem::rename(fsPath(path), fsPath(kept), ec); // a file we may not open can still be moved
    if (ec) SD_WARN("Hollow Orchard: could not keep a copy of {} ({})", path, ec.message());
    else SD_WARN("Hollow Orchard: the unreadable save is kept as {}", kept);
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
        std::ofstream out(fsPath(tmp), std::ios::binary | std::ios::trunc);
        if (!out) {
            SD_WARN("Hollow Orchard: could not write {}", tmp);
            return false;
        }
        out << j.dump();
        out.close(); // the last of it is only written here: a full disk shows up now
        if (!out) {
            SD_WARN("Hollow Orchard: could not finish writing {}", tmp);
            return false;
        }
    }
    // Rename straight over the old save, so there is always a whole one on disk.
    std::error_code ec;
    std::filesystem::rename(fsPath(tmp), fsPath(path), ec);
    if (ec) {
        SD_WARN("Hollow Orchard: could not replace {} ({})", path, ec.message());
        return false;
    }
    return true;
}

bool OrchardScene::loadGame() {
    const std::string path = savePath();
    std::error_code ec;
    if (!std::filesystem::exists(fsPath(path), ec)) return false;
    try {
        std::ifstream in(fsPath(path), std::ios::binary);
        if (!in) throw std::runtime_error("it can't be opened");
        const json j = json::parse(in);
        in.close(); // Windows won't move an open file aside
        if (j.value("format", "") != "hollow-orchard.save") throw std::runtime_error("not a Hollow Orchard save");
        if (j.value("version", 0) > kSaveVersion) throw std::runtime_error("from a newer version of the game");

        // Read everything first and change the scene after, so a bad save leaves it alone.
        const json& tj = j.at("trees");
        if (tj.size() != m_trees.size()) throw std::runtime_error("it has " + std::to_string(tj.size()) + " trees, the hill has " + std::to_string(m_trees.size()));
        std::vector<Tree> trees;
        for (size_t i = 0; i < m_trees.size(); ++i) treeFromJson(tj.at(i), trees.emplace_back(m_trees[i].tree));
        Calendar cal;
        cal.day = j.at("day").get<int>();
        if (cal.day < 0 || cal.day >= kTotalDays) throw std::runtime_error("a day outside the calendar");
        cal.seconds = j.at("seconds").get<float>();
        auto flags = j.at("flags").get<std::vector<std::string>>();
        const uint32_t rng = j.value("rng", m_rng.state);
        const json& p = j.at("player");
        const json& f = p.at("feet");
        const vec3 feet{f.at(0).get<float>(), f.at(1).get<float>() + 0.05f, f.at(2).get<float>()};
        const float yaw = p.at("yaw").get<float>(), pitch = p.at("pitch").get<float>();
        const Tool tool = static_cast<Tool>(p.at("tool").get<int>());
        const bool shears = p.at("shears").get<bool>(), can = p.at("can").get<bool>();
        const float canWater = p.at("canWater").get<float>();
        const int basket = p.at("basket").get<int>(), crates = p.at("crates").get<int>();
        const auto picked = p.at("picked").get<std::array<int, 3>>();
        const json& b = j.at("burr");
        const vec3 burr{b.at(0).get<float>(), b.at(1).get<float>(), b.at(2).get<float>()};
        std::vector<AlmanacEntry> almanac;
        for (const json& e : j.at("almanac")) almanac.push_back({e.at("day").get<int>(), e.at("text").get<std::string>(), e.at("sketch").get<bool>()});

        m_cal = cal;
        m_flags = std::move(flags);
        m_rng.state = rng;
        if (m_body) m_body->setFeet(feet);
        m_eyeSettled = false;
        m_yaw = yaw;
        m_pitch = pitch;
        m_tool = tool;
        m_hasShears = shears;
        m_hasCan = can;
        m_canWater = canWater;
        m_basket = basket;
        m_crates = crates;
        m_picked = picked;
        m_burrPos = burr;
        for (size_t i = 0; i < trees.size(); ++i) {
            m_trees[i].tree = std::move(trees[i]);
            m_trees[i].meshDirty = true;
        }
        m_almanac = std::move(almanac);
    } catch (const std::exception& e) {
        SD_WARN("Hollow Orchard: the save at {} can't be read ({}); starting a new game", path, e.what());
        keepUnreadable(path);
        return false;
    }
    if (m_hasShears) setShown(m_doorShears, false);
    return true;
}

} // namespace ho
