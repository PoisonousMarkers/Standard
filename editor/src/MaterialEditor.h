#pragma once
// Material editing (MaterialEditor.cpp): the MeshRenderer's material in the inspector as
// grouped fields (base colour, metallic, roughness, emission, texture maps with thumbnails
// and drag and drop, options) beside a live preview sphere rendered with
// Renderer::renderPreview, and material assets.
//
// Materials belong to each MeshRenderer: the engine has no shared material asset. A
// material asset (<name>.material.json) is a saved set of values (the same keys the
// MeshRenderer writes: "Color", "Metallic", ..., "Albedo Map"...): applying one copies
// its values into the selected renderers (one undo step); it is not a link, so editing
// the file later doesn't change them. Internal to the editor.
#include "Editor.h"
#include <functional>
#include <string>
#include <vector>

namespace sd::editor {

// Records one undo step (merged while mergeKey is the same), runs `change` on the material
// of every target's MeshRenderer and marks the scene dirty.
void editMaterials(Editor& ed, const std::vector<Entity>& targets, const std::string& label, const std::string& mergeKey,
                   const std::function<void(Material&)>& change);

// Material assets. `path` is project-relative or absolute.
bool saveMaterialAsset(Editor& ed, const Material& material, const std::string& path);
bool loadMaterialAsset(Editor& ed, const std::string& path, Material& out);
// Copies the asset's values into every target's MeshRenderer material (one undo step).
bool applyMaterialAsset(Editor& ed, const std::vector<Entity>& targets, const std::string& path);
// Writes a new material asset with default values (or `from`) into `folder` (project-relative
// or absolute; "" = materials/), named <name>.material.json and made unique. Returns the
// project-relative path, "" on failure.
std::string createMaterialAsset(Editor& ed, const std::string& folder, const std::string& name, const Material* from = nullptr);

// The live preview sphere of `material` for `key` (an entity id, say): re-rendered when the
// values change, at most every `kPreviewInterval` seconds. nullptr until the first render.
inline constexpr double kPreviewInterval = 0.1;
Texture* materialPreview(Editor& ed, const std::string& key, const Material& material);
// Releases the preview textures (before the GPU device goes).
void clearMaterialPreviews();
// How many previews have been rendered (tests).
u64 materialPreviewRenders();

// The materials of a model's parts, read-only (they come from the glTF file).
void drawModelMaterials(Editor& ed, const Model& model);

// The MeshRenderer material group in the inspector.
void registerMaterialInspector();

} // namespace sd::editor
