#include "Pack.h"
#include "GunLevels.h"
#include "SaveFields.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace wl {

namespace {
constexpr float kHair = 1.0e-3f; // kg: ten times 0.1 is not quite 1
constexpr int kPlenty = 1 << 20;

int fits(float kgLeft, float each) { return each > 0.0f ? std::max(static_cast<int>(std::floor((kgLeft + kHair) / each)), 0) : kPlenty; }
} // namespace

// --- A stack ----------------------------------------------------------------------------------

Stack Stack::split(int n) {
    n = std::clamp(n, 0, std::max(count, 0));
    if (n == 0) return {};
    if (n == count) return std::exchange(*this, {});
    Stack out = *this;
    out.count = n;
    out.free = std::min(free, n);
    out.own = std::max(n - out.free - found(), 0);
    count -= out.count;
    free -= out.free;
    own -= out.own;
    return out;
}

void Stack::join(const Stack& s) {
    if (empty()) {
        *this = s;
        return;
    }
    count += s.count;
    own += s.own;
    free += s.free;
}

float kgOf(const LootData& data, const Stack& s) {
    float kg = data.kg(s.item) * static_cast<float>(s.count);
    for (const std::string& m : s.mods)
        if (const ItemDef* d = data.find(m)) kg += d->fittedKg;
    if (s.rounds > 0)
        if (const ItemDef* a = data.ammoFor(s.item)) kg += a->kg * static_cast<float>(s.rounds);
    return kg;
}

Json toJson(const Stack& s) {
    Json j{{"item", s.item}, {"count", s.count}};
    if (s.own > 0) j["own"] = s.own;
    if (s.free > 0) j["free"] = s.free;
    if (!s.mods.empty()) j["mods"] = s.mods;
    if (s.rounds > 0) j["rounds"] = s.rounds;
    if (s.worn > 0.0f) j["worn"] = s.worn;
    if (s.level > 1) j["level"] = s.level;
    return j;
}

int wholeNumber(const Json& j, int least, int most, const char* what) {
    // An unsigned one above the signed range would come out negative.
    if (!j.is_number_integer() || (j.is_number_unsigned() && j.get<u64>() > static_cast<u64>(std::max(most, 0)))) throw std::runtime_error(what);
    const i64 n = j.get<i64>();
    if (n < least || n > most) throw std::runtime_error(what);
    return static_cast<int>(n);
}

Stack stackFrom(const Json& j, const LootData& data, int& lost) {
    Stack s;
    s.item = j.at("item").get<std::string>();
    s.count = wholeNumber(j.at("count"), 1, 9999, "a count is out of range");
    s.own = wholeNumber(j.value("own", Json(0)), 0, s.count, "more of a stack is marked than there is");
    s.free = wholeNumber(j.value("free", Json(0)), 0, s.count - s.own, "more of a stack is marked than there is");
    s.mods = j.value("mods", std::vector<std::string>());
    s.rounds = wholeNumber(j.value("rounds", Json(0)), 0, 9999, "a gun has an odd number of rounds");
    const Json worn = j.value("worn", Json(0));
    if (!readNumber(worn, s.worn) || s.worn < 0.0f) throw std::runtime_error("a vest is worn by an odd amount");
    s.level = wholeNumber(j.value("level", Json(1)), 1, kMostLevel, "a gun has a level there is not");
    if (!s.plain() && s.count != 1) throw std::runtime_error("a gun with parts or a level and a worn vest are one of a kind");
    const ItemDef* d = data.saved(s.item);
    if (!d) {
        ++lost;
        return {};
    }
    s.item = d->id; // its name today
    s.worn = std::min(s.worn, d->points); // the file may have changed since
    if ((!s.mods.empty() || s.rounds > 0 || s.level > 1) && d->kind != ItemKind::Gun) throw std::runtime_error(s.item + " is no gun, but has parts, rounds or a level");
    std::vector<std::string> places;
    std::erase_if(s.mods, [&](const std::string& m) {
        const ItemDef* part = data.find(m);
        const bool gone = !part || part->kind != ItemKind::Mod || !part->isFor(s.item);
        if (gone) ++lost;
        else if (std::find(places.begin(), places.end(), part->part) != places.end()) throw std::runtime_error("a gun has two parts in one place");
        else places.push_back(part->part);
        return gone;
    });
    return s;
}

// --- What goes where --------------------------------------------------------------------------

const char* takesName(Takes t) {
    static constexpr const char* kNames[] = {"", "Gun", "Tool", "Quick slot", "Pack", "Vest", "Boots"};
    return kNames[static_cast<size_t>(t)];
}

bool suits(Takes t, const ItemDef& d) {
    switch (t) {
    case Takes::Any: return true;
    case Takes::Gun: return d.kind == ItemKind::Gun;
    case Takes::Tool: return d.kind == ItemKind::Tool;
    case Takes::Quick: return d.kind == ItemKind::Aid || d.kind == ItemKind::Gadget || d.quick;
    case Takes::Pack: return d.kind == ItemKind::Pack;
    case Takes::Vest: return d.kind == ItemKind::Wear && d.part == "vest";
    case Takes::Boots: return d.kind == ItemKind::Wear && d.part == "boots";
    }
    return false;
}

float Store::weight(const LootData& data) const {
    float kg = 0.0f;
    for (const Stack& s : slots) kg += kgOf(data, s);
    return kg;
}

bool Store::empty() const {
    return std::all_of(slots.begin(), slots.end(), [](const Stack& s) { return s.empty(); });
}

int Store::count(const std::string& item) const {
    int n = 0;
    for (const Stack& s : slots)
        if (s.item == item) n += s.count;
    return n;
}

int Store::slotRoom(const LootData& data, int slot, const Stack& s, const Stack& there) const {
    const ItemDef* d = data.find(s.item);
    if (!d || !suits(use(slot), *d) || (smallOnly && d->bulky)) return 0;
    if (!there.empty() && (there.item != s.item || !there.plain() || !s.plain())) return 0;
    int most = d->stack;
    if (mostSlotKg > 0.0f) most = std::min(most, fits(mostSlotKg, s.plain() ? d->kg : kgOf(data, s)));
    return std::max(most - there.count, 0);
}

int Store::weightRoom(const LootData& data, float each) const { return mostKg > 0.0f ? fits(mostKg - weight(data), each) : kPlenty; }

int Store::put(const LootData& data, Stack& s, bool really) {
    if (s.empty() || !data.find(s.item)) return 0;
    const int most = std::min(s.count, weightRoom(data, s.plain() ? data.kg(s.item) : kgOf(data, s)));
    int done = 0;
    for (const bool onto : {true, false})
        for (size_t i = 0; i < slots.size() && done < most; ++i) {
            if (slots[i].empty() == onto) continue;
            const int n = std::min(slotRoom(data, static_cast<int>(i), s, slots[i]), most - done);
            if (n <= 0) continue;
            done += n;
            if (really) slots[i].join(s.split(n));
        }
    return done;
}

int Store::room(const LootData& data, const std::string& item, int count) const {
    Stack s{item, count};
    return const_cast<Store*>(this)->put(data, s, false); // changes nothing
}

int Store::add(const LootData& data, const std::string& item, int count) {
    Stack s{item, count};
    return put(data, s, true);
}

int Store::add(const LootData& data, Stack& s) { return put(data, s, true); }

Stack Store::take(int slot, int count) { return valid(slot) ? slots[static_cast<size_t>(slot)].split(count) : Stack{}; }

int move(const LootData& data, Store& from, int slot, Store& to, int target, int count) {
    if (!from.valid(slot) || !to.valid(target) || (&from == &to && slot == target)) return 0;
    Stack &a = from.slots[static_cast<size_t>(slot)], &b = to.slots[static_cast<size_t>(target)];
    count = std::min(count, a.count);
    if (!data.find(a.item) || count <= 0) return 0;
    const bool inside = &from == &to; // the weight stays the same

    if (!b.empty() && (b.item != a.item || !a.plain() || !b.plain())) {
        // In exchange, only as a whole.
        if (!data.find(b.item) || count < a.count) return 0;
        if (to.slotRoom(data, target, a, {}) < a.count || from.slotRoom(data, slot, b, {}) < b.count) return 0;
        const float more = kgOf(data, a) - kgOf(data, b);
        const auto carries = [&](const Store& s, float change) { return change <= 0.0f || s.mostKg <= 0.0f || s.weight(data) + change <= s.mostKg + kHair; };
        if (!inside && (!carries(to, more) || !carries(from, -more))) return 0;
        std::swap(a, b);
        return count;
    }
    int n = std::min(count, to.slotRoom(data, target, a, b));
    if (!inside) n = std::min(n, to.weightRoom(data, a.plain() ? data.kg(a.item) : kgOf(data, a)));
    if (n <= 0) return 0;
    b.join(a.split(n));
    return n;
}

int moveAny(const LootData& data, Store& from, int slot, Store& to, int count) {
    if (!from.valid(slot) || &from == &to) return 0;
    Stack s = from.take(slot, count);
    const int n = to.add(data, s);
    if (!s.empty()) from.slots[static_cast<size_t>(slot)].join(s);
    return n;
}

std::string whyNot(const LootData& data, const Store& from, int slot, const Store& to, int target, int count) {
    if (!from.valid(slot) || !to.valid(target)) return {};
    const Stack &a = from.slots[static_cast<size_t>(slot)], &b = to.slots[static_cast<size_t>(target)];
    const ItemDef *d = data.find(a.item), *e = b.empty() ? nullptr : data.find(b.item);
    if (!d) return {};
    const bool swap = !b.empty() && (b.item != a.item || !a.plain() || !b.plain());
    const auto tooBig = [](const Store& into, const ItemDef& what, int many) {
        return into.smallOnly && (what.bulky || (into.mostSlotKg > 0.0f && what.kg * static_cast<float>(many) > into.mostSlotKg + kHair));
    };
    const auto wrongPlace = [](Takes t, const ItemDef& what) {
        static constexpr const char* kFor[] = {"", "a gun", "a tool", "things to use quickly", "a pack", "a vest", "boots"};
        return "That place is for " + std::string(kFor[static_cast<size_t>(t)]) + ", not " + what.name;
    };
    if (!suits(to.use(target), *d)) return wrongPlace(to.use(target), *d);
    if (tooBig(to, *d, 1)) return "Too big for the dry pouch: " + d->name;
    if (swap && count < a.count) return "That slot is taken";
    if (swap && e && !suits(from.use(slot), *e)) return wrongPlace(from.use(slot), *e);
    if (swap && e && tooBig(from, *e, b.count)) return "Too big for the dry pouch: " + e->name;
    if (swap && (!e || tooBig(to, *d, a.count) || &from == &to)) return "These two can't change places";
    if (!b.empty() && !swap && (b.count >= d->stack || tooBig(to, *d, b.count + 1))) return "That stack is full";
    if (&from != &to && to.mostKg > 0.0f) return "Too heavy for the pack: " + d->name;
    if (e && from.mostKg > 0.0f) return "Too heavy for the pack: " + e->name;
    return "These two can't change places";
}

// --- Parts on guns ----------------------------------------------------------------------------

bool fitPart(const LootData& data, Store& from, int slot, Store& guns, int gun, std::string* why) {
    const auto no = [&](const std::string& text) {
        if (why) *why = text;
        return false;
    };
    if (!from.valid(slot) || !guns.valid(gun)) return no("");
    Stack &part = from.slots[static_cast<size_t>(slot)], &g = guns.slots[static_cast<size_t>(gun)];
    const ItemDef *p = data.find(part.item), *d = data.find(g.item);
    if (!p || !d || p->kind != ItemKind::Mod || d->kind != ItemKind::Gun || g.count != 1) return no("");
    if (!p->isFor(g.item)) return no("That part does not fit the " + d->name);
    if (g.free > 0) return no("The free kit's gun keeps its own parts");
    if (part.free > 0) return no("The free kit's parts can't go on your gun");
    const auto old = std::find_if(g.mods.begin(), g.mods.end(), [&](const std::string& m) {
        const ItemDef* o = data.find(m);
        return o && o->part == p->part;
    });
    // A part that goes on takes the gun's mark, and one that comes off leaves with it.
    if (old == g.mods.end()) {
        g.mods.push_back(part.split(1).item);
        std::sort(g.mods.begin(), g.mods.end());
        return true;
    }
    if (*old == part.item) return no("It is on the gun already");
    // Tried on a copy: the part that comes off may be too big for the pouch, or too heavy.
    Store after = from, hand;
    hand.slots = {Stack{*old, 1, g.own}};
    const Stack on = after.take(slot, 1);
    // Into the slot it left, unless there are more of them: those would change places with it.
    const bool left = after.slots[static_cast<size_t>(slot)].empty();
    if ((!left || move(data, hand, 0, after, slot, 1) == 0) && moveAny(data, hand, 0, after, 1) == 0) return no("No room for the part that comes off");
    *old = on.item;
    std::sort(g.mods.begin(), g.mods.end());
    if (&from == &guns) after.slots[static_cast<size_t>(gun)] = g;
    from.slots = std::move(after.slots);
    return true;
}

std::vector<Stack> stripGun(const LootData& data, Stack& gun) {
    std::vector<Stack> off;
    const ItemDef* d = data.find(gun.item);
    if (!d || d->kind != ItemKind::Gun) return off;
    for (std::string& m : gun.mods) off.push_back({std::move(m), 1, gun.own, gun.free});
    gun.mods.clear();
    if (const ItemDef* a = data.ammoFor(gun.item); a && gun.rounds > 0) {
        for (int n = gun.rounds; n > 0; n -= a->stack) {
            const int c = std::min(n, a->stack);
            off.push_back({a->id, c, gun.own * c, gun.free * c});
        }
        gun.rounds = 0;
    }
    return off;
}

// --- Sorting ----------------------------------------------------------------------------------

const char* orderName(Order o) {
    static constexpr const char* kNames[] = {"Kind", "Name", "Weight", "Count"};
    return kNames[static_cast<size_t>(o)];
}
const char* shelfName(Shelf s) {
    static constexpr const char* kNames[] = {"All", "Guns", "Gear", "Salvage", "Goods", "Papers"};
    return kNames[static_cast<size_t>(s)];
}

bool onShelf(Shelf s, ItemKind k) {
    switch (k) {
    case ItemKind::Gun:
    case ItemKind::Mod:
    case ItemKind::Ammo: return s == Shelf::All || s == Shelf::Guns;
    case ItemKind::Aid:
    case ItemKind::Gadget:
    case ItemKind::Tool:
    case ItemKind::Key:
    case ItemKind::Pack:
    case ItemKind::Wear: return s == Shelf::All || s == Shelf::Gear;
    case ItemKind::Scrap:
    case ItemKind::Part:
    case ItemKind::Core:
    case ItemKind::Power: return s == Shelf::All || s == Shelf::Salvage;
    case ItemKind::Goods: return s == Shelf::All || s == Shelf::Goods;
    case ItemKind::Plan:
    case ItemKind::Page: return s == Shelf::All || s == Shelf::Papers;
    case ItemKind::Count: break;
    }
    return false;
}

std::vector<int> listed(const LootData& data, const Store& s, Shelf shelf, Order order) {
    struct Row {
        int slot, kind;
        size_t place; // in items.json, which keeps what belongs together together
        const std::string* name;
        float kg;
        int count;
    };
    // What a player would reach for first comes first.
    static constexpr ItemKind kFirst[] = {ItemKind::Gun, ItemKind::Mod, ItemKind::Ammo, ItemKind::Aid, ItemKind::Gadget, ItemKind::Tool, ItemKind::Key, ItemKind::Pack,
                                          ItemKind::Wear, ItemKind::Core, ItemKind::Power, ItemKind::Part, ItemKind::Scrap, ItemKind::Goods, ItemKind::Plan, ItemKind::Page};
    static_assert(std::size(kFirst) == static_cast<size_t>(ItemKind::Count));
    std::vector<Row> rows;
    for (size_t i = 0; i < s.slots.size(); ++i) {
        const Stack& at = s.slots[i];
        const ItemDef* d = at.empty() ? nullptr : data.find(at.item);
        if (!d || !onShelf(shelf, d->kind)) continue;
        rows.push_back({static_cast<int>(i), static_cast<int>(std::find(std::begin(kFirst), std::end(kFirst), d->kind) - std::begin(kFirst)),
                        static_cast<size_t>(d - data.items.data()), &d->name, kgOf(data, at), at.count});
    }
    std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
        if (order == Order::Name && *a.name != *b.name) return *a.name < *b.name;
        if (order == Order::Weight && a.kg != b.kg) return a.kg > b.kg;
        if (order == Order::Count && a.count != b.count) return a.count > b.count;
        if (a.kind != b.kind) return a.kind < b.kind;
        if (a.place != b.place) return a.place < b.place;
        return a.count > b.count;
    });
    std::vector<int> out;
    for (const Row& r : rows) out.push_back(r.slot);
    return out;
}

void tidy(const LootData& data, Store& s, Order order) {
    if (!s.takes.empty()) return;
    // Onto the first of the same that has room, as `add` does. Weight stays the same, so only a slot's own limits count.
    for (size_t i = 0; i < s.slots.size(); ++i)
        for (size_t k = 0; k < i && !s.slots[i].empty(); ++k)
            // Only what can lie in one stack: a gun with parts or a level would change places instead.
            if (s.slots[k].item == s.slots[i].item && s.slots[k].plain() && s.slots[i].plain()) move(data, s, static_cast<int>(i), s, static_cast<int>(k), s.slots[i].count);
    std::vector<Stack> sorted;
    for (const int i : listed(data, s, Shelf::All, order)) sorted.push_back(std::exchange(s.slots[static_cast<size_t>(i)], {}));
    for (Stack& left : s.slots) // of items that no longer exist: kept, at the end
        if (!left.empty() && !data.find(left.item)) sorted.push_back(std::move(left));
    sorted.resize(s.slots.size());
    s.slots = std::move(sorted);
}

// --- Saving -----------------------------------------------------------------------------------

Json Store::save() const {
    Json j = Json::array();
    for (size_t i = 0; i < slots.size(); ++i)
        if (!slots[i].empty()) {
            j.push_back(toJson(slots[i]));
            j.back()["slot"] = i;
        }
    return j;
}

void Store::load(const Json& j, const LootData& data, int& lost) {
    if (!j.is_array()) throw std::runtime_error("slots are not a list");
    std::vector<Stack> read(slots.size());
    for (const Json& s : j) {
        const int slot = wholeNumber(s.at("slot"), 0, 9999, "a slot has a number out of range");
        Stack stack = stackFrom(s, data, lost);
        if (stack.empty()) continue;
        if (static_cast<size_t>(slot) >= read.size()) read.resize(static_cast<size_t>(slot) + 1); // saved with a bigger pack
        if (!read[static_cast<size_t>(slot)].empty()) throw std::runtime_error("two things in one slot");
        if (!suits(use(slot), *data.find(stack.item))) throw std::runtime_error(stack.item + " is in a place that is not for it");
        read[static_cast<size_t>(slot)] = std::move(stack);
    }
    slots = std::move(read);
}

namespace {
constexpr const char* kWhere[] = {"pack", "pouch", "case", "kit", "storage"};
} // namespace

Json toJson(const Things& things) {
    Json j = Json::array();
    for (const Thing& t : things) {
        j.push_back(toJson(t.stack));
        j.back()["where"] = kWhere[static_cast<size_t>(t.slot.where)];
        j.back()["slot"] = t.slot.index;
    }
    return j;
}

Things thingsFrom(const Json& j, const LootData& data, int& lost) {
    if (!j.is_array()) throw std::runtime_error("the things are not a list");
    Things out;
    for (const Json& t : j) {
        const std::string where = t.value("where", std::string("pack"));
        const auto* w = std::find(std::begin(kWhere), std::end(kWhere), where);
        if (w == std::end(kWhere)) throw std::runtime_error("there is no place \"" + where + "\"");
        Thing thing{{static_cast<Where>(w - std::begin(kWhere)), t.value("slot", 0)}, stackFrom(t, data, lost)};
        if (!thing.stack.empty()) out.push_back(std::move(thing));
    }
    return out;
}

// --- What you have on you ---------------------------------------------------------------------

Pack::Pack() {
    kit.takes = {Takes::Gun, Takes::Gun, Takes::Tool, Takes::Quick, Takes::Quick, Takes::Quick, Takes::Pack, Takes::Vest, Takes::Boots};
    kit.slots.resize(kKitSlots);
}

void Pack::fit(const LootRules& r) {
    const auto size = [](Store& s, int want) {
        const size_t most = static_cast<size_t>(std::max(want, 0));
        while (s.slots.size() > most) {
            const auto free = std::find_if(s.slots.rbegin(), s.slots.rend(), [](const Stack& x) { return x.empty(); });
            if (free == s.slots.rend()) return; // all still in use
            s.slots.erase(std::next(free).base());
        }
        s.slots.resize(most);
    };
    size(bag, r.packSlots + moreSlots);
    size(pouch, r.pouchSlots);
    carries = r.packKg + moreKg;
    bag.mostKg = r.weightIsLimit ? carries : 0.0f;
    pouch.mostSlotKg = r.pouchSlotKg;
    pouch.smallOnly = true;
}

void Pack::fit(const LootData& data) {
    LootRules r = data.rules;
    if (worn) {
        const ItemDef* on = data.find(kit.slots[kPack].item);
        r.packSlots = on ? on->slots : r.pocketSlots;
        r.packKg = on ? on->most : r.pocketKg;
    }
    fit(r);
    // "Inside": what you wear and hold uses up part of the limit. Never all of it, because 0 means no limit.
    if (r.kitWeight == LootRules::KitWeight::Inside) {
        carries = std::max(carries - kit.weight(data), 0.01f);
        if (bag.mostKg > 0.0f) bag.mostKg = carries;
    }
}

float Pack::load(const LootData& data) const {
    return weight(data) + (data.rules.kitWeight == LootRules::KitWeight::None ? 0.0f : kit.weight(data));
}

int Pack::count(const std::string& item) const { return kit.count(item) + bag.count(item) + pouch.count(item); }

bool Pack::useUp(const std::string& item, int n) {
    if (n <= 0 || count(item) < n) return false;
    for (Store* s : {&kit, &bag, &pouch})
        for (Stack& at : s->slots)
            if (at.item == item) n -= at.split(n).count;
    return true;
}

Store* Pack::store(Where w) {
    switch (w) {
    case Where::Pack: return &bag;
    case Where::Pouch: return &pouch;
    case Where::Kit: return &kit;
    default: return nullptr;
    }
}

Things Pack::all() const {
    Things out;
    for (const auto& [where, store] : {std::pair{Where::Kit, &kit}, std::pair{Where::Pouch, &pouch}, std::pair{Where::Pack, &bag}})
        for (size_t i = 0; i < store->slots.size(); ++i)
            if (!store->slots[i].empty()) out.push_back({{where, static_cast<int>(i)}, store->slots[i]});
    return out;
}

void Pack::clear() {
    for (Store* s : {&bag, &pouch, &kit})
        for (Stack& at : s->slots) at = {};
}

Things Pack::put(const LootData& data, const Things& things) {
    Things left;
    // What you wear first: a pack decides how much the rest may be.
    for (const bool wear : {true, false})
        for (Thing t : things) {
            if ((t.slot.where == Where::Kit) != wear) continue;
            Store* s = store(t.slot.where);
            if (s && s->valid(t.slot.index) && s->slots[static_cast<size_t>(t.slot.index)].empty()) {
                Store one;
                one.slots = {std::move(t.stack)};
                move(data, one, 0, *s, t.slot.index, one.slots[0].count);
                t.stack = std::move(one.slots[0]);
            }
            for (Store* other : {s, &bag})
                if (other && !t.stack.empty()) other->add(data, t.stack);
            if (wear) fit(data);
            if (!t.stack.empty()) left.push_back(std::move(t));
        }
    return left;
}

void Pack::mark() {
    for (Store* s : {&bag, &pouch, &kit})
        for (Stack& at : s->slots) at.own = at.count - at.free;
}

Things Pack::takeHome(Keep keep) {
    Things out;
    for (const Thing& t : all()) {
        Stack& at = store(t.slot.where)->slots[static_cast<size_t>(t.slot.index)];
        at.split(at.free); // handed back
        if (at.empty()) continue;
        at.worn = 0.0f;
        if (keep == Keep::All || t.slot.where == Where::Pouch) {
            out.push_back({t.slot, std::exchange(at, {})});
        } else if (keep == Keep::PouchAndOwn && at.own > 0) {
            Stack found = at.split(at.found());
            out.push_back({t.slot, std::exchange(at, std::move(found))});
        }
    }
    return out;
}

Things Pack::rest() {
    Things out;
    for (Thing& t : all()) {
        t.stack.split(t.stack.free);
        t.stack.worn = 0.0f;
        if (!t.stack.empty()) out.push_back(std::move(t));
    }
    clear();
    return out;
}

std::vector<Stack> Pack::lose() {
    std::vector<Stack> gone;
    for (Store* s : {&bag, &kit})
        for (Stack& at : s->slots) {
            at.split(at.free);
            if (!at.empty()) gone.push_back(std::exchange(at, {}));
        }
    return gone;
}

} // namespace wl
