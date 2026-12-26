#include "terrain/TerrainData.h"
#include "assets/Assets.h"
#include "core/Log.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

#define STBI_NO_STDIO
#include <stb_image.h> // implementation lives in render/Texture.cpp

namespace sd {

namespace {

constexpr size_t kDirtyHistory = 96;

u16 toRaw(float metres, float heightScale) {
    const float t = heightScale > 0.0f ? metres / heightScale : 0.0f;
    return static_cast<u16>(std::lround(std::clamp(t, 0.0f, 1.0f) * 65535.0f));
}

template <typename T> void put(std::vector<u8>& out, const T& value) {
    const u8* p = reinterpret_cast<const u8*>(&value);
    out.insert(out.end(), p, p + sizeof(T));
}

struct Reader {
    std::span<const u8> bytes;
    size_t at = 0;
    bool ok = true;
    template <typename T> T get() {
        T value{};
        if (at + sizeof(T) > bytes.size()) {
            ok = false;
            return value;
        }
        std::memcpy(&value, bytes.data() + at, sizeof(T));
        at += sizeof(T);
        return value;
    }
    bool read(void* dst, size_t n) {
        if (at + n > bytes.size()) {
            ok = false;
            return false;
        }
        std::memcpy(dst, bytes.data() + at, n);
        at += n;
        return true;
    }
};

} // namespace

TerrainRect TerrainRect::merged(const TerrainRect& o) const {
    if (empty()) return o;
    if (o.empty()) return *this;
    return {std::min(x0, o.x0), std::min(z0, o.z0), std::max(x1, o.x1), std::max(z1, o.z1)};
}

TerrainRect TerrainRect::clipped(const TerrainRect& b) const {
    TerrainRect r{std::max(x0, b.x0), std::max(z0, b.z0), std::min(x1, b.x1), std::min(z1, b.z1)};
    if (r.empty()) return {};
    return r;
}

size_t TerrainRegion::bytes() const {
    size_t n = heights.size() * sizeof(u16) + splat.size();
    for (const Cell& c : foliage) n += c.instances.size() * sizeof(FoliageInstance);
    return n;
}

TerrainData::TerrainData(int resolution, vec2 size, float heightScale) {
    m_resolution = validResolution(resolution);
    m_size = glm::max(size, vec2(1.0f));
    m_heightScale = std::max(heightScale, 0.01f);
    allocate();
}

int TerrainData::validResolution(int wanted) {
    int best = kPatchQuads + 1;
    for (int r = kPatchQuads; r <= 2048; r *= 2)
        if (std::abs(r + 1 - wanted) < std::abs(best - wanted)) best = r + 1;
    return best;
}

void TerrainData::allocate() {
    const size_t n = static_cast<size_t>(m_resolution) * static_cast<size_t>(m_resolution);
    m_heights.assign(n, 0);
    m_splat.assign(n * kMaxLayers, 0);
    for (size_t i = 0; i < n; ++i) m_splat[i * kMaxLayers] = 255;
    m_foliageCells = std::clamp(static_cast<int>(std::ceil(std::max(m_size.x, m_size.y) / kFoliageCell)), 1, 64);
    m_foliage.assign(static_cast<size_t>(m_foliageCells) * static_cast<size_t>(m_foliageCells), {});
    m_ranges.clear();
    for (int n0 = (m_resolution - 1) / kPatchQuads; n0 >= 1; n0 /= 2)
        m_ranges.emplace_back(static_cast<size_t>(n0) * static_cast<size_t>(n0));
    ++m_layoutRevision;
    for (size_t c = 0; c < 3; ++c) {
        m_dirty[c].clear();
        m_historyStart[c] = ++m_revision[c];
    }
}

AABB TerrainData::bounds() const {
    float lo = 0.0f, hi = 0.0f;
    chunkRange(chunkLevels() - 1, 0, 0, lo, hi);
    return {vec3(0.0f, lo, 0.0f), vec3(m_size.x, hi, m_size.y)};
}

void TerrainData::setDimensions(vec2 size, float heightScale) {
    size = glm::max(size, vec2(1.0f));
    heightScale = std::max(heightScale, 0.01f);
    if (size == m_size && heightScale == m_heightScale) return;
    const vec2 scale = size / m_size;
    std::vector<FoliageInstance> all;
    forEachFoliage([&](const FoliageInstance& f) { all.push_back(f); });
    m_size = size;
    m_heightScale = heightScale;
    for (FoliageInstance& f : all) {
        f.position.x *= scale.x;
        f.position.z *= scale.y;
    }
    rebinFoliage(std::move(all));
    ++m_layoutRevision;
    markDirty(TerrainChannel::Height, fullRect());
    markDirty(TerrainChannel::Foliage, fullRect());
}

void TerrainData::setResolution(int resolution) {
    resolution = validResolution(resolution);
    if (resolution == m_resolution) return;
    const TerrainData old = *this;
    std::vector<FoliageInstance> all;
    forEachFoliage([&](const FoliageInstance& f) { all.push_back(f); });
    m_resolution = resolution;
    allocate();
    const float step = static_cast<float>(old.m_resolution - 1) / static_cast<float>(m_resolution - 1);
    for (int z = 0; z < m_resolution; ++z)
        for (int x = 0; x < m_resolution; ++x) {
            const float fx = static_cast<float>(x) * step, fz = static_cast<float>(z) * step;
            const vec2 cell = old.cellSize();
            m_heights[index(x, z)] = toRaw(old.height(fx * cell.x, fz * cell.y), m_heightScale);
            const int ox = std::clamp(static_cast<int>(std::lround(fx)), 0, old.m_resolution - 1);
            const int oz = std::clamp(static_cast<int>(std::lround(fz)), 0, old.m_resolution - 1);
            std::memcpy(&m_splat[index(x, z) * kMaxLayers], old.splat(ox, oz), kMaxLayers);
        }
    updateRanges(fullRect());
    rebinFoliage(std::move(all));
}

float TerrainData::height(float x, float z) const {
    const vec2 cell = cellSize();
    const float fx = std::clamp(x / cell.x, 0.0f, static_cast<float>(m_resolution - 1));
    const float fz = std::clamp(z / cell.y, 0.0f, static_cast<float>(m_resolution - 1));
    const int ix = std::min(static_cast<int>(fx), m_resolution - 2);
    const int iz = std::min(static_cast<int>(fz), m_resolution - 2);
    const float tx = fx - static_cast<float>(ix), tz = fz - static_cast<float>(iz);
    const float h00 = m_heights[index(ix, iz)], h10 = m_heights[index(ix + 1, iz)];
    const float h01 = m_heights[index(ix, iz + 1)], h11 = m_heights[index(ix + 1, iz + 1)];
    const float h = glm::mix(glm::mix(h00, h10, tx), glm::mix(h01, h11, tx), tz);
    return h * m_heightScale / 65535.0f;
}

float TerrainData::surfaceHeight(float x, float z) const {
    const vec2 p = glm::clamp(vec2(x, z) / cellSize(), vec2(0.0f), vec2(static_cast<float>(m_resolution - 1)));
    const int ix = std::min(static_cast<int>(p.x), m_resolution - 2);
    const int iz = std::min(static_cast<int>(p.y), m_resolution - 2);
    const float tx = p.x - static_cast<float>(ix), tz = p.y - static_cast<float>(iz);
    const float a = sampleHeight(ix, iz), c = sampleHeight(ix + 1, iz + 1);
    if (tz >= tx) return (1.0f - tz) * a + (tz - tx) * sampleHeight(ix, iz + 1) + tx * c;
    return (1.0f - tx) * a + (tx - tz) * sampleHeight(ix + 1, iz) + tz * c;
}

vec3 TerrainData::normal(float x, float z) const {
    const vec2 cell = cellSize();
    const float dx = (height(x + cell.x, z) - height(x - cell.x, z)) / (2.0f * cell.x);
    const float dz = (height(x, z + cell.y) - height(x, z - cell.y)) / (2.0f * cell.y);
    return glm::normalize(vec3(-dx, 1.0f, -dz));
}

float TerrainData::slope(float x, float z) const {
    return glm::degrees(std::acos(std::clamp(normal(x, z).y, -1.0f, 1.0f)));
}

bool TerrainData::raycast(const Ray& ray, float maxDistance, float& distance, vec3* hitNormal) const {
    // Clip the ray to the box around the terrain, then walk it in steps of half a cell
    // until it dips below the surface, and bisect the last step.
    const AABB box = bounds();
    float t0 = 0.0f, t1 = maxDistance;
    for (int a = 0; a < 3; ++a) {
        const float o = ray.origin[a], d = ray.direction[a];
        const float lo = box.min[a] - 1.0e-3f, hi = box.max[a] + 1.0e-3f;
        if (std::abs(d) < 1.0e-8f) {
            if (o < lo || o > hi) return false;
            continue;
        }
        float ta = (lo - o) / d, tb = (hi - o) / d;
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        if (t0 > t1) return false;
    }
    const vec2 cell = cellSize();
    const float horizontal = glm::length(vec2(ray.direction.x, ray.direction.z));
    const float step = horizontal > 1.0e-4f ? 0.5f * std::min(cell.x, cell.y) / horizontal : (t1 - t0) + 1.0f;
    auto above = [&](float t) {
        const vec3 p = ray.origin + ray.direction * t;
        return p.y - height(p.x, p.z);
    };
    float prevT = t0, prev = above(t0);
    if (prev < 0.0f) return false; // starts under the ground
    for (float t = t0 + step;; t += step) {
        const float tt = std::min(t, t1);
        const float cur = above(tt);
        if (cur <= 0.0f) {
            float a = prevT, b = tt;
            for (int i = 0; i < 24; ++i) {
                const float m = 0.5f * (a + b);
                if (above(m) > 0.0f) a = m;
                else b = m;
            }
            distance = 0.5f * (a + b);
            if (hitNormal) {
                const vec3 p = ray.origin + ray.direction * distance;
                *hitNormal = normal(p.x, p.z);
            }
            return true;
        }
        prevT = tt;
        prev = cur;
        if (tt >= t1) break;
    }
    return false;
}

void TerrainData::getHeights(const TerrainRect& rect, std::vector<float>& out) const {
    out.assign(rect.count(), 0.0f);
    const TerrainRect r = rect.clipped(fullRect());
    for (int z = r.z0; z < r.z1; ++z)
        for (int x = r.x0; x < r.x1; ++x)
            out[static_cast<size_t>(z - rect.z0) * static_cast<size_t>(rect.width()) + static_cast<size_t>(x - rect.x0)] = sampleHeight(x, z);
}

void TerrainData::setHeights(const TerrainRect& rect, std::span<const float> values) {
    if (values.size() < rect.count()) return;
    const TerrainRect r = rect.clipped(fullRect());
    if (r.empty()) return;
    for (int z = r.z0; z < r.z1; ++z)
        for (int x = r.x0; x < r.x1; ++x)
            m_heights[index(x, z)] = toRaw(
                values[static_cast<size_t>(z - rect.z0) * static_cast<size_t>(rect.width()) + static_cast<size_t>(x - rect.x0)], m_heightScale);
    markDirty(TerrainChannel::Height, r);
}

void TerrainData::setRawHeights(const TerrainRect& rect, std::span<const u16> values) {
    if (values.size() < rect.count()) return;
    const TerrainRect r = rect.clipped(fullRect());
    if (r.empty()) return;
    for (int z = r.z0; z < r.z1; ++z)
        for (int x = r.x0; x < r.x1; ++x)
            m_heights[index(x, z)] =
                values[static_cast<size_t>(z - rect.z0) * static_cast<size_t>(rect.width()) + static_cast<size_t>(x - rect.x0)];
    markDirty(TerrainChannel::Height, r);
}

void TerrainData::updateRanges(const TerrainRect& rect) {
    if (m_ranges.empty() || rect.empty()) return;
    const int n0 = chunksPerSide(0);
    // A chunk owns samples [c * 32, c * 32 + 32], so a sample on a border belongs to two.
    const int cx0 = std::clamp((rect.x0 - 1) / kPatchQuads, 0, n0 - 1), cx1 = std::clamp((rect.x1 - 1) / kPatchQuads, 0, n0 - 1);
    const int cz0 = std::clamp((rect.z0 - 1) / kPatchQuads, 0, n0 - 1), cz1 = std::clamp((rect.z1 - 1) / kPatchQuads, 0, n0 - 1);
    for (int cz = cz0; cz <= cz1; ++cz)
        for (int cx = cx0; cx <= cx1; ++cx) {
            u16 lo = 65535, hi = 0;
            for (int z = cz * kPatchQuads; z <= (cz + 1) * kPatchQuads; ++z) {
                const u16* row = &m_heights[index(cx * kPatchQuads, z)];
                for (int x = 0; x <= kPatchQuads; ++x) {
                    lo = std::min(lo, row[x]);
                    hi = std::max(hi, row[x]);
                }
            }
            m_ranges[0][static_cast<size_t>(cz) * static_cast<size_t>(n0) + static_cast<size_t>(cx)] = {lo, hi};
        }
    int x0 = cx0, x1 = cx1, z0 = cz0, z1 = cz1;
    for (size_t level = 1; level < m_ranges.size(); ++level) {
        x0 /= 2, x1 /= 2, z0 /= 2, z1 /= 2;
        const size_t n = static_cast<size_t>(chunksPerSide(static_cast<int>(level)));
        const std::vector<Range>& below = m_ranges[level - 1];
        for (int cz = z0; cz <= z1; ++cz)
            for (int cx = x0; cx <= x1; ++cx) {
                Range r{65535, 0};
                for (int k = 0; k < 4; ++k) {
                    const Range& c = below[(static_cast<size_t>(cz) * 2 + static_cast<size_t>(k / 2)) * n * 2 + static_cast<size_t>(cx) * 2 + static_cast<size_t>(k % 2)];
                    r.min = std::min(r.min, c.min);
                    r.max = std::max(r.max, c.max);
                }
                m_ranges[level][static_cast<size_t>(cz) * n + static_cast<size_t>(cx)] = r;
            }
    }
}

void TerrainData::chunkRange(int level, int cx, int cz, float& minHeight, float& maxHeight) const {
    minHeight = maxHeight = 0.0f;
    if (level < 0 || level >= chunkLevels()) return;
    const int n = chunksPerSide(level);
    if (cx < 0 || cz < 0 || cx >= n || cz >= n) return;
    const Range& r = m_ranges[static_cast<size_t>(level)][static_cast<size_t>(cz) * static_cast<size_t>(n) + static_cast<size_t>(cx)];
    minHeight = static_cast<float>(r.min) * m_heightScale / 65535.0f;
    maxHeight = static_cast<float>(r.max) * m_heightScale / 65535.0f;
}

float TerrainData::layerWeight(int layer, float x, float z) const {
    if (layer < 0 || layer >= kMaxLayers) return 0.0f;
    const vec2 cell = cellSize();
    const int ix = std::clamp(static_cast<int>(std::lround(x / cell.x)), 0, m_resolution - 1);
    const int iz = std::clamp(static_cast<int>(std::lround(z / cell.y)), 0, m_resolution - 1);
    return static_cast<float>(splat(ix, iz)[layer]) / 255.0f;
}

int TerrainData::dominantLayer(float x, float z) const {
    const vec2 cell = cellSize();
    const int ix = std::clamp(static_cast<int>(std::lround(x / cell.x)), 0, m_resolution - 1);
    const int iz = std::clamp(static_cast<int>(std::lround(z / cell.y)), 0, m_resolution - 1);
    const u8* w = splat(ix, iz);
    int best = 0;
    for (int i = 1; i < kMaxLayers; ++i)
        if (w[i] > w[best]) best = i;
    return best;
}

void TerrainData::setSplat(const TerrainRect& rect, std::span<const u8> values) {
    if (values.size() < rect.count() * kMaxLayers) return;
    const TerrainRect r = rect.clipped(fullRect());
    if (r.empty()) return;
    for (int z = r.z0; z < r.z1; ++z)
        for (int x = r.x0; x < r.x1; ++x) {
            const u8* src = &values[(static_cast<size_t>(z - rect.z0) * static_cast<size_t>(rect.width()) + static_cast<size_t>(x - rect.x0)) * kMaxLayers];
            u8* dst = &m_splat[index(x, z) * kMaxLayers];
            int sum = 0;
            for (int i = 0; i < kMaxLayers; ++i) sum += src[i];
            if (sum == 0) {
                std::memset(dst, 0, kMaxLayers);
                dst[0] = 255;
                continue;
            }
            // Rescale to 255 and give the rounding remainder to the largest weight.
            int total = 0, largest = 0;
            for (int i = 0; i < kMaxLayers; ++i) {
                dst[i] = static_cast<u8>(src[i] * 255 / sum);
                total += dst[i];
                if (dst[i] > dst[largest]) largest = i;
            }
            dst[largest] = static_cast<u8>(dst[largest] + (255 - total));
        }
    markDirty(TerrainChannel::Splat, r);
}

void TerrainData::clearSplat() {
    std::fill(m_splat.begin(), m_splat.end(), u8{0});
    for (size_t i = 0; i < m_splat.size(); i += kMaxLayers) m_splat[i] = 255;
    markDirty(TerrainChannel::Splat, fullRect());
}

int TerrainData::foliageCellAt(float x, float z) const {
    const int cx = std::clamp(static_cast<int>(x / m_size.x * static_cast<float>(m_foliageCells)), 0, m_foliageCells - 1);
    const int cz = std::clamp(static_cast<int>(z / m_size.y * static_cast<float>(m_foliageCells)), 0, m_foliageCells - 1);
    return cz * m_foliageCells + cx;
}

size_t TerrainData::foliageCount() const {
    size_t n = 0;
    for (const auto& cell : m_foliage) n += cell.size();
    return n;
}

size_t TerrainData::foliageCount(u32 layer) const {
    size_t n = 0;
    forEachFoliage([&](const FoliageInstance& f) { n += f.layer == layer ? 1u : 0u; });
    return n;
}

void TerrainData::addFoliage(FoliageInstance f) {
    f.position.x = std::clamp(f.position.x, 0.0f, m_size.x);
    f.position.z = std::clamp(f.position.z, 0.0f, m_size.y);
    f.position.y = height(f.position.x, f.position.z);
    m_foliage[static_cast<size_t>(foliageCellAt(f.position.x, f.position.z))].push_back(f);
    markDirty(TerrainChannel::Foliage, rectFor(vec2(f.position.x, f.position.z), vec2(f.position.x, f.position.z)));
}

int TerrainData::removeFoliage(vec2 center, float radius, int layer) {
    int removed = 0;
    const int n = m_foliageCells;
    const vec2 cellSz = m_size / static_cast<float>(n);
    const int cx0 = std::clamp(static_cast<int>((center.x - radius) / cellSz.x), 0, n - 1);
    const int cx1 = std::clamp(static_cast<int>((center.x + radius) / cellSz.x), 0, n - 1);
    const int cz0 = std::clamp(static_cast<int>((center.y - radius) / cellSz.y), 0, n - 1);
    const int cz1 = std::clamp(static_cast<int>((center.y + radius) / cellSz.y), 0, n - 1);
    for (int cz = cz0; cz <= cz1; ++cz)
        for (int cx = cx0; cx <= cx1; ++cx) {
            auto& cell = m_foliage[static_cast<size_t>(cz * n + cx)];
            const size_t before = cell.size();
            std::erase_if(cell, [&](const FoliageInstance& f) {
                if (layer >= 0 && f.layer != static_cast<u32>(layer)) return false;
                const vec2 d = vec2(f.position.x, f.position.z) - center;
                return glm::dot(d, d) <= radius * radius;
            });
            removed += static_cast<int>(before - cell.size());
        }
    if (removed > 0) markDirty(TerrainChannel::Foliage, rectFor(center - radius, center + radius));
    return removed;
}

void TerrainData::removeFoliageLayer(u32 layer) {
    for (auto& cell : m_foliage) {
        std::erase_if(cell, [&](const FoliageInstance& f) { return f.layer == layer; });
        for (FoliageInstance& f : cell)
            if (f.layer > layer) --f.layer;
    }
    markDirty(TerrainChannel::Foliage, fullRect());
}

void TerrainData::clearFoliage() {
    for (auto& cell : m_foliage) cell.clear();
    markDirty(TerrainChannel::Foliage, fullRect());
}

void TerrainData::rebinFoliage(std::vector<FoliageInstance> all) {
    m_foliageCells = std::clamp(static_cast<int>(std::ceil(std::max(m_size.x, m_size.y) / kFoliageCell)), 1, 64);
    m_foliage.assign(static_cast<size_t>(m_foliageCells) * static_cast<size_t>(m_foliageCells), {});
    for (FoliageInstance& f : all) {
        f.position.x = std::clamp(f.position.x, 0.0f, m_size.x);
        f.position.z = std::clamp(f.position.z, 0.0f, m_size.y);
        f.position.y = height(f.position.x, f.position.z);
        m_foliage[static_cast<size_t>(foliageCellAt(f.position.x, f.position.z))].push_back(f);
    }
    markDirty(TerrainChannel::Foliage, fullRect());
}

void TerrainData::snapFoliage(const TerrainRect& rect) {
    const vec2 cell = cellSize();
    const vec2 lo = vec2(static_cast<float>(rect.x0), static_cast<float>(rect.z0)) * cell;
    const vec2 hi = vec2(static_cast<float>(rect.x1), static_cast<float>(rect.z1)) * cell;
    const int n = m_foliageCells;
    const vec2 cellSz = m_size / static_cast<float>(n);
    const int cx0 = std::clamp(static_cast<int>(lo.x / cellSz.x), 0, n - 1), cx1 = std::clamp(static_cast<int>(hi.x / cellSz.x), 0, n - 1);
    const int cz0 = std::clamp(static_cast<int>(lo.y / cellSz.y), 0, n - 1), cz1 = std::clamp(static_cast<int>(hi.y / cellSz.y), 0, n - 1);
    bool moved = false;
    for (int cz = cz0; cz <= cz1; ++cz)
        for (int cx = cx0; cx <= cx1; ++cx)
            for (FoliageInstance& f : m_foliage[static_cast<size_t>(cz * n + cx)]) {
                const float h = height(f.position.x, f.position.z);
                if (h != f.position.y) {
                    f.position.y = h;
                    moved = true;
                }
            }
    if (moved) {
        // Not markDirty(Foliage): that would recurse through nothing, but keep it explicit.
        const size_t c = static_cast<size_t>(TerrainChannel::Foliage);
        m_dirty[c].push_back({++m_revision[c], rect});
        if (m_dirty[c].size() > kDirtyHistory) {
            m_historyStart[c] = m_dirty[c].front().revision;
            m_dirty[c].erase(m_dirty[c].begin());
        }
    }
}

TerrainRect TerrainData::dirtySince(TerrainChannel channel, u64 revision) const {
    const size_t c = static_cast<size_t>(channel);
    if (revision >= m_revision[c]) return {};
    if (revision < m_historyStart[c]) return fullRect();
    TerrainRect r;
    for (const DirtyEntry& e : m_dirty[c])
        if (e.revision > revision) r = r.merged(e.rect);
    return r;
}

void TerrainData::markDirty(TerrainChannel channel, const TerrainRect& rect) {
    const TerrainRect r = rect.clipped(fullRect());
    if (r.empty()) return;
    const size_t c = static_cast<size_t>(channel);
    m_dirty[c].push_back({++m_revision[c], r});
    if (m_dirty[c].size() > kDirtyHistory) {
        m_historyStart[c] = m_dirty[c].front().revision;
        m_dirty[c].erase(m_dirty[c].begin());
    }
    if (channel == TerrainChannel::Height) {
        updateRanges(r);
        snapFoliage(r);
    }
}

TerrainRect TerrainData::rectFor(vec2 lo, vec2 hi) const {
    const vec2 cell = cellSize();
    TerrainRect r{static_cast<int>(std::floor(lo.x / cell.x)), static_cast<int>(std::floor(lo.y / cell.y)),
                  static_cast<int>(std::ceil(hi.x / cell.x)) + 1, static_cast<int>(std::ceil(hi.y / cell.y)) + 1};
    return r.clipped(fullRect());
}

TerrainRegion TerrainData::capture(const TerrainRect& rect) const {
    TerrainRegion region;
    region.rect = rect.clipped(fullRect());
    const TerrainRect& r = region.rect;
    if (r.empty()) return region;
    region.heights.resize(r.count());
    region.splat.resize(r.count() * kMaxLayers);
    for (int z = r.z0; z < r.z1; ++z) {
        const size_t row = static_cast<size_t>(z - r.z0) * static_cast<size_t>(r.width());
        std::memcpy(&region.heights[row], &m_heights[index(r.x0, z)], static_cast<size_t>(r.width()) * sizeof(u16));
        std::memcpy(&region.splat[row * kMaxLayers], &m_splat[index(r.x0, z) * kMaxLayers], static_cast<size_t>(r.width()) * kMaxLayers);
    }
    const vec2 cell = cellSize();
    const int n = m_foliageCells;
    const vec2 cellSz = m_size / static_cast<float>(n);
    const int cx0 = std::clamp(static_cast<int>(static_cast<float>(r.x0) * cell.x / cellSz.x), 0, n - 1);
    const int cx1 = std::clamp(static_cast<int>(static_cast<float>(r.x1) * cell.x / cellSz.x), 0, n - 1);
    const int cz0 = std::clamp(static_cast<int>(static_cast<float>(r.z0) * cell.y / cellSz.y), 0, n - 1);
    const int cz1 = std::clamp(static_cast<int>(static_cast<float>(r.z1) * cell.y / cellSz.y), 0, n - 1);
    for (int cz = cz0; cz <= cz1; ++cz)
        for (int cx = cx0; cx <= cx1; ++cx) region.foliage.push_back({cz * n + cx, m_foliage[static_cast<size_t>(cz * n + cx)]});
    return region;
}

void TerrainData::restore(const TerrainRegion& region) {
    const TerrainRect r = region.rect.clipped(fullRect());
    if (r.empty() || region.heights.size() < region.rect.count() || region.splat.size() < region.rect.count() * kMaxLayers) return;
    for (int z = r.z0; z < r.z1; ++z) {
        const size_t row = static_cast<size_t>(z - region.rect.z0) * static_cast<size_t>(region.rect.width()) + static_cast<size_t>(r.x0 - region.rect.x0);
        std::memcpy(&m_heights[index(r.x0, z)], &region.heights[row], static_cast<size_t>(r.width()) * sizeof(u16));
        std::memcpy(&m_splat[index(r.x0, z) * kMaxLayers], &region.splat[row * kMaxLayers], static_cast<size_t>(r.width()) * kMaxLayers);
    }
    for (const TerrainRegion::Cell& c : region.foliage)
        if (c.index >= 0 && static_cast<size_t>(c.index) < m_foliage.size()) m_foliage[static_cast<size_t>(c.index)] = c.instances;
    markDirty(TerrainChannel::Foliage, r);
    markDirty(TerrainChannel::Splat, r);
    markDirty(TerrainChannel::Height, r);
}

// --- Files -------------------------------------------------------------------------------
// Little-endian: magic, version, resolution, size x/z, height scale, layer count, foliage
// cells per side, then the u16 heights, the weights, and per foliage cell a count and its
// instances (position, scale, rotation, layer).

std::vector<u8> TerrainData::serialize() const {
    std::vector<u8> out;
    out.reserve(64 + m_heights.size() * 2 + m_splat.size() + foliageCount() * 24);
    put(out, kFileMagic);
    put(out, kFileVersion);
    put(out, static_cast<u32>(m_resolution));
    put(out, m_size.x);
    put(out, m_size.y);
    put(out, m_heightScale);
    put(out, static_cast<u32>(kMaxLayers));
    put(out, static_cast<u32>(m_foliageCells));
    const u8* h = reinterpret_cast<const u8*>(m_heights.data());
    out.insert(out.end(), h, h + m_heights.size() * sizeof(u16));
    out.insert(out.end(), m_splat.begin(), m_splat.end());
    for (const auto& cell : m_foliage) {
        put(out, static_cast<u32>(cell.size()));
        for (const FoliageInstance& f : cell) {
            put(out, f.position.x);
            put(out, f.position.y);
            put(out, f.position.z);
            put(out, f.scale);
            put(out, f.rotation);
            put(out, f.layer);
        }
    }
    return out;
}

bool TerrainData::deserialize(std::span<const u8> bytes) {
    Reader in{bytes};
    if (in.get<u32>() != kFileMagic || !in.ok) {
        SD_ERROR("Terrain: not a terrain file");
        return false;
    }
    const u32 version = in.get<u32>();
    if (version == 0 || version > kFileVersion) {
        SD_ERROR("Terrain: file version {} is not supported (this build reads up to {})", version, kFileVersion);
        return false;
    }
    const u32 resolution = in.get<u32>();
    const float sx = in.get<float>(), sz = in.get<float>(), hs = in.get<float>();
    const u32 layers = in.get<u32>();
    const u32 cells = in.get<u32>();
    if (!in.ok || static_cast<int>(resolution) != validResolution(static_cast<int>(resolution)) || layers == 0 || layers > 64 || cells == 0 ||
        cells > 4096 || !(sx > 0.0f) || !(sz > 0.0f) || !(hs > 0.0f)) {
        SD_ERROR("Terrain: damaged header");
        return false;
    }
    TerrainData loaded(static_cast<int>(resolution), vec2(sx, sz), hs);
    const size_t n = static_cast<size_t>(resolution) * resolution;
    if (!in.read(loaded.m_heights.data(), n * sizeof(u16))) return false;
    std::vector<u8> splat(n * layers);
    if (!in.read(splat.data(), splat.size())) return false;
    for (size_t i = 0; i < n; ++i) {
        std::memset(&loaded.m_splat[i * kMaxLayers], 0, kMaxLayers);
        std::memcpy(&loaded.m_splat[i * kMaxLayers], &splat[i * layers], std::min<size_t>(layers, kMaxLayers));
    }
    std::vector<FoliageInstance> all;
    for (size_t c = 0; c < static_cast<size_t>(cells) * cells && in.ok; ++c) {
        const u32 count = in.get<u32>();
        if (static_cast<size_t>(count) * 24 > bytes.size() - std::min(in.at, bytes.size())) {
            in.ok = false;
            break;
        }
        for (u32 i = 0; i < count; ++i) {
            FoliageInstance f;
            f.position.x = in.get<float>();
            f.position.y = in.get<float>();
            f.position.z = in.get<float>();
            f.scale = in.get<float>();
            f.rotation = in.get<float>();
            f.layer = in.get<u32>();
            all.push_back(f);
        }
    }
    if (!in.ok) {
        SD_ERROR("Terrain: file is cut short");
        return false;
    }
    loaded.updateRanges(loaded.fullRect());
    loaded.rebinFoliage(std::move(all));
    const u64 layout = m_layoutRevision;
    const std::array<u64, 3> revisions = m_revision;
    const int editing = m_editing;
    *this = std::move(loaded);
    // Keep the counters moving forward so consumers of the old contents notice.
    m_layoutRevision = layout + 1;
    m_editing = editing;
    for (size_t c = 0; c < 3; ++c) {
        m_dirty[c].clear();
        m_revision[c] = revisions[c] + 1;
        m_historyStart[c] = m_revision[c];
    }
    return true;
}

bool TerrainData::save(const std::string& fullPath) const {
    const std::vector<u8> bytes = serialize();
    std::ofstream file(fullPath, std::ios::binary | std::ios::trunc);
    if (!file) {
        SD_ERROR("Terrain: cannot write '{}'", fullPath);
        return false;
    }
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return file.good();
}

bool TerrainData::load(const std::string& fullPath) {
    const auto bytes = assets::readFileBytes(fullPath);
    if (!bytes) return false;
    return deserialize(*bytes);
}

void TerrainData::setHeightsFromImage(std::span<const u16> pixels, int width, int height) {
    if (width <= 0 || height <= 0 || pixels.size() < static_cast<size_t>(width) * static_cast<size_t>(height)) return;
    auto at = [&](int x, int y) {
        return static_cast<float>(pixels[static_cast<size_t>(std::clamp(y, 0, height - 1)) * static_cast<size_t>(width) + static_cast<size_t>(std::clamp(x, 0, width - 1))]);
    };
    for (int z = 0; z < m_resolution; ++z)
        for (int x = 0; x < m_resolution; ++x) {
            const float fx = static_cast<float>(x) / static_cast<float>(m_resolution - 1) * static_cast<float>(width - 1);
            const float fz = static_cast<float>(z) / static_cast<float>(m_resolution - 1) * static_cast<float>(height - 1);
            const int ix = static_cast<int>(fx), iz = static_cast<int>(fz);
            const float tx = fx - static_cast<float>(ix), tz = fz - static_cast<float>(iz);
            const float h = glm::mix(glm::mix(at(ix, iz), at(ix + 1, iz), tx), glm::mix(at(ix, iz + 1), at(ix + 1, iz + 1), tx), tz);
            m_heights[index(x, z)] = static_cast<u16>(std::lround(std::clamp(h, 0.0f, 65535.0f)));
        }
    markDirty(TerrainChannel::Height, fullRect());
}

bool TerrainData::importHeightmap(std::span<const u8> imageFileBytes) {
    int w = 0, h = 0, n = 0;
    stbi_us* px = stbi_load_16_from_memory(imageFileBytes.data(), static_cast<int>(imageFileBytes.size()), &w, &h, &n, 1);
    if (!px) {
        SD_ERROR("Terrain: heightmap could not be decoded: {}", stbi_failure_reason());
        return false;
    }
    setHeightsFromImage(std::span<const u16>(px, static_cast<size_t>(w) * static_cast<size_t>(h)), w, h);
    stbi_image_free(px);
    return true;
}

bool TerrainData::importHeightmapFile(const std::string& fullPath) {
    const auto bytes = assets::readFileBytes(fullPath);
    if (!bytes) {
        SD_ERROR("Terrain: cannot read heightmap '{}'", fullPath);
        return false;
    }
    return importHeightmap(*bytes);
}

} // namespace sd
