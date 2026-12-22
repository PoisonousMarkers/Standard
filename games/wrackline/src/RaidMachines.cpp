#include "RaidMachines.h"
#include <algorithm>

namespace wl {

void StandInMachine::drive(const View& v, const vec3& to, float speed, float dt) {
    const vec2 way(to.x - m_position.x, to.z - m_position.z);
    const float far = glm::length(way);
    if (far < 0.05f) return;
    m_yaw = std::atan2(-way.x, -way.y);
    const vec2 move = way / far * std::min(speed * dt, far);
    vec3 next(m_position.x + move.x, 0.0f, m_position.z + move.y);
    next.y = v.ground(next);
    // Not into the water; out of it is always allowed.
    if (v.water - next.y > 0.4f && next.y <= m_position.y) return;
    m_position = next;
}

bool StandInMachine::sees(const View& v) const {
    const vec3 eye = m_position + vec3(0.0f, 1.2f, 0.0f), to = v.player->chest() - eye;
    const float far = glm::length(to);
    if (!v.player->alive || far > 25.0f || far < 0.01f || eye.y < v.water) return false; // nothing works under water
    if (m_doing != Doing::Fighting && glm::dot(to / far, yawForward(m_yaw)) < 0.4f) return false;
    return !v.physics->raycast(Ray{eye, to / far}, far - 0.3f, kLayerWorld);
}

void StandInMachine::step(View& v, float dt) {
    const RobotTuning& t = v.tuning->robots;
    const bool seen = sees(v);
    const float far = glm::length(v.player->feet - m_position);
    const float time = std::max(math::lerp(t.noticeNear, t.noticeFar, math::saturate(far / 25.0f)), 0.05f);
    m_notice = math::saturate(m_notice + (seen ? dt / time : -0.4f * dt));
    m_nextShot = std::max(m_nextShot - dt, 0.0f);

    if (m_doing != Doing::Fighting && m_position.y + 1.2f > v.water) {
        for (const Noise& n : *v.noises)
            if (glm::length(n.position - m_position) <= n.radius) {
                m_heard = n.position;
                m_doing = Doing::Listening;
                m_wait = 4.0f;
            }
        if (m_notice >= 1.0f) {
            m_doing = Doing::Fighting;
            m_nextShot = 0.8f;
            m_unseen = 0.0f;
        }
    }
    switch (m_doing) {
    case Doing::Round: {
        const vec3& to = m_round[static_cast<size_t>(m_leg)];
        if (glm::length(vec2(to.x - m_position.x, to.z - m_position.z)) < 0.3f || v.water - v.ground(to) > 0.3f) m_leg = (m_leg + 1) % static_cast<int>(m_round.size());
        else drive(v, to, t.droverPatrol, dt);
        break;
    }
    case Doing::Listening: {
        // As near as it needs to be to have a look.
        if (glm::length(vec2(m_heard.x - m_position.x, m_heard.z - m_position.z)) > 6.0f) drive(v, m_heard, t.droverFight, dt);
        m_wait -= dt;
        if (m_wait <= -12.0f) m_doing = Doing::Round;
        break;
    }
    case Doing::Fighting: {
        m_unseen = seen ? 0.0f : m_unseen + dt;
        if (!v.player->alive || m_unseen > 6.0f) {
            m_doing = Doing::Round;
            m_notice = 0.0f;
            break;
        }
        if (far > 12.0f) drive(v, v.player->feet, t.droverFight, dt);
        if (seen) m_yaw = std::atan2(-(v.player->feet.x - m_position.x), -(v.player->feet.z - m_position.z));
        if (seen && m_nextShot <= 0.0f) {
            m_nextShot = 1.0f;
            const float hits = math::lerp(0.8f, 0.2f, math::saturate(far / 25.0f));
            if (std::uniform_real_distribution<float>(0.0f, 1.0f)(*v.rng) < hits) v.hurt(2.0f * t.burstDamage, m_position + vec3(0.0f, 1.2f, 0.0f));
        }
        break;
    }
    }
}

Json StandInMachine::save() const {
    return {{"id", m_id},     {"position", toSave(m_position)}, {"heard", toSave(m_heard)}, {"yaw", m_yaw}, {"notice", m_notice},
            {"wait", m_wait}, {"nextShot", m_nextShot},         {"unseen", m_unseen},       {"leg", m_leg}, {"doing", static_cast<int>(m_doing)}};
}

bool StandInMachine::load(const Json& j) {
    StandInMachine n = *this;
    int id = 0, doing = 0;
    if (!j.is_object() || !fromSave(j, "id", id) || id != m_id || !fromSave(j, "position", n.m_position) || !fromSave(j, "heard", n.m_heard) || !fromSave(j, "yaw", n.m_yaw) ||
        !fromSave(j, "notice", n.m_notice) || !fromSave(j, "wait", n.m_wait) || !fromSave(j, "nextShot", n.m_nextShot) || !fromSave(j, "unseen", n.m_unseen) ||
        !fromSave(j, "leg", n.m_leg) || !fromSave(j, "doing", doing))
        return false;
    if (n.m_leg < 0 || n.m_leg >= static_cast<int>(m_round.size()) || doing < 0 || doing > static_cast<int>(Doing::Fighting)) return false;
    n.m_doing = static_cast<Doing>(doing);
    *this = std::move(n);
    return true;
}

// --- Real robots ------------------------------------------------------------------------------

Json saveRobot(const Robot& r) {
    Json parts = Json::array();
    for (const BodyPart& p : r.body().parts) parts.push_back({{"name", p.name}, {"health", p.health}, {"broken", p.broken}});
    return {{"kind", static_cast<int>(r.kind())}, {"position", toSave(r.position())}, {"yaw", r.yaw()},   {"mood", static_cast<int>(r.mood())},
            {"notice", r.notice()},               {"core", r.body().core},            {"dead", r.dead()}, {"parts", std::move(parts)}};
}

bool restoreRobot(RobotContext& ctx, const Json& j, const Zone& home, std::vector<vec3> route, std::unique_ptr<Robot>& out, bool& gone) {
    int kind = 0;
    vec3 at;
    float yaw = 0.0f;
    bool dead = false;
    if (!j.is_object() || !fromSave(j, "kind", kind) || kind < 0 || kind > static_cast<int>(RobotKind::Bulwark) || !fromSave(j, "position", at) || !fromSave(j, "yaw", yaw) || !fromSave(j, "dead", dead))
        return false;
    static int s_next = 100000; // out of the way of the ids Sim gives
    gone = dead;
    out = dead ? nullptr : std::make_unique<Robot>(ctx, s_next++, static_cast<RobotKind>(kind), at, yaw, home, std::move(route));
    return true;
}

} // namespace wl
