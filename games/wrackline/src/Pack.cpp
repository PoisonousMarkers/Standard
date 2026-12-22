#include "Pack.h"
#include <algorithm>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace wl {

namespace {
constexpr float kHair = 1.0e-3f; // kg: ten times 0.1 is not quite 1

int fits(float kgLeft, float each) { return each > 0.0f ? std::max(static_cast<int>(std::floor((kgLeft + kHair) / each)), 0) : 1 << 20; }
} // namespace

float Store::weight(const LootData& data) const {
    float kg = 0.0f;
    for (const Stack& s : slots) kg += data.kg(s.item) * static_cast<float>(s.count);
    return kg;
}

bool Store::empty() const {
    return std::all_of(slots.begin(), slots.end(), [](const Stack& s) { return s.empty(); });
}

int Store::slotRoom(const ItemDef& d, const Stack& s) const {
    if (smallOnly && d.bulky) return 0;
    if (!s.empty() && s.item != d.id) return 0;
    int most = d.stack;
    if (mostSlotKg > 0.0f) most = std::min(most, fits(mostSlotKg, d.kg));
    return std::max(most - s.count, 0);
}

int Store::weightRoom(const LootData& data, const ItemDef& d) const { return mostKg > 0.0f ? fits(mostKg - weight(data), d.kg) : 1 << 20; }

int Store::room(const LootData& data, const std::string& item, int count) const {
    const ItemDef* d = data.find(item);
    if (!d || count <= 0) return 0;
    int n = 0;
    for (const Stack& s : slots) n = std::min(n + slotRoom(*d, s), count);
    return std::min(n, weightRoom(data, *d));
}

int Store::add(const LootData& data, const std::string& item, int count) {
    const ItemDef* d = data.find(item);
    const int all = room(data, item, count);
    int left = all;
    for (const bool onto : {true, false})
        for (Stack& s : slots) {
            if (left <= 0) return all;
            if (s.empty() == onto) continue;
            const int n = std::min(slotRoom(*d, s), left);
            if (n <= 0) continue;
            s = {item, s.count + n};
            left -= n;
        }
    return all;
}

Stack Store::take(int slot, int count) {
    if (!valid(slot)) return {};
    Stack& s = slots[static_cast<size_t>(slot)];
    const Stack out{s.item, std::clamp(count, 0, s.count)};
    s.count -= out.count;
    if (s.empty()) s = {};
    return out.empty() ? Stack{} : out;
}

int move(const LootData& data, Store& from, int slot, Store& to, int target, int count) {
    if (!from.valid(slot) || !to.valid(target) || (&from == &to && slot == target)) return 0;
    Stack &a = from.slots[static_cast<size_t>(slot)], &b = to.slots[static_cast<size_t>(target)];
    const ItemDef* d = data.find(a.item);
    count = std::min(count, a.count);
    if (!d || count <= 0) return 0;
    const bool inside = &from == &to; // the weight stays the same

    if (!b.empty() && b.item != a.item) {
        // In exchange, only as a whole.
        const ItemDef* e = data.find(b.item);
        if (!e || count < a.count) return 0;
        if (to.slotRoom(*d, {}) < a.count || from.slotRoom(*e, {}) < b.count) return 0;
        const float more = d->kg * static_cast<float>(a.count) - e->kg * static_cast<float>(b.count);
        const auto carries = [&](const Store& s, float change) { return change <= 0.0f || s.mostKg <= 0.0f || s.weight(data) + change <= s.mostKg + kHair; };
        if (!inside && (!carries(to, more) || !carries(from, -more))) return 0;
        std::swap(a, b);
        return count;
    }
    int n = std::min(count, to.slotRoom(*d, b));
    if (!inside) n = std::min(n, to.weightRoom(data, *d));
    if (n <= 0) return 0;
    b = {a.item, b.count + n};
    from.take(slot, n);
    return n;
}

int moveAny(const LootData& data, Store& from, int slot, Store& to, int count) {
    if (!from.valid(slot) || &from == &to) return 0;
    const Stack s = from.slots[static_cast<size_t>(slot)];
    const int n = to.add(data, s.item, std::min(count, s.count));
    from.take(slot, n);
    return n;
}

// --- Saving -----------------------------------------------------------------------------------

Json Store::save() const {
    Json j = Json::array();
    for (size_t i = 0; i < slots.size(); ++i)
        if (!slots[i].empty()) j.push_back({{"slot", i}, {"item", slots[i].item}, {"count", slots[i].count}});
    return j;
}

void Store::load(const Json& j, const LootData& data, int& lost) {
    if (!j.is_array()) throw std::runtime_error("slots are not a list");
    std::vector<Stack> read(slots.size());
    for (const Json& s : j) {
        const int slot = s.at("slot").get<int>(), count = s.at("count").get<int>();
        const std::string item = s.at("item").get<std::string>();
        if (slot < 0 || slot > 999 || count < 1 || count > 9999) throw std::runtime_error("a slot has a number out of range");
        if (!data.find(item)) {
            ++lost;
            continue;
        }
        if (static_cast<size_t>(slot) >= read.size()) read.resize(static_cast<size_t>(slot) + 1); // saved with a bigger pack
        if (!read[static_cast<size_t>(slot)].empty()) throw std::runtime_error("two things in one slot");
        read[static_cast<size_t>(slot)] = {item, count};
    }
    slots = std::move(read);
}

// --- The pack ---------------------------------------------------------------------------------

void Pack::fit(const LootRules& r) {
    const auto size = [](Store& s, int want) {
        size_t n = static_cast<size_t>(std::max(want, 0));
        for (size_t i = n; i < s.slots.size(); ++i)
            if (!s.slots[i].empty()) n = i + 1; // still in use
        s.slots.resize(n);
    };
    size(bag, r.packSlots);
    size(pouch, r.pouchSlots);
    bag.mostKg = r.weightIsLimit ? r.packKg : 0.0f;
    pouch.mostSlotKg = r.pouchSlotKg;
    pouch.smallOnly = true;
}

std::vector<Stack> Pack::lose() {
    std::vector<Stack> gone;
    for (Stack& s : bag.slots)
        if (!s.empty()) gone.push_back(std::exchange(s, {}));
    return gone;
}

} // namespace wl
