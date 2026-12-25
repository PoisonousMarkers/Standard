#pragma once
// High Staithe on the screen, and you in it (Staithe.h has what stands where). HomeScene owns one: between raids you
// walk about the town, and beside every page that is open you see the place it belongs to.
//
//   m_staithe.build(*this, *town, tuning, graphics, dress, home);   // false: there is no such place, and the pages do alone
//   m_staithe.show("Trade", "gunsmith", 0.3f);               // a page is open: the view goes there
//   m_staithe.walk();                                        // it is closed
//   m_staithe.neighbours();                                  // who is about while you walk, for StaitheTalk
#include "Dress.h"
#include "Graphics.h"
#include "PlayerModel.h"
#include "StaitheTalk.h"
#include "Weather.h"
#include <functional>
#include <memory>

namespace wl {

class StaitheView {
public:
    StaitheView();
    ~StaitheView();
    // `home`: you come from a raid, up the ramp. `town` must outlive it.
    bool build(Scene& scene, const Town& town, const Tuning& tuning, const GraphicsSettings& graphics, const Dress& dress, bool home);
    bool there() const { return m != nullptr; }

    // Only the places whose page passes stay: call it once, when the pages are known. The rest is scenery.
    void keep(const std::function<bool(const std::string& page)>& open);

    // A page is open. `free`: the share of the picture, from the left, that no page covers; the place is put there.
    // With `stay` you only look up from where you stand.
    void show(const std::string& page, const std::string& detail, float free, bool stay);
    void walk();
    bool walking() const;
    const StaitheFile::Place* near() const; // what you could open now; only while walking

    // Everybody who is there. You don't talk while a page is open, nor while the view is still on its way back from one.
    std::vector<Neighbour> neighbours() const;
    bool settled() const;                      // you walk, and the view is behind you
    void hears(std::optional<size_t> person);  // who has a word for you: somebody on their way stops for it, and turns to you
    vec3 overHead(size_t person) const;        // the top of it; of the file's folk
    vec3 overYou() const;

    // What you see on yourself. vest: points, 0 for none. Another look is there when you walk again: it takes a moment to load.
    void wear(PlayerPose::Pack pack, float vest, bool quietBoots, const Dress& dress);
    void grown(); // a workshop or morale has changed: show what is new

    // While walking. move: x right, y ahead; look: degrees right and up.
    void input(vec2 move, bool fast, vec2 look);
    void fixedUpdate(float dt);
    void render(Renderer& renderer, float alpha, float dt); // in place of Scene::render

    float dark() const; // 0..1: the view has jumped, so draw this much black over it

    void finish(Renderer& renderer); // everything there at once, for a picture
    void visit(size_t person, bool behind); // from 2 m, for a picture
    void approach(size_t person, float back = 0.0f); // you stand before them, or so many m further back
    StaitheWalk& body();
    const StaitheFile& file() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace wl
