#include "Roll.h"
#include <algorithm>

namespace wl {

namespace {
float smooth(float t) {
    t = math::saturate(t);
    return t * t * (3.0f - 2.0f * t);
}

constexpr size_t kKeys = 14;
using Row = std::array<float, kKeys>;

// A curve through the keys that never swings past them and has no corners.
float through(const Row& at, const Row& v, float q) {
    if (q <= at.front()) return v.front();
    if (q >= at.back()) return v.back();
    size_t i = 0;
    while (i + 2 < kKeys && q > at[i + 1]) ++i;
    const auto rise = [&](size_t k) { return (v[k + 1] - v[k]) / (at[k + 1] - at[k]); };
    const auto slope = [&](size_t k) {
        if (k == 0 || k + 1 == kKeys) return 0.0f;
        const float a = rise(k - 1), b = rise(k), ha = at[k] - at[k - 1], hb = at[k + 1] - at[k];
        if (a * b <= 0.0f) return 0.0f;
        const float wa = 2.0f * hb + ha, wb = hb + 2.0f * ha;
        return (wa + wb) / (wa / a + wb / b);
    };
    const float h = at[i + 1] - at[i], u = (q - at[i]) / h, u2 = u * u, u3 = u2 * u;
    return v[i] * (2.0f * u3 - 3.0f * u2 + 1.0f) + v[i + 1] * (3.0f * u2 - 2.0f * u3) + h * (slope(i) * (u3 - 2.0f * u2 + u) + slope(i + 1) * (u3 - u2));
}

struct Keys {
    Row at, over, curl, tilt, lead, nod, sees, hips, ahead, reach; // degrees, metres
    std::array<Row, 2> thigh, knee, toes; // left, right
};

// dip, reach, hand down, shoulder, upper back, back, lower back, seat, foot under, chest over the knee, up, stride
constexpr Keys kForward{
    //        run    dip    reach  hand   should upper  back   lower  seat   foot   chest  up     stride
    /*at*/    {0.00f, 0.07f, 0.14f, 0.21f, 0.29f, 0.38f, 0.47f, 0.56f, 0.64f, 0.73f, 0.84f, 1.00f, 1.22f, 1.50f},
    /*over*/{10.0f, 25.0f, 44.0f, 70.0f, 116.0f, 178.0f, 236.0f, 280.0f, 308.0f, 332.0f, 354.0f, 370.0f, 372.0f, 368.0f},
    /*curl*/{6.0f, 22.0f, 38.0f, 50.0f, 56.0f, 58.0f, 57.0f, 54.0f, 50.0f, 46.0f, 37.0f, 22.0f, 11.0f, 7.0f},
    /*tilt*/  {0.0f,  3.0f,  10.0f, 22.0f, 34.0f, 38.0f, 34.0f, 26.0f, 18.0f, 11.0f, 6.0f,  2.0f,  0.0f,  0.0f},
    /*lead*/  {0.0f,  10.0f, 24.0f, 34.0f, 34.0f, 26.0f, 16.0f, 8.0f,  4.0f,  2.0f,  0.0f,  0.0f,  0.0f,  0.0f},
    /*nod*/   {0.0f,  5.0f,  18.0f, 36.0f, 48.0f, 50.0f, 46.0f, 36.0f, 22.0f, 8.0f,  0.0f,  0.0f,  0.0f,  0.0f},
    /*sees*/  {1.0f,  0.95f, 0.70f, 0.30f, 0.0f,  0.0f,  0.0f,  0.20f, 0.60f, 0.92f, 1.0f,  1.0f,  1.0f,  1.0f},
    /*hips*/{0.94f, 0.87f, 0.77f, 0.66f, 0.52f, 0.20f, 0.10f, 0.15f, 0.31f, 0.52f, 0.68f, 0.80f, 0.88f, 0.93f},
    /*ahead*/{0.03f, 0.03f, 0.00f, -0.08f, -0.14f, -0.06f, 0.08f, 0.12f, 0.02f, -0.10f, -0.13f, -0.06f, 0.02f, 0.03f},
    /*reach*/ {0.0f,  0.35f, 0.85f, 0.74f, 0.48f, 0.22f, 0.07f,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f},
    {{{20.0f, 22.0f, 36.0f, 58.0f, 82.0f, 104.f, 114.f, 118.f, 116.f, 104.f, 80.0f, 40.0f, 20.0f, 20.0f},
      {20.0f, 24.0f, 38.0f, 54.0f, 76.0f, 100.f, 110.f, 112.f, 108.f, 96.0f, 80.0f, 40.0f, 20.0f, 20.0f}}},
    {{{30.0f, 34.0f, 46.0f, 70.0f, 106.f, 128.f, 134.f, 134.f, 132.f, 120.f, 90.0f, 50.0f, 30.0f, 30.0f},
      {30.0f, 40.0f, 44.0f, 44.0f, 78.0f, 112.f, 122.f, 122.f, 112.f, 104.f, 84.0f, 50.0f, 30.0f, 30.0f}}},
    {{{30.0f, 40.0f, 50.0f, 50.0f, 46.0f, 34.0f, 26.0f, 20.0f, 14.0f, 10.0f, 0.0f,  0.0f,  0.0f,  0.0f},
      {30.0f, 40.0f, 50.0f, 50.0f, 46.0f, 34.0f, 20.0f, 5.0f,  -5.0f, 0.0f,  0.0f,  0.0f,  0.0f,  0.0f}}},
};
// Backwards: sits down into it, over the back and the right shoulder, on to the toes and up.
constexpr Keys kBackward{
    //        stand  drop   sit    seat   back   upper  should over   toes   knees  up     rise   stand
    /*at*/    {0.00f, 0.07f, 0.14f, 0.22f, 0.31f, 0.40f, 0.49f, 0.58f, 0.67f, 0.77f, 0.88f, 1.02f, 1.24f, 1.50f},
    /*over*/  {0.0f,  -8.0f, -24.f, -48.f, -86.f, -134.f, -184.f, -232.f, -274.f, -306.f, -330.f, -346.f, -355.f, -358.f},
    /*curl*/  {5.0f,  22.0f, 42.0f, 54.0f, 58.0f, 60.0f, 60.0f, 58.0f, 52.0f, 44.0f, 34.0f, 20.0f, 9.0f,  5.0f},
    /*tilt*/  {0.0f,  2.0f,  6.0f,  12.0f, 20.0f, 30.0f, 36.0f, 32.0f, 20.0f, 9.0f,  3.0f,  0.0f,  0.0f,  0.0f},
    /*lead*/  {0.0f,  0.0f,  2.0f,  5.0f,  10.0f, 18.0f, 24.0f, 20.0f, 12.0f, 5.0f,  0.0f,  0.0f,  0.0f,  0.0f},
    /*nod*/   {0.0f,  6.0f,  18.0f, 32.0f, 44.0f, 50.0f, 50.0f, 40.0f, 20.0f, 4.0f,  0.0f,  0.0f,  0.0f,  0.0f},
    /*sees*/  {1.0f,  1.0f,  0.85f, 0.50f, 0.10f, 0.0f,  0.0f,  0.0f,  0.25f, 0.70f, 1.0f,  1.0f,  1.0f,  1.0f},
    /*hips*/  {0.94f, 0.82f, 0.60f, 0.36f, 0.10f, 0.10f, 0.10f, 0.30f, 0.50f, 0.55f, 0.60f, 0.74f, 0.88f, 0.94f},
    /*ahead*/ {0.00f, -.03f, -.05f, 0.02f, 0.10f, 0.08f, 0.0f,  -.10f, -.14f, -.10f, -.05f, -.02f, 0.0f,  0.0f},
    /*reach*/ {0.0f,  0.2f,  0.7f,  0.9f,  0.4f,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f},
    {{{10.0f, 40.0f, 66.0f, 88.0f, 104.f, 114.f, 118.f, 112.f, 98.0f, 84.0f, 66.0f, 40.0f, 20.0f, 10.0f},
      {10.0f, 40.0f, 62.0f, 80.0f, 96.0f, 110.f, 116.f, 108.f, 90.0f, 74.0f, 60.0f, 40.0f, 20.0f, 10.0f}}},
    {{{20.0f, 70.0f, 96.0f, 104.f, 104.f, 104.f, 98.0f, 88.0f, 92.0f, 98.0f, 90.0f, 60.0f, 30.0f, 20.0f},
      {20.0f, 70.0f, 90.0f, 94.0f, 92.0f, 90.0f, 80.0f, 70.0f, 80.0f, 92.0f, 88.0f, 60.0f, 30.0f, 20.0f}}},
    {{{0.0f,  0.0f,  0.0f,  10.0f, 24.0f, 30.0f, 20.0f, 0.0f,  -20.f, -20.f, 0.0f,  0.0f,  0.0f,  0.0f},
      {0.0f,  0.0f,  0.0f,  10.0f, 24.0f, 30.0f, 20.0f, 0.0f,  -20.f, -20.f, 0.0f,  0.0f,  0.0f,  0.0f}}},
};
} // namespace

RollPose rollPose(float q, bool backwards) {
    const Keys& k = backwards ? kBackward : kForward;
    const auto at = [&](const Row& v) { return through(k.at, v, q); };
    const auto turn = [&](const Row& v) { return math::radians(at(v)); };
    RollPose r;
    r.weight = smooth(q / 0.11f) * (1.0f - smooth((q - 0.95f) / (kRollOver - 0.95f)));
    r.over = turn(k.over), r.curl = turn(k.curl), r.tilt = turn(k.tilt), r.lead = turn(k.lead), r.nod = turn(k.nod);
    r.sees = at(k.sees), r.hips = at(k.hips), r.ahead = at(k.ahead), r.reach = at(k.reach);
    const float lands = backwards ? 0.70f : 0.60f;
    r.legs = smooth((q - 0.05f) / 0.19f) * (1.0f - smooth((q - lands + 0.12f) / (backwards ? 0.20f : 0.16f)));
    r.through = smooth((q - 0.05f) / 0.19f) * (1.0f - smooth((q - lands + 0.06f) / 0.26f));
    r.shorter = 1.0f - 0.36f * smooth((q - lands + 0.1f) / 0.1f) * (1.0f - smooth((q - 1.0f) / 0.3f));
    r.gun = smooth(q / 0.24f) * (1.0f - smooth((q - 0.62f) / 0.40f));
    r.steps = q < 0.13f || q > lands;
    for (size_t s = 0; s < 2; ++s) r.leg[s] = {turn(k.thigh[s]), turn(k.knee[s]), turn(k.toes[s])};
    return r;
}

} // namespace wl
