// The Luau `big` type (math/BigNum.h) and the `fmt` library. Included by ScriptEngine.cpp
// inside its anonymous namespace.
//
// big values are tagged userdata (kBigTag) sharing one metatable: arithmetic with a big
// or a number on either side, comparisons between two bigs (Luau never calls __lt / __eq
// for a big and a number: use big.lt / big.eq for those), methods through __index.

constexpr int kBigTag = 1; // userdata tag (separate from light userdata tags)

BigNum* toBig(lua_State* L, int idx) { return static_cast<BigNum*>(lua_touserdatatagged(L, idx, kBigTag)); }

void pushBig(lua_State* L, const BigNum& v) {
    void* p = lua_newuserdatataggedwithmetatable(L, sizeof(BigNum), kBigTag);
    new (p) BigNum(v);
}

// A big from a big, number, numeric string ("1.5e400") or a saved {m = .., e = ..} table.
bool tryBig(lua_State* L, int idx, BigNum& out) {
    if (const BigNum* b = toBig(L, idx)) {
        out = *b;
        return true;
    }
    switch (lua_type(L, idx)) {
    case LUA_TNUMBER: {
        const double v = lua_tonumber(L, idx);
        if (std::isnan(v)) return false; // checkBig raises: a NaN is not a quantity
        out = BigNum(v);
        return true;
    }
    case LUA_TSTRING: {
        size_t len = 0;
        const char* s = lua_tolstring(L, idx, &len);
        if (auto parsed = BigNum::parse(std::string_view(s, len))) {
            out = *parsed;
            return true;
        }
        return false;
    }
    case LUA_TTABLE: {
        lua_rawgetfield(L, idx, "m");
        lua_rawgetfield(L, idx, "e");
        const bool ok = lua_type(L, -2) == LUA_TNUMBER && lua_type(L, -1) == LUA_TNUMBER &&
                        !std::isnan(lua_tonumber(L, -2)) && !std::isnan(lua_tonumber(L, -1));
        if (ok) out = BigNum::fromParts(lua_tonumber(L, -2), lua_tonumber(L, -1));
        lua_pop(L, 2);
        return ok;
    }
    default: return false;
    }
}

BigNum checkBig(lua_State* L, int idx) {
    BigNum v;
    if (tryBig(L, idx, v)) return v;
    if (lua_type(L, idx) == LUA_TSTRING) luaL_error(L, "big: can't read '%s' as a number", lua_tostring(L, idx));
    if (lua_type(L, idx) == LUA_TNUMBER) luaL_error(L, "big: argument %d is NaN (0/0 or similar)", idx);
    luaL_error(L, "big: expected a number, numeric string or big (argument %d is a %s)", idx, luaL_typename(L, idx));
    return v;
}

// A plain number from a number or a big (huge bigs become math.huge).
double checkBigNumber(lua_State* L, int idx) {
    if (lua_type(L, idx) == LUA_TNUMBER) return lua_tonumber(L, idx);
    return checkBig(L, idx).toDouble();
}

int l_bigCall(lua_State* L) { // big(x): argument 1 is the library table
    pushBig(L, checkBig(L, 2));
    return 1;
}

int l_bigNew(lua_State* L) {
    const double m = luaL_checknumber(L, 1), e = luaL_optnumber(L, 2, 0.0);
    if (std::isnan(m) || std::isnan(e)) luaL_error(L, "big.new: NaN mantissa or exponent");
    pushBig(L, BigNum::fromParts(m, e));
    return 1;
}

int l_bigIsBig(lua_State* L) {
    lua_pushboolean(L, toBig(L, 1) != nullptr);
    return 1;
}

// The undefined cases BigNum answers with 0 are errors in Luau.
int l_bigAdd(lua_State* L) {
    const BigNum a = checkBig(L, 1), b = checkBig(L, 2);
    if (a.isInfinite() && b.isInfinite() && a.sign() != b.sign()) luaL_error(L, "big: inf - inf is undefined");
    pushBig(L, a + b);
    return 1;
}
int l_bigSub(lua_State* L) {
    const BigNum a = checkBig(L, 1), b = checkBig(L, 2);
    if (a.isInfinite() && b.isInfinite() && a.sign() == b.sign()) luaL_error(L, "big: inf - inf is undefined");
    pushBig(L, a - b);
    return 1;
}
int l_bigMul(lua_State* L) {
    const BigNum a = checkBig(L, 1), b = checkBig(L, 2);
    if ((a.isInfinite() && b.isZero()) || (a.isZero() && b.isInfinite())) luaL_error(L, "big: inf * 0 is undefined");
    pushBig(L, a * b);
    return 1;
}
BigNum checkedDiv(lua_State* L) {
    const BigNum a = checkBig(L, 1), b = checkBig(L, 2);
    if (b.isZero()) luaL_error(L, "big: division by zero");
    if (a.isInfinite() && b.isInfinite()) luaL_error(L, "big: inf / inf is undefined");
    return a / b;
}
int l_bigDiv(lua_State* L) {
    pushBig(L, checkedDiv(L));
    return 1;
}
int l_bigIdiv(lua_State* L) {
    pushBig(L, checkedDiv(L).floor());
    return 1;
}
int l_bigPow(lua_State* L) {
    const BigNum a = checkBig(L, 1);
    const double p = checkBigNumber(L, 2);
    if (std::isnan(p)) luaL_error(L, "big: the power is NaN");
    if (!BigNum::powDefined(a, p)) luaL_error(L, "big: a negative number to a fractional power");
    if (a.isNegative() && std::isinf(p)) luaL_error(L, "big: a negative number to an infinite power");
    if (a.isZero() && p < 0.0) luaL_error(L, "big: zero to a negative power");
    pushBig(L, a.pow(p));
    return 1;
}
int l_bigUnm(lua_State* L) {
    pushBig(L, -checkBig(L, 1));
    return 1;
}
int l_bigEq(lua_State* L) {
    lua_pushboolean(L, BigNum::compare(checkBig(L, 1), checkBig(L, 2)) == 0);
    return 1;
}
int l_bigLt(lua_State* L) {
    lua_pushboolean(L, BigNum::compare(checkBig(L, 1), checkBig(L, 2)) < 0);
    return 1;
}
int l_bigLe(lua_State* L) {
    lua_pushboolean(L, BigNum::compare(checkBig(L, 1), checkBig(L, 2)) <= 0);
    return 1;
}
int l_bigGt(lua_State* L) {
    lua_pushboolean(L, BigNum::compare(checkBig(L, 1), checkBig(L, 2)) > 0);
    return 1;
}
int l_bigGe(lua_State* L) {
    lua_pushboolean(L, BigNum::compare(checkBig(L, 1), checkBig(L, 2)) >= 0);
    return 1;
}
int l_bigMax(lua_State* L) {
    const BigNum a = checkBig(L, 1), b = checkBig(L, 2);
    pushBig(L, BigNum::compare(a, b) >= 0 ? a : b);
    return 1;
}
int l_bigMin(lua_State* L) {
    const BigNum a = checkBig(L, 1), b = checkBig(L, 2);
    pushBig(L, BigNum::compare(a, b) <= 0 ? a : b);
    return 1;
}
int l_bigLog10(lua_State* L) {
    lua_pushnumber(L, checkBig(L, 1).log10());
    return 1;
}
int l_bigFloor(lua_State* L) {
    pushBig(L, checkBig(L, 1).floor());
    return 1;
}
int l_bigCeil(lua_State* L) {
    pushBig(L, checkBig(L, 1).ceil());
    return 1;
}
int l_bigAbs(lua_State* L) {
    pushBig(L, checkBig(L, 1).abs());
    return 1;
}
int l_bigToNumber(lua_State* L) {
    lua_pushnumber(L, checkBig(L, 1).toDouble());
    return 1;
}
int l_bigToString(lua_State* L) {
    const std::string s = checkBig(L, 1).toString();
    lua_pushlstring(L, s.data(), s.size());
    return 1;
}
int l_bigMantissa(lua_State* L) {
    lua_pushnumber(L, checkBig(L, 1).mantissa());
    return 1;
}
int l_bigExponent(lua_State* L) {
    lua_pushnumber(L, checkBig(L, 1).exponent());
    return 1;
}
// "x" .. b and b .. "x": the shortest text of each side.
int l_bigConcat(lua_State* L) {
    std::string out;
    for (int i = 1; i <= 2; ++i) {
        if (const BigNum* b = toBig(L, i)) out += b->toString();
        else if (lua_isstring(L, i)) {
            size_t len = 0;
            const char* s = lua_tolstring(L, i, &len);
            out.append(s, len);
        } else luaL_error(L, "attempt to concatenate a big with a %s", luaL_typename(L, i));
    }
    lua_pushlstring(L, out.data(), out.size());
    return 1;
}

// big.sumGeometric(base, ratio, n): the price of n items when the first costs base and
// each next one ratio times more.
int l_bigSumGeometric(lua_State* L) {
    const BigNum base = checkBig(L, 1);
    const double ratio = checkBigNumber(L, 2);
    const double n = checkBigNumber(L, 3);
    if (!(ratio > 0.0)) luaL_error(L, "big.sumGeometric: ratio must be > 0");
    pushBig(L, BigNum::sumGeometric(base, ratio, n));
    return 1;
}

// big.maxAffordable(budget, base, ratio) -> number: how many of them budget buys.
int l_bigMaxAffordable(lua_State* L) {
    const BigNum budget = checkBig(L, 1);
    const BigNum base = checkBig(L, 2);
    const double ratio = checkBigNumber(L, 3);
    if (!(ratio > 0.0)) luaL_error(L, "big.maxAffordable: ratio must be > 0");
    if (base.sign() <= 0) luaL_error(L, "big.maxAffordable: base must be > 0");
    lua_pushnumber(L, BigNum::maxAffordable(budget, base, ratio));
    return 1;
}

void openBigLibrary(lua_State* L) {
    // Methods (b:log10()) and the library (big.log10(b)) share the functions.
    static const luaL_Reg kMethods[] = {
        {"log10", l_bigLog10},       {"floor", l_bigFloor},       {"ceil", l_bigCeil},
        {"abs", l_bigAbs},           {"tonumber", l_bigToNumber}, {"tostring", l_bigToString},
        {"mantissa", l_bigMantissa}, {"exponent", l_bigExponent}, {nullptr, nullptr},
    };
    lua_createtable(L, 0, 16);
    lua_newtable(L);
    luaL_register(L, nullptr, kMethods);
    lua_setreadonly(L, -1, true);
    lua_setfield(L, -2, "__index");
    static const luaL_Reg kMeta[] = {
        {"__add", l_bigAdd}, {"__sub", l_bigSub}, {"__mul", l_bigMul},   {"__div", l_bigDiv},
        {"__idiv", l_bigIdiv}, {"__pow", l_bigPow}, {"__unm", l_bigUnm}, {"__eq", l_bigEq},
        {"__lt", l_bigLt},   {"__le", l_bigLe},   {"__tostring", l_bigToString}, {"__concat", l_bigConcat},
        {nullptr, nullptr},
    };
    luaL_register(L, nullptr, kMeta);
    lua_pushstring(L, "big");
    lua_setfield(L, -2, "__type");
    lua_pushstring(L, "locked");
    lua_setfield(L, -2, "__metatable");
    lua_setreadonly(L, -1, true);
    lua_setuserdatametatable(L, kBigTag); // pops it

    static const luaL_Reg kLib[] = {
        {"new", l_bigNew},
        {"isbig", l_bigIsBig},
        {"pow", l_bigPow},
        {"log10", l_bigLog10},
        {"floor", l_bigFloor},
        {"ceil", l_bigCeil},
        {"abs", l_bigAbs},
        {"tonumber", l_bigToNumber},
        {"tostring", l_bigToString},
        {"eq", l_bigEq},
        {"lt", l_bigLt},
        {"le", l_bigLe},
        {"gt", l_bigGt},
        {"ge", l_bigGe},
        {"max", l_bigMax},
        {"min", l_bigMin},
        {"sumGeometric", l_bigSumGeometric},
        {"maxAffordable", l_bigMaxAffordable},
        {nullptr, nullptr},
    };
    luaL_register(L, "big", kLib);
    pushBig(L, BigNum());
    lua_setfield(L, -2, "zero");
    pushBig(L, BigNum(1.0));
    lua_setfield(L, -2, "one");
    lua_createtable(L, 0, 1); // big(x)
    lua_pushcfunction(L, l_bigCall, "big");
    lua_setfield(L, -2, "__call");
    lua_setreadonly(L, -1, true);
    lua_setmetatable(L, -2);
    lua_pop(L, 1);
}

// --- fmt --------------------------------------------------------------------------------

// fmt.number(x, notation = "short", digits = 2): x a number, big or numeric string.
int l_fmtNumber(lua_State* L) {
    const BigNum x = checkBig(L, 1);
    NumberNotation notation = NumberNotation::Short;
    if (!lua_isnoneornil(L, 2)) {
        const char* name = luaL_checkstring(L, 2);
        auto parsed = parseNotation(name);
        if (!parsed) luaL_error(L, "fmt.number: unknown notation '%s' (use \"short\", \"sci\" or \"eng\")", name);
        notation = *parsed;
    }
    const double d = luaL_optnumber(L, 3, 2.0);
    const int digits = d >= 0.0 ? static_cast<int>(std::min(d, 15.0)) : 0; // NaN too: 0

    const std::string s = formatNumber(x, notation, digits);
    lua_pushlstring(L, s.data(), s.size());
    return 1;
}

int l_fmtDuration(lua_State* L) {
    const std::string s = formatDuration(checkBigNumber(L, 1));
    lua_pushlstring(L, s.data(), s.size());
    return 1;
}

void openFmtLibrary(lua_State* L) {
    static const luaL_Reg kFmt[] = {{"number", l_fmtNumber}, {"duration", l_fmtDuration}, {nullptr, nullptr}};
    luaL_register(L, "fmt", kFmt);
    lua_pop(L, 1);
}
