// Luau bindings of the game UI (`ui` library and UI node handles). Included by
// ScriptEngine.cpp inside its anonymous namespace, where Impl and state() live.
//
//   ui.panel{id = "menu", anchor = "center", padding = 32, gap = 12, children = {
//       ui.label{text = "<b>PAUSED</b>", fontSize = 40},
//       ui.button{text = "Resume", onClick = function() ui.find("menu"):hide() end},
//       ui.slider{min = 0, max = 1, value = 0.8, onChange = function(v) audio.setBusVolume("music", v) end},
//   }}

// UI nodes are small tagged userdata holding the node's handle (never reused).
// (Light userdata share one metatable in Luau, which entities already use.)
constexpr int kUiTag = 7;

UiContext& checkUi(lua_State* L) {
    UiContext* ui = state(L).ui;
    if (!ui) luaL_error(L, "the ui library is not available here (no UiContext)");
    return *ui;
}

void pushUiNode(lua_State* L, const UiNode* n) {
    if (!n) {
        lua_pushnil(L);
        return;
    }
    auto* h = static_cast<u32*>(lua_newuserdatataggedwithmetatable(L, sizeof(u32), kUiTag));
    *h = n->handle();
}

u32 uiHandleAt(lua_State* L, int idx) {
    const auto* h = static_cast<const u32*>(lua_touserdatatagged(L, idx, kUiTag));
    return h ? *h : 0;
}

UiNode& checkUiNode(lua_State* L, int idx) {
    const u32 h = uiHandleAt(L, idx);
    if (!h) luaL_typeerror(L, idx, "UiNode");
    UiNode* n = checkUi(L).byHandle(h);
    if (!n) luaL_error(L, "this UI node was removed");
    return *n;
}

// A Luau function kept alive by a registry reference while a widget holds it. Calls
// go through Impl::pcall (errors are reported, time budget applies) and do nothing
// once the script engine is gone.
struct LuaCallback {
    lua_State* L = nullptr;
    int ref = LUA_NOREF;
    std::weak_ptr<bool> alive;
    Impl* impl = nullptr;
    const Module* module = nullptr; // whose script made it: its budget applies (modules are never dropped)
    ~LuaCallback() {
        if (!alive.expired() && ref != LUA_NOREF) lua_unref(L, ref);
    }
    template <typename PushArgs> bool call(int nargs, int nresults, PushArgs&& push) {
        if (alive.expired()) return false;
        lua_getref(L, ref);
        push();
        return impl->pcall(L, nargs, nresults, module ? module->budget : -1.0);
    }
};

std::shared_ptr<LuaCallback> refFunction(lua_State* L, int idx) {
    auto cb = std::make_shared<LuaCallback>();
    Impl& s = state(L);
    cb->L = s.L;
    lua_pushvalue(L, idx);
    cb->ref = lua_ref(L, -1);
    lua_pop(L, 1);
    cb->alive = s.uiAlive;
    cb->impl = &s;
    if (s.current) cb->module = s.current->module;
    else if (auto it = s.modules.find(callingFile(L)); it != s.modules.end()) cb->module = it->second.get(); // from another callback
    return cb;
}

UiSize toUiSize(lua_State* L, int idx) {
    if (lua_isnumber(L, idx)) return px(static_cast<float>(lua_tonumber(L, idx)));
    if (lua_isstring(L, idx)) {
        std::string s = lua_tostring(L, idx);
        if (s == "auto") return autoSize();
        if (s == "fill") return fill();
        if (!s.empty() && s.back() == '%') return percent(std::strtof(s.c_str(), nullptr));
        return px(std::strtof(s.c_str(), nullptr));
    }
    luaL_error(L, "size must be a number, \"50%%\", \"fill\" or \"auto\"");
    return {};
}

UiEdges toUiEdges(lua_State* L, int idx) {
    idx = lua_absindex(L, idx);
    if (lua_isnumber(L, idx)) return UiEdges(static_cast<float>(lua_tonumber(L, idx)));
    if (lua_istable(L, idx)) {
        float v[4] = {0, 0, 0, 0};
        const int n = std::min(lua_objlen(L, idx), 4);
        for (int i = 0; i < n; ++i) {
            lua_rawgeti(L, idx, i + 1);
            v[i] = static_cast<float>(lua_tonumber(L, -1));
            lua_pop(L, 1);
        }
        if (n == 2) return UiEdges(v[0], v[1]);
        return UiEdges(v[0], v[1], v[2], v[3]);
    }
    luaL_error(L, "padding / margin must be a number or {left, top, right, bottom}");
    return {};
}

vec2 toVec2(lua_State* L, int idx) {
    idx = lua_absindex(L, idx); // relative indices (-1) move once we push the elements
    if (const float* v = lua_tovector(L, idx)) return {v[0], v[1]};
    if (lua_istable(L, idx)) {
        lua_rawgeti(L, idx, 1);
        lua_rawgeti(L, idx, 2);
        const vec2 r(static_cast<float>(lua_tonumber(L, -2)), static_cast<float>(lua_tonumber(L, -1)));
        lua_pop(L, 2);
        return r;
    }
    luaL_error(L, "expected vec3(x, y, 0) or {x, y}");
    return {};
}

vec4 toColor(lua_State* L, int idx) {
    vec4 c(1.0f);
    if (lua_isstring(L, idx) && parseHexColor(lua_tostring(L, idx), c)) return c;
    if (const float* v = lua_tovector(L, idx)) return {v[0], v[1], v[2], 1.0f};
    luaL_error(L, "colour must be \"#rrggbb\", \"#rrggbbaa\" or vec3(r, g, b)");
    return c;
}

bool parseAnchor(std::string_view s, vec2& out) {
    static const std::pair<const char*, vec2> names[] = {
        {"topleft", anchor::TopLeft}, {"top", anchor::Top},       {"topright", anchor::TopRight},
        {"left", anchor::Left},       {"center", anchor::Center}, {"right", anchor::Right},
        {"bottomleft", anchor::BottomLeft}, {"bottom", anchor::Bottom}, {"bottomright", anchor::BottomRight}};
    for (const auto& [name, v] : names)
        if (s == name) {
            out = v;
            return true;
        }
    return false;
}

template <typename E, size_t N> E enumField(lua_State* L, const char* (&names)[N], const E (&values)[N], const char* what) {
    const char* s = luaL_checkstring(L, -1);
    for (size_t i = 0; i < N; ++i)
        if (!std::strcmp(s, names[i])) return values[i];
    luaL_error(L, "unknown %s '%s'", what, s);
    return values[0];
}

// Applies the fields of the props table at `idx` to a node.
void applyUiProps(lua_State* L, int idx, UiNode& n) {
    UiContext& ui = checkUi(L);
    auto field = [&](const char* name) {
        lua_getfield(L, idx, name);
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            return false;
        }
        return true; // value on top; caller pops
    };
    if (field("id")) n.setId(luaL_checkstring(L, -1)), lua_pop(L, 1);
    if (field("text")) n.setText(luaL_checkstring(L, -1)), lua_pop(L, 1);
    if (field("width")) n.layout.width = toUiSize(L, -1), lua_pop(L, 1);
    if (field("height")) n.layout.height = toUiSize(L, -1), lua_pop(L, 1);
    if (field("minWidth")) n.layout.minSize.x = static_cast<float>(luaL_checknumber(L, -1)), lua_pop(L, 1);
    if (field("minHeight")) n.layout.minSize.y = static_cast<float>(luaL_checknumber(L, -1)), lua_pop(L, 1);
    if (field("maxHeight")) n.layout.maxSize.y = static_cast<float>(luaL_checknumber(L, -1)), lua_pop(L, 1);
    if (field("padding")) n.layout.padding = toUiEdges(L, -1), lua_pop(L, 1);
    if (field("margin")) n.layout.margin = toUiEdges(L, -1), lua_pop(L, 1);
    if (field("gap")) n.layout.gap = static_cast<float>(luaL_checknumber(L, -1)), lua_pop(L, 1);
    if (field("wrap")) n.layout.wrap = lua_toboolean(L, -1) != 0, lua_pop(L, 1);
    if (field("direction")) {
        static const char* names[] = {"column", "row"};
        static const UiDirection values[] = {UiDirection::Column, UiDirection::Row};
        n.layout.direction = enumField(L, names, values, "direction");
        lua_pop(L, 1);
    }
    if (field("align")) {
        static const char* names[] = {"start", "center", "end", "stretch"};
        static const UiAlign values[] = {UiAlign::Start, UiAlign::Center, UiAlign::End, UiAlign::Stretch};
        n.layout.align = enumField(L, names, values, "align");
        lua_pop(L, 1);
    }
    if (field("justify")) {
        static const char* names[] = {"start", "center", "end", "spaceBetween", "spaceAround"};
        static const UiJustify values[] = {UiJustify::Start, UiJustify::Center, UiJustify::End, UiJustify::SpaceBetween,
                                           UiJustify::SpaceAround};
        n.layout.justify = enumField(L, names, values, "justify");
        lua_pop(L, 1);
    }
    if (field("anchor")) {
        vec2 a(0.0f);
        if (lua_isstring(L, -1)) {
            if (!parseAnchor(lua_tostring(L, -1), a)) luaL_error(L, "unknown anchor '%s'", lua_tostring(L, -1));
        } else {
            a = toVec2(L, -1);
        }
        lua_pop(L, 1);
        n.anchorTo(a);
    }
    if (field("offset")) n.layout.offset = toVec2(L, -1), lua_pop(L, 1);
    if (field("pivot")) n.layout.pivot = toVec2(L, -1), lua_pop(L, 1);
    if (field("visible")) n.setVisible(lua_toboolean(L, -1) != 0), lua_pop(L, 1);
    if (field("enabled")) n.setEnabled(lua_toboolean(L, -1) != 0), lua_pop(L, 1);
    if (field("modal")) n.setModal(lua_toboolean(L, -1) != 0), lua_pop(L, 1);
    if (field("blocksInput")) n.setBlocksInput(lua_toboolean(L, -1) != 0), lua_pop(L, 1);
    if (field("focusable")) n.setFocusable(lua_toboolean(L, -1) != 0), lua_pop(L, 1);
    if (field("tooltip")) n.setTooltip(luaL_checkstring(L, -1)), lua_pop(L, 1);
    if (field("fontSize")) {
        const float size = static_cast<float>(luaL_checknumber(L, -1));
        lua_pop(L, 1);
        if (auto* l = dynamic_cast<UiLabel*>(&n)) l->fontSize = size;
        else n.style.fontSize = size;
    }
    if (field("bold")) {
        const bool b = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        if (auto* l = dynamic_cast<UiLabel*>(&n)) l->bold = b;
        else n.style.bold = b;
    }
    if (field("textAlign")) {
        static const char* names[] = {"left", "center", "right"};
        static const TextAlign values[] = {TextAlign::Left, TextAlign::Center, TextAlign::Right};
        const TextAlign a = enumField(L, names, values, "text alignment");
        lua_pop(L, 1);
        if (auto* l = dynamic_cast<UiLabel*>(&n)) l->align = a;
    }
    if (field("color")) {
        const vec4 c = toColor(L, -1);
        lua_pop(L, 1);
        if (auto* l = dynamic_cast<UiLabel*>(&n)) l->color = c;
        else if (auto* p = dynamic_cast<UiProgressBar*>(&n)) p->fillColor = c;
        else n.style.normal.text = n.style.hover.text = n.style.pressed.text = n.style.focused.text = c;
    }
    if (field("background")) {
        const vec4 c = toColor(L, -1);
        lua_pop(L, 1);
        n.style.normal.background = c;
        if (!n.focusable()) n.style.hover.background = n.style.pressed.background = n.style.focused.background = c;
    }
    // Per-state backgrounds, border and shadow (the theme sets these; scripts couldn't).
    if (field("hoverBackground")) n.style.hover.background = n.style.focused.background = toColor(L, -1), lua_pop(L, 1);
    if (field("pressedBackground")) n.style.pressed.background = toColor(L, -1), lua_pop(L, 1);
    if (field("disabledBackground")) n.style.disabled.background = toColor(L, -1), lua_pop(L, 1);
    if (field("borderColor")) {
        const vec4 c = toColor(L, -1);
        lua_pop(L, 1);
        for (UiVisual* v : {&n.style.normal, &n.style.hover, &n.style.pressed, &n.style.focused, &n.style.disabled}) v->border = c;
    }
    if (field("borderWidth")) {
        const float w = static_cast<float>(luaL_checknumber(L, -1));
        lua_pop(L, 1);
        for (UiVisual* v : {&n.style.normal, &n.style.hover, &n.style.pressed, &n.style.focused, &n.style.disabled})
            v->borderWidth = w;
    }
    if (field("shadow")) { // false = none, or a colour
        if (lua_isboolean(L, -1)) {
            if (!lua_toboolean(L, -1)) n.style.shadowColor = vec4(0.0f);
        } else {
            n.style.shadowColor = toColor(L, -1);
        }
        lua_pop(L, 1);
    }
    if (field("radius")) n.style.radius = static_cast<float>(luaL_checknumber(L, -1)), lua_pop(L, 1);
    if (auto* s = dynamic_cast<UiSlider*>(&n)) {
        if (field("min")) s->min = static_cast<float>(luaL_checknumber(L, -1)), lua_pop(L, 1);
        if (field("max")) s->max = static_cast<float>(luaL_checknumber(L, -1)), lua_pop(L, 1);
        if (field("step")) s->step = static_cast<float>(luaL_checknumber(L, -1)), lua_pop(L, 1);
        if (field("showValue")) s->showValue = lua_toboolean(L, -1) != 0, lua_pop(L, 1);
    }
    if (auto* d = dynamic_cast<UiDropdown*>(&n)) {
        if (field("options")) {
            luaL_checktype(L, -1, LUA_TTABLE);
            d->options.clear();
            const int count = lua_objlen(L, -1);
            for (int i = 1; i <= count; ++i) {
                lua_rawgeti(L, -1, i);
                d->options.emplace_back(luaL_checkstring(L, -1));
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
    }
    if (auto* t = dynamic_cast<UiTextInput*>(&n)) {
        if (field("placeholder")) t->placeholder = luaL_checkstring(L, -1), lua_pop(L, 1);
        if (field("maxLength")) t->maxLength = static_cast<size_t>(std::max(0.0, luaL_checknumber(L, -1))), lua_pop(L, 1);
    }
    if (auto* p = dynamic_cast<UiProgressBar*>(&n)) {
        if (field("showText")) p->showText = lua_toboolean(L, -1) != 0, lua_pop(L, 1);
    }
    // Images: `image` is the picture of a ui.image, and on any other node a 9-slice
    // background (tinted by `background`; `slice` = border in texture pixels).
    if (field("image")) {
        const std::string path = luaL_checkstring(L, -1);
        lua_pop(L, 1);
        if (!path.empty() && !safeAssetPath(path)) luaL_error(L, "ui: image '%s' is not a path inside the assets folder", path.c_str());
        const ui::TextureLoader& load = ui::defaultTextureLoader();
        TextureRef tex = path.empty() || !load ? nullptr : load(path);
        if (auto* im = dynamic_cast<UiImage*>(&n)) {
            im->path = path;
            im->texture = std::move(tex);
        } else {
            n.style.image = std::move(tex);
        }
    }
    if (field("slice")) {
        const UiEdges e = toUiEdges(L, -1);
        lua_pop(L, 1);
        n.style.imageSlice = vec4(e.left, e.top, e.right, e.bottom);
    }
    if (field("sliceScale")) n.style.imageScale = static_cast<float>(luaL_checknumber(L, -1)), lua_pop(L, 1);
    if (auto* im = dynamic_cast<UiImage*>(&n)) {
        if (field("tint")) im->tint = toColor(L, -1), lua_pop(L, 1);
        if (field("preserveAspect")) im->preserveAspect = lua_toboolean(L, -1) != 0, lua_pop(L, 1);
        if (field("nineSlice")) im->nineSlice = lua_toboolean(L, -1) != 0, lua_pop(L, 1);
    }
    if (field("value")) n.setValue(static_cast<float>(luaL_checknumber(L, -1))), lua_pop(L, 1);
    if (field("onClick")) {
        luaL_checktype(L, -1, LUA_TFUNCTION);
        auto cb = refFunction(L, -1);
        lua_pop(L, 1);
        n.onClick([cb] { cb->call(0, 0, [] {}); });
    }
    if (field("onChange")) {
        luaL_checktype(L, -1, LUA_TFUNCTION);
        auto cb = refFunction(L, -1);
        lua_pop(L, 1);
        n.onChange([cb](float v) { cb->call(1, 0, [&] { lua_pushnumber(cb->L, v); }); });
    }
    if (field("onSubmit")) {
        luaL_checktype(L, -1, LUA_TFUNCTION);
        auto cb = refFunction(L, -1);
        lua_pop(L, 1);
        n.onSubmit([cb](const std::string& t) { cb->call(1, 0, [&] { lua_pushlstring(cb->L, t.data(), t.size()); }); });
    }
    if (field("onBack")) {
        luaL_checktype(L, -1, LUA_TFUNCTION);
        auto cb = refFunction(L, -1);
        lua_pop(L, 1);
        n.onBack([cb] {
            if (!cb->call(0, 1, [] {})) return false;
            const bool handled = lua_isnil(cb->L, -1) || lua_toboolean(cb->L, -1); // nil counts as handled
            lua_pop(cb->L, 1);
            return handled;
        });
    }
    if (field("children")) {
        luaL_checktype(L, -1, LUA_TTABLE);
        const int count = lua_objlen(L, -1);
        for (int i = 1; i <= count; ++i) {
            lua_rawgeti(L, -1, i);
            n.adopt(checkUiNode(L, -1));
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    (void)ui;
}

// ui.<widget>{props}: creates the widget on the root (children = {...} moves nodes into it).
template <typename T> int l_uiCreate(lua_State* L) {
    UiContext& ui = checkUi(L);
    T& node = ui.root().add<T>();
    if (!lua_isnoneornil(L, 1)) {
        if (lua_isstring(L, 1)) {
            node.setText(lua_tostring(L, 1));
        } else {
            luaL_checktype(L, 1, LUA_TTABLE);
            applyUiProps(L, 1, node);
        }
    }
    pushUiNode(L, &node);
    return 1;
}

int l_uiRoot(lua_State* L) {
    pushUiNode(L, &checkUi(L).root());
    return 1;
}

// ui.load("ui/pause_menu.ui.json") builds a UI document (ui/UiDocument.h) on the root
// and returns its root node (nil, with the error logged, if it can't be loaded).
int l_uiLoad(lua_State* L) {
    UiContext& ui = checkUi(L);
    pushUiNode(L, ui::loadDocumentFile(luaL_checkstring(L, 1), ui.root()));
    return 1;
}

int l_uiFind(lua_State* L) {
    pushUiNode(L, checkUi(L).find(luaL_checkstring(L, 1)));
    return 1;
}

int l_uiFocus(lua_State* L) {
    UiContext& ui = checkUi(L);
    ui.setFocus(lua_isnoneornil(L, 1) ? nullptr : &checkUiNode(L, 1));
    return 0;
}

int l_uiFocused(lua_State* L) {
    pushUiNode(L, checkUi(L).focused());
    return 1;
}

UiTransition optTransition(lua_State* L, int idx, UiTransition fallback) {
    if (lua_isnoneornil(L, idx)) return fallback;
    static const char* names[] = {"none", "fade", "slideUp", "slideDown", "slideLeft", "slideRight", "scale"};
    static const UiTransition values[] = {UiTransition::None,      UiTransition::Fade,       UiTransition::SlideUp,
                                          UiTransition::SlideDown, UiTransition::SlideLeft,  UiTransition::SlideRight,
                                          UiTransition::Scale};
    lua_pushvalue(L, idx);
    const UiTransition t = enumField(L, names, values, "transition");
    lua_pop(L, 1);
    return t;
}

int l_uiNodeShow(lua_State* L) {
    UiNode& n = checkUiNode(L, 1);
    n.show(optTransition(L, 2, UiTransition::Fade), static_cast<float>(luaL_optnumber(L, 3, 0.2)));
    return 0;
}

int l_uiNodeHide(lua_State* L) {
    UiNode& n = checkUiNode(L, 1);
    n.hide(optTransition(L, 2, UiTransition::Fade), static_cast<float>(luaL_optnumber(L, 3, 0.15)));
    return 0;
}

int l_uiNodeSetText(lua_State* L) {
    checkUiNode(L, 1).setText(luaL_checkstring(L, 2));
    return 0;
}

int l_uiNodeText(lua_State* L) {
    const std::string& t = checkUiNode(L, 1).text();
    lua_pushlstring(L, t.data(), t.size());
    return 1;
}

int l_uiNodeSetValue(lua_State* L) {
    checkUiNode(L, 1).setValue(static_cast<float>(luaL_checknumber(L, 2)));
    return 0;
}

int l_uiNodeValue(lua_State* L) {
    lua_pushnumber(L, checkUiNode(L, 1).value());
    return 1;
}

int l_uiNodeSetVisible(lua_State* L) {
    checkUiNode(L, 1).setVisible(lua_toboolean(L, 2) != 0);
    return 0;
}

int l_uiNodeVisible(lua_State* L) {
    lua_pushboolean(L, checkUiNode(L, 1).shown());
    return 1;
}

int l_uiNodeSetEnabled(lua_State* L) {
    checkUiNode(L, 1).setEnabled(lua_toboolean(L, 2) != 0);
    return 0;
}

int l_uiNodeSet(lua_State* L) {
    UiNode& n = checkUiNode(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    applyUiProps(L, 2, n);
    return 0;
}

int l_uiNodeAdd(lua_State* L) {
    UiNode& n = checkUiNode(L, 1);
    UiNode& child = checkUiNode(L, 2);
    n.adopt(child);
    lua_pushvalue(L, 2);
    return 1;
}

// node:index() / node:setIndex(i): position among its siblings, from 1 (drawn and laid out
// in this order), e.g. to sort a list without rebuilding it.
int l_uiNodeIndex(lua_State* L) {
    lua_pushinteger(L, static_cast<int>(checkUiNode(L, 1).indexInParent()) + 1);
    return 1;
}

int l_uiNodeSetIndex(lua_State* L) {
    UiNode& n = checkUiNode(L, 1);
    n.setIndexInParent(static_cast<size_t>(std::max(1, luaL_checkinteger(L, 2)) - 1));
    return 0;
}

int l_uiNodeFind(lua_State* L) {
    pushUiNode(L, checkUiNode(L, 1).find(luaL_checkstring(L, 2)));
    return 1;
}

int l_uiNodeRemove(lua_State* L) {
    UiNode& n = checkUiNode(L, 1);
    if (&n != &checkUi(L).root()) n.remove();
    return 0;
}

int l_uiNodeClear(lua_State* L) {
    checkUiNode(L, 1).clearChildren();
    return 0;
}

int l_uiNodeClick(lua_State* L) {
    checkUiNode(L, 1).click();
    return 0;
}

int l_uiNodeFocus(lua_State* L) {
    UiNode& n = checkUiNode(L, 1);
    checkUi(L).setFocus(&n);
    return 0;
}

int l_uiNodeId(lua_State* L) {
    const std::string& id = checkUiNode(L, 1).id();
    lua_pushlstring(L, id.data(), id.size());
    return 1;
}

int l_uiNodeType(lua_State* L) {
    lua_pushstring(L, checkUiNode(L, 1).typeName());
    return 1;
}

int l_uiNodeToString(lua_State* L) {
    const UiContext* ui = state(L).ui;
    const UiNode* n = ui ? ui->byHandle(uiHandleAt(L, 1)) : nullptr;
    if (n) lua_pushfstring(L, "UiNode(%s '%s')", n->typeName(), n->id().c_str());
    else lua_pushstring(L, "UiNode(removed)");
    return 1;
}

int l_uiNodeEq(lua_State* L) {
    lua_pushboolean(L, uiHandleAt(L, 1) == uiHandleAt(L, 2));
    return 1;
}

void openUiLibrary(lua_State* L) {
    static const luaL_Reg kUiNode[] = {{"show", l_uiNodeShow},       {"hide", l_uiNodeHide},
                                       {"setText", l_uiNodeSetText}, {"text", l_uiNodeText},
                                       {"setValue", l_uiNodeSetValue}, {"value", l_uiNodeValue},
                                       {"setVisible", l_uiNodeSetVisible}, {"visible", l_uiNodeVisible},
                                       {"setEnabled", l_uiNodeSetEnabled}, {"set", l_uiNodeSet},
                                       {"add", l_uiNodeAdd},         {"find", l_uiNodeFind},
                                       {"remove", l_uiNodeRemove},   {"clear", l_uiNodeClear},
                                       {"click", l_uiNodeClick},     {"focus", l_uiNodeFocus},
                                       {"id", l_uiNodeId},           {"type", l_uiNodeType},
                                       {"index", l_uiNodeIndex},     {"setIndex", l_uiNodeSetIndex},
                                       {nullptr, nullptr}};
    lua_createtable(L, 0, 5);
    lua_newtable(L);
    luaL_register(L, nullptr, kUiNode);
    lua_setreadonly(L, -1, true);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_uiNodeToString, "tostring");
    lua_setfield(L, -2, "__tostring");
    lua_pushcfunction(L, l_uiNodeEq, "eq");
    lua_setfield(L, -2, "__eq");
    lua_pushstring(L, "UiNode");
    lua_setfield(L, -2, "__type");
    lua_pushstring(L, "locked");
    lua_setfield(L, -2, "__metatable");
    lua_setreadonly(L, -1, true);
    lua_setuserdatametatable(L, kUiTag); // pops it

    static const luaL_Reg kUi[] = {{"node", l_uiCreate<UiNode>},
                                   {"panel", l_uiCreate<UiPanel>},
                                   {"label", l_uiCreate<UiLabel>},
                                   {"image", l_uiCreate<UiImage>},
                                   {"button", l_uiCreate<UiButton>},
                                   {"toggle", l_uiCreate<UiToggle>},
                                   {"slider", l_uiCreate<UiSlider>},
                                   {"progress", l_uiCreate<UiProgressBar>},
                                   {"scroll", l_uiCreate<UiScrollView>},
                                   {"input", l_uiCreate<UiTextInput>},
                                   {"dropdown", l_uiCreate<UiDropdown>},
                                   {"root", l_uiRoot},
                                   {"load", l_uiLoad},
                                   {"find", l_uiFind},
                                   {"focus", l_uiFocus},
                                   {"focused", l_uiFocused},
                                   {nullptr, nullptr}};
    luaL_register(L, "ui", kUi);
    lua_pop(L, 1);
}
