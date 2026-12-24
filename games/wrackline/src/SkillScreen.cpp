#include "SkillScreen.h"
#include "HudInk.h"
#include "Ears.h"
#include "Fittings.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {

constexpr float kSpace = 18.0f, kRow = 80.0f, kNumber = 112.0f;

std::string pointsText(float p) { return number("%.0f", std::floor(p + 0.001f)); }

// One step: a disc with its number, its name, and what it does in a few words. Along the lower edge of the next one
// runs how far you have come.
struct StepRow : UiButton {
    enum class State { Done, Next, Later } state = State::Later;
    bool fresh = false;  // something you couldn't do before
    bool gained = false; // the last raid brought it
    std::string points;  // "9 / 24", of the next one
    bool chosen = false;
    float share = 0.0f;
    int number = 1;
    OneLine *name, *does;

    StepRow() {
        focusRing = false;
        setJustify(UiJustify::Center).setGap(1.0f).setPadding(UiEdges(58.0f, 0.0f, 12.0f, 7.0f)).setHeight(fill());
        layout.maxSize.y = kRow;
        name = &add<OneLine>();
        name->setFontSize(20.0f).setWidth(percent(100));
        does = &add<OneLine>();
        does->setFontSize(17.0f).setWidth(percent(100));
        does->bold = false;
    }
    void applyTheme(const UiTheme& theme) override {
        UiButton::applyTheme(theme);
        buttonLook(style);
    }
    const char* typeName() const override { return "skill_step"; }
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
        UiButton::draw(ctx, list, p);
        const float s = p.scale, line = std::max(std::round(2.0f * s), 1.0f);
        const vec2 at = p.rect.pos, size = p.rect.size;
        const float dim = (state == State::Later ? 0.55f : 1.0f) * p.opacity;
        if (state == State::Next) { // a gauge along its lower edge
            const vec2 from = glm::round(at + vec2(9.0f, size.y / s - 8.0f) * s), long_(std::round(size.x - 18.0f * s), std::max(std::round(4.0f * s), 3.0f));
            list.rect(from, long_, vec4(0.0f, 0.0f, 0.0f, 0.6f * p.opacity), 2.0f * s, 1.0f, {vec3(kSoft), 0.30f * p.opacity});
            if (share > 0.0f) list.rect(from, {std::max(std::round(long_.x * share), line), long_.y}, {vec3(kCream), p.opacity}, 2.0f * s);
        }
        // The disc. A step that lets you do something new sits in a second ring.
        const vec2 middle = glm::round(at + vec2(31.0f * s, 0.5f * size.y - 3.0f * s));
        const auto disc = [&](float r, vec4 fillWith, vec4 edge, float width) { list.rect(middle - vec2(r * s), vec2(2.0f * r * s), fillWith, r * s, width, edge); };
        const vec4 cream(vec3(kCream), dim);
        if (fresh) disc(19.0f, vec4(0.0f), {vec3(kCream), 0.75f * dim}, line);
        if (state == State::Done) disc(14.5f, cream, vec4(0.0f), 0.0f);
        else disc(14.5f, vec4(0.0f, 0.0f, 0.0f, 0.45f * p.opacity), {vec3(kCream), 0.8f * dim}, line);
        TextFormat f;
        f.font = f.bold = ctx.boldFont();
        f.size = 18.0f;
        f.rich = false;
        f.color = state == State::Done ? kInk : kCream;
        const TextLayout n = layoutText(std::to_string(number), f, 0.0f);
        list.text(n, glm::round(middle - 0.5f * n.size * s), dim, static_cast<size_t>(-1), s);
        // Beside the name: how far you are, that it is from the last raid, or that it is more than a better number.
        if (const std::string tag = state == State::Next ? points : gained ? "Last raid" : fresh && state == State::Later ? "New" : ""; !tag.empty()) {
            f.size = 17.0f;
            f.color = gained ? kPlayer : state == State::Next ? kCream : vec4(vec3(kSoft), 0.85f);
            const TextLayout t = layoutText(tag, f, 0.0f);
            list.text(t, glm::round(vec2(at.x + size.x - (12.0f + t.size.x) * s, at.y + 0.5f * size.y - 24.0f * s)), p.opacity, static_cast<size_t>(-1), s);
        }
        if (chosen) list.rect(at, size, vec4(0.0f), 6.0f * s, 3.0f * s, {vec3(kCream), p.opacity});
    }
};

// One number over all the steps, from none to the eighth: a column for each, the chosen one bright, the ones you don't
// have hollow, and a line across from where it was without the skill.
struct Steps : UiNode {
    std::array<float, kSkillSteps + 1> value{};
    std::array<std::string, kSkillSteps + 1> says; // the same in short
    int has = 0, chosen = 1;

    const char* typeName() const override { return "skill_steps"; }
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
        const float s = p.scale, thin = std::max(std::round(s), 1.0f), foot = std::round(22.0f * s), gap = std::round(7.0f * s);
        const vec2 at = glm::round(p.rect.pos), size = glm::round(p.rect.size);
        const float head = std::round(21.0f * s), high = size.y - foot - head, wide = std::floor((size.x - kSkillSteps * gap) / (kSkillSteps + 1));
        const float most = *std::max_element(value.begin(), value.end());
        if (high < 12.0f * s || most <= 0.0f) return;
        const float floor = at.y + head + high;
        const auto word = [&](const std::string& w, float middle, float y, bool on) {
            TextFormat f;
            f.font = f.bold = ctx.boldFont();
            f.size = 16.0f;
            f.rich = false;
            f.color = on ? kCream : kSoft;
            const TextLayout t = layoutText(w, f, 0.0f);
            list.text(t, glm::round(vec2(middle - 0.5f * t.size.x * s, y)), p.opacity, static_cast<size_t>(-1), s);
        };
        // Where it was without the skill, behind the columns.
        const float y = floor - std::round(high * value[0] / most), dash = std::round(6.0f * s);
        for (float x = at.x + wide; x < at.x + size.x; x += 2.0f * dash) list.rect({x, y}, {std::min(dash, at.x + size.x - x), 2.0f * thin}, {vec3(kSoft), 0.9f * p.opacity});
        for (int n = 0; n <= kSkillSteps; ++n) {
            const float x = at.x + static_cast<float>(n) * (wide + gap), tall = std::max(std::round(high * value[static_cast<size_t>(n)] / most), 2.0f * thin);
            const vec2 from(x, floor - tall), box(wide, tall);
            const bool on = n == chosen;
            if (n <= has) list.rect(from, box, {vec3(kCream), (on ? 1.0f : 0.34f) * p.opacity}, 2.0f * s);
            else list.rect(from, box, {vec3(kCream), (on ? 0.22f : 0.05f) * p.opacity}, 2.0f * s, on ? 2.0f * thin : thin, {vec3(kCream), (on ? 1.0f : 0.36f) * p.opacity});
            word(n == 0 ? "None" : std::to_string(n), x + 0.5f * wide, floor + 3.0f * s, on);
            if (n == 0 || on || says[static_cast<size_t>(n)] != says[static_cast<size_t>(n - 1)]) word(says[static_cast<size_t>(n)], x + 0.5f * wide, floor - tall - 21.0f * s, on);
        }
    }
};

// What your ears show you in a raid with a step, drawn as the raid draws it. The same few things are always there.
struct EarSample : UiNode {
    SkillEffects can;
    SkillRules rules;
    HudInk ink; // it keeps its words laid out

    const char* typeName() const override { return "skill_hearing"; }
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
        const float s = std::max(p.scale, 1e-3f);
        const vec2 at = p.rect.pos / s, size = p.rect.size / s, middle = at + size * 0.5f - vec2(0.0f, 8.0f), reach(0.5f * size.x - 92.0f, 0.5f * size.y - 48.0f);
        if (reach.y < 20.0f) return;
        ink.begin(ctx, list, p, 0.0f);
        ink.k = s; // this picture has a scale of its own
        // You, seen from above, facing up.
        drawPicture(list, sign("you"), {(middle - vec2(17.0f)) * s, vec2(34.0f) * s}, kPlayer, p.opacity);
        struct Thing { HeardMark::Kind kind; RobotKind machine; float metres; int way; vec2 place; };
        using K = HeardMark::Kind;
        for (const Thing& t : {Thing{K::Machine, RobotKind::Lark, 20.0f, -1, {-0.50f, -0.62f}}, {K::Machine, RobotKind::Drover, 25.0f, 1, {0.80f, -0.62f}}, {K::Machine, RobotKind::Locker, 40.0f, 0, {-1.0f, 0.56f}},
                               {K::Machine, RobotKind::Bulwark, 55.0f, 1, {-0.10f, 0.96f}}, {K::Case, RobotKind::Lark, 10.0f, 0, {1.0f, 0.78f}}, {K::Case, RobotKind::Lark, 18.0f, 0, {0.02f, -1.0f}}, {K::Core, RobotKind::Lark, 20.0f, 0, {0.62f, 0.98f}}}) {
            const bool machine = t.kind == K::Machine;
            const float hears = machine ? std::min(can.hearsMachines, soundCarries(rules, t.machine)) : t.kind == K::Case ? can.hearsCases : can.hearsCores;
            if (hears < t.metres) continue;
            HeardMark m;
            m.kind = t.kind;
            m.distance = t.metres, m.metres = static_cast<int>(t.metres);
            if (machine) {
                m.weight = can.tellsWeight <= 0.0f ? HeardMark::Weight::Unknown : heavyMachine(t.machine) ? HeardMark::Weight::Heavy : HeardMark::Weight::Light;
                m.name = can.tellsName > 0.0f ? robotName(t.machine) : "";
                m.way = can.tellsWay > 0.0f ? t.way : 0;
            }
            drawHeard(ink, m, middle + t.place * reach, glm::normalize(t.place * reach), 1.0f);
        }
    }
};

} // namespace

struct SkillScreen::Impl {
    struct Column {
        UiLabel* far = nullptr;
        std::array<StepRow*, kSkillSteps> rows{};
    };
    struct Change {
        UiNode* box;
        UiLabel *name, *from, *to;
        Steps* steps;
    };
    struct Way { // to earn it
        UiNode* row;
        UiLabel *what, *points, *last;
    };

    UiContext* ui = nullptr;
    const Skills* skills = nullptr;
    const Tuning* tuning = nullptr;
    const LootData* items = nullptr;
    bool shown = false, wantFocus = false;
    Skill skill = Skill::Mobility;
    int step = 1;

    std::array<Column, kSkills> columns;
    Picture* emblem = nullptr;
    Title* head = nullptr;
    UiLabel *state = nullptr, *fresh = nullptr, *with = nullptr, *before = nullptr, *raid = nullptr, *ways = nullptr, *most = nullptr;
    UiNode *freshBox = nullptr, *changeBox = nullptr, *wayBox = nullptr, *waysHead = nullptr, *sample = nullptr;
    UiLabel *ends = nullptr, *key = nullptr, *more = nullptr;
    UiNode* moreRow = nullptr;
    EarSample* hearing = nullptr;
    std::vector<Change> changes;
    std::vector<Way> earns;

    const SkillData& data() const { return skills->data(); }

    static UiLabel& column(UiNode& row, float size, vec4 colour, bool bold, float width) {
        UiLabel& l = label(row, "", size, colour, bold);
        l.setAlign(TextAlign::Right).setWidth(px(width));
        l.wrap = false;
        return l;
    }

    void refreshColumn(Skill s) {
        Column& c = columns[static_cast<size_t>(s)];
        const int has = skills->step(s);
        setText(*c.far, std::to_string(has) + " / " + std::to_string(kSkillSteps));
        const SkillReport& last = skills->last();
        for (int n = 1; n <= kSkillSteps; ++n) {
            StepRow& r = *c.rows[static_cast<size_t>(n - 1)];
            const SkillData::Step& of = data().step(s, n);
            r.number = n;
            r.state = n <= has ? StepRow::State::Done : n == has + 1 ? StepRow::State::Next : StepRow::State::Later;
            r.share = skills->share(s);
            r.points = pointsText(std::min(skills->points(s), skills->needed(s))) + " / " + pointsText(skills->needed(s));
            r.fresh = !of.fresh.empty();
            r.gained = last.any && n > last.line(s).before && n <= last.line(s).after;
            r.chosen = s == skill && n == step;
            r.name->say(of.name, of.name);
            r.does->say(of.does, of.does);
            r.does->color = {vec3(kSoft), r.state == StepRow::State::Later ? 0.85f : 1.0f};
            r.name->color = r.state == StepRow::State::Later ? kSoft : kCream;
        }
    }

    void refreshDetail() {
        const SkillData::Step& of = data().step(skill, step);
        const int has = skills->step(skill);
        emblem->image = sign(skillKey(skill));
        setText(*head, of.name);
        const std::string where = "Step " + std::to_string(step) + " of " + data().line(skill).name;
        setText(*state, where + (step <= has ? ", yours" : step == has + 1 ? ", the next one" : ""));
        freshBox->setVisible(!of.fresh.empty());
        setText(*fresh, of.fresh);

        // What it changes against the step before, whatever you have.
        const SkillEffects from = skills->effects(skill, step - 1), to = skills->effects(skill, step);
        setText(*before, step - 1 == has ? "Now" : step == 1 ? "Without" : "Step " + std::to_string(step - 1));
        setText(*with, step == has ? "Now" : "Step " + std::to_string(step));
        const auto gives = [&](const char* key) { return std::any_of(of.gives.begin(), of.gives.end(), [&](const auto& g) { return std::string(skillGains()[g.first].key) == key; }); };
        const bool listens = gives("hears machines") || gives("hears cases") || gives("hears cores") || gives("tells weight") || gives("tells name") || gives("tells way");
        for (size_t i = 0; i < std::max(of.gives.size(), changes.size()); ++i) {
            if (i >= changes.size()) {
                UiNode& box = changeBox->add<UiNode>();
                box.setGap(8.0f).setWidth(percent(100)).setHeight(fill());
                box.layout.maxSize.y = 250.0f;
                UiNode& row = box.add<UiNode>();
                row.row().setAlign(UiAlign::End).setGap(10.0f);
                UiLabel& name = label(row, "", 20.0f, kCream);
                name.setWidth(fill());
                UiLabel &a = column(row, 20.0f, kSoft, false, kNumber), &b = column(row, 20.0f, kCream, true, kNumber);
                Steps& steps = box.add<Steps>();
                steps.setWidth(percent(100)).setHeight(fill());
                changes.push_back({&box, &name, &a, &b, &steps});
            }
            Change& c = changes[i];
            c.box->setVisible(i < of.gives.size());
            if (i >= of.gives.size()) continue;
            const GainText t = gainText(of.gives[i].first, from, to, *tuning, items->rules);
            setText(*c.name, t.name);
            setText(*c.from, t.from);
            setText(*c.to, t.to);
            c.steps->setVisible(!listens);
            for (int n = 0; n <= kSkillSteps; ++n) {
                const GainText g = gainText(of.gives[i].first, from, skills->effects(skill, n), *tuning, items->rules);
                c.steps->value[static_cast<size_t>(n)] = g.after;
                c.steps->says[static_cast<size_t>(n)] = g.after > 0.0f ? g.to.substr(0, g.to.find(' ')) : "0"; // without the unit
            }
            c.steps->has = has, c.steps->chosen = step;
        }
        sample->setVisible(listens);
        hearing->can = to;
        hearing->rules = data().rules;
        changeBox->setHeight(listens ? UiSize{} : fill());
        changeBox->layout.maxSize.y = 250.0f * static_cast<float>(of.gives.size()) + 22.0f * static_cast<float>(of.gives.size() - 1);
        // A machine that makes less noise has no mark from as far as your ears would reach.
        std::string quiet;
        for (const RobotKind k : {RobotKind::Picker, RobotKind::Drover, RobotKind::Lark, RobotKind::Locker, RobotKind::Bulwark, RobotKind::Gantry})
            if (const float carries = soundCarries(data().rules, k); carries < to.hearsMachines) quiet += (quiet.empty() ? "" : ", ") + std::string(robotName(k)) + number(" %.0f m", carries);
        ends->setVisible(gives("hears machines") && !quiet.empty());
        setText(*ends, "Quieter ones not from as far: " + quiet);
        setText(*key, gives("tells weight") ? "In a raid you see: one wave for a light machine, three for a heavy one"
                      : gives("tells way")  ? "In a raid you see: arrows to you when it comes closer, away from you when it leaves"
                      : gives("hears cores") ? "In a raid you see: violet for a wreck with a core"
                                             : "In a raid you see");

        const SkillReport& last = skills->last();
        setText(*ways, "How to improve " + data().line(skill).name);
        setText(*most, last.any ? "Last raid" : "In a raid");
        size_t n = 0;
        for (size_t d = 0; d < kDeeds; ++d) {
            const Deed deed = static_cast<Deed>(d);
            const SkillRules::Worth& w = data().rules.deeds[d];
            if (skillOf(deed) != skill || w.most == 0 || w.points <= 0.0f) continue;
            if (n >= earns.size()) {
                UiNode& row = wayBox->add<UiNode>();
                row.row().setAlign(UiAlign::Center).setGap(10.0f);
                UiLabel& what = label(row, "", 18.5f, kCream);
                what.setWidth(fill());
                UiLabel &points = column(row, 18.5f, kSoft, false, 60.0f), &done = column(row, 18.5f, kCream, true, 92.0f);
                earns.push_back({&row, &what, &points, &done});
            }
            Way& y = earns[n++];
            y.row->setVisible(true);
            setText(*y.what, deedText(data().rules, deed));
            setText(*y.points, "+" + pointsText(w.points));
            setText(*y.last, last.any ? std::to_string(last.done[d]) + " of " + std::to_string(w.most) : "up to " + std::to_string(w.most));
            y.last->color = last.done[d] > 0 ? kCream : kSoft;
        }
        for (; n < earns.size(); ++n) earns[n].row->setVisible(false);

        const SkillReport::Line& got = last.line(skill);
        const bool all = has >= kSkillSteps, bonus = last.any && last.out && data().rules.gotOut > 1.0f && got.points > 0.0f;
        const std::string quarter = std::abs(data().rules.gotOut - 1.25f) < 0.001f ? "a quarter" : number("%.0f%%", 100.0 * (data().rules.gotOut - 1.0f));
        waysHead->setVisible(!all), wayBox->setVisible(!all), moreRow->setVisible(!all && bonus);
        setText(*more, "+" + pointsText(got.points - std::floor(got.points / data().rules.gotOut + 0.001f)));
        std::string text;
        if (last.any && got.points > 0.0f) {
            text = "The last raid brought " + pointsText(got.points) + (std::floor(got.points + 0.001f) == 1.0f ? " point" : " points") + (got.after > got.before ? " and step " + std::to_string(got.after) : "") + ". ";
            if (got.held) text += "One step a raid is the most, so the next one comes with the next raid. ";
        }
        if (all) text += "All eight steps of " + data().line(skill).name + " are yours.";
        else if (!got.held) text += "You keep your points when you go down. Getting out adds " + quarter + ". One step a raid is the most.";
        if (!all) text += " Near means within " + number("%.0f m", data().rules.near) + ".";
        setText(*raid, text);
    }

    void refresh() {
        if (!data().ready()) return;
        for (size_t s = 0; s < kSkills; ++s) refreshColumn(static_cast<Skill>(s));
        refreshDetail();
    }

    void buildColumn(UiNode& all, Skill s) {
        Column& c = columns[static_cast<size_t>(s)];
        UiPanel& panel = all.add<UiPanel>();
        panel.setPadding(UiEdges(18.0f, 16.0f, 18.0f, 22.0f)).setGap(8.0f).setWidth(fill()).setHeight(percent(100));
        panelLook(panel);
        UiNode& top = panel.add<UiNode>();
        plateLook(top);
        top.row().setAlign(UiAlign::Center).setGap(12.0f).setPadding(UiEdges(28.0f, 5.0f));
        picture(top, sign(skillKey(s)), vec2(32.0f), kInk);
        title(top, data().line(s).name, 27.0f, kInk);
        top.add<UiNode>().setWidth(fill());
        c.far = &label(top, "", 22.0f, kInk, true);
        c.far->wrap = false;
        label(panel, data().line(s).about, 18.0f, kSoft).setWidth(fill()).setHeight(px(52.0f));
        UiNode& steps = panel.add<UiNode>(); // all eight are always there: in a low window they are lower
        steps.setHeight(fill()).setGap(5.0f);
        for (int n = 1; n <= kSkillSteps; ++n) {
            StepRow& r = steps.add<StepRow>();
            r.setWidth(percent(100));
            r.setId(std::string("skill_") + skillKey(s) + "_" + std::to_string(n));
            const auto take = [this, s, n] { skill = s, step = n; };
            r.onFocus([take](bool on) {
                if (on) take();
            });
            r.onClick(take);
            c.rows[static_cast<size_t>(n - 1)] = &r;
        }
    }

    void build(UiNode& body) {
        UiNode& all = body.add<Coupled>();
        all.row().setGap(kSpace).setHeight(fill());
        for (size_t s = 0; s < kSkills; ++s) buildColumn(all, static_cast<Skill>(s));

        UiPanel& right = all.add<UiPanel>();
        right.setPadding(UiEdges(24.0f, 16.0f)).setGap(10.0f).setWidth(percent(35.0f)).setHeight(percent(100));
        panelLook(right);
        UiNode& top = right.add<UiNode>();
        top.row().setAlign(UiAlign::Center).setGap(16.0f);
        UiNode& tray = top.add<UiNode>();
        wellLook(tray);
        tray.setPadding(12.0f);
        emblem = &picture(tray, sign(skillKey(skill)), vec2(58.0f), kCream);
        UiNode& says = top.add<UiNode>();
        says.setWidth(fill()).setGap(2.0f);
        head = &title(says, "", 31.0f, kCream);
        state = &label(says, "", 19.0f, kSoft);

        freshBox = &right.add<UiNode>();
        plateLook(*freshBox, false);
        freshBox->setPadding(UiEdges(16.0f, 10.0f)).setGap(2.0f);
        label(*freshBox, "New ability", 17.0f, kInkSoft, true);
        fresh = &label(*freshBox, "", 20.0f, kInk);
        fresh->setWidth(fill());

        UiNode& columnsOf = right.add<UiNode>();
        columnsOf.row().setAlign(UiAlign::End).setGap(10.0f);
        label(columnsOf, "What it changes", 21.0f, kCream, true).setWidth(fill());
        before = &column(columnsOf, 17.0f, kSoft, false, kNumber);
        with = &column(columnsOf, 17.0f, kSoft, false, kNumber);
        changeBox = &right.add<UiNode>();
        changeBox->setGap(14.0f).setWidth(percent(100)).setPadding(UiEdges(0.0f, 0.0f, 0.0f, 8.0f));
        ends = &label(right, "", 17.0f, kSoft);
        ends->setWidth(percent(100));
        sample = &right.add<UiNode>();
        sample->setWidth(percent(100)).setHeight(fill()).setGap(6.0f);
        sample->layout.maxSize.y = 380.0f;
        key = &label(*sample, "", 17.0f, kSoft);
        key->setWidth(percent(100));
        UiNode& tray2 = sample->add<UiNode>();
        wellLook(tray2);
        tray2.setWidth(percent(100)).setHeight(fill());
        hearing = &tray2.add<EarSample>();
        hearing->setWidth(percent(100)).setHeight(percent(100));

        UiNode& waysOf = right.add<UiNode>();
        waysHead = &waysOf;
        waysOf.row().setAlign(UiAlign::End).setGap(10.0f);
        ways = &label(waysOf, "", 21.0f, kCream, true);
        ways->setWidth(fill());
        column(waysOf, 17.0f, kSoft, false, 60.0f).setText("Each");
        most = &column(waysOf, 17.0f, kSoft, false, 92.0f);
        wayBox = &right.add<UiNode>();
        wayBox->setGap(6.0f);
        moreRow = &right.add<UiNode>();
        moreRow->row().setAlign(UiAlign::Center).setGap(10.0f);
        label(*moreRow, "Got out of the raid", 18.5f, kCream).setWidth(fill());
        more = &column(*moreRow, 18.5f, kCream, true, 92.0f);
        raid = &label(right, "", 18.0f, kSoft);
        raid->setWidth(fill());
    }
};

void SkillScreen::build(Scene& scene, const Skills& skills, const Tuning& tuning, const LootData& items, UiNode& parent) {
    m = std::make_shared<Impl>();
    m->ui = &scene.ui();
    m->skills = &skills;
    m->tuning = &tuning;
    m->items = &items;
    if (skills.data().ready()) m->build(parent);
    else label(parent, "The skills could not be read: assets/data/skills.json has a mistake.", 20.0f, kSoft);
}

void SkillScreen::choose(Skill skill, int step) {
    if (!m) return;
    m->skill = skill;
    m->step = std::clamp(step, 1, kSkillSteps);
}
Skill SkillScreen::skill() const { return m ? m->skill : Skill::Mobility; }
int SkillScreen::step() const { return m ? m->step : 1; }

void SkillScreen::show(bool shown) {
    if (!m) return;
    if (shown && !m->shown) { // on what the last raid brought, else on the next step of the same skill
        const SkillReport& last = m->skills->last();
        for (size_t s = kSkills; s-- > 0;)
            if (last.any && last.lines[s].after > last.lines[s].before) m->skill = static_cast<Skill>(s);
        const SkillReport::Line& l = last.line(m->skill);
        m->step = last.any && l.after > l.before ? l.after : std::min(m->skills->step(m->skill) + 1, kSkillSteps);
    }
    m->shown = m->wantFocus = shown;
    if (shown) m->refresh();
}

void SkillScreen::update() {
    if (!m || !m->shown || !m->skills->data().ready()) return;
    if (std::exchange(m->wantFocus, false)) m->ui->setFocus(m->columns[static_cast<size_t>(m->skill)].rows[static_cast<size_t>(m->step - 1)]); // once the layout knows where things are
    m->refresh();
}

} // namespace wl
