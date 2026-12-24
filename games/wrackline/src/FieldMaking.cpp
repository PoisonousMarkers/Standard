#include "FieldMaking.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace wl {

// A mistake in the file is no reason not to play: an entry that can't be read is left out, with a line in the log.
void LootData::parseField(const std::string& text) {
    field = {};
    try {
        const Json j = Json::parse(text, nullptr, true, true); // comments allowed
        const float seconds = j.value("seconds", field.seconds), strays = j.value("strays", field.strays);
        if (seconds > 0.0f && seconds < 600.0f) field.seconds = seconds;
        if (strays > 0.0f && strays < 100.0f) field.strays = strays;
        for (const Json& one : j.at("makes")) {
            try {
                FieldRecipe r;
                r.item = one.at("item").get<std::string>();
                r.count = one.value("count", 1);
                for (const auto& [id, n] : one.at("from").items()) r.from.push_back({id, n.get<int>()});
                const auto known = [&](const std::string& id) { return find(id) != nullptr; };
                const bool fine = known(r.item) && r.count > 0 && !r.from.empty() && std::all_of(r.from.begin(), r.from.end(), [&](const auto& f) { return known(f.item) && f.count > 0; });
                if (!fine) throw std::runtime_error("an item that does not exist, or a count below 1");
                field.recipes.push_back(std::move(r));
            } catch (const std::exception& e) {
                SD_WARN("field.json: {} is left out: {}", one.dump(), e.what());
            }
        }
    } catch (const std::exception& e) {
        SD_WARN("field.json can't be read, so nothing can be made in a raid: {}", e.what());
    }
}

const FieldRecipe* FieldMaking::find(const std::string& item) const {
    for (const FieldRecipe& r : recipes())
        if (r.item == item) return &r;
    return nullptr;
}

bool FieldMaking::has(const FieldRecipe& r) const {
    return std::all_of(r.from.begin(), r.from.end(), [&](const FieldRecipe::Need& n) { return m_pack->count(n.item) >= n.count; });
}

const std::string& FieldMaking::item() const {
    static const std::string none;
    return active() ? recipes()[static_cast<size_t>(m_recipe)].item : none;
}

float FieldMaking::share() const { return active() ? math::saturate(m_time / std::max(m_data->field.seconds, 0.01f)) : 0.0f; }

namespace {
// The pack as it would be afterwards. False: something is missing, or there is no room for what is made.
bool make(const LootData& data, const FieldRecipe& r, Pack& pack, std::string* why) {
    Stack made{r.item, r.count};
    bool free = false, own = true;
    for (const FieldRecipe::Need& n : r.from) {
        int left = n.count;
        for (Store* s : {&pack.bag, &pack.pouch, &pack.kit})
            for (Stack& at : s->slots) {
                if (left <= 0 || at.item != n.item) continue;
                const Stack used = at.split(left);
                left -= used.count;
                free |= used.free > 0;
                own &= used.own == used.count;
            }
        if (left > 0) {
            const ItemDef* d = data.find(n.item);
            if (why) *why = "Needs " + std::to_string(left) + " more: " + (d ? d->name : n.item);
            return false;
        }
    }
    // Made of the free kit's things it is the free kit's; of yours alone it is yours.
    if (free) made.free = made.count;
    else if (own) made.own = made.count;
    // Onto more of the same first, wherever that is, then into the bag, and last into a quick slot.
    for (Store* s : {&pack.kit, &pack.bag, &pack.pouch})
        for (size_t i = 0; i < s->slots.size() && !made.empty(); ++i) {
            if (s->slots[i].item != made.item) continue;
            Store one;
            one.slots = {std::exchange(made, {})};
            move(data, one, 0, *s, static_cast<int>(i), one.slots[0].count);
            made = std::move(one.slots[0]);
        }
    for (Store* s : {&pack.bag, &pack.pouch, &pack.kit})
        if (!made.empty()) s->add(data, made);
    if (!made.empty() && why) *why = "No room in the pack for it";
    return made.empty();
}
} // namespace

bool FieldMaking::can(const std::string& item, std::string* why) const {
    const FieldRecipe* r = find(item);
    if (!r) {
        if (why) *why = "That can't be made out here";
        return false;
    }
    Pack after = *m_pack;
    return make(*m_data, *r, after, why);
}

bool FieldMaking::start(const std::string& item, const vec3& at, std::string* why) {
    if (active()) {
        if (why) *why = "Your hands are busy";
        return false;
    }
    if (!can(item, why)) return false;
    m_recipe = static_cast<int>(find(item) - recipes().data());
    m_time = 0.0f;
    m_from = at;
    events.push_back({FieldEvent::Started, item});
    return true;
}

void FieldMaking::stop() {
    if (!active()) return;
    events.push_back({FieldEvent::Stopped, item()});
    notice = "Stopped: nothing is used up";
    m_recipe = -1;
    m_time = 0.0f;
}

void FieldMaking::step(const Now& now, float dt) {
    if (!active()) return;
    const vec3 off = now.at - m_from;
    if (now.hit || !now.steady || !now.looks || glm::length(off) > m_data->field.strays || static_cast<size_t>(m_recipe) >= recipes().size()) return stop();
    m_time += dt;
    if (m_time >= m_data->field.seconds - 1.0e-4f) finish();
}

void FieldMaking::finish() {
    const FieldRecipe r = recipes()[static_cast<size_t>(m_recipe)];
    Pack after = *m_pack; // things may have been moved, dropped or used since it began
    std::string why;
    const ItemDef* d = m_data->find(r.item);
    m_recipe = -1;
    m_time = 0.0f;
    if (!make(*m_data, r, after, &why)) {
        notice = why;
        events.push_back({FieldEvent::Stopped, r.item});
        return;
    }
    *m_pack = std::move(after);
    notice = "Made: " + (d ? d->name : r.item) + (r.count > 1 ? " x" + std::to_string(r.count) : std::string());
    events.push_back({FieldEvent::Made, r.item});
}

} // namespace wl
