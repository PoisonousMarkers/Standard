#pragma once
// Saving a class with many members: it names each of them once, in a visit(), and the same list
// writes and reads them. Exact: a float comes back bit for bit.
//
//   FieldWriter w{json};          Thing::visit(thing, w);
//   FieldReader look{json};       Thing::visit(thing, look);    // changes nothing
//   if (!look.ok) return false;
//   FieldReader take{json, true}; Thing::visit(thing, take);
#include <Standard.h>
#include <cmath>
#include <vector>

namespace wl {
using namespace sd;

// Nothing in a raid is farther away or takes longer than this. It also keeps sums on them finite.
inline constexpr double kSaveMost = 1.0e7;

inline bool readNumber(const Json& j, float& out, double most = kSaveMost) {
    if (!j.is_number()) return false;
    const double d = j.get<double>();
    if (!std::isfinite(d) || std::abs(d) > most) return false;
    out = static_cast<float>(d);
    return true;
}
inline bool readPlace(const Json& j, vec3& out, double most = kSaveMost) {
    vec3 v;
    if (!j.is_array() || j.size() != 3 || !readNumber(j[0], v.x, most) || !readNumber(j[1], v.y, most) || !readNumber(j[2], v.z, most)) return false;
    out = v;
    return true;
}
inline Json writePlace(const vec3& v) { return Json::array({v.x, v.y, v.z}); }

struct FieldWriter {
    Json& to;
    void operator()(const char* key, float v, double = 0.0) { to[key] = v; }
    // A time that is left. Only kept while it is not 0, so that saves from before there was such a thing still fit.
    void lately(const char* key, float v, double) {
        if (v != 0.0f) to[key] = v;
    }
    void operator()(const char* key, bool v) { to[key] = v; }
    void operator()(const char* key, int v, int = 0, int = 0) { to[key] = v; }
    void operator()(const char* key, size_t v, size_t = 0) { to[key] = v; }
    void operator()(const char* key, const vec3& v) { to[key] = writePlace(v); }
    template <typename E> void pick(const char* key, E v, int) { to[key] = static_cast<int>(v); }
    void later(const char* key, float v, double = 0.0) { to[key] = v; }
    void later(const char* key, bool v) { to[key] = v; }
    void later(const char* key, const vec3& v) { to[key] = writePlace(v); }
};

struct FieldReader {
    const Json& from;
    bool apply = false;
    bool ok = true;

    void operator()(const char* key, float& v, double most = kSaveMost) {
        float n = 0.0f;
        if (const Json* j = find(key); j && readNumber(*j, n, most)) set(v, n);
        else ok = false;
    }
    void lately(const char* key, float& v, double most) {
        float n = 0.0f;
        if (const Json* j = find(key); j && (!readNumber(*j, n, most) || n < 0.0f)) ok = false;
        else set(v, n);
    }
    void operator()(const char* key, bool& v) {
        if (const Json* j = find(key); j && j->is_boolean()) set(v, j->get<bool>());
        else ok = false;
    }
    void operator()(const char* key, int& v, int least = -1000000, int most = 1000000) {
        if (const Json* j = find(key); j && whole(*j, least, most)) set(v, j->get<int>());
        else ok = false;
    }
    void operator()(const char* key, size_t& v, size_t most = 1000000) {
        if (const Json* j = find(key); j && whole(*j, 0, static_cast<int>(most))) set(v, j->get<size_t>());
        else ok = false;
    }
    void operator()(const char* key, vec3& v) {
        vec3 n;
        if (const Json* j = find(key); j && readPlace(*j, n)) set(v, n);
        else ok = false;
    }
    template <typename E> void pick(const char* key, E& v, int count) { // an enum with so many values
        if (const Json* j = find(key); j && whole(*j, 0, count - 1)) set(v, static_cast<E>(j->get<int>()));
        else ok = false;
    }
    // Came after the first saves: one that has none keeps what is there.
    void later(const char* key, float& v, double most = kSaveMost) {
        if (find(key)) (*this)(key, v, most);
    }
    void later(const char* key, bool& v) {
        if (find(key)) (*this)(key, v);
    }
    void later(const char* key, vec3& v) {
        if (find(key)) (*this)(key, v);
    }

private:
    const Json* find(const char* key) const {
        if (!from.is_object()) return nullptr;
        const auto it = from.find(key);
        return it == from.end() ? nullptr : &*it;
    }
    static bool whole(const Json& j, int least, int most) {
        if (!j.is_number_integer()) return false;
        const double d = j.get<double>();
        return d >= least && d <= most;
    }
    template <typename T> void set(T& to, const T& value) const {
        if (apply) to = value;
    }
};

} // namespace wl
