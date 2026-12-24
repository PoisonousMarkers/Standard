#pragma once
// wrackline --fight-film <folder> [--film-at Keelyard] [--film-seconds 20] [--film-plan fight|hide] [--film-eyes]:
// a fight with the machines on the real Flats, seen from above and behind you, as numbered pictures. The player in
// it moves aside, shoots and hides by itself. For looking at how the machines move, one picture after another.
#include "Graphics.h"
#include <memory>
#include <string>

namespace wl {

struct FightFilmOptions {
    std::string folder;
    std::string site;       // where: the machine with the most company there. Empty: anywhere
    std::string plan = "fight";
    float seconds = 20.0f;
    int every = 2;          // a picture each so many frames of a sixtieth
    bool eyes = false;      // through the player's own camera
};

std::unique_ptr<AppLayer> makeFightFilm(FightFilmOptions options); // attach it, then run() a RaidScene that sets out at once

} // namespace wl
