#pragma once
// The stand-in for a machine in a raid, from before the real ones could be saved (Robot::save).
#include "RaidParts.h"
#include "Robots.h"

namespace wl {

// A box that drives its round, looks where a noise came from, and shoots at you once it has
// noticed you. It keeps to dry ground. Not a robot of the game.
class StandInMachine {
public:
    enum class Doing { Round, Listening, Fighting };
    struct View {
        const PlayerView* player = nullptr;
        const std::vector<Noise>* noises = nullptr;
        const Tuning* tuning = nullptr; // of the difficulty
        PhysicsWorld* physics = nullptr;
        std::function<float(const vec3&)> ground;
        float water = -1.0e9f;
        std::mt19937* rng = nullptr;
        std::function<void(float damage, const vec3& from)> hurt;
    };
    StandInMachine(int id, std::vector<vec3> round) : m_id(id), m_round(std::move(round)), m_position(m_round.front()) {}
    void step(View& v, float dt);

    vec3 position() const { return m_position; }
    float yaw() const { return m_yaw; }
    Doing doing() const { return m_doing; }
    float notice() const { return m_notice; }

    Json save() const;
    bool load(const Json& j);

private:
    void drive(const View& v, const vec3& to, float speed, float dt);
    bool sees(const View& v) const;

    int m_id;
    std::vector<vec3> m_round;
    vec3 m_position{0.0f}, m_heard{0.0f};
    float m_yaw = 0.0f, m_notice = 0.0f, m_wait = 0.0f, m_nextShot = 0.0f, m_unseen = 0.0f;
    int m_leg = 0;
    Doing m_doing = Doing::Round;
};

} // namespace wl
