#include "PlayerColours.h"
#include <algorithm>
#include <charconv>

namespace wl {

namespace {
constexpr PlayerColours kSets[] = {
    {"storm-green", "Storm green"},
    {"harbour-navy", "Harbour navy"},
    {"breaker-blue", "Breaker blue"},
    {"blackwater", "Blackwater"},
    {"reef-teal", "Reef teal"},
    {"urchin-violet", "Urchin violet"},
    {"kelp-lime", "Kelp lime"},
    {"gull-grey", "Gull grey"},
    {"anemone", "Anemone"},
};
constexpr const char* kSheets[] = {"cloth", "hard", "gear"}; // the suit, its hard parts, and what is worn over it
const std::string kFolder = "models/stage-03/player/";
int g_chosen = 0;
} // namespace

std::span<const PlayerColours> playerColours() { return kSets; }

int findPlayerColours(std::string_view which) {
    int number = 0;
    const auto [end, error] = std::from_chars(which.data(), which.data() + which.size(), number);
    if (error == std::errc() && end == which.data() + which.size()) return number >= 1 && number <= static_cast<int>(std::size(kSets)) ? number - 1 : -1;
    const auto* found = std::ranges::find(kSets, which, &PlayerColours::id);
    return found == std::end(kSets) ? -1 : static_cast<int>(found - std::begin(kSets));
}

void choosePlayerColours(int set) { g_chosen = std::clamp(set, 0, static_cast<int>(std::size(kSets)) - 1); }
int chosenPlayerColours() { return g_chosen; }

void paintPlayer(Renderer& r, const Art& art) {
    for (const char* sheet : kSheets) {
        // The folds of a sheet are the same in every set: they tell which parts are on it.
        const TextureRef folds = r.loadTexture(kFolder + "shared/" + sheet + "_normal.png", false);
        const TextureRef colours = r.loadTexture(kFolder + std::string(kSets[g_chosen].id) + "/" + sheet + ".jpg");
        if (!folds || !colours) continue;
        for (const ModelRef& model : {art.player, art.smallPack, art.pack, art.bigPack, art.vest50, art.vest75, art.quietBoots})
            if (model)
                for (ModelPart& part : model->parts)
                    if (part.material.normalMap == folds) part.material.albedo = colours;
    }
}

} // namespace wl
