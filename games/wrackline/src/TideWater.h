#pragma once
// The sea: one water volume over the whole map, as high as the tide clock says.
#include <Standard.h>

namespace wl {

class TideWater {
public:
    // `centre`: of the map, x and z. The water starts at `height`.
    void build(sd::World& world, const sd::vec2& centre, float size, float height);
    // Each fixed step. `jump`: the clock was set instead of stepped, so don't blend the way there.
    void follow(sd::World& world, float height, bool jump = false);
    sd::Entity entity() const { return m_entity; }

private:
    sd::Entity m_entity = sd::kNullEntity;
};

} // namespace wl
