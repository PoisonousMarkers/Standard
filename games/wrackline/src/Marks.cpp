#include "Marks.h"

namespace wl {

struct Marks::Impl {};

void Marks::build(World&, Renderer&) { m = std::make_shared<Impl>(); }
void Marks::setDetail(float) {}
void Marks::bullet(const vec3&, const vec3&, Ground, float) {}
void Marks::scorch(const vec3&, const vec3&, float) {}
void Marks::follow(const Sim&, float, float) {}
void Marks::update(float) {}
void Marks::draw(Renderer&) {}
void Marks::clear() {}

} // namespace wl
