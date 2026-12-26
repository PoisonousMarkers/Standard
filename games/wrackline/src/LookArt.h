#pragma once
// Puts a Dress on the player's models while they are read: takes away the plates that another part replaces, and dyes
// the sheets. What of a sheet is plate, cloth or mark says models/looks/<name>_mask.png (red, green, blue).
#include "Looks.h"
#include <Standard.h>

namespace wl {

// What to change in a file of models/stage-03 or models/looks for it, by the name without its folder. Without anything
// to change the edit is empty, and the model is the one everybody else has.
ModelEdit lookEdit(const Dress& dress, const std::string& model);

vec3 lookSrgb(vec3 linear); // dye colours for untextured materials

// Add the same rigid fittings to the model and the mirror's untextured copy.
void fitArmour(ModelData& data, const Dress& dress, const std::string& model);

// --- What it is made of, for the tests ---
void takePlates(ModelData& suit, const Dress& dress); // off the suit, where another part goes
void dye(Image& sheet, const Image& mask, const Dress& dress);

} // namespace wl
