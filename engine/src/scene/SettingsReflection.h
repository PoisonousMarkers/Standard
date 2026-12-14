#pragma once
// Field descriptions for the settings structs that are not components:
// Environment (saved with each scene), PostProcess (Environment::post) and
// RenderSettings (per machine). Scene files save Environment and PostProcess
// with them; the editor draws all three with the same widgets as components.
//
//   Json j; fieldsToJson(environmentInfo(), &env, j, {});
#include "scene/Reflection.h"

namespace sd {

const ComponentInfo& environmentInfo();
const ComponentInfo& postProcessInfo();
const ComponentInfo& renderSettingsInfo();

} // namespace sd
