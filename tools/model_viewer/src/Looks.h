#pragma once
// The light and post-processing a model is shown in.
#include <render/Renderer.h>

namespace viewer {

enum class Look { Painted, Studio };
enum class Season { Spring, Summer, Autumn, Winter };

// Painted: Hollow Orchard's picture (its painted storybook post-processing and the sun, sky
// and palette of a season at `hour`, 5..24). The numbers are those of OrchardScene::onEnter
// and OrchardScene::updateEnvironment in games/hollow_orchard; change them together.
// Studio: neutral daylight on a plain background with no painting, to judge the model itself.
sd::Environment makeLook(Look look, Season season, float hour);

} // namespace viewer
