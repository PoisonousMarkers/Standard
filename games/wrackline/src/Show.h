#pragma once
// The show area: every new model side by side, standing still, with its name and what it does in
// the game so far. Only models: nothing here moves, fights or can be broken.
#include "RobotModel.h"
#include "Yard.h"

namespace wl {

class Show {
public:
    struct Exhibit {
        Entity entity = kNullEntity;
        std::string name;
        std::string state; // a few words, always there
        std::string more;  // a line for the one you look at
        vec3 top{0.0f};    // where the name goes
    };
    // Leaves out what `art` has no model of.
    void build(World& world, const Art& art);
    const std::vector<Exhibit>& exhibits() const { return m_exhibits; }

private:
    std::vector<Exhibit> m_exhibits;
};

} // namespace wl
