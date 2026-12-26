#include "HudWords.h"
#include <algorithm>
#include <cstdio>

namespace wl {

static constexpr float kFreeLoad = 15.0f; // kg: up to there you are as fast as without, see PlayerMotor::loadFactor

Ahead lootAhead(const Loot& loot, const std::string& key) {
    const LootData& data = loot.data();
    const Loot::Target t = loot.target();
    if (t.type == Loot::Target::Type::Item) {
        const Loot::Item& i = loot.ground()[static_cast<size_t>(t.index)];
        const ItemDef* d = data.find(i.stack.item);
        char kg[24];
        std::snprintf(kg, sizeof(kg), "%.1f kg", static_cast<double>(data.kg(i.stack.item) * static_cast<float>(i.stack.count)));
        const bool slows = loot.carried() + data.kg(i.stack.item) * static_cast<float>(i.stack.count) > kFreeLoad;
        HudPrompt p{.key = key, .verb = "Take", .thing = d ? d->name : i.stack.item, .more = slows ? kg : "", .item = i.stack.item, .count = i.stack.count};
        Store bag = loot.pack.bag; // would it take one of them?
        if (Stack one{i.stack.item, 1}; d && bag.add(data, one) == 0) {
            const bool slot = std::any_of(bag.slots.begin(), bag.slots.end(), [](const Stack& s) { return s.empty(); });
            p.key.clear();
            p.more = slot ? std::string("Too heavy, ") + kg : "No free slot";
        }
        return {p, loot.position(i) + vec3(0.0f, 0.15f, 0.0f)};
    }
    if (t.type != Loot::Target::Type::Case) return {};
    const Loot::Case& c = loot.cases()[static_cast<size_t>(t.index)];
    const bool wreck = !c.machine.empty(), opening = loot.opening() == t.index;
    HudPrompt p{.key = key, .verb = opening ? (wreck ? "Getting into" : "Opening") : !c.sealed ? "Look into" : wreck ? "Search" : "Open", .thing = c.name, .sign = wreck ? "machine" : c.bag ? "pack" : "case"};
    if (opening) p.held = std::max(loot.openProgress(), 0.001f);
    else if (!c.sealed) p.more = c.holds.empty() ? "Empty" : loot.searching(c) ? "Not all searched" : "";
    const float high = wreck ? data.machines.at(c.machine).half.y * 2.0f : c.bag ? 0.5f : loot.kindOf(c)->size.y;
    return {p, c.spot.position + vec3(0.0f, high + 0.15f, 0.0f)};
}

Ahead raidAhead(const Raid& raid, const RaidPlayer& player, const std::string& key, bool hatchKey) {
    if (const auto d = raid.deviceAt(player.feet)) {
        const auto& station = Raid::station(*d);
        return {{.key = key, .verb = station.verb, .thing = station.name}, station.anchor};
    }
    const Raid::Reach reach = raid.reach(player);
    if (reach.pack) return {{.key = key, .verb = "Take", .thing = "Your lost pack", .sign = "pack"}, raid.lostPack()->at + vec3(0.0f, 0.7f, 0.0f)};
    if (!reach.exit) return {};
    const size_t i = *reach.exit;
    const ExitPlace& place = raid.place(i);
    const bool skip = place.kind == ExitKind::Skip, hatch = place.kind == ExitKind::Hatch, idle = raid.exit(i).state == Raid::ExitState::Idle;
    HudPrompt p{.sign = exitSign(place.kind)};
    if (raid.open(i) && idle && (!hatch || hatchKey)) {
        p.key = key;
        if (place.kind == ExitKind::Breach) {
            p.thing = place.name;
            if (player.crouched) p.verb = "Crawl through";
            else p.key.clear(), p.more = "Crouch to enter";
        } else if (place.kind == ExitKind::Hoist) {
            p.verb = "Call";
            p.thing = place.name;
            p.more = "One trip   /   Here in " + clockText(Raid::kHoistWait);
        } else {
            p.verb = skip ? "Call" : hatch ? "Open" : "Ring for";
            p.thing = skip ? "The skip" : hatch ? "The hatch" : "The boat";
            p.more = hatch ? "Uses your key" : "Here in " + clockText(static_cast<double>(skip ? raid.times().skipWait : raid.times().boatWait));
        }
    } else { // what keeps it shut, as the list of the ways out has it
        const double opens = raid.window(i).from - raid.seconds();
        p.thing = place.name;
        p.more = idle && opens > 0.0 && opens < 0.5 * kNever ? "Opens in " + clockText(opens) : raid.status(i);
    }
    return {p, raid.afloat(place.at) + vec3(0.0f, markOver(place.kind) - 0.6f, 0.0f)};
}

int rareOf(const ItemDef& item, int worth) {
    if (item.kind == ItemKind::Page) return 3;
    const int rare = worth >= 160 ? 3 : worth >= 60 ? 2 : worth >= 20 ? 1 : 0;
    return item.kind == ItemKind::Core ? std::max(rare, 2) : rare;
}

float markOver(ExitKind kind) {
    switch (kind) {
    case ExitKind::Gate: return 3.4f; // in its arch
    case ExitKind::Hoist:
    case ExitKind::Skip: return 2.0f; // the call post
    case ExitKind::Boat: return 2.9f; // the buoy
    default: return 1.4f;             // low openings
    }
}

const char* exitSign(ExitKind kind) {
    switch (kind) {
    case ExitKind::Gate: return "exit_gate";
    case ExitKind::Hoist:
    case ExitKind::Skip: return "exit_skip";
    case ExitKind::Boat: return "exit_boat";
    case ExitKind::Breach:
    case ExitKind::Hatch: return "exit_hatch";
    }
    return "out";
}

std::vector<float> tideCurve(const Raid& raid, int steps) {
    std::vector<float> h;
    for (int i = 0; i <= steps; ++i) h.push_back(raid.waterAt(static_cast<double>(raid.times().length) * i / steps));
    const auto [low, high] = std::minmax_element(h.begin(), h.end());
    const float from = *low, range = std::max(*high - *low, 0.01f);
    for (float& v : h) v = (v - from) / range;
    return h;
}

} // namespace wl
