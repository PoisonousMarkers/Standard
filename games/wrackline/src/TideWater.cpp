#include "TideWater.h"
#include "Tide.h"

namespace wl {

using namespace sd;

void TideWater::build(World& world, const vec2& centre, float size, float height) {
    m_entity = world.create(Transform{{centre.x, height, centre.y}}, "Sea");
    WaterVolume w;
    w.size = vec2(size);
    // The bed goes up and down with the surface, so it has to be under the lowest ground at high water.
    w.depth = TideChart::kHigh - TideChart::kLow + 2.0f;
    w.look.color = vec3(0.345f, 0.33f, 0.285f); // silt, as in RaidProps
    w.look.tintDistance = 0.42f;
    world.add<WaterVolume>(m_entity, w);
}

void TideWater::follow(World& world, float height, bool jump) {
    Transform t = world.get<Transform>(m_entity);
    t.position.y = height;
    if (jump) world.setTransformImmediate(m_entity, t);
    else world.get<Transform>(m_entity) = t;
}

} // namespace wl
