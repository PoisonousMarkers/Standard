// The hint director, tier 1 only for M1 (boards 05 and 08): three details that are below
// notice and always on. Made things never vary, so these play with no random pitch, level
// or take, mixed well under the ambience bed.
//
//   1. The songbird's 30-second phrase, from the same post, note for note, every time.
//   2. A hum in the trunk under your hand: lean in close and study a tree.
//   3. Bees on a single pitch while the blossom is out.
//
// Finding one (Inspect for 2 s) puts an unmarked sketch in the almanac.
#include "Orchard.h"
#include <cmath>

namespace ho {

namespace {
constexpr float kHintLevel = 0.11f; // about 19 dB under a full-scale bed
}

void OrchardScene::buildHints() {
    // The songbird: small, brown, and painted a little too evenly.
    m_bird = world().create(Transform{m_birdPost, glm::angleAxis(glm::radians(30.0f), math::kUp)}, "Songbird");
    if (Entity model = placeModel("songbird.glb", vec3(0.0f), 90.0f, 1.0f, "Songbird model"); model != kNullEntity) {
        world().setParent(model, m_bird, false); // the model faces +Z; the bird's frame faces +X
        return;
    }
    part(m_bird, m_sphere, {0, 0.02f, 0}, {0.16f, 0.12f, 0.11f}, 0x8a5a36, quat(1, 0, 0, 0), 0.7f);
    part(m_bird, m_sphere, {0.02f, 0.0f, 0}, {0.1f, 0.08f, 0.09f}, 0xd9b27a);              // breast
    part(m_bird, m_sphere, {0.07f, 0.09f, 0}, vec3(0.085f), 0x7a4e2e);                     // head
    part(m_bird, m_cube, {0.12f, 0.085f, 0}, {0.04f, 0.015f, 0.015f}, 0x3a2a1f);          // beak
    part(m_bird, m_cube, {-0.1f, 0.05f, 0}, {0.1f, 0.02f, 0.05f}, 0x6b4428,
         glm::angleAxis(glm::radians(35.0f), vec3(0, 0, 1)));                               // cocked tail
}

void OrchardScene::updateHints(float dt) {
    Audio& audio = app().audio();
    const Phase phase = m_cal.phase();
    const Season season = m_cal.season();
    const bool day = phase == Phase::Dawn || phase == Phase::Morning || phase == Phase::Afternoon;

    // 1. The songbird. One perch, one phrase, a perfect loop.
    const bool sing = m_playing && day && season != Season::Winter && !m_sleeping;
    if (sing && m_birdVoice == kNoVoice)
        m_birdVoice = audio.play3D(sound("hints/hint_birdsong_perch_loop"), m_birdPost,
                                   {.volume = 0.45f, .bus = Bus::Ambience, .loop = true, .priority = 200, .fadeIn = 2.0f,
                                    .minDistance = 3.0f, .maxDistance = 45.0f});
    if (!sing && m_birdVoice != kNoVoice) {
        audio.stop(m_birdVoice, 2.0f);
        m_birdVoice = kNoVoice;
    }
    // The bird's head turns on a fixed beat: every 1.5 s, exactly.
    if (m_bird != kNullEntity) {
        const float beat = std::fmod(m_cal.seconds, 1.5f) < 0.75f ? 1.0f : -1.0f;
        world().get<Transform>(m_bird).rotation = glm::angleAxis(glm::radians(30.0f + beat * 25.0f), math::kUp);
        world().get<Transform>(m_bird).position.y = m_birdPost.y;
    }

    // 2. The trunk hum: close enough to lay a hand on the bark, and studying it.
    int humTree = -1;
    if (m_inspecting && m_aimTree >= 0 && m_trees[static_cast<size_t>(m_aimTree)].interactive) {
        const TreeSlot& s = m_trees[static_cast<size_t>(m_aimTree)];
        if (glm::distance(vec2(camera.position.x, camera.position.z), vec2(s.base.x, s.base.z)) < 1.6f) humTree = m_aimTree;
    }
    const float humTarget = humTree >= 0 ? kHintLevel : 0.0f;
    m_humLevel += (humTarget - m_humLevel) * std::min(1.0f, dt * 1.5f);
    if (m_humLevel > 0.004f && m_humVoice == kNoVoice && humTree >= 0)
        m_humVoice = audio.play3D(sound("hints/hint_trunk_hum_loop"), m_trees[static_cast<size_t>(humTree)].base + vec3(0, 1.0f, 0),
                                  {.volume = 0.0f, .loop = true, .priority = 200, .minDistance = 0.5f, .maxDistance = 4.0f});
    if (m_humVoice != kNoVoice) {
        audio.setVoiceVolume(m_humVoice, m_humLevel);
        if (m_humLevel <= 0.004f && humTree < 0) {
            audio.stop(m_humVoice, 0.2f);
            m_humVoice = kNoVoice;
        }
    }

    // 3. Bees on one pitch while the blossom is out (spring days 3-7, daytime).
    const bool bloom = m_playing && !m_sleeping && season == Season::Spring && m_cal.dayOfSeason() >= 3 && m_cal.dayOfSeason() <= 7 &&
                       (phase == Phase::Morning || phase == Phase::Afternoon);
    if (bloom && m_beeVoices.empty()) {
        for (const vec3& k : m_skeps)
            m_beeVoices.push_back(audio.play3D(sound("hints/hint_bees_one_pitch_loop"), k + vec3(0, 0.8f, 0),
                                               {.volume = 0.35f, .bus = Bus::Ambience, .loop = true, .fadeIn = 3.0f, .maxDistance = 22.0f}));
        // And among the blossom on the nearest trees.
        for (size_t i = 0; i < m_trees.size() && m_beeVoices.size() < 6; ++i)
            if (m_trees[i].interactive && i % 3 == 0 && m_trees[i].tree.buds > 0)
                m_beeVoices.push_back(audio.play3D(sound("hints/hint_bees_one_pitch_loop"), m_trees[i].base + vec3(0, 2.2f, 0),
                                                   {.volume = 0.22f, .bus = Bus::Ambience, .loop = true, .fadeIn = 3.0f, .maxDistance = 14.0f}));
    }
    if (!bloom && !m_beeVoices.empty()) {
        for (VoiceId v : m_beeVoices) audio.stop(v, 3.0f);
        m_beeVoices.clear();
    }
}

} // namespace ho
