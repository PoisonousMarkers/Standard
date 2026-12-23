#include "Weather.h"

namespace wl {

struct Weather::Impl {};

void Weather::build(Scene&, const Art&) { m = std::make_shared<Impl>(); }
void Weather::setDetail(float, bool) {}
void Weather::update(Scene&, const SkyClock&, float) {}
void Weather::clear() {}

} // namespace wl
