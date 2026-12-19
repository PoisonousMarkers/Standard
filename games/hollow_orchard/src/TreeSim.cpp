#include "TreeSim.h"
#include <algorithm>
#include <cmath>

namespace ho {

const std::array<Variety, 6> kVarieties{{
    {"Wren's Russet", "Eater", 5, 3, 3, 2, 0xc9893a, 19, "Sweet and rough-skinned. Everyone's favourite to eat."},
    {"Linnet Pippin", "Early", 3, 1, 3, 3, 0xd8c24a, 15, "Bright and early, and bruises if you look at it."},
    {"Hob's Scarlet", "Show", 3, 2, 1, 5, 0xc8452d, 20, "Showy red, and frost tender at blossom."},
    {"Winter Hoard", "Keeper", 2, 5, 4, 2, 0x8aa04a, 22, "Dull to look at; keeps until spring."},
    {"Marrow Green", "Cooker", 1, 4, 4, 1, 0x9cc47a, 21, "Sharp and heavy."},
    {"Sourwick", "Cider", 1, 2, 5, 3, 0x9a6b2e, 21, "Bitter and perfect for the press."},
}};

int varietyIndex(std::string_view name) {
    for (size_t i = 0; i < kVarieties.size(); ++i)
        if (kVarieties[i].name == name) return static_cast<int>(i);
    return -1;
}

std::string_view gradeName(Grade g) {
    switch (g) {
    case Grade::Eating: return "eating";
    case Grade::Keeping: return "keeping";
    default: return "pressing";
    }
}

int Tree::fruitOnTree() const {
    int n = 0;
    for (const Fruit& f : fruit) n += f.picked ? 0 : 1;
    return n;
}

namespace {

constexpr int kMaxLimbs = 170;
constexpr float kOpenCentreRadius = 0.32f;
constexpr float kCentreHeight = 1.45f;

vec3 anyPerpendicular(const vec3& d) {
    const vec3 a = std::abs(d.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    return glm::normalize(glm::cross(d, a));
}

vec3 rotateAround(const vec3& v, const vec3& axis, float angle) {
    return glm::normalize(glm::angleAxis(angle, glm::normalize(axis)) * v);
}

// Squared distance between segments p1-q1 and p2-q2; s and t are the closest parameters.
float segmentDistance2(const vec3& p1, const vec3& q1, const vec3& p2, const vec3& q2, float& s, float& t) {
    const vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    const float a = glm::dot(d1, d1), e = glm::dot(d2, d2), f = glm::dot(d2, r);
    if (a <= 1e-8f && e <= 1e-8f) {
        s = t = 0.0f;
        return glm::dot(r, r);
    }
    if (a <= 1e-8f) {
        s = 0.0f;
        t = std::clamp(f / e, 0.0f, 1.0f);
    } else {
        const float c = glm::dot(d1, r);
        if (e <= 1e-8f) {
            t = 0.0f;
            s = std::clamp(-c / a, 0.0f, 1.0f);
        } else {
            const float b = glm::dot(d1, d2), denom = a * e - b * b;
            s = denom != 0.0f ? std::clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = std::clamp(-c / a, 0.0f, 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = std::clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
    }
    const vec3 c1 = p1 + d1 * s, c2 = p2 + d2 * t;
    return glm::dot(c1 - c2, c1 - c2);
}

bool related(const Tree& tree, int a, int b) {
    const Limb& la = tree.limbs[static_cast<size_t>(a)];
    const Limb& lb = tree.limbs[static_cast<size_t>(b)];
    if (la.parent == b || lb.parent == a) return true;
    if (la.parent >= 0 && la.parent == lb.parent && std::abs(la.at - lb.at) < 0.2f) return true;
    // Grandparent junctions: a child starting at the very base of its parent.
    if (la.parent >= 0 && tree.limbs[static_cast<size_t>(la.parent)].parent == b && la.at < 0.15f) return true;
    if (lb.parent >= 0 && tree.limbs[static_cast<size_t>(lb.parent)].parent == a && lb.at < 0.15f) return true;
    return false;
}

std::vector<int> childCounts(const Tree& tree) {
    std::vector<int> n(tree.limbs.size(), 0);
    for (const Limb& l : tree.limbs)
        if (l.parent >= 0) ++n[static_cast<size_t>(l.parent)];
    return n;
}

float baseShootLength(int order) {
    static constexpr float lengths[] = {0.75f, 0.62f, 0.48f, 0.36f, 0.28f, 0.22f};
    return lengths[std::min(order, 5)];
}

// One spring of growth: every tip extends, and some throw a side shoot.
void growShoots(Tree& tree, Rng& rng) {
    updateGeometry(tree);
    const std::vector<int> children = childCounts(tree);
    const float vig = std::clamp(tree.vigour / 100.0f, 0.2f, 1.0f);
    const float youth = tree.age < 4.0f ? 1.25f : tree.age > 18.0f ? 0.7f : 1.0f;
    const size_t count = tree.limbs.size();
    for (size_t i = 0; i < count; ++i) {
        if (children[i] != 0) continue;
        if (tree.limbs.size() >= static_cast<size_t>(kMaxLimbs)) break;
        const Limb parent = tree.limbs[i];
        if (parent.order >= 6) continue;
        const float len = baseShootLength(parent.order) * (0.6f + 0.6f * vig) * youth;
        // The leader / extension: keeps the limb's line, bends up toward the light.
        Limb ext;
        ext.parent = static_cast<int>(i);
        ext.at = 1.0f;
        ext.order = parent.order;
        const float upPull = parent.order == 0 ? 0.6f : parent.order <= 2 ? 0.18f : 0.05f;
        const vec3 wander{rng.range(-1, 1), rng.range(-0.3f, 0.3f), rng.range(-1, 1)};
        ext.dir = glm::normalize(parent.dir + vec3(0, upPull, 0) + wander * 0.22f);
        if (parent.order >= 3) ext.dir = glm::normalize(ext.dir + vec3(0, -0.08f, 0)); // fruit wood droops
        ext.length = len * rng.range(0.8f, 1.15f);
        tree.limbs.push_back(ext);
        // Side shoots: the trunk throws scaffolds, the rest one or two laterals.
        const int laterals = parent.order == 0 ? (tree.end[i].y > 0.7f ? 3 : 0)
                             : rng.uniform() < 0.75f ? (rng.uniform() < 0.3f ? 2 : 1)
                                                     : 0;
        const float azimuth0 = rng.range(0.0f, sd::math::kTau);
        for (int k = 0; k < laterals; ++k) {
            if (tree.limbs.size() >= static_cast<size_t>(kMaxLimbs)) break;
            Limb lat;
            lat.parent = static_cast<int>(i);
            lat.at = parent.order == 0 ? rng.range(0.55f, 0.95f) : rng.range(0.6f, 1.0f);
            lat.order = parent.order + 1;
            const vec3 side = rotateAround(anyPerpendicular(parent.dir), parent.dir, azimuth0 + 2.39996f * static_cast<float>(k));
            const float spread = parent.order == 0 ? glm::radians(rng.range(48.0f, 62.0f)) : glm::radians(rng.range(32.0f, 55.0f));
            vec3 d = glm::normalize(parent.dir * std::cos(spread) + side * std::sin(spread));
            d = glm::normalize(d + vec3(0, lat.order <= 2 ? 0.12f : -0.06f, 0));
            lat.dir = d;
            lat.length = baseShootLength(lat.order) * (0.6f + 0.6f * vig) * youth * rng.range(0.75f, 1.1f);
            tree.limbs.push_back(lat);
        }
    }
}

// Unpruned years: scaffolds throw water sprouts straight up through the canopy. They
// ignore the growth cap, which is what makes a neglected tree a thicket.
void throwWaterSprouts(Tree& tree, Rng& rng, int count) {
    updateGeometry(tree);
    std::vector<int> scaffolds;
    for (size_t i = 0; i < tree.limbs.size(); ++i)
        if (tree.limbs[i].order == 1 || tree.limbs[i].order == 2) scaffolds.push_back(static_cast<int>(i));
    if (scaffolds.size() < 2) return;
    auto pickScaffold = [&] { return scaffolds[static_cast<size_t>(rng.uniform() * static_cast<float>(scaffolds.size())) % scaffolds.size()]; };
    for (int k = 0; k < count; ++k) {
        const int p = pickScaffold();
        // Sprouts shoot for the light through the crown, straight through a neighbour's wood.
        int q = -1;
        for (int tries = 0; tries < 12 && q < 0; ++tries) {
            const int c = pickScaffold();
            const Limb& lc = tree.limbs[static_cast<size_t>(c)];
            const Limb& lp = tree.limbs[static_cast<size_t>(p)];
            if (c != p && lc.parent != p && lp.parent != c && lc.parent != lp.parent && tree.end[static_cast<size_t>(c)].y > tree.start[static_cast<size_t>(p)].y + 0.3f) q = c;
        }
        if (q < 0) continue;
        Limb s;
        s.parent = p;
        s.at = rng.range(0.35f, 0.7f);
        s.order = tree.limbs[static_cast<size_t>(p)].order + 1;
        const vec3 from = glm::mix(tree.start[static_cast<size_t>(p)], tree.end[static_cast<size_t>(p)], s.at);
        const vec3 target = glm::mix(tree.start[static_cast<size_t>(q)], tree.end[static_cast<size_t>(q)], rng.range(0.4f, 0.7f));
        const vec3 to = target - from;
        if (glm::length(to) < 0.4f) continue;
        s.dir = glm::normalize(to);
        s.length = glm::length(to) * rng.range(1.3f, 1.6f);
        tree.limbs.push_back(s);
    }
}

void removeLimbs(Tree& tree, const std::vector<int>& dead) {
    if (dead.empty()) return;
    std::vector<int> remap(tree.limbs.size(), 0);
    std::vector<char> kill(tree.limbs.size(), 0);
    for (int d : dead) kill[static_cast<size_t>(d)] = 1;
    std::vector<Limb> kept;
    kept.reserve(tree.limbs.size());
    for (size_t i = 0; i < tree.limbs.size(); ++i) {
        if (kill[i]) {
            remap[i] = -1;
            continue;
        }
        remap[i] = static_cast<int>(kept.size());
        kept.push_back(tree.limbs[i]);
    }
    for (Limb& l : kept)
        if (l.parent >= 0) l.parent = remap[static_cast<size_t>(l.parent)];
    std::vector<Fruit> fruit;
    for (Fruit f : tree.fruit) {
        if (kill[static_cast<size_t>(f.limb)]) continue;
        f.limb = remap[static_cast<size_t>(f.limb)];
        fruit.push_back(f);
    }
    tree.limbs = std::move(kept);
    tree.fruit = std::move(fruit);
}

// Mabry's winter prune: open the centre, take out one of every crossing pair, keep the
// tree under 4 m and off the ground.
void keeperPrune(Tree& tree) {
    for (int pass = 0; pass < 3; ++pass) {
        updateGeometry(tree);
        const StructureReport r = evaluateStructure(tree);
        std::vector<int> cuts;
        for (int c : r.centre) cuts.push_back(c);
        for (int c : r.tooHigh) cuts.push_back(c);
        for (int c : r.tooLow) cuts.push_back(c);
        for (auto [a, b] : r.crossings) cuts.push_back(tree.limbs[static_cast<size_t>(a)].order >= tree.limbs[static_cast<size_t>(b)].order ? a : b);
        if (cuts.empty()) break;
        std::vector<char> mark(tree.limbs.size(), 0);
        for (int c : cuts)
            if (c > 0) // never the trunk's first limb
                for (int s : subtree(tree, c)) mark[static_cast<size_t>(s)] = 1;
        std::vector<int> dead;
        for (size_t i = 0; i < mark.size(); ++i)
            if (mark[i]) dead.push_back(static_cast<int>(i));
        removeLimbs(tree, dead);
    }
    updateGeometry(tree);
}

} // namespace

float totalWood(const Tree& tree) {
    float w = 0.0f;
    for (const Limb& l : tree.limbs) w += l.length;
    return w;
}

void updateGeometry(Tree& tree) {
    const size_t n = tree.limbs.size();
    tree.start.assign(n, vec3(0));
    tree.end.assign(n, vec3(0));
    for (size_t i = 0; i < n; ++i) { // parents always come before their children
        const Limb& l = tree.limbs[i];
        if (l.parent >= 0) {
            const size_t p = static_cast<size_t>(l.parent);
            tree.start[i] = tree.start[p] + (tree.end[p] - tree.start[p]) * l.at;
        }
        tree.end[i] = tree.start[i] + l.dir * l.length;
    }
    // Pipe model: a limb is as thick as the tips it feeds.
    std::vector<float> feeds(n, 1.0f);
    std::vector<int> children = childCounts(tree);
    for (size_t k = n; k-- > 0;) {
        if (children[k] > 0) feeds[k] = std::max(feeds[k] - 1.0f, 1.0f); // seeded with 1; children add below
        const int p = tree.limbs[k].parent;
        if (p >= 0) feeds[static_cast<size_t>(p)] += feeds[k];
    }
    tree.radius.assign(n, 0.0f);
    tree.tipRadius.assign(n, 0.0f);
    const float ageThick = 1.0f + 0.025f * std::min(tree.age, 40.0f);
    for (size_t i = 0; i < n; ++i) tree.radius[i] = std::min(0.006f + 0.0085f * std::sqrt(feeds[i]) * ageThick, 0.28f);
    for (size_t i = 0; i < n; ++i) tree.tipRadius[i] = tree.radius[i] * 0.45f;
    for (size_t i = 0; i < n; ++i) {
        const int p = tree.limbs[i].parent;
        if (p >= 0 && tree.limbs[i].at > 0.98f && tree.limbs[i].order == tree.limbs[static_cast<size_t>(p)].order)
            tree.tipRadius[static_cast<size_t>(p)] = std::max(tree.tipRadius[static_cast<size_t>(p)], tree.radius[i]);
    }
}

StructureReport evaluateStructure(const Tree& tree) {
    StructureReport r;
    const size_t n = tree.limbs.size();
    if (tree.start.size() != n) return r;
    for (size_t i = 0; i < n; ++i) {
        const Limb& l = tree.limbs[i];
        r.height = std::max(r.height, tree.end[i].y);
        const vec3& s = tree.start[i];
        // The open centre: nothing climbing straight up the middle above the scaffolds.
        if (i > 0 && s.y > kCentreHeight && std::hypot(s.x, s.z) < kOpenCentreRadius && l.dir.y > 0.72f) r.centre.push_back(static_cast<int>(i));
        if (i > 0 && l.order > 0 && tree.end[i].y < 0.5f) r.tooLow.push_back(static_cast<int>(i));
        if (tree.end[i].y > 4.0f && tree.start[i].y < 4.0f) r.tooHigh.push_back(static_cast<int>(i));
    }
    for (size_t a = 1; a < n; ++a) {
        for (size_t b = a + 1; b < n; ++b) {
            if (related(tree, static_cast<int>(a), static_cast<int>(b))) continue;
            float s = 0.0f, t = 0.0f;
            const float d2 = segmentDistance2(tree.start[a], tree.end[a], tree.start[b], tree.end[b], s, t);
            const float reach = tree.radius[a] + tree.radius[b] + 0.035f;
            if (d2 < reach * reach && s > 0.12f && t > 0.12f) r.crossings.emplace_back(static_cast<int>(a), static_cast<int>(b));
        }
    }
    float penalty = 7.0f * static_cast<float>(r.crossings.size()) + 9.0f * static_cast<float>(r.centre.size()) +
                    4.0f * static_cast<float>(r.tooLow.size()) + 6.0f * static_cast<float>(r.tooHigh.size());
    if (r.height > 4.0f) penalty += (r.height - 4.0f) * 20.0f;
    r.score = std::clamp(100.0f - penalty, 0.0f, 100.0f);
    return r;
}

std::vector<int> subtree(const Tree& tree, int limb) {
    std::vector<int> out{limb};
    std::vector<char> in(tree.limbs.size(), 0);
    in[static_cast<size_t>(limb)] = 1;
    for (size_t i = static_cast<size_t>(limb) + 1; i < tree.limbs.size(); ++i) {
        const int p = tree.limbs[i].parent;
        if (p >= 0 && in[static_cast<size_t>(p)]) {
            in[i] = 1;
            out.push_back(static_cast<int>(i));
        }
    }
    return out;
}

float cut(Tree& tree, int limb) {
    if (limb <= 0 || limb >= static_cast<int>(tree.limbs.size())) return 0.0f; // the trunk stays
    const std::vector<int> dead = subtree(tree, limb);
    float wood = 0.0f;
    for (int d : dead) wood += tree.limbs[static_cast<size_t>(d)].length;
    removeLimbs(tree, dead);
    tree.cutThisYear += wood;
    updateGeometry(tree);
    tree.structure = evaluateStructure(tree).score;
    return wood;
}

float cutFraction(const Tree& tree) {
    return tree.woodAtYearStart > 0.0f ? tree.cutThisYear / tree.woodAtYearStart : 0.0f;
}

std::vector<int> tips(const Tree& tree) {
    const std::vector<int> children = childCounts(tree);
    std::vector<int> out;
    for (size_t i = 0; i < children.size(); ++i)
        if (children[i] == 0) out.push_back(static_cast<int>(i));
    return out;
}

void seasonStep(Tree& tree, Season season, Rng& rng) {
    switch (season) {
    case Season::Spring:
        tree.age += 1.0f;
        growShoots(tree, rng);
        break;
    case Season::Summer:
        break;
    case Season::Autumn:
        break;
    case Season::Winter: {
        // Unpicked fruit falls; wood ages; buds form on two-year wood for next year.
        tree.fruit.clear();
        tree.fruitSize = 0.0f;
        for (Limb& l : tree.limbs) ++l.woodAge;
        float budWood = 0.0f;
        for (const Limb& l : tree.limbs)
            if (l.woodAge >= 2 && !l.damaged && l.order > 0) budWood += l.length;
        float buds = budWood * 6.0f * (0.5f + tree.vigour / 200.0f) * std::clamp(tree.health / 100.0f, 0.2f, 1.0f);
        if (cutFraction(tree) > 0.3f) buds *= 0.6f;
        tree.buds = static_cast<int>(std::min(buds, 220.0f));
        // Heavy pruning wakes the tree up; neglect slows it down.
        tree.vigour = std::clamp(0.7f * tree.vigour + 0.3f * (35.0f + tree.health * 0.4f + tree.soil * 5.0f) +
                                     (cutFraction(tree) > 0.15f ? 8.0f : 0.0f),
                                 10.0f, 100.0f);
        tree.resting = tree.health < 15.0f;
        tree.cutThisYear = 0.0f;
        tree.woodAtYearStart = totalWood(tree);
        break;
    }
    }
    updateGeometry(tree);
    tree.structure = evaluateStructure(tree).score;
}

void nightly(Tree& tree, const NightContext& ctx, Rng& rng) {
    // Water drains 8 a day (15 in drought); rain tops it up. Winter trees barely drink.
    float drain = ctx.drought ? 15.0f : 8.0f;
    if (ctx.season == Season::Winter) drain = 2.0f;
    tree.water = std::clamp(tree.water - drain + (ctx.rain ? 30.0f : 0.0f), 0.0f, 100.0f);
    // Health moves up to 3 a day toward a target set by water, soil and damage.
    int damaged = 0;
    for (const Limb& l : tree.limbs) damaged += l.damaged ? 1 : 0;
    const float target = std::clamp(30.0f + 0.8f * std::min(tree.water, 70.0f) + 4.0f * static_cast<float>(tree.soil) - 10.0f * static_cast<float>(damaged), 0.0f, 100.0f);
    tree.health += std::clamp(target - tree.health, -3.0f, 3.0f);
    // Fruit swells through summer and early autumn; Structure adds up to 25% size.
    if ((ctx.season == Season::Summer || ctx.season == Season::Autumn) && tree.fruitOnTree() > 0) {
        const float grow = 0.065f * std::clamp(tree.health / 100.0f, 0.1f, 1.0f) * (tree.water > 30.0f ? 1.0f : 0.4f);
        tree.fruitSize = std::min(1.0f, tree.fruitSize + grow * (1.0f + 0.25f * tree.structure / 100.0f));
    }
    // Below 40 health a tree drops fruit.
    if (tree.health < 40.0f)
        for (Fruit& f : tree.fruit)
            if (!f.picked && rng.uniform() < 0.05f) f.picked = true;
    tree.nightsWatered = 0;
}

int setFruit(Tree& tree, float beeCoverage, float frostSurvival, Rng& rng) {
    tree.fruit.clear();
    tree.fruitSize = 0.05f;
    if (tree.resting || tree.buds <= 0) return 0;
    const float n = static_cast<float>(tree.buds) * std::clamp(beeCoverage, 0.0f, 1.0f) * std::clamp(frostSurvival, 0.0f, 1.0f) *
                    std::clamp(tree.health / 100.0f, 0.0f, 1.0f) * 0.6f;
    const int count = std::min(static_cast<int>(n), 140);
    std::vector<int> wood;
    std::vector<float> weight;
    float total = 0.0f;
    for (size_t i = 0; i < tree.limbs.size(); ++i) {
        const Limb& l = tree.limbs[i];
        if (l.woodAge >= 2 && l.order > 0) {
            wood.push_back(static_cast<int>(i));
            total += l.length;
            weight.push_back(total);
        }
    }
    if (wood.empty()) return 0;
    for (int k = 0; k < count; ++k) {
        const float pick = rng.uniform() * total;
        const size_t w = static_cast<size_t>(std::lower_bound(weight.begin(), weight.end(), pick) - weight.begin());
        Fruit f;
        f.limb = wood[std::min(w, wood.size() - 1)];
        f.t = rng.range(0.2f, 0.95f);
        f.angle = rng.range(0.0f, sd::math::kTau);
        tree.fruit.push_back(f);
    }
    return count;
}

float ripeness(const Tree& tree, int dayOfYear) {
    const int ripe = kVarieties[static_cast<size_t>(tree.variety)].ripeDayOfYear;
    return std::clamp(static_cast<float>(dayOfYear - (ripe - 6)) / 6.0f, 0.0f, 1.0f);
}

vec3 fruitPosition(const Tree& tree, const Fruit& fruit) {
    const size_t i = static_cast<size_t>(fruit.limb);
    const vec3 p = tree.start[i] + (tree.end[i] - tree.start[i]) * fruit.t;
    const vec3 side = rotateAround(anyPerpendicular(tree.limbs[i].dir), tree.limbs[i].dir, fruit.angle);
    const float r = tree.radius[i] + 0.035f;
    return p + side * r * 0.6f - vec3(0, r + 0.02f, 0);
}

Grade gradeFor(const Tree& tree) {
    if (tree.fruitSize >= 0.78f && tree.structure >= 55.0f) return Grade::Eating;
    if (tree.fruitSize >= 0.55f) return Grade::Keeping;
    return Grade::Pressing;
}

int pickLimb(const Tree& tree, const vec3& origin, const vec3& dir, float maxDist, float* tOut) {
    int best = -1;
    float bestT = maxDist;
    const vec3 q = origin + dir * maxDist;
    for (size_t i = 0; i < tree.limbs.size(); ++i) {
        float s = 0.0f, t = 0.0f;
        const float d2 = segmentDistance2(origin, q, tree.start[i], tree.end[i], s, t);
        const float r = std::max(tree.radius[i], 0.02f) + 0.035f;
        if (d2 < r * r) {
            const float along = s * maxDist;
            if (along < bestT) {
                bestT = along;
                best = static_cast<int>(i);
            }
        }
    }
    if (tOut) *tOut = bestT;
    return best;
}

Tree makeTree(int variety, int ageYears, uint32_t seed, bool keptWell, int wildYears) {
    Tree tree;
    tree.variety = variety;
    tree.seed = seed;
    Rng rng(seed * 2654435761u + 17u);
    Limb trunk;
    trunk.dir = glm::normalize(vec3(rng.range(-0.08f, 0.08f), 1.0f, rng.range(-0.08f, 0.08f)));
    trunk.length = 0.8f;
    tree.limbs.push_back(trunk);
    for (int y = 0; y < ageYears; ++y) {
        const bool wild = y >= ageYears - wildYears;
        seasonStep(tree, Season::Spring, rng);
        seasonStep(tree, Season::Winter, rng);
        if (keptWell && !wild) keeperPrune(tree);
        if (wild) throwWaterSprouts(tree, rng, 3);
    }
    tree.age = static_cast<float>(ageYears);
    tree.cutThisYear = 0.0f;
    tree.woodAtYearStart = totalWood(tree);
    updateGeometry(tree);
    tree.structure = evaluateStructure(tree).score;
    return tree;
}

} // namespace ho
