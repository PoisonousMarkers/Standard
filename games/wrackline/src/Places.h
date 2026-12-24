#pragma once
// Where to fight from. Many places are tried and each gets points, as Killzone's soldiers did it: a clear shot at
// you, a low wall in front of its hull, a side of you where no other machine stands, the distance it likes, and no
// friend in the line of fire. The best one wins. Every machine can ask, with its own sizes.
#include "Crew.h"
#include <optional>
#include <random>

namespace wl {

struct PlaceAsk {
    vec3 at{0.0f};                       // where it stands
    vec3 you{0.0f};                      // your feet, as far as it knows
    float yourHeight = 1.8f;             // m
    float gun = 1.2f, hull = 0.6f;       // m over its ground: what it shoots with, and the middle of what it would rather hide
    float near = 12.0f, far = 25.0f;     // m from you
    float way = 9.0f;                    // m it likes to go for a new place
    float yaw = 0.0f;                    // where its hull points: it does not like turning on the spot
    float muchWay = 60.0f;               // m: never further
    bool hides = false;                  // out of your sight altogether instead of a shot at you
    int id = 0;
    std::span<const Mate> crew;
    std::function<std::optional<vec3>(const vec3&)> stands;  // the nearest place it may go to, or none
    std::function<bool(const vec3&, const vec3&)> clear;     // nothing in the way
};

struct Place {
    vec3 at{0.0f};
    bool sees = false;    // a clear shot from there
    bool covered = false; // and its hull behind something
    float score = -1.0e9f;
};

// None: nowhere to go. `tries`: how many places are looked at.
std::optional<Place> bestPlace(const PlaceAsk& ask, std::mt19937& rng, int tries = 24);
Place judge(const PlaceAsk& ask, const vec3& p); // the points of one place

} // namespace wl
