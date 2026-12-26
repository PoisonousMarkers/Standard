#include "Contact.h"
#include "GunArt.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <thread>
#include <unordered_set>

namespace wl {

namespace {

constexpr float kAbout = 0.09f; // metres of air that are kept round a shape

vec3 nearestOn(const vec3& p, const vec3& a, const vec3& b, const vec3& c) {
    const vec3 ab = b - a, ac = c - a, ap = p - a;
    const float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) return a;
    const vec3 bp = p - b;
    const float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) return a + ab * (d1 / std::max(d1 - d3, 1e-12f));
    const vec3 cp = p - c;
    const float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) return a + ac * (d2 / std::max(d2 - d6, 1e-12f));
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && d4 - d3 >= 0.0f && d5 - d6 >= 0.0f) return b + (c - b) * ((d4 - d3) / std::max(d4 - d3 + d5 - d6, 1e-12f));
    const float sum = va + vb + vc;
    return std::abs(sum) < 1e-18f ? a : a + ab * (vb / sum) + ac * (vc / sum);
}

struct Corner {
    std::array<vec3, 3> at;
    vec3 normal{0.0f};
    std::array<int, 3> bone{};
};

} // namespace

std::shared_ptr<const Shape> Shape::of(const ModelData& model, float cell, const std::vector<std::string>& without) {
    auto made = std::make_shared<Shape>();
    Shape& s = *made;
    s.m_cell = cell;
    for (const Joint& j : model.skeleton.joints) s.unposed.push_back(j.inverseBind), s.names.push_back(j.name), s.parents.push_back(j.parent);
    if (s.names.empty()) s.unposed.push_back(mat4(1.0f)), s.names.push_back(""), s.parents.push_back(-1);
    s.about.assign(s.names.size(), AABB{vec3(1e9f), vec3(-1e9f)});
    std::vector<Corner> faces;
    vec3 low(1e9f), high(-1e9f);
    for (size_t p = 0; p < model.parts.size(); ++p) {
        if (std::find(without.begin(), without.end(), model.parts[p].name) != without.end()) continue;
        const MeshData mesh = atRest(model, p);
        const std::vector<SkinVertex>& weights = model.parts[p].mesh.skin;
        const auto boneOf = [&](u32 v) {
            if (weights.size() != mesh.vertices.size()) return 0;
            const SkinVertex& w = weights[v];
            return static_cast<int>(w.joints[std::max_element(w.weights, w.weights + 4) - w.weights]);
        };
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            Corner f;
            for (size_t k = 0; k < 3; ++k) f.at[k] = mesh.vertices[mesh.indices[i + k]].position, f.bone[k] = boneOf(mesh.indices[i + k]);
            const vec3 n = glm::cross(f.at[1] - f.at[0], f.at[2] - f.at[0]);
            const float area = glm::length(n);
            if (area < 1e-12f) continue;
            f.normal = n / area;
            for (const vec3& v : f.at) low = glm::min(low, v), high = glm::max(high, v);
            faces.push_back(f);
        }
    }
    if (faces.empty()) return made;
    s.bounds = {low, high};
    s.m_low = low - vec3(kAbout);
    s.m_size = ivec3(glm::ceil((high - low + vec3(2.0f * kAbout)) / cell)) + 1;
    const size_t count = static_cast<size_t>(s.m_size.x) * static_cast<size_t>(s.m_size.y) * static_cast<size_t>(s.m_size.z);

    // What is inside: along every line through the places, how often it went in and has not come out again. The models
    // have cracks, and a line may run into one: two of the three directions decide.
    std::vector<uint8_t> votes(count, 0);
    for (int axis = 0; axis < 3; ++axis) {
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        struct Cross { float at; int way; };
        std::vector<std::vector<Cross>> lines(static_cast<size_t>(s.m_size[u]) * static_cast<size_t>(s.m_size[v]));
        for (const Corner& f : faces) {
            const vec2 a(f.at[0][u], f.at[0][v]), b(f.at[1][u], f.at[1][v]), c(f.at[2][u], f.at[2][v]);
            const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
            if (std::abs(area) < 1e-14f) continue;
            const vec2 off(s.m_low[u] + 3.1e-5f, s.m_low[v] + 1.7e-5f), lo = (glm::min(a, glm::min(b, c)) - off) / cell, hi = (glm::max(a, glm::max(b, c)) - off) / cell;
            for (int y = std::max(static_cast<int>(std::ceil(lo.y)), 0); y <= std::min(static_cast<int>(std::floor(hi.y)), s.m_size[v] - 1); ++y)
                for (int x = std::max(static_cast<int>(std::ceil(lo.x)), 0); x <= std::min(static_cast<int>(std::floor(hi.x)), s.m_size[u] - 1); ++x) {
                    const vec2 p = off + vec2(static_cast<float>(x), static_cast<float>(y)) * cell;
                    const auto side = [&](const vec2& q, const vec2& r) { return (r.x - q.x) * (p.y - q.y) - (r.y - q.y) * (p.x - q.x); };
                    const float wa = side(b, c) / area, wb = side(c, a) / area, wc = 1.0f - wa - wb;
                    if (wa < 0.0f || wb < 0.0f || wc < 0.0f) continue;
                    lines[static_cast<size_t>(y * s.m_size[u] + x)].push_back({f.at[0][axis] * wa + f.at[1][axis] * wb + f.at[2][axis] * wc, area > 0.0f ? -1 : 1});
                }
        }
        for (int y = 0; y < s.m_size[v]; ++y)
            for (int x = 0; x < s.m_size[u]; ++x) {
                auto& line = lines[static_cast<size_t>(y * s.m_size[u] + x)];
                if (line.size() < 2) continue;
                std::sort(line.begin(), line.end(), [](const Cross& a, const Cross& b) { return a.at < b.at; });
                int in = 0;
                size_t next = 0;
                for (int z = 0; z < s.m_size[axis]; ++z) {
                    const float at = s.m_low[axis] + static_cast<float>(z) * cell;
                    while (next < line.size() && line[next].at <= at) in += line[next++].way;
                    ivec3 c;
                    c[axis] = z, c[u] = x, c[v] = y;
                    if (in > 0) ++votes[s.index(c)];
                }
            }
    }
    const auto place = [&](const ivec3& c) { return s.m_low + vec3(c) * cell; };
    const auto cellOf = [&](const vec3& at) { return glm::clamp(ivec3(glm::round((at - s.m_low) / cell)), ivec3(0), s.m_size - 1); };
    const auto inside = [&](const vec3& at) { return votes[s.index(cellOf(at))] >= 2; };

    // The nearest skin: near it from the faces themselves, further away handed on from place to place. Faces that
    // lie inside of something else are not its outer skin.
    std::vector<vec3> skinAt(count, vec3(1e6f));
    std::vector<uint8_t> boneAt(count, kNoBone);
    std::unordered_set<uint64_t> spread;
    for (const Corner& f : faces) {
        const vec3 lo = glm::min(f.at[0], glm::min(f.at[1], f.at[2])), hi = glm::max(f.at[0], glm::max(f.at[1], f.at[2]));
        const ivec3 from = glm::clamp(ivec3(glm::floor((lo - s.m_low) / cell)) - 1, ivec3(0), s.m_size - 1), to = glm::clamp(ivec3(glm::ceil((hi - s.m_low) / cell)) + 1, ivec3(0), s.m_size - 1);
        for (int z = from.z; z <= to.z; ++z)
            for (int y = from.y; y <= to.y; ++y)
                for (int x = from.x; x <= to.x; ++x) {
                    const ivec3 c(x, y, z);
                    const vec3 p = place(c), near = nearestOn(p, f.at[0], f.at[1], f.at[2]);
                    const float d = glm::length(p - near);
                    if (d > 1.8f * cell || d >= glm::length(p - skinAt[s.index(c)])) continue;
                    if (inside(near + f.normal * (0.9f * cell))) continue; // under something else
                    size_t k = 0;
                    for (size_t i = 1; i < 3; ++i)
                        if (glm::length(f.at[i] - near) < glm::length(f.at[k] - near)) k = i;
                    skinAt[s.index(c)] = near, boneAt[s.index(c)] = static_cast<uint8_t>(f.bone[k]);
                    const ivec3 q = ivec3(glm::floor((near - low) / (1.5f * cell)));
                    if (d < 0.9f * cell && spread.insert((static_cast<uint64_t>(q.x) << 42) | (static_cast<uint64_t>(q.y) << 21) | static_cast<uint64_t>(q.z)).second) s.skin.push_back({near, f.bone[k]});
                }
    }
    for (int round = 0; round < 2; ++round)
        for (int way = 0; way < 8; ++way) {
            const ivec3 step((way & 1) ? 1 : -1, (way & 2) ? 1 : -1, (way & 4) ? 1 : -1);
            const auto run = [&](int axis, auto&& each) {
                for (int i = step[axis] > 0 ? 0 : s.m_size[axis] - 1; i >= 0 && i < s.m_size[axis]; i += step[axis]) each(i);
            };
            run(2, [&](int z) { run(1, [&](int y) { run(0, [&](int x) {
                const ivec3 c(x, y, z);
                const size_t at = s.index(c);
                const vec3 p = place(c);
                float best = glm::length(p - skinAt[at]);
                for (int axis = 0; axis < 3; ++axis) {
                    ivec3 o = c;
                    o[axis] -= step[axis];
                    if (o[axis] < 0 || o[axis] >= s.m_size[axis]) continue;
                    const size_t other = s.index(o);
                    if (const float d = glm::length(p - skinAt[other]); d < best) best = d, skinAt[at] = skinAt[other], boneAt[at] = boneAt[other];
                }
            }); }); });
        }
    s.m_distance.resize(count);
    for (size_t i = 0; i < count; ++i) {
        const ivec3 c(static_cast<int>(i) % s.m_size.x, static_cast<int>(i) / s.m_size.x % s.m_size.y, static_cast<int>(i) / (s.m_size.x * s.m_size.y));
        const vec3 p = place(c);
        const float d = std::min(glm::length(p - skinAt[i]), 3.0f);
        s.m_distance[i] = static_cast<int16_t>(std::lround((votes[i] >= 2 ? -d : d) * 1.0e4f));
        if (boneAt[i] != kNoBone && (votes[i] >= 2 || d < 0.075f)) {
            AABB& box = s.about[boneAt[i]];
            box.min = glm::min(box.min, p - cell), box.max = glm::max(box.max, p + cell);
        }
    }
    s.m_bone = std::move(boneAt);
    // Fewer points, in clumps.
    std::map<std::array<int, 4>, std::vector<vec3>> lumps;
    std::set<std::array<int, 4>> seen;
    const auto key = [&](const Point& p, float size) {
        const ivec3 q = ivec3(glm::floor((p.at - low) / size));
        return std::array<int, 4>{p.bone, q.x, q.y, q.z};
    };
    for (const Point& p : s.skin)
        if (seen.insert(key(p, std::max(0.022f, 1.5f * cell))).second) lumps[key(p, 0.10f)].push_back(p.at);
    for (const auto& [k, points] : lumps) {
        Clump c;
        c.bone = k[0], c.from = s.few.size();
        vec3 lo(1e9f), hi(-1e9f);
        for (const vec3& p : points) lo = glm::min(lo, p), hi = glm::max(hi, p), s.few.push_back(p);
        c.to = s.few.size(), c.centre = 0.5f * (lo + hi);
        for (const vec3& p : points) c.radius = std::max(c.radius, glm::length(p - c.centre));
        s.clumps.push_back(c);
    }
    return made;
}

float Shape::distance(const vec3& at) const {
    if (m_distance.empty()) return 1.0f;
    const vec3 p = (at - m_low) / m_cell;
    const ivec3 c = ivec3(glm::floor(p));
    if (glm::any(glm::lessThan(c, ivec3(0))) || glm::any(glm::greaterThanEqual(c, m_size - 1))) return 1.0f;
    const vec3 f = p - vec3(c);
    const size_t i = index(c), y = static_cast<size_t>(m_size.x), z = y * static_cast<size_t>(m_size.y);
    const auto v = [&](size_t n) { return static_cast<float>(m_distance[n]); };
    const auto row = [&](size_t n) { return v(n) + (v(n + 1) - v(n)) * f.x; };
    const float a = row(i), b = row(i + y), d = row(i + z), e = row(i + y + z);
    const float near = a + (b - a) * f.y, far = d + (e - d) * f.y;
    return (near + (far - near) * f.z) * 1.0e-4f;
}

vec3 Shape::outward(const vec3& at) const {
    const float h = 0.75f * m_cell;
    vec3 g;
    for (int i = 0; i < 3; ++i) {
        vec3 e(0.0f);
        e[i] = h;
        g[i] = distance(at + e) - distance(at - e);
    }
    const float l = glm::length(g);
    return l > 1e-6f ? g / l : vec3(0, 1, 0);
}

int Shape::bone(const vec3& at) const {
    const ivec3 c = ivec3(glm::round((at - m_low) / m_cell));
    if (m_bone.empty() || glm::any(glm::lessThan(c, ivec3(0))) || glm::any(glm::greaterThanEqual(c, m_size))) return kNoBone;
    return m_bone[index(c)];
}

std::shared_ptr<const FigureShapes> FigureShapes::load(const std::function<std::optional<ModelData>(const std::string&)>& read, const std::vector<std::string>& guns, const std::array<std::string, 3>& looks) {
    auto all = std::make_shared<FigureShapes>();
    all->guns.resize(guns.size());
    struct Job { std::string name; float cell; std::shared_ptr<const Shape>* to; };
    std::vector<Job> jobs{{"wracker", 0.010f, &all->body}, {"gear_holster", 0.006f, &all->holster}, {"small_pack", 0.010f, &all->worn[SmallPack]}, {"pack", 0.010f, &all->worn[StandardPack]},
                          {"big_pack", 0.010f, &all->worn[BigPack]}, {"vest_50", 0.010f, &all->worn[Vest50]}, {"vest_75", 0.010f, &all->worn[Vest75]}, {"quiet_boots", 0.010f, &all->worn[QuietBoots]}};
    for (size_t g = 0; g < guns.size(); ++g) jobs.push_back({guns[g], 0.007f, &all->guns[g]});
    for (size_t i = 0; i < looks.size(); ++i)
        if (!looks[i].empty()) jobs.push_back({looks[i], 0.010f, &all->worn[LookHelmet + i]});
    std::atomic<size_t> next{0};
    const auto work = [&] {
        for (size_t i = next++; i < jobs.size(); i = next++)
            if (const auto model = read(jobs[i].name)) *jobs[i].to = Shape::of(*model, jobs[i].cell);
    };
    std::vector<std::thread> others;
    for (unsigned i = 1; i < std::clamp(std::thread::hardware_concurrency(), 1u, 6u); ++i) others.emplace_back(work);
    work();
    for (std::thread& t : others) t.join();
    return all;
}

void Solid::set(std::shared_ptr<const Shape> shape) {
    m_shape = std::move(shape);
    const size_t n = m_shape ? m_shape->names.size() : 0;
    m_to.assign(n, mat4(1.0f)), m_from.assign(n, mat4(1.0f)), m_ball.assign(n, vec4(0.0f, 0.0f, 0.0f, -1.0f)), m_there.assign(n, 0);
}

void Solid::placed(size_t i) {
    const AABB& box = m_shape->about[i];
    m_there[i] = 1;
    m_ball[i] = box.min.x > box.max.x ? vec4(0.0f, 0.0f, 0.0f, -1.0f) : vec4(vec3(m_to[i] * vec4((box.min + box.max) * 0.5f, 1.0f)), 0.5f * glm::length(box.max - box.min));
}

void Solid::put(int bone, const mat4& world) {
    const size_t i = static_cast<size_t>(bone);
    m_to[i] = world * m_shape->unposed[i];
    m_from[i] = glm::inverse(m_to[i]);
    placed(i);
}

void Solid::moveAll(const mat4& world) {
    const mat4 back = glm::inverse(world);
    for (size_t i = 0; i < m_to.size(); ++i) m_to[i] = world, m_from[i] = back, placed(i);
}

void Solid::leave(int bone) { m_there[static_cast<size_t>(bone)] = 0; }

void Solid::rest() {
    for (size_t i = 0; i < m_to.size(); ++i)
        if (const int up = m_shape->parents[i]; !m_there[i] && up >= 0 && m_there[static_cast<size_t>(up)]) m_to[i] = m_to[static_cast<size_t>(up)], m_from[i] = m_from[static_cast<size_t>(up)], placed(i);
}

void Solid::among(const vec3& at, float radius, const std::vector<uint8_t>& counts, Bones& found) const {
    found.clear();
    for (size_t i = 0; i < m_to.size(); ++i) {
        const vec4& ball = m_ball[i];
        if (ball.w < 0.0f || !m_there[i] || (!counts.empty() && !counts[i])) continue;
        const vec3 to = at - vec3(ball);
        if (glm::dot(to, to) > (radius + ball.w) * (radius + ball.w)) continue;
        const AABB& box = m_shape->about[i];
        const vec3 p = vec3(m_from[i] * vec4(at, 1.0f)), off = p - glm::clamp(p, box.min, box.max);
        if (glm::dot(off, off) <= radius * radius) found.push_back(static_cast<uint8_t>(i));
    }
}

Solid::Touch Solid::touch(const vec3& at, float near, const Bones& bones) const {
    std::vector<mat4> ways;
    for (const uint8_t i : bones) ways.push_back(m_from[i]);
    return touch(at, ways, near, bones);
}

Solid::Touch Solid::touch(const vec3& at, const std::vector<mat4>& ways, float near, const Bones& bones) const {
    Touch best;
    best.distance = near;
    vec3 where(0.0f);
    for (size_t n = 0; n < bones.size(); ++n) {
        const uint8_t i = bones[n];
        const AABB& box = m_shape->about[i];
        const mat4& way = ways[n];
        const vec3 p = vec3(way[0]) * at.x + vec3(way[1]) * at.y + vec3(way[2]) * at.z + vec3(way[3]);
        if (p.x < box.min.x || p.y < box.min.y || p.z < box.min.z || p.x > box.max.x || p.y > box.max.y || p.z > box.max.z) continue;
        const float d = m_shape->distance(p);
        if (d >= best.distance || m_shape->bone(p) != static_cast<int>(i)) continue;
        best.distance = d, best.bone = i, where = p;
    }
    if (best.bone != Shape::kNoBone) best.out = mat3(m_to[static_cast<size_t>(best.bone)]) * m_shape->outward(where);
    return best;
}

float Solid::distance(const vec3& at, float near, const Bones& bones) const {
    for (const uint8_t i : bones) {
        const vec3 to = at - vec3(m_ball[i]);
        if (glm::dot(to, to) > (near + m_ball[i].w) * (near + m_ball[i].w)) continue;
        const vec3 p = vec3(m_from[i] * vec4(at, 1.0f));
        if (const float d = m_shape->distance(p); d < near && m_shape->bone(p) == static_cast<int>(i)) near = d;
    }
    return near;
}

bool Solid::close(const vec3& at, float near, const Bones& bones) const {
    // The place itself may go with the next bone while what is about it goes with this one, so only the box of the bone counts.
    for (const uint8_t i : bones) {
        const vec3 p = vec3(m_from[i] * vec4(at, 1.0f));
        const AABB& box = m_shape->about[i];
        if (glm::any(glm::lessThan(p, box.min - near)) || glm::any(glm::greaterThan(p, box.max + near))) continue;
        if (m_shape->distance(p) < near) return true;
    }
    return false;
}

Solid::Touch Solid::touch(const vec3& at, float near) const {
    Bones all;
    among(at, 0.0f, {}, all);
    return touch(at, near, all);
}

mat4 yielded(const mat4& frame, const vec3& about, const Yield& y) {
    const float a = glm::length(y.turn);
    const quat turn = a > 1e-7f ? glm::angleAxis(a, y.turn / a) : quat(1, 0, 0, 0);
    return frame * glm::translate(mat4(1.0f), about + y.move) * glm::mat4_cast(turn) * glm::translate(mat4(1.0f), -about);
}

float yield(Solid& thing, const std::vector<uint8_t>& counts, const mat4& frame, const vec3& about, const std::vector<Obstacle>& obstacles, const Willing& willing, Yield& kept, int rounds, const std::vector<Reach>& arms) {
    if (!thing.shape()) return 0.0f;
    const Shape& shape = *thing.shape();
    const mat4 toFrame = glm::inverse(frame);
    // Every point as it stands in the frame that moves, clump by clump.
    struct Lump { vec3 centre; const Shape::Clump* of; mat4 to; };
    std::vector<Lump> lumps;
    for (const Shape::Clump& c : shape.clumps) {
        if (!thing.there(c.bone) || (!counts.empty() && !counts[static_cast<size_t>(c.bone)])) continue;
        const mat4 to = toFrame * thing.of(c.bone);
        lumps.push_back({vec3(to * vec4(c.centre, 1.0f)), &c, to});
    }
    constexpr float kLever = 0.25f; // metres: a turn counts as much as moving this far from what it turns about
    constexpr float kSpare = 0.03f; // metres it may go before what is near each clump is looked for again
    struct Pair { size_t lump; const Obstacle* with; Solid::Bones bones; };
    std::vector<Pair> pairs;
    std::vector<mat4> ways; // from the file of `thing` to that of what is in its way, by bone
    Yield looked;
    float worst = 0.0f;
    Yield best;
    float least = std::numeric_limits<float>::max();
    for (int round = 0; round <= rounds; ++round) {
        const mat4 now = yielded(frame, about, kept);
        const mat3 back = glm::transpose(mat3(now));
        if (round == 0 || glm::length(kept.move - looked.move) + 0.8f * glm::length(kept.turn - looked.turn) > kSpare) {
            pairs.clear(), looked = kept;
            Solid::Bones found;
            for (size_t l = 0; l < lumps.size(); ++l) {
                const vec3 centre = vec3(now * vec4(lumps[l].centre, 1.0f));
                for (const Obstacle& o : obstacles) {
                    if (!o.solid || !o.solid->shape()) continue;
                    o.solid->among(centre, lumps[l].of->radius + kSpare, o.counts, found);
                    if (!found.empty()) pairs.push_back({l, &o, found});
                }
            }
        }
        float m[6][7]{}, all = 0.0f;
        worst = 0.0f;
        for (const Pair& pair : pairs) {
            const Lump& l = lumps[pair.lump];
            const vec3 centre = vec3(now * vec4(l.centre, 1.0f));
            {
                const Obstacle& o = *pair.with;
                const Solid::Bones& near = pair.bones;
                if (!o.solid->close(centre, l.of->radius + 0.011f, near)) continue;
                ways.clear();
                const mat4 there = now * l.to;
                for (const uint8_t b : near) ways.push_back(o.solid->from(b) * there);
                for (size_t i = l.of->from; i < l.of->to; ++i) {
                    const Solid::Touch t = o.solid->touch(shape.few[i], ways, o.room, near);
                    if (t.bone == Shape::kNoBone) continue;
                    const vec3 local = vec3(l.to * vec4(shape.few[i], 1.0f));
                    const float need = o.room - t.distance;
                    worst = std::max(worst, need);
                    const vec3 n = back * t.out, spin = glm::cross(local - about - kept.move, n) / kLever;
                    const float row[7] = {n.x, n.y, n.z, spin.x, spin.y, spin.z, need};
                    for (int a = 0; a < 6; ++a)
                        for (int b = 0; b < 7; ++b) m[a][b] += need * row[a] * row[b]; // the deeper, the more it says
                    all += need;
                }
            }
        }
        float stretched = 0.0f;
        for (const Reach& arm : arms) {
            if (worst > 0.002f && round + 1 >= rounds && rounds > 1) break; // the body has the last word
            const vec3 at = vec3(now * vec4(arm.at, 1.0f)), to = arm.shoulder - at;
            const float far = std::max(glm::length(to), 1e-4f), off = far > arm.most ? far - arm.most : std::max(arm.least - far, 0.0f);
            if (off <= 0.0f) continue;
            constexpr float kSays = 10.0f; // as much as so many places that touch
            const vec3 n = back * to / (far > arm.most ? far : -far), spin = glm::cross(arm.at - about, n) / kLever;
            const float row[7] = {n.x, n.y, n.z, spin.x, spin.y, spin.z, off};
            for (int a = 0; a < 6; ++a)
                for (int b = 0; b < 7; ++b) m[a][b] += kSays * off * row[a] * row[b];
            all += kSays * off;
            stretched = std::max(stretched, off);
        }
        // A knee can press the gun against the arm and the next correction can drive it back
        // into the knee. Keep the better fit before looking for a different grip.
        if (!arms.empty() && stretched <= 0.001f && worst < least) {
            least = worst;
            best = kept;
        }
        if ((worst <= 0.0005f && stretched <= 0.001f) || round == rounds) break;
        float x[6]{};
        for (int a = 0; a < 6; ++a) {
            const float free = std::max((a < 3 ? willing.move[a] : willing.turn[a - 3]), 1e-4f);
            m[a][a] += 0.015f * all / free;
        }
        for (int a = 0; a < 6; ++a) { // symmetric and positive: no need to look for the largest
            for (int b = a + 1; b < 6; ++b) {
                const float f = m[b][a] / m[a][a];
                for (int c = a; c < 7; ++c) m[b][c] -= f * m[a][c];
            }
        }
        for (int a = 5; a >= 0; --a) {
            x[a] = m[a][6];
            for (int b = a + 1; b < 6; ++b) x[a] -= m[a][b] * x[b];
            x[a] /= m[a][a];
        }
        kept.move += vec3(x[0], x[1], x[2]);
        kept.turn += vec3(x[3], x[4], x[5]) / kLever;
        if (const float l = glm::length(kept.move); l > willing.mostMove) kept.move *= willing.mostMove / l;
        if (const float l = glm::length(kept.turn); l > willing.mostTurn) kept.turn *= willing.mostTurn / l;
    }
    if (worst > 0.025f && least < worst) { // same threshold as the grip search in PlayerModel
        kept = best;
        worst = least;
    }
    const mat4 moved = yielded(frame, about, kept);
    for (size_t i = 0; i < shape.names.size(); ++i)
        if (const int b = static_cast<int>(i); thing.there(b) && (counts.empty() || counts[i])) thing.put(b, moved * toFrame * thing.of(b) * glm::inverse(shape.unposed[i]));
    return worst;
}

} // namespace wl
