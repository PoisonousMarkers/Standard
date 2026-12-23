#include "PackCarried.h"
#include "GunLevels.h"
#include <algorithm>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace wl {

void PackCarried::clear() {
    m_pack.clear();
    m_pack.fit(m_data);
}

bool PackCarried::useUp(const std::string& id) { return m_pack.useUp(id); }

std::optional<Things> PackCarried::read(const Json& things) const {
    int lost = 0;
    try {
        Things t = thingsFrom(things, m_data, lost);
        if (lost > 0) SD_WARN("pack: {} things of a raid no longer exist, and were left out", lost);
        return t;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

Json PackCarried::add(const Json& things) {
    std::optional<Things> t = read(things);
    if (!t) return things;
    // A bigger pack goes on your back, and the one you wear into it: the free kit's is too small for a lost one's things.
    Stack& worn = m_pack.kit.slots[Pack::kPack];
    for (Thing& x : *t) {
        if (x.slot.where != Where::Kit || x.slot.index != Pack::kPack) continue;
        const ItemDef *found = m_data.find(x.stack.item), *on = m_data.find(worn.item);
        if (found && on && found->slots > on->slots) std::swap(x.stack, worn);
    }
    m_pack.fit(m_data);
    const Things left = m_pack.put(m_data, *t);
    m_pack.fit(m_data);
    return toJson(left);
}

Json PackCarried::takeHome(Keeps keeps) {
    return toJson(m_pack.takeHome(keeps == Keeps::All ? Keep::All : keeps == Keeps::PouchAndOwn ? Keep::PouchAndOwn : Keep::Pouch));
}

Json PackCarried::rest() {
    const Things t = m_pack.rest();
    m_pack.fit(m_data);
    return toJson(t);
}

std::vector<PackCarried::Line> PackCarried::lines(const Json& things) const {
    // What you found comes first: the page has no room for all of a full pack.
    // The same thing from two places is one line. A gun with parts is one of its own.
    std::vector<Line> out;
    std::vector<int> counts;
    Things all = read(things).value_or(Things{});
    std::stable_partition(all.begin(), all.end(), [](const Thing& t) { return t.stack.found() > 0; });
    for (const Thing& t : all) {
        const auto* d = m_data.find(t.stack.item);
        std::string name = d ? d->name : t.stack.item;
        if (t.stack.level > 1) name += std::string(" ") + levelName(t.stack.level);
        if (const size_t n = t.stack.mods.size()) name += ", " + std::to_string(n) + (n == 1 ? " part" : " parts");
        const auto same = std::find_if(out.begin(), out.end(), [&](const Line& l) { return l.text == name; });
        if (same == out.end()) {
            out.push_back({std::move(name), t.stack.item});
            counts.push_back(t.stack.count);
        } else {
            counts[static_cast<size_t>(same - out.begin())] += t.stack.count;
        }
    }
    for (size_t i = 0; i < out.size(); ++i)
        if (counts[i] > 1) out[i].text += " x " + std::to_string(counts[i]);
    return out;
}

std::vector<std::string> PackCarried::describe(const Json& things) const {
    std::vector<std::string> out;
    for (Line& l : lines(things)) out.push_back(std::move(l.text));
    return out;
}

// By slots and not as a list, so that a pack that is over its limit comes back as it was.
Json PackCarried::save() const { return {{"worn", m_pack.worn}, {"kit", m_pack.kit.save()}, {"pack", m_pack.bag.save()}, {"pouch", m_pack.pouch.save()}}; }

bool PackCarried::load(const Json& j) {
    Pack p;
    p.moreSlots = m_pack.moreSlots;
    p.moreKg = m_pack.moreKg;
    int lost = 0;
    try {
        p.worn = j.at("worn").get<bool>();
        p.kit.load(j.at("kit"), m_data, lost);
        if (p.kit.slots.size() != Pack::kKitSlots) return false;
        p.fit(m_data);
        p.bag.load(j.at("pack"), m_data, lost);
        p.pouch.load(j.at("pouch"), m_data, lost);
    } catch (const std::exception&) {
        return false;
    }
    if (lost > 0) SD_WARN("pack: {} saved things no longer exist, and were left out", lost);
    p.fit(m_data);
    m_pack = std::move(p);
    return true;
}

} // namespace wl
