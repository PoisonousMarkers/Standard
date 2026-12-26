#include "Home.h"
#include "SaveVersion.h"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace wl {

namespace {
constexpr int kHomeVersion = 1, kMostRaids = 1000000000;
void unmark(Stack& s) { s.own = s.free = 0; }

// Whether nothing can be made of the file. One from a newer version of the game is whole, and not to be replaced.
bool damaged(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return true;
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return !Json::parse(text, nullptr, false).is_object();
}
} // namespace

Home::Home(const LootData& data) : m_data(data) {
    pack.worn = true;
    fit();
}

void Home::fit() {
    size_t used = 0;
    for (size_t i = 0; i < storage.slots.size(); ++i)
        if (!storage.slots[i].empty()) used = i + 1;
    storage.slots.resize(std::max(used, static_cast<size_t>(limit())));
    // Over the limit, a slot that came free is one less, not room for more.
    for (size_t i = storage.slots.size(); limit() > 0 && i-- > 0 && storage.slots.size() > static_cast<size_t>(limit());)
        if (storage.slots[i].empty()) storage.slots.erase(storage.slots.begin() + static_cast<std::ptrdiff_t>(i));
    pack.fit(m_data);
}

// --- By item ----------------------------------------------------------------------------------

int Home::count(const std::string& item) const {
    int n = 0;
    for (const Stack& s : storage.slots)
        if (s.item == item && !s.worked()) n += s.count;
    return n;
}

int Home::room(const std::string& item, int n) const {
    if (!m_data.find(item) || n <= 0) return 0;
    return limit() == 0 ? n : storage.room(m_data, item, n);
}

int Home::store(Stack& s) {
    const int before = s.count;
    storage.add(m_data, s);
    while (!s.empty() && limit() == 0 && m_data.find(s.item)) {
        storage.slots.emplace_back();
        if (storage.add(m_data, s) == 0) break;
    }
    return before - s.count;
}

int Home::add(const std::string& item, int n) {
    if (n <= 0) return 0;
    Stack s{item, n};
    return store(s);
}

void Home::giveBack(Stack s) {
    s.split(s.free);
    unmark(s);
    store(s);
    while (!s.empty()) { // over the limit
        storage.slots.emplace_back();
        if (storage.add(m_data, s) == 0) storage.slots.back() = std::exchange(s, {}); // of a kind nobody knows: kept all the same
    }
}

bool Home::take(const std::string& item, int n) {
    if (n <= 0 || count(item) < n) return false;
    std::vector<Stack> rounds;
    // The smallest stacks first, so that slots come free.
    while (n > 0) {
        Stack* least = nullptr;
        for (Stack& s : storage.slots)
            if (s.item == item && !s.worked() && (!least || s.count < least->count)) least = &s;
        Stack out = least->split(n);
        n -= out.count;
        for (Stack& r : stripGun(m_data, out)) rounds.push_back(std::move(r)); // its rounds stay yours
    }
    for (Stack& r : rounds) giveBack(std::move(r));
    fit();
    return true;
}

Stack Home::takeSlot(int slot, int n) {
    Stack out = storage.take(slot, n);
    fit();
    return out;
}

// --- By slot ----------------------------------------------------------------------------------

Store* Home::store(Where w) { return w == Where::Storage ? &storage : pack.store(w); }

Stack Home::at(const Slot& s) const {
    const Store* from = const_cast<Home*>(this)->store(s.where);
    return from && from->valid(s.index) ? from->slots[static_cast<size_t>(s.index)] : Stack{};
}

int Home::toStorage(const Slot& from, int count) {
    Store* a = store(from.where);
    if (!a) return 0;
    Stack s = a->take(from.index, count);
    if (s.empty()) return 0;
    const int all = s.count, back = s.free;
    s.split(s.free);
    unmark(s);
    if (back > 0) notice = "Handed back: it is the free kit's";
    if (!s.empty()) store(s);
    const int left = s.count;
    if (left > 0) {
        a->slots[static_cast<size_t>(from.index)].join(s);
        notice = "The storage is full";
    }
    fit();
    return all - left;
}

int Home::move(const Slot& from, const Slot& to, int count) {
    Store *a = store(from.where), *b = store(to.where);
    const Stack s = at(from), there = at(to);
    if (!a || !b || s.empty() || count <= 0 || from == to) return 0;
    const ItemDef *d = m_data.find(s.item), *e = m_data.find(there.item);
    if (!d) return 0;
    if (d->kind == ItemKind::Mod && e && e->kind == ItemKind::Gun && (to.where != Where::Storage || d->isFor(e->id))) {
        std::string why;
        const bool ok = fitPart(m_data, *a, from.index, *b, to.index, &why);
        notice = ok ? "Fitted: " + d->name : why;
        fit();
        return ok ? 1 : 0;
    }
    if (to.where == Where::Storage) return from.where == Where::Storage ? 0 : toStorage(from, count);
    if (!b->valid(to.index)) return 0;

    // What was the free kit's in that place goes back to the town, not into the storage.
    Stack& target = b->slots[static_cast<size_t>(to.index)];
    if (from.where == Where::Storage && there.free > 0 && (there.item != s.item || !s.plain() || there.count >= d->stack)) target.split(there.free);
    const int n = wl::move(m_data, *a, from.index, *b, to.index, count);
    if (n == 0) {
        target = there;
        notice = whyNot(m_data, *a, from.index, *b, to.index, count);
    } else if (from.where == Where::Storage) {
        unmark(a->slots[static_cast<size_t>(from.index)]);
    }
    fit();
    return n;
}

int Home::moveAny(const Slot& from, Where to, int count) {
    if (to == Where::Storage) return from.where == Where::Storage ? 0 : toStorage(from, count);
    Store *a = store(from.where), *b = store(to);
    const Stack s = at(from);
    if (!a || !b || a == b || s.empty()) return 0;
    const int n = wl::moveAny(m_data, *a, from.index, *b, count);
    if (n == 0) {
        const ItemDef* d = m_data.find(s.item);
        notice = std::string(to == Where::Kit ? "No free place for: " : to == Where::Pouch ? "Does not fit the dry pouch: " : "No room in the pack: ") + (d ? d->name : s.item);
    }
    fit();
    return n;
}

int Home::send(const Slot& from, int count) {
    if (from.where != Where::Storage) return toStorage(from, count);
    const Stack s = at(from);
    const ItemDef* d = m_data.find(s.item);
    if (!d) return 0;
    const auto place = [&](int i) { return Slot{Where::Kit, i}; };
    if (d->kind == ItemKind::Mod) // onto the gun you take along
        for (int i = Pack::kGuns; i < Pack::kTool; ++i)
            if (const Stack gun = at(place(i)); d->isFor(gun.item) && gun.free == 0 && std::find(gun.mods.begin(), gun.mods.end(), s.item) == gun.mods.end()) return move(from, place(i), 1);
    if (pack.kit.room(m_data, s.item, 1) > 0) return moveAny(from, Where::Kit, count);
    // Places there is only one of: change what is there.
    for (const int i : {Pack::kTool, Pack::kPack, Pack::kVest, Pack::kBoots})
        if (suits(pack.kit.use(i), *d)) return move(from, place(i), 1);
    return moveAny(from, Where::Pack, count);
}

bool Home::fitOn(const Slot& gun, const std::string& place, const std::string& part, std::string* why) {
    const auto no = [&](const std::string& text) {
        if (why) *why = text;
        return false;
    };
    Store* with = store(gun.where);
    if (!with || !with->valid(gun.index)) return no("");
    if (!part.empty()) {
        for (const Where w : {Where::Storage, Where::Pack, Where::Pouch}) {
            const Store& from = *store(w);
            for (size_t i = 0; i < from.slots.size(); ++i) {
                if (from.slots[i].empty() || from.slots[i].item != part) continue;
                if (move({w, static_cast<int>(i)}, gun, 1) > 0) return notice.clear(), true;
                return no(std::exchange(notice, {}));
            }
        }
        return no("You have none left");
    }
    Stack& g = with->slots[static_cast<size_t>(gun.index)];
    const auto on = std::find_if(g.mods.begin(), g.mods.end(), [&](const std::string& m) {
        const ItemDef* d = m_data.find(m);
        return d && d->part == place;
    });
    if (on == g.mods.end()) return no("It has its standard part already");
    if (g.free > 0) return no("The free kit's gun keeps its own parts");
    const std::string id = *on;
    if (room(id, 1) == 0) return no("The storage is full");
    g.mods.erase(on); // before the storage grows, which moves its slots
    add(id, 1);
    return true;
}

void Home::strip(const Slot& gun) {
    Store* s = store(gun.where);
    if (!s || !s->valid(gun.index)) return;
    std::vector<Stack> off = stripGun(m_data, s->slots[static_cast<size_t>(gun.index)]);
    for (Stack& o : off) giveBack(std::move(o));
    if (!off.empty()) notice = "Parts and rounds are in the storage";
    fit();
}

void Home::putAway() {
    for (Thing& t : pack.all()) giveBack(std::move(t.stack));
    pack.clear();
    fit();
}

void Home::freeKit() {
    putAway();
    std::vector<Stack> rest;
    for (const LootRules::KitItem& k : m_data.rules.freeKit) {
        Stack s{k.item, k.count, 0, k.count};
        pack.kit.add(m_data, s);
        if (!s.empty()) rest.push_back(std::move(s));
    }
    fit(); // now that the pack is on
    for (Stack& s : rest) pack.bag.add(m_data, s);
    fit();
}

void Home::packUp(const std::string& item, int count) {
    for (size_t i = 0; i < storage.slots.size() && count > 0;) {
        const int sent = storage.slots[i].item == item ? send({Where::Storage, static_cast<int>(i)}, std::min(count, storage.slots[i].count)) : 0;
        count -= sent;
        if (sent == 0) ++i; // else another may stand there now
    }
    notice.clear();
}

void Home::packAmmo() {
    const ItemDef* previous = nullptr;
    int moved = 0;
    bool stocked = false;
    for (int slot = Pack::kGuns; slot < Pack::kTool; ++slot) {
        const ItemDef* ammo = m_data.ammoFor(pack.kit.slots[static_cast<size_t>(slot)].item);
        if (!ammo || ammo == previous) continue;
        previous = ammo;
        const int before = storage.count(ammo->id);
        if (before == 0) continue;
        stocked = true;
        packUp(ammo->id, ammo->stack);
        moved += before - storage.count(ammo->id);
    }
    if (moved > 0) notice = "Packed " + std::to_string(moved) + (moved == 1 ? " round" : " rounds");
    else if (!previous) notice = "Equip a gun first";
    else notice = stocked ? "No room for ammo" : "No matching ammo in storage";
}

bool Home::hasFreeKit() const {
    const Things all = pack.all();
    return std::any_of(all.begin(), all.end(), [](const Thing& t) { return t.stack.free > 0; });
}

int Home::sameAgain() {
    const Things want = m_last;
    putAway();
    int missing = 0;
    Things ready;
    for (const Thing& t : want) {
        Stack got{t.stack.item, 0};
        const int mine = t.stack.count - t.stack.free;
        const ItemDef* d = m_data.find(t.stack.item);
        if (!d) continue;
        if (d->kind == ItemKind::Gun && mine > 0) {
            // The very same one if it is there, else one like it: its level first, it cost the most.
            Stack* best = nullptr;
            const auto like = [&](const Stack& s) { return (s.level == t.stack.level ? 2 : 0) + (s.mods == t.stack.mods ? 1 : 0); };
            for (Stack& s : storage.slots)
                if (s.item == t.stack.item && (!best || like(s) > like(*best))) best = &s;
            if (best) got = best->split(1);
        } else {
            for (Stack& s : storage.slots)
                if (s.item == t.stack.item && got.count < mine) got.join(s.split(mine - got.count));
        }
        if (got.count < mine) ++missing;
        if (t.stack.free > 0) got.join(Stack{t.stack.item, t.stack.free, 0, t.stack.free});
        if (!got.empty()) ready.push_back({t.slot, std::move(got)});
    }
    fit();
    for (Thing& t : pack.put(m_data, ready)) giveBack(std::move(t.stack));
    fit();
    notice = missing == 0 ? "The same as last time" : std::to_string(missing) + (missing == 1 ? " thing is" : " things are") + " missing or short";
    return missing;
}

// --- Out and back -----------------------------------------------------------------------------

Pack Home::setOut() {
    if (m_isOut) {
        Pack nothing;
        nothing.worn = true;
        return nothing;
    }
    pack.mark();
    Pack p = pack;
    m_last = m_out = p.all();
    m_raid = m_raid < kMostRaids ? m_raid + 1 : 1;
    m_isOut = true;
    pack.clear();
    fit();
    return p;
}

bool Home::setOutLent() {
    if (m_isOut) return false;
    m_out.clear();
    m_raid = m_raid < kMostRaids ? m_raid + 1 : 1;
    return m_isOut = true;
}

bool Home::comeBack(int raid, const Things& things) {
    if (!m_isOut || raid != m_raid) return false;
    Things kit;
    for (Thing t : things) {
        t.stack.split(t.stack.free);
        unmark(t.stack);
        if (t.stack.empty()) continue;
        if (t.slot.where == Where::Kit) kit.push_back(std::move(t));
        else giveBack(std::move(t.stack));
    }
    for (Thing& t : pack.put(m_data, kit)) giveBack(std::move(t.stack));
    m_out.clear();
    m_isOut = false;
    fit();
    return true;
}

bool Home::callOff() {
    if (!m_isOut) return false;
    for (Thing& t : m_out) t.stack.own = 0;
    for (Thing& t : pack.put(m_data, m_out)) giveBack(std::move(t.stack));
    m_out.clear();
    m_isOut = false;
    fit();
    return true;
}

// --- Saving -----------------------------------------------------------------------------------

Json Home::save() const {
    return {{"version", kHomeVersion}, {"storage", storage.save()}, {"ready", toJson(pack.all())}, {"last", toJson(m_last)}, {"raid", m_raid}, {"out", m_isOut}, {"with", toJson(m_out)}};
}

bool Home::load(const Json& j, std::string* error) {
    Home read(m_data);
    read.moreRoom = moreRoom;
    read.pack.moreSlots = pack.moreSlots;
    read.pack.moreKg = pack.moreKg;
    read.fit();
    int lost = 0;
    if (!j.is_null()) try {
            if (j.at("version").get<int>() != kHomeVersion) throw std::runtime_error("it is from another version");
            read.storage.load(j.at("storage"), m_data, lost);
            const Things ready = thingsFrom(j.at("ready"), m_data, lost);
            read.m_last = thingsFrom(j.at("last"), m_data, lost);
            read.m_out = thingsFrom(j.at("with"), m_data, lost);
            read.m_raid = wholeNumber(j.at("raid"), 0, kMostRaids, "the raid has an odd number");
            read.m_isOut = j.at("out").get<bool>();
            for (const Thing& t : read.pack.put(m_data, ready)) read.giveBack(t.stack);
        } catch (const std::exception& e) {
            if (error) *error = std::string("the storage could not be read: ") + e.what();
            return false;
        }
    if (lost > 0) SD_WARN("home: {} saved stacks or parts are of items that no longer exist, and were left out", lost);
    become(read);
    fit();
    return true;
}

void Home::become(const Home& other) {
    storage = other.storage;
    pack = other.pack;
    m_last = other.m_last;
    m_out = other.m_out;
    m_raid = other.m_raid;
    m_isOut = other.m_isOut;
}

// --- The file ---------------------------------------------------------------------------------

void HomeFile::add(Home& home) {
    add({"home", [&home] { return home.save(); }, [&home](const Json& j, std::string* error) { return home.load(j, error); },
         [&home] { return [&home, was = home] { home.become(was); }; }});
}

bool HomeFile::exists() const { return m_saves.exists(m_slot) || m_saves.hasBackup(m_slot); }

bool HomeFile::save(std::string* error, JobSystem* later) {
    if (m_locked) {
        if (error) *error = "the file on disk could not be read, so it is not written over";
        return false;
    }
    SaveData d;
    Json all = m_unknown;
    for (const Section& s : m_sections) all[s.name] = s.save();
    d.game["sections"] = std::move(all);
    d.meta.summary = summary;
    d.meta.dataOnly = true;
    d.meta.gameVersion = m_versions ? m_versions->write : m_saves.gameVersion(); // write() leaves that to us
    if (later) {
        m_saves.writeLater(m_slot, std::move(d), *later);
        return true;
    }
    const SaveResult r = m_saves.write(m_slot, std::move(d));
    if (!r && error) *error = r.error;
    return r.ok();
}

bool HomeFile::give(const Json& all, std::string* error) {
    std::vector<std::function<void()>> back;
    for (const Section& s : m_sections) back.push_back(s.hold ? s.hold() : [&s, was = s.save()] { s.load(was, nullptr); });
    for (size_t i = 0; i < m_sections.size(); ++i) {
        const Section& s = m_sections[i];
        std::string why;
        bool ok = false;
        try {
            const auto at = all.find(s.name);
            ok = s.load(at == all.end() ? Json() : *at, &why);
        } catch (const std::exception& e) {
            why = e.what();
        }
        if (ok) continue;
        for (size_t k = 0; k < i; ++k) back[k](); // this one has changed nothing
        if (error) *error = s.name + ": " + why;
        return false;
    }
    m_unknown = Json::object();
    for (const auto& [name, value] : all.items())
        if (std::none_of(m_sections.begin(), m_sections.end(), [&](const Section& s) { return s.name == name; })) m_unknown[name] = value;
    return true;
}

bool HomeFile::startNew(std::string* error) {
    if (!give(Json::object(), error)) return false;
    m_locked = false;
    return true;
}

bool HomeFile::load(std::string* error) {
    if (!m_saves.exists(m_slot) && !m_saves.hasBackup(m_slot)) return startNew(error);
    std::optional<SaveVersion> ours;
    if (m_versions) ours.emplace(m_saves, m_versions->newest, m_versions->oldest);
    SaveData d;
    std::string note;
    SaveResult r = m_saves.read(m_slot, d);
    if (!r && m_saves.hasBackup(m_slot) && damaged(m_saves.pathOf(m_slot))) {
        note = r.error;
        if (r = m_saves.restoreBackup(m_slot); r) r = m_saves.read(m_slot, d);
        if (r) note = "The file was damaged, so this is the one saved before it (" + note + ")";
    }
    std::string why = r.error;
    if (r) {
        const auto all = d.game.find("sections");
        if (all == d.game.end() || !all->is_object()) why = "it holds nothing from home";
        else if (give(*all, &why)) {
            m_locked = false;
            if (error) *error = note;
            return true;
        }
    }
    m_locked = true;
    if (error) *error = why;
    return false;
}

} // namespace wl
