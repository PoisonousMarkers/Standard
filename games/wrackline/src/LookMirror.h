#pragma once
// A picture of the player as it stands, with a look on: for a page on the screen (LookScreen.h). It has models of its
// own, loads only what the look needs, and draws them apart from the scene (Renderer::renderPreview).
#include "Dress.h"
#include <memory>

namespace wl {

class LookMirror {
public:
    struct Wears { // names of files in models/stage-03, empty: nothing
        std::string pack, vest;
        bool quietBoots = false;
        std::string gun = "bodkin";
        bool operator==(const Wears&) const = default;
    };
    enum class Near { All, Head, Arms, Legs };

    void build(Renderer& r);
    void show(const Dress& dress, const Wears& wears); // loads what is missing; what was there stays until all of it is
    void look(Near what) { m_near = what; }
    void turn(float radians) { m_yaw += radians; } // to the right on the picture
    void update(float dt, float seen = 1.0f); // each frame while it is seen, and this share of its width, about the middle
    const TextureRef& picture() const { return m_picture; } // square, on nothing; none before the first is ready
    void leave(); // forgets the models, not the way it stood

private:
    struct Impl;
    std::shared_ptr<Impl> m;
    TextureRef m_picture;
    Near m_near = Near::All;
    float m_yaw = 0.45f; // from its front to its left
};

} // namespace wl
