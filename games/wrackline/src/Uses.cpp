#include "Uses.h"
#include "Story.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {

int in(const Bill& bill, const std::string& item) {
    for (const Amount& a : bill)
        if (a.item == item) return a.count;
    return 0;
}
std::string nameOf(const Town& town, const std::string& item) {
    const ItemDef* d = town.items().find(item);
    return d ? d->name : item;
}
std::string range(const Use& u) { return std::to_string(u.need) + (u.most > u.need ? " to " + std::to_string(u.most) : ""); }
bool isLevel(const Use& u) { return u.kind == Use::Kind::Level; }
bool kept(const Use& u) { return u.goal || u.kind == Use::Kind::Contract || (isLevel(u) && !u.later); }
std::string capital(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}
// What has no text of its own that says what it is good for.
bool salvage(ItemKind k) { return k == ItemKind::Scrap || k == ItemKind::Part || k == ItemKind::Core || k == ItemKind::Power || k == ItemKind::Goods || k == ItemKind::Plan || k == ItemKind::Page; }

} // namespace

ItemUses usesOf(const std::string& item, const Town& town, int with, const Goals* goals) {
    const TownData& data = town.data();
    const ItemDef* def = town.items().find(item);
    const Goal goal = goals ? goals->goal() : Goal{};
    ItemUses u;
    u.home = town.holdings().count(item);
    u.with = with;

    for (const std::string& id : town.contracts())
        if (const Contract* c = data.contract(id))
            if (const int n = in(c->wants, item)) u.open.push_back({.kind = Use::Kind::Contract, .id = id, .name = c->name, .need = n, .goal = goal.kind == Goal::Kind::Contract && goal.id == id});
    const bool core = def && def->kind == ItemKind::Core; // rare enough to keep for a level further on
    for (const Workshop& w : data.workshops) {
        const size_t now = static_cast<size_t>(town.level(w.id));
        for (size_t i = now; i < std::min(w.levels.size(), now + (core ? 99 : 1)); ++i)
            if (const int n = in(w.levels[i].cost, item)) {
                const int level = static_cast<int>(i) + 1;
                u.open.push_back({.kind = Use::Kind::Level, .id = w.id, .name = w.name + " level " + std::to_string(level), .need = n, .level = level, .later = i > now, .goal = goal.kind == Goal::Kind::Level && goal.id == w.id && goal.level == level});
            }
    }
    const GunLevels& levels = data.gunLevels;
    if (levels.ready() && !town.hasTable())
        if (const int n = in(levels.table.parts, item)) u.open.push_back({.kind = Use::Kind::Table, .name = "upgrade table", .need = n});

    Use parts{.kind = Use::Kind::Build, .name = "gun parts", .need = 0}; // there are too many to name them all
    std::vector<std::string> unknown; // the drawings that would open more
    for (const Recipe& r : data.recipes) {
        const int n = in(r.cost, item);
        if (n == 0) continue;
        const bool pinned = goal.kind == Goal::Kind::Recipe && goal.id == r.id;
        const ItemDef* makes = town.items().find(r.makes.item);
        if (pinned) u.open.push_back({.kind = Use::Kind::Build, .id = r.id, .name = nameOf(town, r.makes.item), .need = goals->needs(town, item), .goal = true}); // its drawing may be the same item
        else if (!town.knows(r)) {
            if (std::find(unknown.begin(), unknown.end(), r.drawing) == unknown.end()) unknown.push_back(r.drawing);
        } else if (!makes || makes->family.empty()) u.open.push_back({.kind = Use::Kind::Build, .id = r.id, .name = nameOf(town, r.makes.item), .need = n});
        else parts.need = parts.need == 0 ? n : std::min(parts.need, n), parts.most = std::max(parts.most, n);
    }
    if (goal.kind == Goal::Kind::Recipe && std::none_of(u.open.begin(), u.open.end(), [](const Use& x) { return x.goal; }))
        if (const int n = goals->needs(town, item)) u.open.push_back({.kind = Use::Kind::Build, .id = goal.id, .name = goals->name(town), .need = n, .goal = true}); // the drawing for it
    if (parts.need > 0) u.open.push_back(parts);

    if (levels.ready()) {
        Use raise{.kind = Use::Kind::GunLevel, .need = 0};
        for (int level = 2; level <= kMostLevel; ++level) {
            bool some = false;
            for (const auto& tier : levels.costs)
                if (const int n = in(tier[static_cast<size_t>(level - 2)].parts, item)) raise.need = raise.need == 0 ? n : std::min(raise.need, n), raise.most = std::max(raise.most, n), some = true;
            if (some) raise.name += (raise.name.empty() ? "" : ", ") + std::string(levelName(level));
        }
        if (raise.need > 0) u.open.push_back(raise);
    }
    if (const int n = static_cast<int>(town.teaches(item).size()); n > 0) u.open.push_back({.kind = Use::Kind::Teach, .need = n});
    for (const std::string& drawing : unknown) u.open.push_back({.kind = Use::Kind::Learn, .id = drawing, .name = nameOf(town, drawing)});
    if (item == Story::kPage) u.open.push_back({.kind = Use::Kind::Story, .name = "register"});

    std::stable_partition(u.open.begin(), u.open.end(), [](const Use& x) { return x.goal; });
    for (const Use& x : u.open) {
        if (kept(x)) u.keep += x.need;
        if (x.goal || x.kind == Use::Kind::Contract || (core && isLevel(x))) u.promised += x.need;
    }
    return u;
}

const Use* shortOf(const ItemUses& uses, int have, int* left) {
    for (const Use& u : uses.open) {
        if (!kept(u)) continue;
        have -= u.need;
        if (have >= 0) continue;
        if (left) *left = std::min(-have, u.need);
        return &u;
    }
    return nullptr;
}

int mine(const Pack& pack, const std::string& item) {
    int n = 0;
    for (const Store* s : {&pack.bag, &pack.pouch, &pack.kit})
        for (const Stack& x : s->slots)
            if (x.item == item && !x.worked()) n += std::max(x.count - x.free, 0);
    return n;
}

// --- In words ----------------------------------------------------------------------------------

std::string wantedText(const ItemUses& uses) {
    std::string out, builds;
    const auto add = [&](const std::string& line) { out += (out.empty() ? "" : "\n") + line; };
    for (const Use& u : uses.open)
        if (u.goal) add("Your goal, " + u.name + ", needs " + std::to_string(u.need));
        else if (u.kind == Use::Kind::Contract) add("Contract \"" + u.name + "\" needs " + std::to_string(u.need));
        else if (isLevel(u)) add(u.name + " needs " + std::to_string(u.need));
        else if (u.kind == Use::Kind::Table) add("The upgrade table needs " + std::to_string(u.need));
        else if (u.kind == Use::Kind::Build) builds += (builds.empty() ? "" : "; ") + u.name + " " + range(u);
    if (!builds.empty()) add("To build: " + builds);
    for (const Use& u : uses.open)
        if (u.kind == Use::Kind::GunLevel) add("To raise a gun to level " + u.name + ": " + range(u));
        else if (u.kind == Use::Kind::Learn) add("And for what a " + u.name + " teaches");
    if (uses.keep > 0 && uses.spare() > 0) add("You can spare " + std::to_string(uses.spare()));
    return out;
}

namespace {
// The first that fits. When none does, the last one, cut off.
std::string fitting(std::initializer_list<std::string> ways, size_t most) {
    for (const std::string& way : ways)
        if (way.size() <= most) return way;
    return std::data(ways)[ways.size() - 1].substr(0, most - 3) + "...";
}
// A long name in the middle gives way to what stands around it.
std::string around(const std::string& before, std::string name, const std::string& after, size_t most) {
    const size_t room = most - std::min(before.size() + after.size(), most - 4);
    if (name.size() > room) {
        name.resize(room - 3);
        while (!name.empty() && (name.back() == ' ' || name.back() == ',')) name.pop_back();
        name += "...";
    }
    return before + name + after;
}
// The names that fit, and how many there are besides.
std::string listed(const std::vector<std::string>& names, size_t most) {
    if (names.size() == 1) return around("For ", names[0], "", most);
    std::string text = around("For ", names[0], "", most - 13);
    size_t n = 1;
    for (; n < names.size() && text.size() + names[n].size() + (n + 1 < names.size() ? 15 : 2) <= most; ++n) text += ", " + names[n];
    return n < names.size() ? text + " and " + std::to_string(names.size() - n) + " more" : text;
}
} // namespace

UseLine useLine(const std::string& item, const ItemUses& uses, const Town& town, size_t most) {
    const ItemDef* def = town.items().find(item);
    const Use* goal = !uses.open.empty() && uses.open.front().goal ? &uses.open.front() : nullptr;
    if (goal && uses.have() < goal->need) return {around("Goal: ", goal->name, ", " + std::to_string(uses.have()) + " of " + std::to_string(goal->need), most), true, true};
    int left = 0;
    if (const Use* u = shortOf(uses, uses.have(), &left)) return {around("Needed: " + std::to_string(left) + " more for ", u->name, "", most), false, true};
    if (uses.keep > 0) {
        const std::string spare = uses.spare() > 0 ? ". " + std::to_string(uses.spare()) + " to spare" : "";
        if (goal) return {fitting({"Enough for your goal and all else that is open" + spare, "Enough for your goal" + spare}, most), true, false};
        return {fitting({"Enough for all that is open" + spare, "Enough for now" + spare}, most), false, false};
    }
    if (def && !salvage(def->kind)) return {};

    const auto first = [&](Use::Kind k) { return std::find_if(uses.open.begin(), uses.open.end(), [k](const Use& u) { return u.kind == k; }); };
    const auto none = uses.open.end();
    if (const auto u = first(Use::Kind::Level); u != none) return {around("For later: ", u->name, "", most)};
    if (first(Use::Kind::Story) != none) return {fitting({"A page of Morrow's register, for the ledger at home", "For the ledger at home"}, most)};
    if (const auto u = first(Use::Kind::Teach); u != none) {
        const std::string things = std::to_string(u->need) + (u->need == 1 ? " thing" : " things");
        return {fitting({"Study it at home: it teaches one of " + things, "Teaches one of " + things + " at home"}, most)};
    }
    std::vector<std::string> names;
    for (const Use& u : uses.open)
        if (u.kind == Use::Kind::Build) names.push_back(u.name);
        else if (u.kind == Use::Kind::Table) names.push_back("the upgrade table");
        else if (u.kind == Use::Kind::GunLevel) names.push_back("raising guns");
    if (!names.empty()) return {listed(names, most)};
    if (const auto u = first(Use::Kind::Learn); u != none) return {fitting({"For things you can learn from a " + u->name, "For what a " + u->name + " teaches"}, most)};
    const int worth = static_cast<int>(std::lround(town.data().worthOf(item) * town.data().rules.pay));
    if (worth <= 0) return {"Nothing asks for it now"};
    return {fitting({"Nothing asks for it now. It brings about " + town.coins(worth), "To sell, for about " + town.coins(worth)}, most)};
}

std::string saleQuestion(const std::string& item, const ItemUses& uses, int count, const Town& town) {
    if (count <= 0 || uses.promised <= 0 || uses.home - count >= uses.promised) return {};
    int have = uses.home - count;
    const ItemDef* def = town.items().find(item);
    const bool core = def && def->kind == ItemKind::Core;
    for (const Use& u : uses.open) {
        if (!u.goal && u.kind != Use::Kind::Contract && !(core && isLevel(u))) continue;
        have -= u.need;
        if (have >= 0) continue;
        const int then = uses.home - count;
        return u.name + (u.goal ? ", your goal," : "") + " needs " + std::to_string(u.need) + " " + nameOf(town, item) + ". You would have " + (then == 0 ? "none" : std::to_string(then)) + " left.\nSell anyway?";
    }
    return {};
}

// --- After a raid ------------------------------------------------------------------------------

std::vector<std::string> progress(const Town& town, const Goals& goals, const std::map<std::string, int>& before, const std::set<std::string>& found, size_t most) {
    struct Line {
        std::string text;
        int rank = 0; // 2: the goal, 1: everything is there
        double share = 0.0;
    };
    std::vector<Line> lines;
    const auto look = [&](const std::string& name, const Bill& bill, bool goal) {
        std::string gained;
        double share = 0.0;
        bool all = !bill.empty();
        for (const Amount& a : bill) {
            const int have = town.holdings().count(a.item);
            const auto was = before.find(a.item);
            const int had = was == before.end() ? 0 : was->second;
            all &= have >= a.count;
            share += std::min(static_cast<double>(have) / std::max(a.count, 1), 1.0) / static_cast<double>(bill.size());
            if (!found.count(a.item) || had >= a.count || have <= had) continue; // you had enough, or it is no more than before
            gained += (gained.empty() ? "" : ", ") + nameOf(town, a.item) + (have >= a.count ? " done" : " " + std::to_string(have) + " of " + std::to_string(a.count));
        }
        if (!gained.empty()) lines.push_back({(goal ? "Your goal, " + name : name) + ": " + (all ? "you have all the things for it" : gained), goal ? 2 : all ? 1 : 0, share});
    };
    const Goal& goal = goals.goal();
    if (goal && !(goal.kind == Goal::Kind::Contract && town.canDeliver(goal.id))) look(goals.name(town), goals.bill(town), true);
    for (const std::string& id : town.contracts())
        if (const Contract* c = town.data().contract(id); c && !town.canDeliver(id) && !(goal.kind == Goal::Kind::Contract && goal.id == id)) look(c->name, c->wants, false);
    for (const Workshop& w : town.data().workshops) {
        const int level = town.level(w.id) + 1;
        if (const WorkshopLevel* next = town.next(w.id); next && !(goal.kind == Goal::Kind::Level && goal.id == w.id && goal.level == level)) look(w.name + " level " + std::to_string(level), next->cost, false);
    }
    std::stable_sort(lines.begin(), lines.end(), [](const Line& a, const Line& b) { return a.rank != b.rank ? a.rank > b.rank : a.share > b.share; });
    std::vector<std::string> out;
    for (size_t i = 0; i < std::min(most, lines.size()); ++i) out.push_back(capital(lines[i].text));
    return out;
}

std::string withUse(const std::string& does, const ItemDef& item, const UseLine& use) {
    if (use.text.empty()) return does;
    const std::string text = use.text + ".";
    // Where a core comes from you know in a raid, and the page has room for one of the two.
    if (does.empty() || item.kind == ItemKind::Core) return text;
    return use.wanted ? does + " " + text : does;
}

} // namespace wl
