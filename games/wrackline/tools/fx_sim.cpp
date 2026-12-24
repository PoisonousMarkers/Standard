// Smoke, dust and fire for assets/fx, computed as gas in a box and pictured from the side. A small tool by itself:
//   g++ -O3 -march=native -ffast-math -fopenmp -o /tmp/fx_sim tools/fx_sim.cpp && /tmp/fx_sim <scene> <folder>
// scenes: blast, smoke, dust, flame (gas), mud, crown, column (thrown). It writes <folder>/<scene>_NN.raw, 32-bit floats;
// tools/fx_gas.py <folder> packs the sheets.
//
// What a pixel holds is not a colour but how light gets to it, so the game can light it by the sky and the sun of that
// moment (shaders/particle.frag.hlsl, "gas"):
//   R how much more comes from the right than from the left (0.5: the same), G from above, B heat, A how much it covers.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

using Field = std::vector<float>;
int X = 128, Y = 128, Z = 128;
inline size_t at(int x, int y, int z) { return static_cast<size_t>((z * Y + y) * X + x); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float smooth(float a, float b, float v) { const float t = clamp((v - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }

inline float hash(int x, int y, int z, int seed) {
    unsigned h = static_cast<unsigned>(x) * 374761393u + static_cast<unsigned>(y) * 668265263u + static_cast<unsigned>(z) * 2147483647u + static_cast<unsigned>(seed) * 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xffffffu) / 16777215.0f;
}
float noise(float x, float y, float z, int seed) {
    const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
    const int i = static_cast<int>(fx), j = static_cast<int>(fy), k = static_cast<int>(fz);
    const auto s = [](float t) { return t * t * (3 - 2 * t); };
    const float u = s(x - fx), v = s(y - fy), w = s(z - fz);
    const auto h = [&](int a, int b, int c) { return hash(i + a, j + b, k + c, seed); };
    return mix(mix(mix(h(0, 0, 0), h(1, 0, 0), u), mix(h(0, 1, 0), h(1, 1, 0), u), v), mix(mix(h(0, 0, 1), h(1, 0, 1), u), mix(h(0, 1, 1), h(1, 1, 1), u), v), w);
}
float fbm(float x, float y, float z, int seed, int octaves) {
    float sum = 0, weight = 0.5f, total = 0;
    for (int o = 0; o < octaves; ++o) {
        sum += weight * noise(x, y, z, seed + o * 17), total += weight;
        x *= 2.03f, y *= 2.03f, z *= 2.03f, weight *= 0.5f;
    }
    return sum / total;
}

float sample(const Field& f, float x, float y, float z) {
    x = clamp(x, 0, static_cast<float>(X) - 1.001f), y = clamp(y, 0, static_cast<float>(Y) - 1.001f), z = clamp(z, 0, static_cast<float>(Z) - 1.001f);
    const int i = static_cast<int>(x), j = static_cast<int>(y), k = static_cast<int>(z);
    const float u = x - static_cast<float>(i), v = y - static_cast<float>(j), w = z - static_cast<float>(k);
    const float* p = &f[at(i, j, k)];
    const size_t dy = static_cast<size_t>(X), dz = static_cast<size_t>(X) * static_cast<size_t>(Y);
    return mix(mix(mix(p[0], p[1], u), mix(p[dy], p[dy + 1], u), v), mix(mix(p[dz], p[dz + 1], u), mix(p[dz + dy], p[dz + dy + 1], u), v), w);
}

struct Gas {
    Field u, v, w, dens, heat, press, div, source, a, b, c;
    float swirl = 0.25f, lift = 0.0f, weight = 0.0f, thins = 0.0f, cools = 1.0f, stirs = 0.0f, stirSize = 0.06f;
    bool ground = true;
    int step = 0;

    Gas() {
        for (Field* f : {&u, &v, &w, &dens, &heat, &press, &div, &source, &a, &b, &c}) f->assign(static_cast<size_t>(X) * static_cast<size_t>(Y) * static_cast<size_t>(Z), 0.0f);
    }
    template <typename F> void each(F&& f) {
#pragma omp parallel for schedule(static)
        for (int z = 0; z < Z; ++z)
            for (int y = 0; y < Y; ++y)
                for (int x = 0; x < X; ++x) f(x, y, z, at(x, y, z));
    }
    // There and back again, which keeps what is fine (MacCormack), and no more than was there.
    void carry(Field& f, const Field& U, const Field& V, const Field& W, float dt) {
        each([&](int x, int y, int z, size_t i) { a[i] = sample(f, static_cast<float>(x) - dt * U[i], static_cast<float>(y) - dt * V[i], static_cast<float>(z) - dt * W[i]); });
        each([&](int x, int y, int z, size_t i) {
            const float px = static_cast<float>(x) - dt * U[i], py = static_cast<float>(y) - dt * V[i], pz = static_cast<float>(z) - dt * W[i];
            const float back = sample(a, static_cast<float>(x) + dt * U[i], static_cast<float>(y) + dt * V[i], static_cast<float>(z) + dt * W[i]);
            const float better = a[i] + 0.5f * (f[i] - back);
            const int ix = static_cast<int>(clamp(px, 0, static_cast<float>(X - 2))), iy = static_cast<int>(clamp(py, 0, static_cast<float>(Y - 2))), iz = static_cast<int>(clamp(pz, 0, static_cast<float>(Z - 2)));
            float lo = 1e9f, hi = -1e9f;
            for (int k = 0; k < 8; ++k) {
                const float s = f[at(ix + (k & 1), iy + ((k >> 1) & 1), iz + (k >> 2))];
                lo = std::min(lo, s), hi = std::max(hi, s);
            }
            b[i] = clamp(better, lo, hi);
        });
        f.swap(b);
    }
    void walls() {
        each([&](int x, int y, int z, size_t i) {
            if (y == 0) v[i] = ground ? 0.0f : v[i];
            if (y == 0 && ground) u[i] *= 0.9f, w[i] *= 0.9f;
            const int edge = std::min({x, z, X - 1 - x, Z - 1 - z, Y - 1 - y});
            if (edge < 3) u[i] *= 0.8f, v[i] *= 0.8f, w[i] *= 0.8f;
        });
    }
    void project(float dt, int rounds) {
        const float scale = 1.0f / dt;
        const auto n = [&](const Field& f, int x, int y, int z) { return f[at(std::clamp(x, 0, X - 1), std::clamp(y, 0, Y - 1), std::clamp(z, 0, Z - 1))]; };
        // One side for the divergence and the other for the slope, by turns: together they are what is solved for, and no
        // checks are left over as with the middle of both.
        const int s = step & 1 ? 1 : -1;
        each([&](int x, int y, int z, size_t i) {
            const auto d = [&](const Field& f, int dx, int dy, int dz) { return static_cast<float>(s) * (n(f, x + s * dx, y + s * dy, z + s * dz) - f[i]); };
            div[i] = scale * (d(u, 1, 0, 0) + d(v, 0, 1, 0) + d(w, 0, 0, 1) - source[i]);
        });
        for (int r = 0; r < rounds * 2; ++r) { // red and black by turns, over-relaxed
#pragma omp parallel for schedule(static)
            for (int z = 1; z < Z - 1; ++z)
                for (int y = 0; y < Y - 1; ++y)
                    for (int x = 1 + ((y + z + r) & 1); x < X - 1; x += 2) {
                        const size_t i = at(x, y, z);
                        const float below = y == 0 ? (ground ? press[i] : 0.0f) : press[i - static_cast<size_t>(X)];
                        const float sum = press[i - 1] + press[i + 1] + below + press[i + static_cast<size_t>(X)] + press[i - static_cast<size_t>(X) * static_cast<size_t>(Y)] + press[i + static_cast<size_t>(X) * static_cast<size_t>(Y)];
                        press[i] += 1.75f * ((sum - div[i]) / 6.0f - press[i]);
                    }
        }
        each([&](int x, int y, int z, size_t i) {
            const auto d = [&](int dx, int dy, int dz) { return static_cast<float>(-s) * (n(press, x - s * dx, y - s * dy, z - s * dz) - press[i]); };
            u[i] -= dt * d(1, 0, 0), v[i] -= dt * d(0, 1, 0), w[i] -= dt * d(0, 0, 1);
        });
    }
    // What small eddies lose in so coarse a grid is given back.
    void curl(float dt) {
        const auto n = [&](const Field& f, int x, int y, int z) { return f[at(std::clamp(x, 0, X - 1), std::clamp(y, 0, Y - 1), std::clamp(z, 0, Z - 1))]; };
        const auto turn = [&](int x, int y, int z, float o[3]) {
            o[0] = 0.5f * (n(w, x, y + 1, z) - n(w, x, y - 1, z) - n(v, x, y, z + 1) + n(v, x, y, z - 1));
            o[1] = 0.5f * (n(u, x, y, z + 1) - n(u, x, y, z - 1) - n(w, x + 1, y, z) + n(w, x - 1, y, z));
            o[2] = 0.5f * (n(v, x + 1, y, z) - n(v, x - 1, y, z) - n(u, x, y + 1, z) + n(u, x, y - 1, z));
        };
        each([&](int x, int y, int z, size_t i) { float o[3]; turn(x, y, z, o); a[i] = std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]); });
        std::array<Field*, 3> add{&b, &c, &div};
        each([&](int x, int y, int z, size_t i) {
            float g[3] = {n(a, x + 1, y, z) - n(a, x - 1, y, z), n(a, x, y + 1, z) - n(a, x, y - 1, z), n(a, x, y, z + 1) - n(a, x, y, z - 1)}, o[3];
            const float len = std::sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]) + 1e-4f;
            for (float& k : g) k /= len;
            turn(x, y, z, o);
            const float some = swirl * dt * smooth(0.0f, 0.05f, dens[i]);
            (*add[0])[i] = some * (g[1] * o[2] - g[2] * o[1]);
            (*add[1])[i] = some * (g[2] * o[0] - g[0] * o[2]);
            (*add[2])[i] = some * (g[0] * o[1] - g[1] * o[0]);
        });
        each([&](int, int, int, size_t i) { u[i] += b[i], v[i] += c[i], w[i] += div[i]; });
    }
    void forces(float dt, float slow) {
        const float t = 0.05f * static_cast<float>(step);
        each([&](int x, int y, int z, size_t i) {
            v[i] += dt * (lift * heat[i] - weight * dens[i]);
            if (stirs > 0.0f && dens[i] > 0.002f) {
                float s = stirSize, much = dt * stirs;
                for (int o = 0; o < 3; ++o) { // large eddies, and smaller ones in them
                    const float px = static_cast<float>(x) * s, py = static_cast<float>(y) * s, pz = static_cast<float>(z) * s;
                    u[i] += much * (noise(px, py + t, pz, 91 + o) - 0.5f);
                    v[i] += much * (noise(px + 31.0f, py, pz + t, 94 + o) - 0.5f);
                    w[i] += much * (noise(px + t, py + 57.0f, pz, 97 + o) - 0.5f);
                    s *= 2.1f, much *= 0.8f;
                }
            }
            const float keep = std::exp(-slow * dt);
            u[i] *= keep, v[i] *= keep, w[i] *= keep;
        });
    }
    void advance(float dt, float slow, int rounds) {
        forces(dt, slow);
        if (swirl > 0.0f) curl(dt);
        walls();
        project(dt, rounds);
        walls();
        const Field U = u, V = v, W = w;
        const float t = 0.05f * static_cast<float>(step);
        for (Field* f : {&u, &v, &w, &dens, &heat}) carry(*f, U, V, W, dt);
        each([&](int x, int y, int z, size_t i) {
            const float patch = heat[i] > 0.0f ? 0.35f + 2.2f * smooth(0.3f, 0.7f, fbm(0.13f * static_cast<float>(x), 0.13f * static_cast<float>(y) - 1.6f * t, 0.13f * static_cast<float>(z), 71, 3)) : 1.0f;
            dens[i] = std::max(dens[i] * std::exp(-thins * dt) - 0.0004f * dt, 0.0f);
            heat[i] = std::max(heat[i] * std::exp(-cools * patch * dt * (0.35f + 0.65f * heat[i])) - 0.02f * cools * dt, 0.0f);
        });
        ++step;
    }
};

// How much light comes in from one side: what is in the way is added up slice by slice, along (dx, dy, dz) towards the light.
void shade(const Field& dens, Field& sum, int axis, int sign, float s1, float s2, float thick) {
    Field way(dens.size(), 0.0f);
    const int n[3] = {X, Y, Z};
    const int A = axis, B = (axis + 1) % 3, C = (axis + 2) % 3;
    const float length = std::sqrt(1 + s1 * s1 + s2 * s2);
    const auto cell = [&](int a, int b, int c) { int q[3]; q[A] = a, q[B] = b, q[C] = c; return at(q[0], q[1], q[2]); };
    for (int k = 1; k < n[A]; ++k) {
        const int here = sign > 0 ? n[A] - 1 - k : k, from = here + sign;
#pragma omp parallel for schedule(static)
        for (int c = 0; c < n[C]; ++c)
            for (int b = 0; b < n[B]; ++b) {
                const float fb = clamp(static_cast<float>(b) + s1, 0, static_cast<float>(n[B]) - 1.001f), fc = clamp(static_cast<float>(c) + s2, 0, static_cast<float>(n[C]) - 1.001f);
                const int ib = static_cast<int>(fb), ic = static_cast<int>(fc);
                const float u = fb - static_cast<float>(ib), v = fc - static_cast<float>(ic);
                const auto w = [&](int i, int j) { const size_t q = cell(from, i, j); return way[q] + length * dens[q]; };
                way[cell(here, b, c)] = mix(mix(w(ib, ic), w(ib + 1, ic), u), mix(w(ib, ic + 1), w(ib + 1, ic + 1), u), v);
            }
    }
#pragma omp parallel for schedule(static)
    for (size_t i = 0; i < way.size(); ++i) {
        const float o = thick * way[i];
        sum[i] += 0.6f * std::exp(-o) + 0.4f * std::exp(-0.22f * o); // the second part has been scattered on the way
    }
}

struct View {
    int size;           // pixels across
    float left, bottom; // cells
    float cells;        // cells the picture is wide
    float thick;        // how much a cell of density 1 covers
    float light;        // the same for the light on its way in
};

void picture(const Gas& g, const View& s, const std::string& file) {
    const size_t cells = g.dens.size();
    Field top(cells, 0.0f), right(cells, 0.0f), left(cells, 0.0f);
    shade(g.dens, top, 1, 1, 0.0f, 0.0f, s.light);
    for (const float a : {-0.7f, 0.7f}) shade(g.dens, top, 1, 1, a, 0.2f, s.light), shade(g.dens, top, 1, 1, 0.2f, a, s.light);
    for (const float a : {-0.45f, 0.45f}) shade(g.dens, right, 0, 1, 0.35f, a, s.light), shade(g.dens, left, 0, -1, 0.35f, a, s.light);
    std::vector<float> out(static_cast<size_t>(s.size * s.size) * 4);
    const float step = s.cells / static_cast<float>(s.size);
#pragma omp parallel for schedule(dynamic, 4)
    for (int py = 0; py < s.size; ++py)
        for (int px = 0; px < s.size; ++px) {
            float sum[4] = {0, 0, 0, 0};
            const int sub = 2;
            for (int q = 0; q < sub * sub; ++q) {
                const float x = s.left + (static_cast<float>(px) + (0.5f + static_cast<float>(q % sub)) / sub) * step;
                const float y = s.bottom + s.cells - (static_cast<float>(py) + (0.5f + static_cast<float>(q / sub)) / sub) * step;
                if (y < 0 || y > static_cast<float>(Y - 1) || x < 0 || x > static_cast<float>(X - 1)) continue;
                float clear = 1.0f, l[3] = {0, 0, 0}, glow = 0.0f;
                for (int z = Z - 1; z >= 0 && clear > 0.004f; --z) {
                    const float d = sample(g.dens, x, y, static_cast<float>(z)), h = sample(g.heat, x, y, static_cast<float>(z));
                    if (d < 1e-4f) continue;
                    const float a = 1.0f - std::exp(-s.thick * d), some = clear * a;
                    l[0] += some * sample(right, x, y, static_cast<float>(z)) / 2.0f;
                    l[1] += some * sample(left, x, y, static_cast<float>(z)) / 2.0f;
                    l[2] += some * sample(top, x, y, static_cast<float>(z)) / 5.0f;
                    glow += some * h;
                    clear *= 1.0f - a;
                }
                const float cover = 1.0f - clear;
                sum[0] += 0.5f * (cover + l[0] - l[1]), sum[1] += l[2], sum[2] += glow, sum[3] += cover;
            }
            float* o = &out[static_cast<size_t>(py * s.size + px) * 4];
            const float cover = sum[3] / 4.0f;
            for (int k = 0; k < 3; ++k) o[k] = sum[3] > 1e-5f ? sum[k] / sum[3] : (k == 2 ? 0.0f : 0.5f);
            o[3] = cover;
        }
    if (FILE* f = std::fopen(file.c_str(), "wb")) {
        std::fwrite(out.data(), sizeof(float), out.size(), f);
        std::fclose(f);
    }
}

std::string name(const std::string& folder, const char* scene, int i) {
    char b[64];
    std::snprintf(b, sizeof(b), "/%s_%02d.raw", scene, i);
    return folder + b;
}

// A charge on the ground: hot gas shoots out in torn tongues, goes dark in a sixth of a second, then rolls up and stands.
void blast(const std::string& folder) {
    X = 208, Y = 208, Z = 160;
    Gas g;
    g.swirl = 20.0f, g.cools = 7.0f, g.stirSize = 0.07f;
    const float cx = 0.5f * static_cast<float>(X), cz = 0.5f * static_cast<float>(Z);
    constexpr int kFrames = 48;
    constexpr float kLength = 3.0f; // s
    float t = 0.0f;
    for (int f = 0; f < kFrames; ++f) {
        const float until = kLength * std::pow(static_cast<float>(f + 1) / kFrames, 2.0f); // most of the pictures early
        while (t < until - 1e-5f) {
            const float dt = std::min(until - t, t < 0.12f ? 1.0f / 240.0f : 1.0f / 60.0f);
            const float push = std::exp(-t / 0.028f);
            g.each([&](int x, int y, int z, size_t i) {
                const float dx = static_cast<float>(x) - cx, dy = static_cast<float>(y) + 1.0f, dz = static_cast<float>(z) - cz;
                const float r = std::sqrt(dx * dx + 1.3f * dy * dy + dz * dz) + 1e-3f;
                g.source[i] = 0.0f;
                if (t > 0.14f) return;
                // Some ways it goes twice as far as others, in tongues.
                const float n = fbm(7.0f * dx / r + 9.0f, 7.0f * dy / r, 7.0f * dz / r, 5, 4), far = 0.35f + 1.7f * smooth(0.35f, 0.66f, n);
                const float reach = 17.0f * far * (0.6f + 0.4f * smooth(0.0f, 0.03f, t));
                if (r < reach) {
                    const float in = 1.0f - smooth(0.55f, 1.0f, r / reach);
                    g.source[i] = 46.0f * in * push * far;
                    if (t < 0.045f) {
                        const float grain = fbm(0.22f * static_cast<float>(x), 0.22f * static_cast<float>(y), 0.22f * static_cast<float>(z), 61, 3);
                        g.dens[i] = std::max(g.dens[i], in * (0.35f + 1.3f * grain)), g.heat[i] = std::max(g.heat[i], in * smooth(0.15f, 0.55f, grain));
                        const float kick = 900.0f * dt * 240.0f * 0.10f * in * far * push;
                        g.u[i] += kick * dx / r, g.v[i] += 1.25f * kick * dy / r, g.w[i] += kick * dz / r;
                    }
                }
            });
            g.lift = 420.0f * std::exp(-0.5f * t) + 40.0f;
            // Hot smoke goes on rising when it no longer glows.
            g.each([&](int, int, int, size_t i) { g.v[i] += dt * 230.0f * std::exp(-0.8f * t) * std::min(g.dens[i], 1.0f); });
            g.thins = t < 0.3f ? 0.05f : 0.38f;
            g.stirs = 900.0f * std::exp(-t / 0.10f) + 420.0f * std::exp(-1.0f * t) + 40.0f;
            g.advance(dt, t < 0.20f ? 3.0f : 0.9f, 26);
            t += dt;
        }
        const float side = 150.0f;
        picture(g, {256, cx - 0.5f * side, -0.08f * side, side, 0.34f, 0.22f}, name(folder, "blast", f));
        std::printf("blast %d  %.3f s\n", f, static_cast<double>(t)), std::fflush(stdout);
    }
}

// One puff that rolls as it grows and thins; seen from beside it, so it stays in the middle.
void puff(const std::string& folder, bool dust) {
    X = Y = Z = 144;
    Gas g;
    g.ground = false;
    g.swirl = dust ? 9.0f : 12.0f, g.cools = 0.0f;
    const float c = 0.5f * static_cast<float>(X);
    const int seed = dust ? 40 : 7;
    g.each([&](int x, int y, int z, size_t i) {
        const float dx = static_cast<float>(x) - c, dy = static_cast<float>(y) - c, dz = static_cast<float>(z) - c;
        const float r = std::sqrt(dx * dx + dy * dy + dz * dz) + 1e-3f, s = dust ? 0.055f : 0.05f;
        const float n = fbm(s * static_cast<float>(x), s * static_cast<float>(y), s * static_cast<float>(z), seed, 4);
        const float round = (dust ? 30.0f : 34.0f) * (0.15f + 1.7f * n);
        g.dens[i] = (1.0f - smooth(0.6f * round, round, r)) * (dust ? smooth(0.30f, 0.65f, n) : 0.55f + 0.7f * n);
        g.heat[i] = 0.0f;
        const float ring = std::exp(-r * r / (2 * 26.0f * 26.0f));
        const float way = fbm(3.0f * dx / r + 5.0f, 3.0f * dy / r + 5.0f, 3.0f * dz / r, seed + 3, 2);
        const float out = (dust ? 130.0f : 90.0f) * ring * smooth(0.2f, 0.8f, way) * r / 26.0f;
        g.u[i] = out * dx / r, g.v[i] = out * dy / r + (dust ? 0.0f : 60.0f * ring), g.w[i] = out * dz / r;
    });
    constexpr int kFrames = 64;
    const float dt = 1.0f / 30.0f;
    for (int f = 0; f < kFrames; ++f) {
        const float t = static_cast<float>(f) / kFrames;
        g.stirs = (dust ? 260.0f : 300.0f) * std::exp(-1.6f * t);
        g.stirSize = 0.045f;
        g.thins = dust ? 0.45f : 0.40f;
        // A little gas is added inside, so it goes on growing.
        g.each([&](int, int, int, size_t i) { g.source[i] = (dust ? 0.35f : 0.55f) * (1.0f - 0.6f * t) * std::min(g.dens[i], 1.0f); });
        for (int k = 0; k < 2; ++k) g.advance(0.5f * dt, dust ? 1.4f : 0.5f, 22);
        // Held in the middle.
        double sum = 0, my = 0;
        for (int z = 0; z < Z; ++z) for (int y = 0; y < Y; ++y) for (int x = 0; x < X; ++x) { const float d = g.dens[at(x, y, z)]; sum += d, my += d * g.v[at(x, y, z)]; }
        const float mean = sum > 0 ? static_cast<float>(my / sum) : 0.0f;
        g.each([&](int, int, int, size_t i) { g.v[i] -= mean; });
        const float side = 140.0f;
        picture(g, {256, c - 0.5f * side, c - 0.5f * side, side, dust ? 0.20f : 0.28f, dust ? 0.12f : 0.20f}, name(folder, dust ? "dust" : "smoke", f));
        std::printf("puff %d\n", f), std::fflush(stdout);
    }
}

// A small fire that goes on burning: oil and wire in a wreck. 40 pictures, 24 a second; the last 8 are for the packer to
// lead back into the first with.
void flame(const std::string& folder) {
    X = 112, Y = 160, Z = 96;
    Gas g;
    g.swirl = 16.0f, g.cools = 3.1f, g.lift = 520.0f, g.stirs = 420.0f, g.stirSize = 0.06f, g.thins = 1.0f;
    const float cx = 0.5f * static_cast<float>(X), cz = 0.5f * static_cast<float>(Z), dt = 1.0f / 96.0f;
    for (int s = 0; s < 96 + 40 * 4; ++s) {
        const float t = static_cast<float>(s) * dt;
        g.each([&](int x, int y, int z, size_t i) {
            const float dx = (static_cast<float>(x) - cx) / 22.0f, dz = (static_cast<float>(z) - cz) / 17.0f, r = std::sqrt(dx * dx + dz * dz);
            g.source[i] = 0.0f;
            if (y > 7 || r > 1.0f) return;
            const float feeds = smooth(0.38f, 0.62f, fbm(0.11f * static_cast<float>(x), 2.4f * t, 0.11f * static_cast<float>(z), 33, 3)) * (1.0f - smooth(0.6f, 1.0f, r));
            g.dens[i] = std::max(g.dens[i], 0.55f * feeds), g.heat[i] = std::max(g.heat[i], feeds);
            g.source[i] = 3.0f * feeds;
        });
        g.advance(dt, 0.8f, 24);
        if (s >= 96 && (s - 96) % 4 == 3) picture(g, {192, cx - 60.0f, -8.0f, 120.0f, 0.16f, 0.10f}, name(folder, "flame", (s - 96) / 4));
    }
}

// --- What is thrown: water and mud ---
// Jets of many drops, each jet drawn out because its drops are not equally fast. Their light comes from the same box,
// coarsely; the drops themselves are drawn at full sharpness over a haze of the smallest ones.
struct Drop { float x, y, z, vx, vy, vz, size, born, clear; };
struct Throw {
    float length = 1.0f;     // s
    float gravity = 9.81f, drag = 0.6f;
    float wide = 3.0f;       // m across the picture; the ground lies kLow of it above the lower edge
    float haze = 0.5f, solid = 0.9f, fade = 0.75f;
    float clod = 1.0f;       // m, what is larger is a lump and not drawn out
    float shrinks = 0.35f;
    float open = 0.022f;     // s, how long the picture is exposed
};
constexpr float kLow = 0.10f;

float chance(unsigned& seed) { return static_cast<float>((seed = seed * 1664525u + 1013904223u) >> 8) / 16777216.0f; }

void jet(std::vector<Drop>& all, unsigned& seed, int count, float x, float z, float turn, float lean, float speed, float size, float spread, float born, float slowest) {
    const auto r = [&] { return chance(seed); };
    for (int i = 0; i < count; ++i) {
        const float share = std::pow(r(), 0.75f), s = speed * mix(slowest, 1.0f, share);
        const float a = lean + spread * (r() - 0.5f) * (0.6f + share), t = turn + spread * (r() - 0.5f) * 2.2f;
        const float big = size * mix(1.4f, 0.45f, share) * (0.35f + 2.2f * std::pow(r(), 5.0f)); // many small ones, a few large
        all.push_back({x + 0.03f * (r() - 0.5f), 0.0f, z + 0.03f * (r() - 0.5f), s * std::sin(a) * std::cos(t), s * std::cos(a), s * std::sin(a) * std::sin(t), big, born + 0.05f * r() * r(), 0.55f + 0.45f * r()});
    }
}

void thrown(const std::string& folder, const char* scene, const std::vector<Drop>& drops, const Throw& how, int frames) {
    X = Y = Z = 128;
    const int size = 256, sub = 2, n = size * sub;
    const float cell = how.wide / static_cast<float>(X), px = how.wide / static_cast<float>(n);
    struct Seen { float x, y, z, vx, vy, size, cover, right, top; };
    for (int f = 0; f < frames; ++f) {
        const float t = how.length * std::pow((static_cast<float>(f) + 0.35f) / static_cast<float>(frames), 1.25f);
        Gas g;
        std::vector<Seen> seen;
        for (const Drop& d : drops) {
            const float age = t - d.born;
            if (age <= 0) continue;
            const float k = how.drag * (0.6f + 0.02f / std::max(d.size, 0.004f)), e = std::exp(-k * age), way = (1 - e) / k; // small ones are held back more
            const float x = d.x + d.vx * way, z = d.z + d.vz * way, y = d.y + (d.vy + how.gravity / k) * way - how.gravity / k * age;
            if (y < -d.size) continue;
            const float vy = (d.vy + how.gravity / k) * e - how.gravity / k;
            const float gone = 1.0f - smooth(how.fade, 1.0f, t / how.length);
            seen.push_back({x, y, z, d.vx * e, vy, d.size * (1 - how.shrinks * std::min(age / how.length, 1.0f)), d.clear * gone * smooth(0, 0.02f, age), 0, 0});
            // Into the box, for light and haze.
            const float gx = x / cell + 0.5f * static_cast<float>(X), gy = y / cell + 1.0f, gz = z / cell + 0.5f * static_cast<float>(Z);
            const int ix = static_cast<int>(gx), iy = static_cast<int>(gy), iz = static_cast<int>(gz);
            if (ix < 1 || iy < 0 || iz < 1 || ix >= X - 2 || iy >= Y - 2 || iz >= Z - 2) continue;
            const float amount = 9.0f * std::min(d.size * d.size, 0.6f * cell * cell) / (cell * cell) * gone; // a large one makes no haze
            for (int c = 0; c < 8; ++c) {
                const float wx = c & 1 ? gx - static_cast<float>(ix) : 1 - gx + static_cast<float>(ix), wy = c & 2 ? gy - static_cast<float>(iy) : 1 - gy + static_cast<float>(iy), wz = c & 4 ? gz - static_cast<float>(iz) : 1 - gz + static_cast<float>(iz);
                g.dens[at(ix + (c & 1), iy + ((c >> 1) & 1), iz + (c >> 2))] += amount * wx * wy * wz;
            }
        }
        for (int blur = 0; blur < 7; ++blur) { // the haze between the drops, never one ball to a drop
            Field to = g.dens;
            g.each([&](int x, int y, int z, size_t i) {
                if (x == 0 || y == 0 || z == 0 || x == X - 1 || y == Y - 1 || z == Z - 1) return;
                to[i] = 0.25f * g.dens[i] + 0.125f * (g.dens[i - 1] + g.dens[i + 1] + g.dens[i - static_cast<size_t>(X)] + g.dens[i + static_cast<size_t>(X)] + g.dens[i - static_cast<size_t>(X) * static_cast<size_t>(Y)] + g.dens[i + static_cast<size_t>(X) * static_cast<size_t>(Y)]);
            });
            g.dens.swap(to);
        }
        Field top(g.dens.size(), 0.0f), right(g.dens.size(), 0.0f), left(g.dens.size(), 0.0f);
        shade(g.dens, top, 1, 1, 0.2f, 0.2f, 0.5f), shade(g.dens, top, 1, 1, -0.4f, -0.2f, 0.5f);
        shade(g.dens, right, 0, 1, 0.35f, 0.2f, 0.5f), shade(g.dens, left, 0, -1, 0.35f, 0.2f, 0.5f);
        std::vector<float> big(static_cast<size_t>(n * n) * 4, 0.0f); // premultiplied: side, top, 0, cover
        const auto over = [&](int x, int y, float a, float side, float up) {
            float* o = &big[static_cast<size_t>(y * n + x) * 4];
            o[0] = o[0] * (1 - a) + a * side, o[1] = o[1] * (1 - a) + a * up, o[3] = o[3] * (1 - a) + a;
        };
        // The haze first.
#pragma omp parallel for schedule(dynamic, 8)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float gx = (static_cast<float>(x) + 0.5f) * px / cell, gy = (static_cast<float>(n - 1 - y) + 0.5f) * px / cell - kLow * static_cast<float>(Y) + 1.0f;
                if (gy < 0.5f || gy > static_cast<float>(Y - 2)) continue;
                for (int z = 1; z < Z - 1; ++z) {
                    const float d = sample(g.dens, gx, gy, static_cast<float>(z));
                    if (d < 1e-4f) continue;
                    const float a = 1 - std::exp(-how.haze * d);
                    over(x, y, a, 0.5f + 0.5f * (sample(right, gx, gy, static_cast<float>(z)) - sample(left, gx, gy, static_cast<float>(z))), 0.5f * sample(top, gx, gy, static_cast<float>(z)));
                }
            }
        for (Seen& s : seen) {
            const float gx = s.x / cell + 0.5f * static_cast<float>(X), gy = s.y / cell + 1.0f, gz = s.z / cell + 0.5f * static_cast<float>(Z);
            s.right = 0.5f * (sample(right, gx, gy, gz) - sample(left, gx, gy, gz)), s.top = 0.5f * sample(top, gx, gy, gz);
        }
        std::sort(seen.begin(), seen.end(), [](const Seen& a, const Seen& b) { return a.z < b.z; });
        for (const Seen& s : seen) {
            const float cx = (s.x + 0.5f * how.wide) / px, cy = static_cast<float>(n) - (s.y / px + kLow * static_cast<float>(n));
            const float speed = std::sqrt(s.vx * s.vx + s.vy * s.vy) + 1e-4f, dx = s.vx / speed, dy = -s.vy / speed;
            float across = s.size / px, cover = s.cover * how.solid;
            if (across < 0.8f) cover *= across / 0.8f, across = 0.8f;
            const float along = across + (across < how.clod / px ? 0.5f * speed * how.open / px : 0.0f);
            const int reach = static_cast<int>(along + 2);
            for (int y = std::max(static_cast<int>(cy) - reach, 0); y <= std::min(static_cast<int>(cy) + reach, n - 1); ++y)
                for (int x = std::max(static_cast<int>(cx) - reach, 0); x <= std::min(static_cast<int>(cx) + reach, n - 1); ++x) {
                    const float ox = static_cast<float>(x) + 0.5f - cx, oy = static_cast<float>(y) + 0.5f - cy;
                    const float l = (ox * dx + oy * dy) / along, c = (-ox * dy + oy * dx) / across;
                    float r = std::sqrt(l * l + c * c);
                    if (across > 2.5f) r *= 0.75f + 0.55f * noise(1.7f * ox / across + 40.0f * s.z, 1.7f * oy / across + 9.0f, 0.0f, 3); // no two alike, and none round
                    if (r >= 1.0f) continue;
                    // A drop is a ball too: lit from above, and on the side of the light.
                    const float a = cover * (1 - smooth(0.45f, 1.0f, r)) * std::sqrt(across / along);
                    over(x, y, a, 0.5f + 0.6f * s.right + 0.22f * ox / across, clamp(s.top * (0.85f - 0.35f * oy / across), 0, 1));
                }
        }
        std::vector<float> out(static_cast<size_t>(size * size) * 4);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                float sum[4] = {0, 0, 0, 0};
                for (int q = 0; q < sub * sub; ++q)
                    for (int k = 0; k < 4; ++k) sum[k] += big[static_cast<size_t>((y * sub + q / sub) * n + x * sub + q % sub) * 4 + static_cast<size_t>(k)];
                float* o = &out[static_cast<size_t>(y * size + x) * 4];
                for (int k = 0; k < 3; ++k) o[k] = sum[3] > 1e-5f ? sum[k] / sum[3] : (k == 2 ? 0.0f : 0.5f);
                o[3] = sum[3] / static_cast<float>(sub * sub);
            }
        if (FILE* file = std::fopen(name(folder, scene, f).c_str(), "wb")) std::fwrite(out.data(), sizeof(float), out.size(), file), std::fclose(file);
    }
}

void mud(const std::string& folder) { // spikes of wet silt that go up dark, bend over and fall back
    std::vector<Drop> d;
    unsigned seed = 29;
    for (int i = 0; i < 74; ++i) {
        const float a = chance(seed), lean = 0.02f + 1.10f * a, fast = mix(9.5f, 5.0f, a) * (0.45f + 0.8f * chance(seed));
        jet(d, seed, 700, 0.3f * (chance(seed) - 0.5f), 0.3f * (chance(seed) - 0.5f), 6.2832f * chance(seed), lean, fast, 0.014f, 0.05f + 0.12f * chance(seed), 0.04f * chance(seed), 0.08f);
    }
    for (int i = 0; i < 420; ++i) jet(d, seed, 1, 0, 0, 6.2832f * chance(seed), 1.2f * chance(seed), 2.5f + 7.5f * chance(seed), 0.016f + 0.05f * std::pow(chance(seed), 3.0f), 0, 0.02f, 0.9f); // clods by themselves
    thrown(folder, "mud", d, {1.4f, 9.81f, 0.5f, 5.0f, 0.38f, 0.95f, 0.72f, 0.045f, 0.45f}, 32);
}

void crown(const std::string& folder) { // something small falls in: a sheet opens round it, tears into fingers and falls
    std::vector<Drop> d;
    unsigned seed = 5;
    for (int i = 0; i < 40; ++i) {
        const float turn = 6.2832f * (static_cast<float>(i) + 0.9f * chance(seed)) / 40.0f, fast = 2.9f * (0.35f + 0.95f * chance(seed));
        jet(d, seed, 420, 0.08f * std::cos(turn), 0.08f * std::sin(turn), turn, 0.30f + 0.50f * chance(seed), fast, 0.0036f, 0.05f, 0.01f * chance(seed), 0.06f);
    }
    for (int i = 0; i < 90; ++i) jet(d, seed, 1, 0, 0, 6.2832f * chance(seed), 0.2f + 0.7f * chance(seed), 1.2f + 2.4f * chance(seed), 0.006f, 0, 0.0f, 0.9f);
    for (int i = 0; i < 9; ++i) jet(d, seed, 260, 0, 0, 6.2832f * chance(seed), 0.16f * chance(seed), 1.6f + 1.9f * chance(seed), 0.0045f, 0.06f, 0.06f + 0.05f * chance(seed), 0.1f); // and the middle comes up after it
    thrown(folder, "crown", d, {0.70f, 9.81f, 1.0f, 1.05f, 0.16f, 0.72f, 0.45f, 1.0f, 0.6f}, 32);
}

void column(const std::string& folder) { // a charge in water: a white tree that stands for a moment and comes down as spray
    std::vector<Drop> d;
    unsigned seed = 23;
    for (int i = 0; i < 110; ++i) {
        const float a = chance(seed), lean = 0.02f + 0.34f * a * a, fast = 12.5f * (0.30f + 0.80f * chance(seed)) * (1.0f - 0.35f * a);
        jet(d, seed, 700, 0.6f * (chance(seed) - 0.5f), 0.6f * (chance(seed) - 0.5f), 6.2832f * chance(seed), lean, fast, 0.011f, 0.06f, 0.08f * chance(seed), 0.05f);
    }
    for (int i = 0; i < 50; ++i) jet(d, seed, 330, 0, 0, 6.2832f * chance(seed), 0.45f + 0.8f * chance(seed), 2.5f + 4.5f * chance(seed), 0.010f, 0.12f, 0.02f, 0.08f); // the skirt
    thrown(folder, "column", d, {2.4f, 9.81f, 0.50f, 4.8f, 0.20f, 0.60f, 0.60f, 1.0f, 0.4f}, 32);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return std::printf("fx_sim <blast|smoke|dust|mud|crown|column> <folder>\n"), 1;
    const std::string scene = argv[1], folder = argv[2];
    if (scene == "blast") blast(folder);
    else if (scene == "smoke") puff(folder, false);
    else if (scene == "dust") puff(folder, true);
    else if (scene == "flame") flame(folder);
    else if (scene == "mud") mud(folder);
    else if (scene == "crown") crown(folder);
    else if (scene == "column") column(folder);
    return 0;
}
