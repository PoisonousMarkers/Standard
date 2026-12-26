#pragma once
// Exit timing is visual only. The raid still decides whether the runner got out.
#include "Raid.h"

namespace wl {
struct PlayerPose;

struct ExitMotion {
    static constexpr float duration = 3.0f, approach = 4.0f; // PLACEHOLDER seconds
    // Local distances to the contact surfaces in the exit models, in metres.
    static constexpr float railHalf = 0.48f, railHeight = 1.89f, shutterLift = 4.01f;
    static constexpr float boatDelay = 1.16f, skipDelay = 0.98f; // PLACEHOLDER seconds
    static float departureDelay(ExitKind kind) { return kind == ExitKind::Boat ? boatDelay : skipDelay; }
    float stroke() const { return 0.025f * press(); }
    int index = -1;
    float call = -1.0f, left = -1.0f; // seconds since using the control and since boarding
    vec3 start{0.0f};
    bool film = false;
    float until = 0.0f; // arrival in the staged shot

    bool leaving() const { return left >= 0.0f; }
    bool reaching() const { return call >= 0.0f && call < 0.85f; }
    float grille() const;
    float hoistHeight() const;
    float hoistPress() const;
    void breachPose(const ExitPlace& e, PlayerPose& p) const;
    void breachView(const ExitPlace& e, vec3& eye, vec3& look) const;
    void hoistPose(const ExitPlace& e, PlayerPose& p) const;
    void hoistView(const ExitPlace& e, vec3& eye, vec3& look) const;
    float lid() const;
    float gate() const;
    float press() const;
    float skipButton() const;
    quat lidTurn() const;
    quat lockTurn() const;
    vec3 lockCentre() const;
    static constexpr vec3 hinge{0.0f, 0.124f, 0.75f};
    vec3 gateButton(const ExitPlace& e) const;
    vec3 bellGrip(const ExitPlace& e, float water) const;
    void pose(const ExitPlace& e, float water, PlayerPose& p) const;
    void view(const ExitPlace& e, float water, vec3& eye, vec3& look) const;
};

// Negative arrival time means it is already there. A departure starts after the runner gets aboard.
vec3 ridePosition(const ExitPlace& e, float water, float until, float leaving);
ExitMotion exitFilm(const ExitPlace& e, int index, float water, float seconds);
} // namespace wl
