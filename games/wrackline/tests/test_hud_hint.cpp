// Words with keys among them, as the hints of a raid have them.
#include "HudHint.h"
#include <doctest/doctest.h>

using namespace wl;

TEST_CASE("hint: what stands in brackets is a key") {
    using W = KeyedWord;
    CHECK(keyedWords("Hold [Ctrl] to crouch.") == std::vector<W>{{"Hold"}, {"Ctrl", true}, {"to"}, {"crouch."}});
    CHECK(keyedWords("[W] [A]  now") == std::vector<W>{{"W", true}, {"A", true}, {"now"}});
    CHECK(keyedWords("Press [Left mouse].") == std::vector<W>{{"Press"}, {"Left mouse", true}, {".", false, true}});
    CHECK(keyedWords("([E]) out") == std::vector<W>{{"("}, {"E", true, true}, {")", false, true}, {"out"}});
}

TEST_CASE("hint: brackets that hold nothing or never close are only letters") {
    CHECK(keyedWords("").empty());
    CHECK(keyedWords("   ").empty());
    CHECK(keyedWords("a [] b") == std::vector<KeyedWord>{{"a"}, {"[]"}, {"b"}});
    CHECK(keyedWords("a [b") == std::vector<KeyedWord>{{"a"}, {"[b"}});
}
