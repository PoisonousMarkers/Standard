#pragma once
// Making something out of the pack in the middle of a raid: a bandage, a decoy bell or a fog pot, from what they are
// made of at home, for more of it. No workshop and no money, but both hands for a few seconds in which the game goes
// on. What is used is taken at the very end, so that whatever stops it costs nothing. There is nothing here to
// save: a raid that is saved in the middle has all of its things, and you start again.
//
//   making.start("bandage", place, &why);
//   making.step(situation, place, dt); // each step; what came of it is in `events`
#include "Loot.h"

namespace wl {

struct FieldEvent {
    enum What { Started, Made, Stopped } what;
    std::string item;
};

class FieldMaking {
public:
    FieldMaking(const LootData& data, Pack& pack) : m_data(&data), m_pack(&pack) {}

    const std::vector<FieldRecipe>& recipes() const { return m_data->field.recipes; }
    bool has(const FieldRecipe& r) const; // everything it needs is in the pack
    // Whether it could be begun now. `why` is for the screen.
    bool can(const std::string& item, std::string* why = nullptr) const;
    bool start(const std::string& item, const vec3& at, std::string* why = nullptr);
    void stop(); // nothing is lost

    struct Now {              // how things stand in this step
        vec3 at{0.0f};        // your feet
        bool steady = true;   // on your feet, and the hands are not on anything else
        bool looks = true;    // the pack is open in front of you
        bool hit = false;     // something hurt you
    };
    void step(const Now& now, float dt);

    bool active() const { return m_recipe >= 0; }
    const std::string& item() const; // what is being made; empty: nothing
    float share() const;             // 0..1 of its time

    std::vector<FieldEvent> events; // since the last call; the caller empties them
    std::string notice;             // one line for the screen

private:
    const FieldRecipe* find(const std::string& item) const;
    void finish();

    const LootData* m_data;
    Pack* m_pack;
    int m_recipe = -1;
    float m_time = 0.0f;
    vec3 m_from{0.0f};
};

} // namespace wl
