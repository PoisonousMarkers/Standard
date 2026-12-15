#include "render/BakedLighting.h"
#include "core/Log.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace sd {

// --- Half floats ------------------------------------------------------------------------

u16 floatToHalf(float f) {
    u32 x;
    std::memcpy(&x, &f, 4);
    const u32 sign = (x >> 16) & 0x8000u;
    const u32 mant = x & 0x007fffffu;
    const int exp = static_cast<int>((x >> 23) & 0xffu);
    if (exp == 255) return static_cast<u16>(sign | 0x7c00u | (mant ? 0x200u : 0u)); // inf / nan
    int e = exp - 127 + 15;
    if (e >= 31) return static_cast<u16>(sign | 0x7c00u); // overflow -> inf
    if (e <= 0) {
        if (e < -10) return static_cast<u16>(sign); // too small -> zero
        const u32 m = mant | 0x00800000u;
        const int shift = 14 - e;
        u32 half = m >> shift;
        if ((m >> (shift - 1)) & 1u) ++half; // round
        return static_cast<u16>(sign | half);
    }
    u32 half = sign | (static_cast<u32>(e) << 10) | (mant >> 13);
    if (mant & 0x00001000u) ++half; // round to nearest (may carry into the exponent: fine)
    return static_cast<u16>(half);
}

float halfToFloat(u16 h) {
    const u32 sign = (static_cast<u32>(h) & 0x8000u) << 16;
    const u32 exp = (h >> 10) & 0x1fu;
    const u32 mant = h & 0x3ffu;
    u32 x;
    if (exp == 0) {
        if (mant == 0) {
            x = sign;
        } else { // subnormal
            float f = std::ldexp(static_cast<float>(mant), -24);
            return sign ? -f : f;
        }
    } else if (exp == 31) {
        x = sign | 0x7f800000u | (mant << 13);
    } else {
        x = sign | ((exp - 15 + 127) << 23) | (mant << 13);
    }
    float f;
    std::memcpy(&f, &x, 4);
    return f;
}

// --- Spherical harmonics ----------------------------------------------------------------

namespace sh {

std::array<float, 9> basis(const vec3& d) {
    return {0.282095f,
            0.488603f * d.y,
            0.488603f * d.z,
            0.488603f * d.x,
            1.092548f * d.x * d.y,
            1.092548f * d.y * d.z,
            0.315392f * (3.0f * d.z * d.z - 1.0f),
            1.092548f * d.x * d.z,
            0.546274f * (d.x * d.x - d.y * d.y)};
}

void addSample(SH9& s, const vec3& dir, const vec3& radiance, float weight) {
    const auto b = basis(dir);
    for (int i = 0; i < 9; ++i) s.c[static_cast<size_t>(i)] += radiance * (b[static_cast<size_t>(i)] * weight);
}

vec3 evaluate(const SH9& s, const vec3& dir) {
    const auto b = basis(dir);
    vec3 r(0.0f);
    for (size_t i = 0; i < 9; ++i) r += s.c[i] * b[i];
    return r;
}

vec3 irradiance(const SH9& s, const vec3& n) {
    // Convolution with the clamped cosine: band l is scaled by A_l.
    constexpr float a0 = math::kPi, a1 = 2.0f * math::kPi / 3.0f, a2 = math::kPi / 4.0f;
    const auto b = basis(n);
    vec3 r = s.c[0] * (a0 * b[0]);
    for (size_t i = 1; i < 4; ++i) r += s.c[i] * (a1 * b[i]);
    for (size_t i = 4; i < 9; ++i) r += s.c[i] * (a2 * b[i]);
    return glm::max(r, vec3(0.0f));
}

SH9 toL1(const SH9& s) {
    SH9 r = s;
    for (size_t i = 4; i < 9; ++i) r.c[i] = vec3(0.0f);
    return r;
}

SH9 lerp(const SH9& a, const SH9& b, float t) {
    SH9 r;
    for (size_t i = 0; i < 9; ++i) r.c[i] = a.c[i] + (b.c[i] - a.c[i]) * t;
    return r;
}

SH9 scaled(const SH9& s, float k) {
    SH9 r;
    for (size_t i = 0; i < 9; ++i) r.c[i] = s.c[i] * k;
    return r;
}

vec3 cubeDirection(int face, float x, float y, u32 size) {
    const float u = 2.0f * x / static_cast<float>(size) - 1.0f;
    const float v = 2.0f * y / static_cast<float>(size) - 1.0f;
    vec3 d;
    switch (face) {
    case 0: d = {1.0f, -v, -u}; break;
    case 1: d = {-1.0f, -v, u}; break;
    case 2: d = {u, 1.0f, v}; break;
    case 3: d = {u, -1.0f, -v}; break;
    case 4: d = {u, -v, 1.0f}; break;
    default: d = {-u, -v, -1.0f}; break;
    }
    return glm::normalize(d);
}

namespace {
float areaElement(float x, float y) { return std::atan2(x * y, std::sqrt(x * x + y * y + 1.0f)); }
} // namespace

float texelSolidAngle(u32 x, u32 y, u32 size) {
    const float inv = 1.0f / static_cast<float>(size);
    const float u = (2.0f * (static_cast<float>(x) + 0.5f) * inv) - 1.0f;
    const float v = (2.0f * (static_cast<float>(y) + 0.5f) * inv) - 1.0f;
    const float x0 = u - inv, x1 = u + inv, y0 = v - inv, y1 = v + inv;
    return areaElement(x0, y0) - areaElement(x0, y1) - areaElement(x1, y0) + areaElement(x1, y1);
}

SH9 projectCube(const float* rgba, u32 size) {
    SH9 s;
    if (!rgba || size == 0) return s;
    float total = 0.0f;
    for (int face = 0; face < 6; ++face)
        for (u32 y = 0; y < size; ++y)
            for (u32 x = 0; x < size; ++x) {
                const float* p = rgba + ((static_cast<size_t>(face) * size + y) * size + x) * 4;
                const float w = texelSolidAngle(x, y, size);
                total += w;
                addSample(s, cubeDirection(face, static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, size),
                          vec3(p[0], p[1], p[2]), w);
            }
    // The texel solid angles add up to 4 pi up to rounding: make it exact.
    return total > 0.0f ? scaled(s, 4.0f * math::kPi / total) : s;
}

} // namespace sh

// --- Oriented boxes ----------------------------------------------------------------------

vec3 OrientedBox::axis(int i) const {
    vec3 a(0.0f);
    a[i] = 1.0f;
    return rotation * a;
}

bool OrientedBox::contains(const vec3& p) const {
    const vec3 l = toLocal(p);
    const vec3 slack = halfExtents * 1e-5f + vec3(1e-6f); // points on a face count
    return glm::all(glm::lessThanEqual(glm::abs(l), halfExtents + slack));
}

float OrientedBox::influence(const vec3& p, float blend) const {
    const vec3 d = halfExtents - glm::abs(toLocal(p));
    const float m = std::min(std::min(d.x, d.y), d.z);
    if (m < 0.0f) return 0.0f;
    return blend > 1e-4f ? math::saturate(m / blend) : 1.0f;
}

vec3 OrientedBox::closestPoint(const vec3& p) const {
    return toWorld(glm::clamp(toLocal(p), -halfExtents, halfExtents));
}

vec3 OrientedBox::projectDirection(const vec3& p, const vec3& dir, const vec3& capture) const {
    if (!valid()) return dir;
    const vec3 l = glm::clamp(toLocal(p), -halfExtents, halfExtents);
    vec3 d = glm::inverse(rotation) * dir;
    for (int i = 0; i < 3; ++i)
        if (std::abs(d[i]) < 1e-5f) d[i] = d[i] < 0.0f ? -1e-5f : 1e-5f;
    const vec3 tFar = glm::max((halfExtents - l) / d, (-halfExtents - l) / d);
    const float t = std::min(std::min(tFar.x, tFar.y), tFar.z);
    return toWorld(l + d * t) - capture;
}

std::array<vec3, 8> OrientedBox::corners() const {
    std::array<vec3, 8> c;
    for (int i = 0; i < 8; ++i)
        c[static_cast<size_t>(i)] = toWorld(halfExtents * vec3(i & 1 ? 1.0f : -1.0f, i & 2 ? 1.0f : -1.0f, i & 4 ? 1.0f : -1.0f));
    return c;
}

AABB OrientedBox::bounds() const {
    // |R| * half: the world half extents of the rotated box.
    const mat3 r = glm::mat3_cast(rotation);
    vec3 h(0.0f);
    for (int i = 0; i < 3; ++i) h += glm::abs(r[i]) * halfExtents[i];
    return AABB::fromCenterHalf(center, h);
}

bool OrientedBox::overlaps(const AABB& box) const {
    // Separating axis test: 3 + 3 face normals and 9 edge cross products.
    const vec3 ac = box.center(), ah = box.halfExtents();
    const mat3 r = glm::mat3_cast(rotation); // columns: this box's axes in world space
    const vec3 t = center - ac;
    float R[3][3], absR[3][3];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            R[i][j] = r[j][i]; // world axis i . box axis j
            absR[i][j] = std::abs(R[i][j]) + 1e-6f;
        }
    const vec3& bh = halfExtents;
    for (int i = 0; i < 3; ++i) { // world axes
        const float rb = bh.x * absR[i][0] + bh.y * absR[i][1] + bh.z * absR[i][2];
        if (std::abs(t[i]) > ah[i] + rb) return false;
    }
    for (int j = 0; j < 3; ++j) { // the box's axes
        const float ra = ah.x * absR[0][j] + ah.y * absR[1][j] + ah.z * absR[2][j];
        const float tj = t.x * R[0][j] + t.y * R[1][j] + t.z * R[2][j];
        if (std::abs(tj) > ra + bh[j]) return false;
    }
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) { // world axis i x box axis j
            const int i1 = (i + 1) % 3, i2 = (i + 2) % 3, j1 = (j + 1) % 3, j2 = (j + 2) % 3;
            const float ra = ah[i1] * absR[i2][j] + ah[i2] * absR[i1][j];
            const float rb = bh[j1] * absR[i][j2] + bh[j2] * absR[i][j1];
            const float tl = std::abs(t[i2] * R[i1][j] - t[i1] * R[i2][j]);
            if (tl > ra + rb) return false;
        }
    return true;
}

// --- Probes and volumes -------------------------------------------------------------------

size_t BakedReflectionProbe::texelCount(u32 size, u32 mips) {
    size_t n = 0;
    for (u32 m = 0; m < mips; ++m) {
        const size_t s = std::max<size_t>(1, size >> m);
        n += s * s * 6 * 4;
    }
    return n;
}

bool BakedLightVolume::valid() const {
    return counts.x >= 1 && counts.y >= 1 && counts.z >= 1 && counts.x <= 64 && counts.y <= 64 && counts.z <= 64 &&
           probes.size() == static_cast<size_t>(counts.x) * counts.y * counts.z && box.valid();
}

size_t BakedLightVolume::index(int x, int y, int z) const {
    return (static_cast<size_t>(z) * counts.y + y) * counts.x + x;
}

vec3 BakedLightVolume::probePosition(int x, int y, int z) const {
    vec3 t;
    const ivec3 c(x, y, z);
    for (int i = 0; i < 3; ++i) t[i] = counts[i] > 1 ? static_cast<float>(c[i]) / static_cast<float>(counts[i] - 1) : 0.5f;
    return box.toWorld((t * 2.0f - 1.0f) * box.halfExtents);
}

vec3 BakedLightVolume::gridCoordinates(const vec3& p) const {
    const vec3 local = box.toLocal(p);
    vec3 g(0.0f);
    for (int a = 0; a < 3; ++a) {
        if (counts[a] <= 1 || box.halfExtents[a] <= 0.0f) continue;
        const float t = math::saturate((local[a] + box.halfExtents[a]) / (2.0f * box.halfExtents[a]));
        g[a] = t * static_cast<float>(counts[a] - 1);
    }
    return g;
}

SH9 BakedLightVolume::sample(const vec3& p) const {
    if (!valid()) return {};
    const vec3 g = gridCoordinates(p);
    ivec3 i0, i1;
    vec3 f;
    for (int a = 0; a < 3; ++a) {
        if (counts[a] <= 1) {
            i0[a] = i1[a] = 0;
            f[a] = 0.0f;
            continue;
        }
        i0[a] = std::min(static_cast<int>(g[a]), counts[a] - 2);
        i1[a] = i0[a] + 1;
        f[a] = g[a] - static_cast<float>(i0[a]);
    }
    auto at = [&](int x, int y, int z) -> const SH9& { return probes[index(x, y, z)]; };
    const SH9 x00 = sh::lerp(at(i0.x, i0.y, i0.z), at(i1.x, i0.y, i0.z), f.x);
    const SH9 x10 = sh::lerp(at(i0.x, i1.y, i0.z), at(i1.x, i1.y, i0.z), f.x);
    const SH9 x01 = sh::lerp(at(i0.x, i0.y, i1.z), at(i1.x, i0.y, i1.z), f.x);
    const SH9 x11 = sh::lerp(at(i0.x, i1.y, i1.z), at(i1.x, i1.y, i1.z), f.x);
    return sh::lerp(sh::lerp(x00, x10, f.y), sh::lerp(x01, x11, f.y), f.z);
}

const BakedLightVolume* BakedLighting::findVolume(u32 key) const {
    for (const BakedLightVolume& v : volumes)
        if (v.key == key) return &v;
    return nullptr;
}

SH9 BakedLighting::sampleVolumes(const vec3& p, float blendDistance, float* weight) const {
    SH9 sum;
    float total = 0.0f;
    for (const BakedLightVolume& v : volumes) {
        if (!v.valid()) continue;
        const float w = v.box.influence(p, blendDistance);
        if (w <= 0.0f) continue;
        const SH9 s = v.sample(p);
        for (size_t i = 0; i < 9; ++i) sum.c[i] += s.c[i] * w;
        total += w;
    }
    if (weight) *weight = total;
    return total > 0.0f ? sh::scaled(sum, 1.0f / total) : SH9{};
}

const BakedLightVolume* BakedLighting::volumeAt(const vec3& p, float blendDistance) const {
    const BakedLightVolume* best = nullptr;
    float bestWeight = 0.0f;
    for (const BakedLightVolume& v : volumes) {
        if (!v.valid() || !v.box.contains(p)) continue;
        const float w = v.box.influence(p, blendDistance);
        if (!best || w > bestWeight + 1e-6f || (std::abs(w - bestWeight) <= 1e-6f && v.box.volume() < best->box.volume())) {
            best = &v;
            bestWeight = w;
        }
    }
    return best;
}

const BakedReflectionProbe* BakedLighting::findProbe(u32 key) const {
    for (const BakedReflectionProbe& p : probes)
        if (p.key == key) return &p;
    return nullptr;
}

std::string BakedLighting::pathForScene(const std::string& scenePath) {
    std::string base = scenePath;
    for (const std::string ext : {".json", ".scene"}) // like Navigation::pathForScene: "a.scene.json" -> "a.lighting"
        if (base.size() > ext.size() && base.compare(base.size() - ext.size(), ext.size(), ext) == 0) base.resize(base.size() - ext.size());
    return base + ".lighting";
}

// --- File ---------------------------------------------------------------------------------

namespace {
constexpr char kMagic[4] = {'S', 'D', 'L', 'B'};
constexpr u32 kVersion = BakedLighting::kFileVersion;

struct Writer {
    std::ofstream& out;
    template <typename T> void put(const T& v) { out.write(reinterpret_cast<const char*>(&v), sizeof(T)); }
    void putVec3(const vec3& v) { put(v.x), put(v.y), put(v.z); }
    void putSH(const SH9& s) {
        for (const vec3& c : s.c) putVec3(c);
    }
};

struct Reader {
    std::ifstream& in;
    template <typename T> bool get(T& v) { return static_cast<bool>(in.read(reinterpret_cast<char*>(&v), sizeof(T))); }
    bool getVec3(vec3& v) { return get(v.x) && get(v.y) && get(v.z); }
    bool getSH(SH9& s) {
        for (vec3& c : s.c)
            if (!getVec3(c)) return false;
        return true;
    }
};
} // namespace

bool BakedLighting::save(const std::string& path, std::string* error) const {
    // Written to a temporary file first and renamed over the old one: a failed or interrupted
    // write never leaves a half-written .lighting behind.
    const std::string temp = path + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "can't write " + temp;
            return false;
        }
        Writer w{out};
        out.write(kMagic, 4);
        w.put(kVersion);
        w.put(static_cast<u32>(probes.size()));
        for (const BakedReflectionProbe& p : probes) {
            w.put(p.key);
            w.putVec3(p.position);
            w.put(p.size);
            w.put(p.mips);
            w.putSH(p.irradiance);
            w.put(static_cast<u64>(p.texels.size()));
            out.write(reinterpret_cast<const char*>(p.texels.data()), static_cast<std::streamsize>(p.texels.size() * sizeof(u16)));
        }
        u32 valid = 0;
        for (const BakedLightVolume& v : volumes) valid += v.valid() ? 1u : 0u;
        w.put(valid);
        for (const BakedLightVolume& v : volumes) {
            if (!v.valid()) continue;
            w.put(v.key);
            w.putVec3(v.box.center);
            w.putVec3(v.box.halfExtents);
            w.put(v.box.rotation.x), w.put(v.box.rotation.y), w.put(v.box.rotation.z), w.put(v.box.rotation.w);
            w.put(v.counts.x), w.put(v.counts.y), w.put(v.counts.z);
            for (const SH9& s : v.probes) w.putSH(s);
        }
        out.flush();
        if (!out) {
            if (error) *error = "write failed: " + temp;
            out.close();
            std::error_code ec;
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        if (error) *error = "can't replace " + path + ": " + ec.message();
        std::filesystem::remove(temp, ec);
        return false;
    }
    return true;
}

bool BakedLighting::load(const std::string& path, BakedLighting& result, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = path + ": " + why;
        return false;
    };
    std::ifstream in(path, std::ios::binary);
    if (!in) return fail("can't open");
    Reader r{in};
    char magic[4];
    u32 version = 0;
    if (!in.read(magic, 4) || std::memcmp(magic, kMagic, 4) != 0) return fail("not a baked lighting file");
    if (!r.get(version) || version < 1 || version > kVersion) return fail("unsupported version");
    BakedLighting out;
    u32 count = 0;
    if (!r.get(count) || count > 4096) return fail("bad probe count");
    for (u32 i = 0; i < count; ++i) {
        BakedReflectionProbe p;
        u64 n = 0;
        if (!r.get(p.key) || !r.getVec3(p.position) || !r.get(p.size) || !r.get(p.mips) || !r.getSH(p.irradiance) || !r.get(n))
            return fail("truncated probe");
        if (p.size == 0 || p.size > 4096 || p.mips == 0 || p.mips > 13 || n != BakedReflectionProbe::texelCount(p.size, p.mips))
            return fail("bad probe size");
        p.texels.resize(n);
        if (!in.read(reinterpret_cast<char*>(p.texels.data()), static_cast<std::streamsize>(n * sizeof(u16))))
            return fail("truncated probe texels");
        if (!out.probes.empty() && (p.size != out.probes.front().size || p.mips != out.probes.front().mips))
            return fail("probes of different sizes");
        out.probes.push_back(std::move(p));
    }
    // Version 1: a flag and one axis-aligned volume (min, max). Version 2: a count of
    // oriented volumes (centre, half extents, rotation).
    u32 volumeCount = 0;
    if (!r.get(volumeCount)) return fail("truncated");
    if (volumeCount > 1024 || (version == 1 && volumeCount > 1)) return fail("bad volume count");
    for (u32 i = 0; i < volumeCount; ++i) {
        BakedLightVolume v;
        if (!r.get(v.key)) return fail("truncated volume");
        if (version == 1) {
            vec3 lo, hi;
            if (!r.getVec3(lo) || !r.getVec3(hi)) return fail("truncated volume");
            v.box = OrientedBox::fromMinMax(lo, hi);
        } else {
            quat q;
            if (!r.getVec3(v.box.center) || !r.getVec3(v.box.halfExtents) || !r.get(q.x) || !r.get(q.y) || !r.get(q.z) || !r.get(q.w))
                return fail("truncated volume");
            const float len = glm::length(q);
            if (!(len > 0.5f && len < 1.5f)) return fail("bad volume rotation");
            v.box.rotation = std::abs(len - 1.0f) > 1e-4f ? q / len : q; // as saved, unless it drifted
        }
        if (!r.get(v.counts.x) || !r.get(v.counts.y) || !r.get(v.counts.z)) return fail("truncated volume");
        if (v.counts.x < 1 || v.counts.y < 1 || v.counts.z < 1 || v.counts.x > 64 || v.counts.y > 64 || v.counts.z > 64)
            return fail("bad volume size");
        v.probes.resize(static_cast<size_t>(v.counts.x) * v.counts.y * v.counts.z);
        for (SH9& s : v.probes)
            if (!r.getSH(s)) return fail("truncated volume probes");
        if (!v.valid()) return fail("bad volume");
        out.volumes.push_back(std::move(v));
    }
    result = std::move(out);
    return true;
}

std::shared_ptr<const BakedLighting> BakedLighting::loadShared(const std::string& path) {
    auto baked = std::make_shared<BakedLighting>();
    std::string error;
    std::ifstream probe(path, std::ios::binary);
    if (!probe) return nullptr; // no file: nothing baked (not an error)
    probe.close();
    if (!load(path, *baked, &error)) {
        SD_WARN("Baked lighting: {}", error);
        return nullptr;
    }
    return baked;
}

} // namespace sd
