#include "ui/UiDocument.h"
#include "assets/Assets.h"
#include "core/Log.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace sd::ui {

namespace {

TextureLoader& loaderSlot() {
    static TextureLoader loader;
    return loader;
}

const UiTheme& fallbackTheme() {
    static const UiTheme theme = UiTheme::dark();
    return theme;
}

const UiTheme& themeFor(const UiTheme* given, const UiNode& node) {
    if (given) return *given;
    if (node.context()) return node.context()->theme();
    return fallbackTheme();
}

// Values are written with three decimals: files stay readable and diffs stable.
double rounded(float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; }

Json vecJson(vec2 v) { return Json::array({rounded(v.x), rounded(v.y)}); }

bool readVec2(const Json& j, vec2& out) {
    if (!j.is_array() || j.size() != 2 || !j[0].is_number() || !j[1].is_number()) return false;
    out = vec2(j[0].get<float>(), j[1].get<float>());
    return true;
}

Json edgesJson(const UiEdges& e) {
    if (e.left == e.right && e.top == e.bottom) {
        if (e.left == e.top) return rounded(e.left);
        return Json::array({rounded(e.left), rounded(e.top)});
    }
    return Json::array({rounded(e.left), rounded(e.top), rounded(e.right), rounded(e.bottom)});
}

bool readEdges(const Json& j, UiEdges& out) {
    if (j.is_number()) {
        out = UiEdges(j.get<float>());
        return true;
    }
    if (!j.is_array()) return false;
    for (const Json& v : j)
        if (!v.is_number()) return false;
    if (j.size() == 2) out = UiEdges(j[0].get<float>(), j[1].get<float>());
    else if (j.size() == 4) out = UiEdges(j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j[3].get<float>());
    else return false;
    return true;
}

bool sameEdges(const UiEdges& a, const UiEdges& b) {
    return rounded(a.left) == rounded(b.left) && rounded(a.top) == rounded(b.top) && rounded(a.right) == rounded(b.right) &&
           rounded(a.bottom) == rounded(b.bottom);
}

bool readColor(const Json& j, vec4& out) {
    if (j.is_string()) return parseHexColor(j.get<std::string>(), out);
    if (j.is_array() && (j.size() == 3 || j.size() == 4)) {
        out = vec4(1.0f);
        for (size_t i = 0; i < j.size(); ++i) {
            if (!j[i].is_number()) return false;
            out[static_cast<int>(i)] = j[i].get<float>();
        }
        return true;
    }
    return false;
}

// Writes `key` when the value differs from the default (as it would be written).
struct Writer {
    Json& j;
    void num(const char* key, float v, float def) {
        if (rounded(v) != rounded(def)) j[key] = rounded(v);
    }
    void flag(const char* key, bool v, bool def) {
        if (v != def) j[key] = v;
    }
    void str(const char* key, const std::string& v, const std::string& def) {
        if (v != def) j[key] = v;
    }
    void color(const char* key, const vec4& v, const vec4& def) {
        const std::string h = colorToHex(v);
        if (h != colorToHex(def)) j[key] = h;
    }
    void v2(const char* key, vec2 v, vec2 def) {
        if (rounded(v.x) != rounded(def.x) || rounded(v.y) != rounded(def.y)) j[key] = vecJson(v);
    }
    void size(const char* key, const UiSize& v, const UiSize& def) {
        if (v.unit != def.unit || rounded(v.value) != rounded(def.value)) j[key] = sizeToJson(v);
    }
    void edges(const char* key, const UiEdges& v, const UiEdges& def) {
        if (!sameEdges(v, def)) j[key] = edgesJson(v);
    }
};

// Reads `key` if present; a value of the wrong type is an error.
struct Reader {
    const Json& j;
    std::string& error;
    const Json* at(const char* key) const {
        auto it = j.find(key);
        return it == j.end() || it->is_null() ? nullptr : &*it;
    }
    void fail(const char* key, const char* what) {
        if (error.empty()) error = std::string("'") + key + "' must be " + what;
    }
    void num(const char* key, float& out) {
        if (const Json* v = at(key)) {
            if (v->is_number()) out = v->get<float>();
            else fail(key, "a number");
        }
    }
    void flag(const char* key, bool& out) {
        if (const Json* v = at(key)) {
            if (v->is_boolean()) out = v->get<bool>();
            else fail(key, "true or false");
        }
    }
    bool str(const char* key, std::string& out) {
        if (const Json* v = at(key)) {
            if (v->is_string()) {
                out = v->get<std::string>();
                return true;
            }
            fail(key, "a string");
        }
        return false;
    }
    void color(const char* key, vec4& out) {
        if (const Json* v = at(key))
            if (!readColor(*v, out)) fail(key, "a colour (\"#rrggbb\" or \"#rrggbbaa\")");
    }
    void v2(const char* key, vec2& out) {
        if (const Json* v = at(key))
            if (!readVec2(*v, out)) fail(key, "[x, y]");
    }
    void size(const char* key, UiSize& out) {
        if (const Json* v = at(key))
            if (!sizeFromJson(*v, out)) fail(key, "a number, \"50%\", \"fill\", \"fill:2\" or \"auto\"");
    }
    void edges(const char* key, UiEdges& out) {
        if (const Json* v = at(key))
            if (!readEdges(*v, out)) fail(key, "a number, [h, v] or [left, top, right, bottom]");
    }
    template <typename E, size_t N> void enumeration(const char* key, E& out, const char* const (&names)[N]) {
        if (const Json* v = at(key)) {
            if (v->is_string()) {
                const std::string s = v->get<std::string>();
                for (size_t i = 0; i < N; ++i)
                    if (s == names[i]) {
                        out = static_cast<E>(i);
                        return;
                    }
            }
            fail(key, "one of the listed names");
        }
    }
};

constexpr const char* kDirections[] = {"column", "row"};
constexpr const char* kAligns[] = {"start", "center", "end", "stretch"};
constexpr const char* kJustifies[] = {"start", "center", "end", "spaceBetween", "spaceAround"};
constexpr const char* kTextAligns[] = {"left", "center", "right"};
constexpr const char* kStates[] = {"normal", "hover", "pressed", "focused", "disabled"};

UiVisual& stateOf(UiStyle& s, int i) {
    UiVisual* v[] = {&s.normal, &s.hover, &s.pressed, &s.focused, &s.disabled};
    return *v[i];
}
const UiVisual& stateOf(const UiStyle& s, int i) { return stateOf(const_cast<UiStyle&>(s), i); }

std::string texturePath(const TextureRef& t) { return t ? t->path() : std::string(); }

TextureRef loadTexture(const LoadOptions& o, const std::string& path) {
    if (path.empty()) return nullptr;
    const TextureLoader& loader = o.loadTexture ? o.loadTexture : loaderSlot();
    return loader ? loader(path) : nullptr;
}

Json styleJson(const UiStyle& s, const UiStyle& d) {
    Json j = Json::object();
    Writer w{j};
    w.num("radius", s.radius, d.radius);
    w.num("fontSize", s.fontSize, d.fontSize);
    w.flag("bold", s.bold, d.bold);
    w.num("transition", s.transition, d.transition);
    w.color("shadowColor", s.shadowColor, d.shadowColor);
    w.v2("shadowOffset", s.shadowOffset, d.shadowOffset);
    w.num("shadowBlur", s.shadowBlur, d.shadowBlur);
    w.str("image", texturePath(s.image), texturePath(d.image));
    if (rounded(s.imageSlice.x) != rounded(d.imageSlice.x) || rounded(s.imageSlice.y) != rounded(d.imageSlice.y) ||
        rounded(s.imageSlice.z) != rounded(d.imageSlice.z) || rounded(s.imageSlice.w) != rounded(d.imageSlice.w))
        j["imageSlice"] = Json::array({rounded(s.imageSlice.x), rounded(s.imageSlice.y), rounded(s.imageSlice.z), rounded(s.imageSlice.w)});
    w.num("imageScale", s.imageScale, d.imageScale);
    for (int i = 0; i < 5; ++i) {
        const UiVisual& v = stateOf(s, i);
        const UiVisual& dv = stateOf(d, i);
        Json sj = Json::object();
        Writer sw{sj};
        sw.color("background", v.background, dv.background);
        sw.color("border", v.border, dv.border);
        sw.num("borderWidth", v.borderWidth, dv.borderWidth);
        sw.color("text", v.text, dv.text);
        sw.color("accent", v.accent, dv.accent);
        sw.num("scale", v.scale, dv.scale);
        sw.v2("offset", v.offset, dv.offset);
        if (!sj.empty()) j[kStates[i]] = std::move(sj);
    }
    return j;
}

void readStyle(Reader& r, UiStyle& s, const LoadOptions& o) {
    r.num("radius", s.radius);
    r.num("fontSize", s.fontSize);
    r.flag("bold", s.bold);
    r.num("transition", s.transition);
    r.color("shadowColor", s.shadowColor);
    r.v2("shadowOffset", s.shadowOffset);
    r.num("shadowBlur", s.shadowBlur);
    std::string image;
    if (r.str("image", image)) s.image = loadTexture(o, image);
    if (const Json* v = r.at("imageSlice")) {
        if (v->is_array() && v->size() == 4 && std::all_of(v->begin(), v->end(), [](const Json& n) { return n.is_number(); }))
            s.imageSlice = vec4((*v)[0].get<float>(), (*v)[1].get<float>(), (*v)[2].get<float>(), (*v)[3].get<float>());
        else r.fail("imageSlice", "[left, top, right, bottom]");
    }
    r.num("imageScale", s.imageScale);
    for (int i = 0; i < 5; ++i) {
        const Json* sj = r.at(kStates[i]);
        if (!sj) continue;
        if (!sj->is_object()) {
            r.fail(kStates[i], "an object");
            continue;
        }
        Reader sr{*sj, r.error};
        UiVisual& v = stateOf(s, i);
        sr.color("background", v.background);
        sr.color("border", v.border);
        sr.num("borderWidth", v.borderWidth);
        sr.color("text", v.text);
        sr.color("accent", v.accent);
        sr.num("scale", v.scale);
        sr.v2("offset", v.offset);
    }
}

std::string fileText(const std::string& path, bool& ok) {
    ok = false;
    namespace fs = std::filesystem;
    const std::string full = fs::path(path).is_absolute() ? path : assets::path(path);
    std::ifstream in(full, std::ios::binary);
    if (!in) return {};
    ok = true;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

} // namespace

void setDefaultTextureLoader(TextureLoader loader) { loaderSlot() = std::move(loader); }
const TextureLoader& defaultTextureLoader() { return loaderSlot(); }

const std::vector<std::string>& nodeTypes() {
    static const std::vector<std::string> types = {"node",   "panel",    "label", "image", "button", "toggle",
                                                   "slider", "progress", "scroll", "input", "dropdown"};
    return types;
}

std::unique_ptr<UiNode> createNode(std::string_view type) {
    if (type == "node") return std::make_unique<UiNode>();
    if (type == "panel") return std::make_unique<UiPanel>();
    if (type == "label") return std::make_unique<UiLabel>();
    if (type == "image") return std::make_unique<UiImage>();
    if (type == "button") return std::make_unique<UiButton>();
    if (type == "toggle") return std::make_unique<UiToggle>();
    if (type == "slider") return std::make_unique<UiSlider>();
    if (type == "progress") return std::make_unique<UiProgressBar>();
    if (type == "scroll") return std::make_unique<UiScrollView>();
    if (type == "input") return std::make_unique<UiTextInput>();
    if (type == "dropdown") return std::make_unique<UiDropdown>();
    if (type == "dialogue") return std::make_unique<UiDialogueBox>();
    return nullptr;
}

std::string colorToHex(const vec4& c) {
    auto b = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    char buf[16];
    if (b(c.a) == 255) std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", b(c.r), b(c.g), b(c.b));
    else std::snprintf(buf, sizeof(buf), "#%02x%02x%02x%02x", b(c.r), b(c.g), b(c.b), b(c.a));
    return buf;
}

Json sizeToJson(const UiSize& s) {
    switch (s.unit) {
    case UiUnit::Auto: return "auto";
    case UiUnit::Px: return rounded(s.value);
    case UiUnit::Percent: {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%g%%", rounded(s.value));
        return buf;
    }
    case UiUnit::Fill: {
        if (rounded(s.value) == 1.0) return "fill";
        char buf[32];
        std::snprintf(buf, sizeof(buf), "fill:%g", rounded(s.value));
        return buf;
    }
    }
    return "auto";
}

bool sizeFromJson(const Json& j, UiSize& out) {
    if (j.is_number()) {
        out = px(j.get<float>());
        return true;
    }
    if (!j.is_string()) return false;
    const std::string s = j.get<std::string>();
    if (s == "auto") {
        out = autoSize();
        return true;
    }
    if (s == "fill") {
        out = fill();
        return true;
    }
    char* end = nullptr;
    if (s.rfind("fill:", 0) == 0) {
        const float g = std::strtof(s.c_str() + 5, &end);
        if (end == s.c_str() + 5 || *end) return false;
        out = fill(g);
        return true;
    }
    const float v = std::strtof(s.c_str(), &end);
    if (end == s.c_str()) return false;
    if (*end == '%' && !end[1]) out = percent(v);
    else if (!*end || !std::strcmp(end, "px")) out = px(v);
    else return false;
    return true;
}

Json nodeToJson(const UiNode& node, const UiTheme* themeIn) {
    const UiTheme& theme = themeFor(themeIn, node);
    std::unique_ptr<UiNode> fresh = createNode(node.typeName());
    if (!fresh) fresh = std::make_unique<UiNode>();
    fresh->restyle(theme);
    const UiNode& d = *fresh;
    Json j = Json::object();
    j["type"] = std::string(createNode(node.typeName()) ? node.typeName() : "node");
    Writer w{j};
    w.str("name", node.id(), "");
    const bool hasText = !dynamic_cast<const UiDropdown*>(&node) && !dynamic_cast<const UiDialogueBox*>(&node);
    if (hasText) w.str("text", node.text(), d.text());
    w.str("tooltip", node.tooltip(), d.tooltip());
    w.flag("visible", node.visible(), d.visible());
    w.flag("enabled", node.enabledSelf(), d.enabledSelf());
    w.flag("focusable", node.focusable(), d.focusable());
    w.flag("modal", node.modal(), d.modal());
    w.flag("blocksInput", node.blocksInput(), d.blocksInput());

    const UiLayout& L = node.layout;
    const UiLayout& D = d.layout;
    if (L.absolute) {
        j["anchor"] = vecJson(L.anchor);
        w.v2("pivot", L.pivot, L.anchor);
        w.v2("offset", L.offset, vec2(0.0f));
    }
    w.size("width", L.width, D.width);
    w.size("height", L.height, D.height);
    w.num("minWidth", L.minSize.x, D.minSize.x);
    w.num("minHeight", L.minSize.y, D.minSize.y);
    if (std::isfinite(L.maxSize.x)) w.num("maxWidth", L.maxSize.x, D.maxSize.x);
    if (std::isfinite(L.maxSize.y)) w.num("maxHeight", L.maxSize.y, D.maxSize.y);
    if (L.direction != D.direction) j["direction"] = kDirections[static_cast<int>(L.direction)];
    if (L.align != D.align) j["align"] = kAligns[static_cast<int>(L.align)];
    if (L.justify != D.justify) j["justify"] = kJustifies[static_cast<int>(L.justify)];
    w.edges("padding", L.padding, D.padding);
    w.edges("margin", L.margin, D.margin);
    w.num("gap", L.gap, D.gap);
    w.flag("wrap", L.wrap, D.wrap);

    Json style = styleJson(node.style, d.style);
    if (!style.empty()) j["style"] = std::move(style);

    if (const auto* l = dynamic_cast<const UiLabel*>(&node)) {
        const auto& dl = static_cast<const UiLabel&>(d);
        if (l->align != dl.align) j["textAlign"] = kTextAligns[static_cast<int>(l->align)];
        w.num("fontSize", l->fontSize, dl.fontSize);
        w.flag("bold", l->bold, dl.bold);
        w.color("color", l->color, dl.color);
        w.flag("wordWrap", l->wrap, dl.wrap);
        w.flag("rich", l->rich, dl.rich);
        w.flag("centerVertically", l->centerVertically, dl.centerVertically);
    } else if (const auto* im = dynamic_cast<const UiImage*>(&node)) {
        const auto& di = static_cast<const UiImage&>(d);
        const std::string path = im->texture && !im->texture->path().empty() ? im->texture->path() : im->path;
        w.str("image", path, "");
        w.color("tint", im->tint, di.tint);
        w.v2("uv0", im->uv0, di.uv0);
        w.v2("uv1", im->uv1, di.uv1);
        w.flag("preserveAspect", im->preserveAspect, di.preserveAspect);
        w.flag("nineSlice", im->nineSlice, di.nineSlice);
    } else if (const auto* t = dynamic_cast<const UiToggle*>(&node)) {
        w.flag("on", t->on(), false);
    } else if (const auto* s = dynamic_cast<const UiSlider*>(&node)) {
        const auto& ds = static_cast<const UiSlider&>(d);
        w.num("min", s->min, ds.min);
        w.num("max", s->max, ds.max);
        w.num("step", s->step, ds.step);
        w.num("value", s->value(), ds.value());
        w.flag("showValue", s->showValue, ds.showValue);
        if (s->decimals != ds.decimals) j["decimals"] = s->decimals;
    } else if (const auto* p = dynamic_cast<const UiProgressBar*>(&node)) {
        const auto& dp = static_cast<const UiProgressBar&>(d);
        w.num("value", p->value(), dp.value());
        w.color("fillColor", p->fillColor, dp.fillColor);
        w.flag("showText", p->showText, dp.showText);
        w.num("smoothing", p->smoothing, dp.smoothing);
    } else if (const auto* sv = dynamic_cast<const UiScrollView*>(&node)) {
        w.num("wheelSpeed", sv->wheelSpeed, static_cast<const UiScrollView&>(d).wheelSpeed);
    } else if (const auto* in = dynamic_cast<const UiTextInput*>(&node)) {
        const auto& di = static_cast<const UiTextInput&>(d);
        w.str("placeholder", in->placeholder, di.placeholder);
        if (in->maxLength != di.maxLength) j["maxLength"] = in->maxLength;
    } else if (const auto* dd = dynamic_cast<const UiDropdown*>(&node)) {
        if (!dd->options.empty()) j["options"] = dd->options;
        if (dd->selected() != 0) j["selected"] = dd->selected();
    }

    // A dialogue box builds its own children.
    if (!dynamic_cast<const UiDialogueBox*>(&node)) {
        Json kids = Json::array();
        for (const auto& c : node.children())
            if (!c->removed()) kids.push_back(nodeToJson(*c, &theme));
        if (!kids.empty()) j["children"] = std::move(kids);
    }
    return j;
}

UiNode* nodeFromJson(const Json& j, UiNode& parent, const LoadOptions& o, std::string* errorOut, size_t index) {
    std::string error;
    auto failWith = [&](const std::string& msg) -> UiNode* {
        if (errorOut) *errorOut = msg;
        return nullptr;
    };
    if (!j.is_object()) return failWith("a node must be an object");
    std::string type = "node";
    if (auto it = j.find("type"); it != j.end()) {
        if (!it->is_string()) return failWith("'type' must be a string");
        type = it->get<std::string>();
    }
    std::unique_ptr<UiNode> owned = createNode(type);
    if (!owned) return failWith("unknown node type '" + type + "'");
    UiNode& n = *owned;
    n.restyle(o.theme ? *o.theme : themeFor(nullptr, parent));

    Reader r{j, error};
    std::string s;
    if (r.str("name", s)) n.setId(s);
    if (r.str("text", s)) n.setText(s);
    if (r.str("tooltip", s)) n.setTooltip(s);
    bool b = n.visible();
    r.flag("visible", b);
    n.setVisible(b);
    b = n.enabledSelf();
    r.flag("enabled", b);
    n.setEnabled(b);
    b = n.focusable();
    r.flag("focusable", b);
    n.setFocusable(b);
    b = n.modal();
    r.flag("modal", b);
    n.setModal(b);
    b = n.blocksInput();
    r.flag("blocksInput", b);
    n.setBlocksInput(b);

    UiLayout& L = n.layout;
    if (r.at("anchor")) {
        vec2 a(0.0f);
        r.v2("anchor", a);
        L.absolute = true;
        L.anchor = a;
        L.pivot = a;
        r.v2("pivot", L.pivot);
        r.v2("offset", L.offset);
    }
    r.size("width", L.width);
    r.size("height", L.height);
    r.num("minWidth", L.minSize.x);
    r.num("minHeight", L.minSize.y);
    r.num("maxWidth", L.maxSize.x);
    r.num("maxHeight", L.maxSize.y);
    r.enumeration("direction", L.direction, kDirections);
    r.enumeration("align", L.align, kAligns);
    r.enumeration("justify", L.justify, kJustifies);
    r.edges("padding", L.padding);
    r.edges("margin", L.margin);
    r.num("gap", L.gap);
    r.flag("wrap", L.wrap);

    if (const Json* st = r.at("style")) {
        if (st->is_object()) {
            Reader sr{*st, error};
            readStyle(sr, n.style, o);
        } else {
            r.fail("style", "an object");
        }
    }

    if (auto* l = dynamic_cast<UiLabel*>(&n)) {
        r.enumeration("textAlign", l->align, kTextAligns);
        r.num("fontSize", l->fontSize);
        r.flag("bold", l->bold);
        r.color("color", l->color);
        r.flag("wordWrap", l->wrap);
        r.flag("rich", l->rich);
        r.flag("centerVertically", l->centerVertically);
    } else if (auto* im = dynamic_cast<UiImage*>(&n)) {
        if (r.str("image", im->path)) im->texture = loadTexture(o, im->path);
        r.color("tint", im->tint);
        r.v2("uv0", im->uv0);
        r.v2("uv1", im->uv1);
        r.flag("preserveAspect", im->preserveAspect);
        r.flag("nineSlice", im->nineSlice);
    } else if (auto* t = dynamic_cast<UiToggle*>(&n)) {
        bool on = t->on();
        r.flag("on", on);
        t->setOn(on);
    } else if (auto* sl = dynamic_cast<UiSlider*>(&n)) {
        r.num("min", sl->min);
        r.num("max", sl->max);
        r.num("step", sl->step);
        float v = sl->value();
        r.num("value", v);
        sl->setValue(v);
        r.flag("showValue", sl->showValue);
        if (const Json* d = r.at("decimals")) {
            if (d->is_number_integer()) sl->decimals = d->get<int>();
            else r.fail("decimals", "a whole number");
        }
    } else if (auto* p = dynamic_cast<UiProgressBar*>(&n)) {
        float v = p->value();
        r.num("value", v);
        p->setValue(v);
        r.color("fillColor", p->fillColor);
        r.flag("showText", p->showText);
        r.num("smoothing", p->smoothing);
    } else if (auto* sv = dynamic_cast<UiScrollView*>(&n)) {
        r.num("wheelSpeed", sv->wheelSpeed);
    } else if (auto* in = dynamic_cast<UiTextInput*>(&n)) {
        r.str("placeholder", in->placeholder);
        if (const Json* m = r.at("maxLength")) {
            if (m->is_number_unsigned()) in->maxLength = m->get<size_t>();
            else r.fail("maxLength", "a whole number");
        }
    } else if (auto* dd = dynamic_cast<UiDropdown*>(&n)) {
        if (const Json* opts = r.at("options")) {
            dd->options.clear();
            if (opts->is_array()) {
                for (const Json& v : *opts)
                    if (v.is_string()) dd->options.push_back(v.get<std::string>());
            } else {
                r.fail("options", "a list of strings");
            }
        }
        if (const Json* sel = r.at("selected")) {
            if (sel->is_number_integer()) dd->select(sel->get<int>());
            else r.fail("selected", "a whole number");
        }
    }
    if (!error.empty()) {
        const std::string where = n.id().empty() ? type : type + " '" + n.id() + "'";
        return failWith(where + ": " + error);
    }

    parent.adopt(std::move(owned));
    if (index != static_cast<size_t>(-1)) n.setIndexInParent(index);
    if (const Json* kids = r.at("children")) {
        if (!kids->is_array()) {
            n.remove();
            return failWith("'children' must be a list");
        }
        if (!dynamic_cast<UiDialogueBox*>(&n)) {
            for (const Json& c : *kids) {
                if (!nodeFromJson(c, n, o, errorOut)) {
                    n.remove();
                    return nullptr;
                }
            }
        }
    }
    return &n;
}

UiNode* loadDocument(const Json& doc, UiNode& parent, const LoadOptions& options, DocumentInfo* info, std::string* error) {
    auto fail = [&](const std::string& msg) -> UiNode* {
        if (error) *error = msg;
        return nullptr;
    };
    if (!doc.is_object()) return fail("a UI document must be a JSON object");
    if (auto it = doc.find("version"); it != doc.end() && it->is_number_integer() && it->get<int>() > kDocumentVersion)
        return fail("the document is from a newer version (" + std::to_string(it->get<int>()) + ")");
    DocumentInfo di;
    if (auto it = doc.find("reference"); it != doc.end() && !readVec2(*it, di.reference)) return fail("'reference' must be [width, height]");
    if (auto it = doc.find("match"); it != doc.end()) {
        if (!it->is_number()) return fail("'match' must be a number");
        di.match = it->get<float>();
    }
    auto root = doc.find("root");
    if (root == doc.end()) return fail("the document has no 'root' node");
    UiNode* n = nodeFromJson(*root, parent, options, error);
    if (n && info) *info = di;
    return n;
}

UiNode* loadDocumentFile(const std::string& path, UiNode& parent, const LoadOptions& options, DocumentInfo* info, std::string* error) {
    bool ok = false;
    const std::string text = fileText(path, ok);
    if (!ok) {
        if (error) *error = "cannot read " + path;
        SD_ERROR("UI document: cannot read {}", path);
        return nullptr;
    }
    Json doc = Json::parse(text, nullptr, false);
    if (doc.is_discarded()) {
        if (error) *error = path + " is not valid JSON";
        SD_ERROR("UI document: {} is not valid JSON", path);
        return nullptr;
    }
    std::string err;
    UiNode* n = loadDocument(doc, parent, options, info, &err);
    if (!n) {
        SD_ERROR("UI document {}: {}", path, err);
        if (error) *error = err;
    }
    return n;
}

Json saveDocument(const UiNode& root, const DocumentInfo& info, const UiTheme* theme) {
    Json doc = Json::object();
    doc["format"] = "standard.ui";
    doc["version"] = kDocumentVersion;
    doc["reference"] = vecJson(info.reference);
    doc["match"] = rounded(info.match);
    doc["root"] = nodeToJson(root, theme);
    return doc;
}

bool saveDocumentFile(const std::string& path, const UiNode& root, const DocumentInfo& info, const UiTheme* theme,
                      std::string* error) {
    namespace fs = std::filesystem;
    const std::string full = fs::path(path).is_absolute() ? path : assets::path(path);
    std::error_code ec;
    if (fs::path(full).has_parent_path()) fs::create_directories(fs::path(full).parent_path(), ec);
    std::ofstream out(full, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error) *error = "cannot write " + full;
        return false;
    }
    out << saveDocument(root, info, theme).dump(2) << '\n';
    if (!out.good()) {
        if (error) *error = "cannot write " + full;
        return false;
    }
    return true;
}

} // namespace sd::ui
