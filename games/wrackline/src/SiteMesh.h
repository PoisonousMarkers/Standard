#pragma once
// What a site's model goes through between its file and the graphics card (sd::ModelEdit). The files have a part for
// each material of each 24 m chunk; every part is a draw call in every pass. Here they become fewer: larger pieces for
// the eye, and for the shadow maps, which know no materials, one plain mesh of all that casts a shadow in a chunk.
// Needs no screen.
#include "render/Model.h"

namespace wl {

struct SiteMesh {
    static constexpr float kNear = 48.0f, kSite = 60.0f, kLand = 100.0f; // m: pieces of small things, of a site, of the land between
    static constexpr float kShadow = 24.0f, kLandShadow = 50.0f;
    static constexpr float kTown = 24.0f, kTownShadow = 8.0f; // under a roof, with a lamp every few metres that draws its own map

    // Parts are called "<c or n>_<piece>_<material>", those for the shadow maps "<c or n>_<piece>_shadow".
    // `cell` above 0: coarse (see below), for the distance, without small things and shadows.
    static sd::ModelEdit site(bool land, float cell = 0.0f); // land: flats.json's own model, which is all over the map
    static sd::ModelEdit town();
    // Something with a place of its own: its parts of the same material become one, and all of it one for the shadows.
    static sd::ModelEdit prop(float cell = 0.0f);
    // A machine, seen from far. Everything of one material is one part, or with `one` everything there is; what glows
    // stays by itself. Each part is called by the number that the first of what is in it has in the model.
    static sd::ModelEdit machine(float cell, bool one);
    // Group small details by cubes of `cell` metres. Keep large structural faces on buildings and props.
    static sd::MeshData coarse(const sd::MeshData& mesh, float cell, bool structure = true);

    // "c-3_1_cast_low" -> "cast_low"
    static std::string materialOf(const std::string& part);
    // Flat on the ground, or too small: a shadow nobody would miss, but each is drawn into every map.
    static bool casts(const std::string& material);
    static bool castsInTown(const std::string& material); // no ropes, handles and goods either
};

} // namespace wl
