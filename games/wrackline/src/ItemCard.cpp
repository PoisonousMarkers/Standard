#include "ItemCard.h"
#include "Fittings.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {
constexpr size_t kStats = 9, kPlaces = 3;
const vec4 kLess = color::hex(0xc9605a, 1.0f);

// "Long barrel" for the Long barrel 2, rifles.
std::string plainName(const LootData& data, const Stack& s) {
    const ItemDef* d = data.find(s.item);
    if (!d) return s.item;
    return d->kind == ItemKind::Mod ? d->name.substr(0, d->name.find(',')) : fullName(data, s);
}
std::string gunsOf(const LootData& data, const ItemDef& part) {
    std::string all;
    for (size_t i = 0; i < part.guns.size(); ++i) {
        const auto* gun = data.find(part.guns[i]);
        all += (i == 0 ? "" : i + 1 == part.guns.size() ? " and " : ", ") + (gun ? gun->name.substr(0, gun->name.find(' ')) : part.guns[i]);
    }
    return all;
}
// The first `most` lines, and how many more there are.
std::string linesOf(const std::string& text, int most) {
    size_t at = 0;
    for (int n = 1; (at = text.find('\n', at)) != std::string::npos; ++at, ++n) {
        if (n < most) continue;
        const auto more = std::count(text.begin() + static_cast<std::ptrdiff_t>(at), text.end(), '\n');
        return more < 1 ? text : text.substr(0, at) + ", and " + std::to_string(more) + " more";
    }
    return text;
}
} // namespace

// A lit place with nothing in it but the thing.
struct ItemCard::Stage : UiNode {
    TextureRef picture, drawn, glow = art("glow.png"), mat = art("bench.png");
    vec4 colour{1.0f};
    float high = 1.0f;
    bool core = false;
    int count = 1;
    float dragged = 0.0f, pressedAt = 0.0f; // radians since it was asked
    Stage() { setBlocksInput(true); }
    const char* typeName() const override { return "stage"; }
    void pointerDown(UiContext&, vec2 pixel) override { pressedAt = pixel.x; }
    void pointerDrag(UiContext& ctx, vec2 pixel) override {
        dragged += (pressedAt - pixel.x) / std::max(ctx.scale(), 0.01f) * 0.012f;
        pressedAt = pixel.x;
    }
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
        UiNode::draw(ctx, list, p);
        const float s = p.scale;
        const UiRect in{p.rect.pos + vec2(4.0f * s), p.rect.size - vec2(8.0f * s)};
        list.pushClip(in.pos, in.size);
        if (mat) tiled(list, mat, in, s, {1.0f, 1.0f, 1.0f, 0.85f * p.opacity}, vec2(0.0f));
        if (glow) {
            const vec2 wide(in.size.x * 1.25f, in.size.y * 1.5f);
            list.image(glow.get(), in.center() - 0.5f * wide, wide, {0.86f, 0.92f, 0.96f, 0.30f * p.opacity});
            list.image(glow.get(), in.center() - 0.4f * wide, wide * 0.8f, {vec3(core ? kCore : colour), (core ? 0.5f : 0.22f) * p.opacity});
        }
        const float air = 12.0f * s;
        if (picture) {
            const float side = std::min(in.size.x - air, (in.size.y - air) / std::max(high, 0.1f));
            const vec2 at = in.center() - vec2(0.5f * side), foot(in.center().x, in.center().y + 0.5f * side * high);
            if (glow) { // the shadow on the mat
                const vec2 dark(side * 0.95f, std::min(0.34f * side, 0.6f * in.size.y));
                list.image(glow.get(), foot - vec2(0.5f * dark.x, 0.62f * dark.y), dark, {0.0f, 0.0f, 0.0f, 0.85f * p.opacity});
            }
            list.image(picture.get(), at, vec2(side), {1.0f, 1.0f, 1.0f, p.opacity});
        } else if (drawn || core) {
            const UiRect box{in.pos + vec2(air), in.size - vec2(2.0f * air)};
            if (drawn) drawThing(list, drawn, box, p.opacity, s);
            else drawCore(list, drawn, box, p.opacity);
        }
        list.popClip();
    }
};

struct ItemCard::Fill : UiNode {
    int count = 0, most = 0;
    const char* typeName() const override { return "fill"; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
        // As many slots as they take, side by side, the last one as full as it is.
        if (most <= 0) return;
        const int slots = std::clamp((count + most - 1) / most, 1, 6);
        const float gap = 5.0f * p.scale, each = std::min((p.rect.size.x - gap * static_cast<float>(slots - 1)) / static_cast<float>(slots), 130.0f * p.scale);
        int left = count;
        for (int i = 0; i < slots; ++i, left -= most) drawFill(list, {{p.rect.pos.x + static_cast<float>(i) * (each + gap), p.rect.pos.y}, {each, p.rect.size.y}}, std::clamp(left, 0, most), std::max(most, 2), p.scale, p.opacity);
    }
};

struct ItemCard::StatBar : UiNode {
    float share = 0.0f, rival = -1.0f; // of the rival; less than 0: there is none
    int verdict = 0;                   // 1: better than the rival's
    const char* typeName() const override { return "stat_bar"; }
    float value() const override { return share; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
        const vec2 at = glm::round(p.rect.pos), size = glm::round(p.rect.size);
        const auto x = [&](float v) { return std::round(size.x * math::saturate(v)); };
        list.rect(at, size, {0.0f, 0.0f, 0.0f, 0.55f * p.opacity}, 1.5f * p.scale);
        const float mine = x(share), other = rival >= 0.0f ? x(rival) : mine, both = std::min(mine, other);
        list.rect(at, {std::max(both, 1.0f), size.y}, {vec3(kCream), 0.95f * p.opacity}, 1.5f * p.scale);
        if (rival < 0.0f) return;
        // What it has more or less than yours stands out: blue when that is good for you.
        const vec4 colour = verdict > 0 ? kPlayer : verdict < 0 ? kLess : kSoft;
        if (mine != other) list.rect({at.x + both, at.y}, {std::abs(mine - other), size.y}, {vec3(colour), (mine > other ? 0.95f : 0.55f) * p.opacity});
        const float mark = std::max(2.0f, std::round(2.0f * p.scale));
        list.rect({at.x + other - 0.5f * mark, at.y - 3.0f * p.scale}, {mark, size.y + 6.0f * p.scale}, {vec3(kSoft), p.opacity});
    }
};

void ItemCard::build(UiNode& parent, Shape shape, const LootData& data, const Tuning* tuning) {
    m_shape = shape;
    m_data = &data;
    m_tuning = tuning;
    const bool strip = shape == Shape::Strip;
    m_box = &parent.add<UiPanel>();
    if (strip) panelLook(*m_box);
    else stripLook(*m_box);
    m_box->row().setGap(strip ? 24.0f : 14.0f).setPadding(strip ? UiEdges(18.0f, 16.0f) : UiEdges(8.0f, 8.0f));
    m_stage = &m_box->add<Stage>();
    m_stage->setWidth(px(strip ? 372.0f : 150.0f)).setHeight(percent(100));
    wellLook(*m_stage);
    if (strip) frame(*m_stage);

    m_words = &m_box->add<UiNode>();
    m_words->setWidth(fill()).setGap(strip ? 5.0f : 2.0f);
    m_kind = &label(*m_words, "", 16.0f, kSoft, true);
    m_name = &label(*m_words, "", strip ? 30.0f : 22.0f, kCream, true);
    m_does = &label(*m_words, "", strip ? 18.0f : 16.0f, kCream);
    m_costs = &label(*m_words, "", strip ? 18.0f : 16.0f, kSoft);
    if (!strip) {
        m_need = &label(*m_words, "", 16.0f, kCream, true);
        return;
    }
    m_needHead = &label(*m_words, "Still wanted", 17.0f, kSoft, true);
    m_need = &label(*m_words, "", 17.0f, kCream);
    m_note = &label(*m_words, "", 17.0f, kSoft);

    m_stats = &m_box->add<UiNode>();
    m_stats->setWidth(px(372.0f)).setGap(1.0f);
    m_rival = &label(*m_stats, "", 15.0f, kSoft);
    m_rival->wrap = false;
    for (size_t i = 0; i < kStats; ++i) {
        Line l{&m_stats->add<UiNode>(), nullptr, nullptr, nullptr, nullptr};
        l.box->row().setAlign(UiAlign::Center).setGap(8.0f);
        l.name = &label(*l.box, "", 16.0f, kSoft);
        l.name->setWidth(px(108.0f));
        l.bar = &l.box->add<StatBar>();
        l.bar->setWidth(fill()).setHeight(px(9.0f));
        l.value = &label(*l.box, "", 17.0f, kCream, true);
        l.value->setAlign(TextAlign::Right).setWidth(px(68.0f));
        l.other = &label(*l.box, "", 15.0f, kSoft);
        l.other->setWidth(px(58.0f));
        for (UiLabel* t : {l.name, l.value, l.other}) t->wrap = false;
        m_lines.push_back(l);
    }

    m_have = &m_box->add<UiNode>();
    m_have->setWidth(px(258.0f)).setGap(7.0f);
    for (size_t i = 0; i < kPlaces; ++i) {
        Many n{&m_have->add<UiNode>(), nullptr, nullptr, nullptr};
        n.box->setGap(3.0f);
        UiNode& row = n.box->add<UiNode>();
        row.row().setAlign(UiAlign::End).setGap(8.0f);
        n.where = &label(row, "", 17.0f, kSoft);
        n.where->setWidth(fill());
        n.count = &label(row, "", 24.0f, kCream, true);
        for (UiLabel* t : {n.where, n.count}) t->wrap = false;
        n.fill = &n.box->add<Fill>();
        n.fill->setHeight(px(6.0f));
        m_many.push_back(n);
    }
    m_worth = &label(*m_have, "", 17.0f, kCream);
    setHigh(kHigh);
}

void ItemCard::setHigh(float units) {
    m_box->setHeight(px(units));
    m_low = units < kHigh;
    // The lines share what there is.
    for (const Line& l : m_lines) {
        l.box->setHeight(px(m_low ? 19.0f : 23.0f));
        l.name->setFontSize(m_low ? 14.5f : 16.0f);
        l.value->setFontSize(m_low ? 15.0f : 17.0f);
    }
}
float cardTurn(const Input& in, float dt) {
    const float x = in.rightStick().x;
    return std::abs(x) < 0.2f ? 0.0f : x * 3.0f * dt; // a stick is never quite still
}

float ItemCard::mostOf(const std::string& fact) const {
    if (m_most.empty() && m_tuning)
        for (const ItemDef& d : m_data->items) {
            if (d.kind != ItemKind::Gun && d.kind != ItemKind::Pack) continue;
            for (const Fact& f : facts(*m_data, *m_tuning, {d.id, 1}))
                if (f.better != 0) m_most[f.name] = std::max(m_most[f.name], f.value);
        }
    const auto it = m_most.find(fact);
    return it == m_most.end() ? 0.0f : it->second;
}

void ItemCard::stats(const CardFacts& c) {
    const ItemDef* d = m_data->find(c.thing.item);
    std::vector<Fact> mine;
    if (d && m_tuning && (d->kind == ItemKind::Gun || d->kind == ItemKind::Pack || d->kind == ItemKind::Wear)) {
        Stack one = c.thing;
        one.count = 1;
        mine = facts(*m_data, *m_tuning, one, m_levels, m_parts);
        std::erase_if(mine, [](const Fact& f) { return f.better == 0; }); // words: they are beside it
        if (d->points > 0.0f) mine.insert(mine.begin(), {"Takes", number("%.0f damage", d->points - c.thing.worn), d->points - c.thing.worn, 1});
    }
    m_stats->setVisible(!mine.empty() && (d->kind != ItemKind::Wear || d->points > 0.0f));
    if (!m_stats->visible()) return;
    const std::vector<Fact> other = c.rivals.empty() ? std::vector<Fact>{} : facts(*m_data, *m_tuning, c.rivals.front(), m_levels, m_parts);
    const std::vector<Compared> against = compare(mine, other);
    setText(*m_rival, c.rivals.empty() ? "" : "Beside " + (c.rivalIs.empty() ? "your " + fullName(*m_data, c.rivals.front()) : c.rivalIs));
    m_rival->setVisible(!c.rivals.empty());
    if (m_low && mine.size() > 8) mine.resize(8);
    for (size_t i = 0; i < m_lines.size(); ++i) {
        Line& l = m_lines[i];
        l.box->setVisible(i < mine.size());
        if (i >= mine.size()) continue;
        const Fact& f = mine[i];
        const auto same = std::find_if(other.begin(), other.end(), [&](const Fact& o) { return o.name == f.name; });
        const float most = std::max({mostOf(f.name), f.value, same != other.end() ? same->value : 0.0f, d->points > 0.0f && f.name == "Takes" ? 100.0f : 0.0f, 1.0e-3f});
        setText(*l.name, f.name);
        setText(*l.value, f.text);
        l.bar->share = f.value / most;
        l.bar->rival = same != other.end() ? same->value / most : -1.0f;
        l.bar->verdict = i < against.size() ? against[i].verdict : 0;
        setText(*l.other, l.bar->verdict == 0 || same == other.end() ? "" : same->text);
        l.other->setVisible(!c.rivals.empty());
        l.value->color = l.bar->verdict > 0 ? glm::mix(kPlayer, vec4(1.0f), 0.35f) : l.bar->verdict < 0 ? glm::mix(kLess, vec4(1.0f), 0.25f) : kCream;
    }
}

void ItemCard::show(const CardFacts& c) {
    const ItemDef* d = c.thing.empty() ? nullptr : m_data->find(c.thing.item);
    const bool strip = m_shape == Shape::Strip;
    for (UiNode* n : {m_words, static_cast<UiNode*>(m_stage)}) n->opacity = d ? 1.0f : 0.0f; // they keep their places
    if (!d) {
        if (strip) m_stats->setVisible(false), m_have->setVisible(false);
        return m_turner.show(nullptr, {}, {});
    }
    // In a raid it lies still: a picture for every frame would cost the game too much there.
    if (strip) m_turner.show(shots(), c.thing.item, c.thing.mods);
    m_stage->drawn = strip ? pictureOf(c.thing.item) : lookOf(c.thing);
    m_stage->colour = kindColour(d->kind);
    m_stage->core = isCore(d);

    const float kg = c.thing.count > 1 ? d->kg : kgOf(*m_data, c.thing);
    std::string kind = kindName(d->kind);
    if (d->tier > 0) kind += d->tier <= 3 ? ", tier " + std::to_string(d->tier) : ", special";
    kind += "  \u00b7  " + kilos(kg) + (c.thing.count > 1 ? " each, " + kilos(kgOf(*m_data, c.thing)) + " together" : "");
    if (c.thing.free > 0) kind += c.thing.free < c.thing.count ? "  \u00b7  " + std::to_string(c.thing.free) + " from the free kit" : "  \u00b7  From the free kit";
    setText(*m_kind, kind);
    setText(*m_name, plainName(*m_data, c.thing));

    // Of a part the good and the bad stand apart; of all else it is one line.
    const bool part = d->kind == ItemKind::Mod;
    std::string does = part ? "+ " + d->gain : whatItDoes(*m_data, c.thing);
    std::string costs = part && !d->cost.empty() ? "\u2212 " + d->cost : "";
    if (part && strip) {
        costs += (costs.empty() ? "" : "\n") + std::string("Fits the ") + gunsOf(*m_data, *d);
        if (!c.rivals.empty()) costs += "\nOn your gun now: " + plainName(*m_data, c.rivals.front()) + ". " + whatItDoes(*m_data, c.rivals.front());
    }
    if (does.empty() && strip) does = d->stack > 1 ? "Up to " + std::to_string(d->stack) + " in a slot." : "One in a slot.";
    setText(*m_does, does);
    setText(*m_costs, costs);
    m_does->setVisible(!does.empty());
    m_costs->setVisible(!costs.empty());
    setText(*m_need, linesOf(c.need, part ? 1 : m_low ? 2 : 4));
    m_need->setVisible(!c.need.empty());
    if (!strip) return;
    m_needHead->setVisible(!c.need.empty());
    setText(*m_note, c.note);
    m_note->setVisible(!c.note.empty());
    stats(c);

    m_have->setVisible(!c.counts.empty() || !c.worth.empty());
    for (size_t i = 0; i < m_many.size(); ++i) {
        Many& n = m_many[i];
        n.box->setVisible(i < c.counts.size());
        if (i >= c.counts.size()) continue;
        const CardFacts::Count& k = c.counts[i];
        setText(*n.where, k.where);
        setText(*n.count, std::to_string(k.count));
        n.count->color = k.count > 0 ? kCream : vec4(vec3(kSoft), 0.6f);
        n.fill->count = k.count;
        n.fill->most = k.most;
        n.fill->setVisible(k.most > 1);
    }
    std::string worth;
    for (const std::string& w : c.worth) worth += (worth.empty() ? "" : "\n") + w;
    setText(*m_worth, worth);
    m_worth->setVisible(!worth.empty());
}

void ItemCard::update(float dt, float turn) {
    if (!m_box) return;
    if (const float by = turn + std::exchange(m_stage->dragged, 0.0f); by != 0.0f) m_turner.turn(by);
    m_turner.update(dt);
    m_stage->picture = m_turner.picture();
    m_stage->high = m_turner.high();
}

} // namespace wl
