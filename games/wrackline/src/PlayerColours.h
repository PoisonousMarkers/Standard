#pragma once
// The colours the player's suit comes in. The figure and all it can wear are one set of models; each set of colours is
// three pictures in models/stage-03/player/<id>/, and folds, wear and shine are shared (player/shared/). The models
// themselves name the first set. Made by tools/player_colours/.
#include "Yard.h"
#include <span>

namespace wl {

struct PlayerColours {
    std::string_view id, name;
};
std::span<const PlayerColours> playerColours();
int findPlayerColours(std::string_view which); // its id, or its number from 1; -1: there is none

// Which set the player is drawn in, for every scene after this (--colours).
void choosePlayerColours(int set);
int chosenPlayerColours();
// Puts the chosen set on the loaded models. Whatever draws them has it from the next frame.
void paintPlayer(Renderer& r, const Art& art);

} // namespace wl
