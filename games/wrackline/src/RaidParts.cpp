#include "RaidParts.h"
#include <algorithm>
#include <exception>
#include <sstream>

namespace wl {

Json toSave(const vec3& v) { return Json::array({v.x, v.y, v.z}); }

bool fromSave(const Json& j, vec3& out) {
    if (!j.is_array() || j.size() != 3 || !j[0].is_number() || !j[1].is_number() || !j[2].is_number()) return false;
    out = {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
    return true;
}

std::string saveRandom(const std::mt19937& rng) {
    std::ostringstream s;
    s << rng;
    return s.str();
}

bool loadRandom(const std::string& text, std::mt19937& rng) {
    std::istringstream s(text);
    std::mt19937 next;
    try { // text that is no state fails the stream, but with Visual C++ it throws
        if (!(s >> next)) return false;
    } catch (const std::exception&) {
        return false;
    }
    rng = next;
    return true;
}

// --- Tide -------------------------------------------------------------------------------------

float StandInTide::height(double seconds) const {
    const auto ease = [](double u) {
        u = std::clamp(u, 0.0, 1.0);
        return static_cast<float>(u * u * (3.0 - 2.0 * u));
    };
    if (seconds < static_cast<double>(m_t.floodFrom)) return math::lerp(m_shape.start, m_shape.low, ease(seconds / static_cast<double>(m_t.slackFrom)));
    return math::lerp(m_shape.low, m_shape.high, ease((seconds - static_cast<double>(m_t.floodFrom)) / static_cast<double>(m_t.length - m_t.floodFrom)));
}

double StandInTide::reaches(float level, double from) const {
    // It only rises from the flood on.
    double lo = std::max(from, static_cast<double>(m_t.floodFrom)), hi = static_cast<double>(m_t.length);
    if (height(hi) < level) return kNever;
    if (height(lo) >= level) return lo;
    for (int i = 0; i < 48; ++i) {
        const double mid = 0.5 * (lo + hi);
        (height(mid) < level ? lo : hi) = mid;
    }
    return hi;
}

// --- Pack -------------------------------------------------------------------------------------

void StandInPack::put(Item item) {
    for (Item& i : m_items)
        if (i.id == item.id && i.from == item.from && i.pouch == item.pouch) {
            i.count += item.count;
            return;
        }
    m_items.push_back(std::move(item));
}

int StandInPack::count(const std::string& id) const {
    int n = 0;
    for (const Item& i : m_items) n += i.id == id ? i.count : 0;
    return n;
}

bool StandInPack::useUp(const std::string& id) {
    for (size_t i = 0; i < m_items.size(); ++i) {
        if (m_items[i].id != id) continue;
        if (--m_items[i].count <= 0) m_items.erase(m_items.begin() + static_cast<std::ptrdiff_t>(i));
        return true;
    }
    return false;
}

Json StandInPack::add(const Json& things) {
    std::vector<Item> items;
    if (!read(things, items)) return things;
    for (Item& i : items) put(std::move(i));
    return Json::array();
}

Json StandInPack::takeHome(Keeps keeps) {
    std::vector<Item> home, left;
    for (Item& i : m_items) {
        if (i.from == From::Free) continue; // handed back
        const bool kept = keeps == Keeps::All || i.pouch || (keeps == Keeps::PouchAndOwn && i.from == From::Own);
        (kept ? home : left).push_back(std::move(i));
    }
    m_items = std::move(left);
    return write(home);
}

Json StandInPack::rest() {
    std::erase_if(m_items, [](const Item& i) { return i.from == From::Free; });
    Json out = write(m_items);
    m_items.clear();
    return out;
}

std::vector<std::string> StandInPack::describe(const Json& things) const {
    std::vector<Item> items;
    std::vector<std::string> lines;
    read(things, items);
    StandInPack joined; // the same thing from two raids is one line
    for (Item& i : items) joined.put({std::move(i.id), i.count, From::Found, false});
    for (const Item& i : joined.m_items) {
        std::string name = i.id;
        std::replace(name.begin(), name.end(), '_', ' ');
        if (!name.empty() && name[0] >= 'a' && name[0] <= 'z') name[0] = static_cast<char>(name[0] - 'a' + 'A');
        lines.push_back(i.count > 1 ? name + " x " + std::to_string(i.count) : name);
    }
    return lines;
}

namespace {
constexpr const char* kFrom[] = {"own", "free", "found"};
}

Json StandInPack::write(const std::vector<Item>& items) {
    Json out = Json::array();
    for (const Item& i : items) out.push_back({{"id", i.id}, {"count", i.count}, {"from", kFrom[static_cast<size_t>(i.from)]}, {"pouch", i.pouch}});
    return out;
}

bool StandInPack::read(const Json& j, std::vector<Item>& out) {
    if (!j.is_array()) return false;
    std::vector<Item> items;
    for (const Json& e : j) {
        Item i;
        std::string from;
        if (!e.is_object() || !fromSave(e, "id", i.id) || !fromSave(e, "count", i.count) || !fromSave(e, "from", from) || !fromSave(e, "pouch", i.pouch)) return false;
        const auto* known = std::find(std::begin(kFrom), std::end(kFrom), from);
        if (known == std::end(kFrom) || i.count < 1) return false;
        i.from = static_cast<From>(known - std::begin(kFrom));
        items.push_back(std::move(i));
    }
    out = std::move(items);
    return true;
}

bool StandInPack::readable(const Json& things) const {
    std::vector<Item> items;
    return read(things, items);
}

bool StandInPack::load(const Json& j) { return read(j, m_items); }

} // namespace wl
