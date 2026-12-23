#include "ScreenFx.h"

namespace wl {

struct ScreenFx::Impl {};

void ScreenFx::build(Scene&) { m = std::make_shared<Impl>(); }
void ScreenFx::setOn(bool) {}
void ScreenFx::play(const FxEvent&, const vec3&) {}
void ScreenFx::update(Scene&, const ScreenState&, float) {}
void ScreenFx::clear() {}

} // namespace wl
