#pragma once
// UI documents (.ui.json): a node tree saved as JSON, made in the editor's UI Editor or by
// hand, loaded by a game at runtime. A game loads one under a node of its UiContext and
// finds the widgets by name to bind callbacks:
//
//   UiNode* menu = ui::loadDocumentFile("ui/pause_menu.ui.json", ui().root());
//   menu->find<UiButton>("resume")->onClick([&] { menu->hide(); });
//   menu->find<UiSlider>("volume")->onChange([&](float v) { app().audio().setBusVolume(Bus::Master, v); });
//
// Format (every key but "type" is optional; missing keys keep the widget's defaults):
//   { "format": "standard.ui", "version": 1, "reference": [1920, 1080], "match": 0.5,
//     "root": { "type": "node", "name": "root", "width": "100%", "height": "100%",
//               "anchor": [0, 0], "children": [ { "type": "panel", ... } ] } }
// Node keys:
//   type        node | panel | label | image | button | toggle | slider | progress | scroll |
//               input | dropdown
//   name        the node's id (UiNode::find)
//   text, tooltip, visible, enabled, focusable, modal, blocksInput
//   width, height       400 (px) | "50%" | "fill" | "fill:2" (grow weight) | "auto"
//   minWidth, minHeight, maxWidth, maxHeight
//   direction ("column" | "row"), align ("start" | "center" | "end" | "stretch"),
//   justify ("start" | "center" | "end" | "spaceBetween" | "spaceAround"), gap, wrap,
//   padding, margin     n | [horizontal, vertical] | [left, top, right, bottom]
//   anchor, pivot, offset   [x, y]; "anchor" takes the node out of the flow (absolute)
//   style       { radius, fontSize, bold, transition, shadowColor, shadowOffset, shadowBlur,
//                 image, imageSlice, imageScale,
//                 normal / hover / pressed / focused / disabled: { background, border,
//                 borderWidth, text, accent, scale, offset } }
//               only what differs from the theme's style for the widget is written;
//               colours are "#rrggbb" / "#rrggbbaa" (sRGB)
//   label       textAlign ("left" | "center" | "right"), fontSize, bold, color, wordWrap, rich,
//               centerVertically
//   image       image (texture asset path), tint, uv0, uv1, preserveAspect, nineSlice
//   toggle      on;  slider: min, max, step, value, showValue, decimals
//   progress    value, fillColor, showText, smoothing;  scroll: wheelSpeed
//   input       placeholder, maxLength;  dropdown: options [..], selected
//   children    [ nodes ]
#include "ui/UiContext.h"
#include <functional>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace sd::ui {

using Json = nlohmann::ordered_json;

inline constexpr int kDocumentVersion = 1;
inline constexpr const char* kDocumentExtension = ".ui.json";

/// Document-wide settings: the reference resolution it was designed at (and the match of
/// UiContext::setReferenceResolution). Games may apply them to their context.
struct DocumentInfo {
    vec2 reference{1920.0f, 1080.0f};
    float match = 0.5f;
};

/// Loads textures for image paths. Without one, loadDocument uses the default loader
/// (the Application sets it to Renderer::loadTexture); images stay empty if there is none.
using TextureLoader = std::function<TextureRef(const std::string& assetPath)>;
void setDefaultTextureLoader(TextureLoader loader);
const TextureLoader& defaultTextureLoader();

struct LoadOptions {
    TextureLoader loadTexture;       // nullptr = the default loader
    const UiTheme* theme = nullptr;  // nullptr = the parent's context's theme (else UiTheme::dark())
};

/// The node types a document can hold, in palette order.
const std::vector<std::string>& nodeTypes();
/// A new widget of a type ("panel", "button"...); nullptr if the type is unknown.
std::unique_ptr<UiNode> createNode(std::string_view type);

/// Builds the document's tree as the last child of `parent` and returns its root node
/// (nullptr on error, with a message in *error). info receives the document settings.
UiNode* loadDocument(const Json& doc, UiNode& parent, const LoadOptions& options = {}, DocumentInfo* info = nullptr,
                     std::string* error = nullptr);
/// Same, from a file: an assets-relative path ("ui/menu.ui.json") or an absolute one.
UiNode* loadDocumentFile(const std::string& path, UiNode& parent, const LoadOptions& options = {},
                         DocumentInfo* info = nullptr, std::string* error = nullptr);
/// The document for a tree whose root is `root`. theme: what style values are compared
/// with (nullptr = the root's context's theme, else UiTheme::dark()).
Json saveDocument(const UiNode& root, const DocumentInfo& info = {}, const UiTheme* theme = nullptr);
/// Writes saveDocument to a file (absolute or assets-relative path). False on failure.
bool saveDocumentFile(const std::string& path, const UiNode& root, const DocumentInfo& info = {},
                      const UiTheme* theme = nullptr, std::string* error = nullptr);

/// One node (with its children) as JSON, and back: nodeFromJson appends the new node to
/// `parent` (at `index` among its children when given) and returns it.
Json nodeToJson(const UiNode& node, const UiTheme* theme = nullptr);
UiNode* nodeFromJson(const Json& j, UiNode& parent, const LoadOptions& options = {}, std::string* error = nullptr,
                     size_t index = static_cast<size_t>(-1));

/// Size values as the document writes them ("50%", "fill", 400...), for tools.
Json sizeToJson(const UiSize& size);
bool sizeFromJson(const Json& j, UiSize& out);
/// "#rrggbb" / "#rrggbbaa".
std::string colorToHex(const vec4& c);

} // namespace sd::ui
