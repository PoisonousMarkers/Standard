#include "ChartPage.h"
#include "Fittings.h"
#include "HudWords.h"
#include "UiSounds.h"
#include <Standard.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wl {

namespace {
constexpr float kMargin = 32.0f, kSide = 430.0f, kInset = 24.0f; // units
constexpr float kUnfold = 0.24f;            // s
constexpr double kAhead = 300.0;            // s: the hatched ground is under water by then
constexpr float kClick = 5.0f;              // units a press may move and still be a click
constexpr float kFind = 20.0f;              // units around a mark that count as on it
constexpr int kFolds = 4;
constexpr float kRow = 41.0f;               // of a way out
constexpr float kGraph = 148.0f;

// While a picture is on its way there is one white dot in its place: then the sheet is plain paper.
bool loaded(const TextureRef& t) { return t && t->width() > 1; }

const vec4 kInkBlue = color::hex(0x1660b5, 1.0f); // you and what is yours, on paper: the blue of the screen is too light for it
const vec4 kPaperInk = color::hex(0x2a2d2e, 1.0f), kPaper = color::hex(0xe7e2d6, 1.0f), kRust = color::hex(0xa8322a, 1.0f);
const vec4 kPencil = color::hex(0x8c1a63, 1.0f); // your own marks: the magenta that is written over the print of sea charts
const vec4 kWater = color::hex(0x3d7088, 0.52f), kShore = color::hex(0x173c50, 0.92f), kSea = color::hex(0x6d9fb5, 1.0f);

vec4 fade(vec4 c, float a) { return {c.r, c.g, c.b, c.a * a}; }
std::string metres(float v) { // with a real minus
    return (v <= -0.05f ? "\u2212" : "") + number("%.1f m", static_cast<double>(std::abs(v)));
}
float ease(float t) { return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t); }
} // namespace

struct ChartPage::Impl {
    struct Canvas;
    struct Page;

    UiContext* ui = nullptr;
    ChartNotes* notes = nullptr;
    std::function<void()> closed, changed;
    std::shared_ptr<const ChartSheet> sheet;
    TextureRef paper, levels;
    std::array<TextureRef, kSigns> signs;
    TextureRef arrow, look;

    UiNode* page = nullptr;
    KeyHints* hints = nullptr;
    bool open = false, raid = false;
    ChartState s;
    ChartView view;
    float age = 0.0f, time = 0.0f;
    std::optional<double> preview;
    Sign sign = Sign::Ring;
    std::string message;
    float messageLeft = 0.0f;

    // The hand
    enum class Drag { None, Press, Sheet, Time } drag = Drag::None;
    bool pad = false, known = false; // known: the pointer has been somewhere
    vec2 cursor{0.0f}, hand{0.0f}, from{0.0f}, last{0.0f}; // pixels; hand: where the mouse was
    float rest = 0.0f;                         // s the pointer has been still
    float zoomLeft = 0.0f;                     // of a turn of the wheel, as a logarithm
    std::optional<vec2> goal;                  // dots: the sheet is on its way there

    // Where things are, in units.
    vec2 size{1920.0f, 1080.0f};
    float k = 1.0f;
    UiRect window, column, graph, rows, here, course, palette;

    float zoomed() const { return view.scale() * sheet->size.y / std::max(window.size.y * k, 1.0f); }
    double now() const { return preview.value_or(s.seconds); }
    float water(double t) const { return s.tide ? s.tide->height(math::clamp(t, 0.0, s.length)) : -1000.0f; }
    // Can it be used then? What is so now is told; another time goes by the clock.
    bool usable(const ChartState::Way& w) const {
        if (w.used) return false;
        if (!preview || w.kind == ExitKind::Hatch || !s.tide) return w.open;
        return *preview >= w.from && *preview < w.to;
    }
    // The nearest way out that is open at the time shown, or -1.
    int nearest() const {
        int best = -1;
        for (size_t i = 0; s.raid && i < s.ways.size(); ++i)
            if (usable(s.ways[i]) && (best < 0 || glm::length(s.ways[i].at - s.you) < glm::length(s.ways[static_cast<size_t>(best)].at - s.you))) best = static_cast<int>(i);
        return best;
    }
    // In a raid the words are about now; once another time is shown they are about that.
    std::string statusThen(const ChartState::Way& w) const {
        if (!s.raid || !preview || w.used || w.kind == ExitKind::Hatch || w.from >= kNever || !s.tide) return w.status;
        if (*preview < w.from) return "Not open yet";
        return *preview < w.to ? "Open then" : "Closed by then";
    }
    UiRect pixels(const UiRect& r) const { return {r.pos * k, r.size * k}; }
    vec2 at(vec2 world) const { return view.toScreen(sheet->toSheet({world.x, 0.0f, world.y})); } // pixels
    vec2 world(vec2 pixel) const { return sheet->toWorld(view.toSheet(pixel)); }
    bool overSheet() const { return pixels(window).contains(cursor) && sheet->onGround(view.toSheet(cursor)); }
    float timeX(double t) const { return graph.pos.x + graph.size.x * static_cast<float>(math::saturate(t / std::max(s.length, 1.0))); }
    UiRect signBox(size_t i) const {
        const float w = palette.size.x / static_cast<float>(kSigns - 1);
        return {palette.pos + vec2(w * static_cast<float>(i), 0.0f), {w - 6.0f, palette.size.y}};
    }

    void arrange() {
        size = ui->size();
        k = std::max(ui->scale(), 1e-3f);
        const float side = std::min(kSide, 0.36f * size.x);
        column = {{size.x - kMargin - side, kMargin}, {side, size.y - 2.0f * kMargin}};
        window = {vec2(kMargin), {column.pos.x - 20.0f - kMargin, size.y - 2.0f * kMargin}};
        const float x = column.pos.x + kInset, w = column.size.x - 2.0f * kInset;
        float y = column.pos.y + 140.0f;
        graph = {{x, y}, {w, kGraph}};
        y += kGraph + 40.0f;
        // What is left between the scale and the foot is for the ways out.
        const float foot = 292.0f;
        const float row = std::min(kRow, (column.max().y - foot - y) / std::max(static_cast<float>(s.ways.size()), 1.0f));
        rows = {{x, y}, {w, row * static_cast<float>(s.ways.size())}};
        here = {{x, column.max().y - 280.0f}, {w, 26.0f}};
        course = {{x, column.max().y - 252.0f}, {w, 26.0f}};
        palette = {{x, column.max().y - 184.0f}, {w, 56.0f}};
        hints->anchorTo(anchor::TopLeft, vec2(x, column.max().y - 98.0f));
        view.fit(sheet->size, pixels(window));
    }

    // --- What lies under the hand ---
    struct Find {
        enum class What { None, Way, Mark, Pack, Machine, You } what = What::None;
        size_t index = 0;
    };
    Find find() const {
        Find best;
        if (int r = row(); r >= 0) return {Find::What::Way, static_cast<size_t>(r)};
        if (!overSheet() || drag == Drag::Sheet) return best;
        float within = kFind * k;
        const auto look = [&](Find::What what, size_t i, vec2 where) {
            if (const float d = glm::length(at(where) - cursor); d < within) within = d, best = {what, i};
        };
        look(Find::What::You, 0, s.you);
        for (size_t i = 0; i < s.machines.size(); ++i) look(Find::What::Machine, i, s.machines[i].at);
        for (size_t i = 0; i < s.ways.size(); ++i) look(Find::What::Way, i, s.ways[i].at);
        if (s.pack) look(Find::What::Pack, 0, *s.pack);
        for (size_t i = 0; i < notes->marks().size(); ++i) look(Find::What::Mark, i, notes->marks()[i].at);
        return best;
    }
    int row() const {
        const vec2 p = cursor / k;
        if (!known || !rows.contains(p) || s.ways.empty()) return -1;
        return std::min(static_cast<int>((p.y - rows.pos.y) / rows.size.y * static_cast<float>(s.ways.size())), static_cast<int>(s.ways.size()) - 1);
    }

    // "Floods in 6:20", for a place this high at the time that is shown.
    std::string sea(float ground) const {
        if (!s.tide) return {};
        const float over = water(now()) - ground;
        if (!s.times) return over > 0.0f ? "Under " + metres(over) + " of water" : "Dry";
        const std::string when = preview && std::abs(*preview - s.seconds) > 0.5 ? (s.raid ? *preview >= s.seconds ? "By then " : "" : "At " + clockText(*preview) + " ") : "";
        std::string text = over > 0.05f ? metres(over) + (when.empty() ? " of water" : " deep") : "dry";
        if (when.empty()) text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
        text = when + text;
        if (over > 0.05f) {
            for (double t = now(); t < s.length; t += 5.0) // does it fall dry?
                if (water(t) < ground) return text + (s.raid ? ", dry in " + clockText(t - s.seconds) : ", dry at " + clockText(t));
            return text;
        }
        const double floods = s.tide->reaches(ground, now());
        if (floods >= kNever || floods >= s.length) return text + " to the end";
        return text + (s.raid ? ", floods in " + clockText(std::max(floods - s.seconds, 0.0)) : ", floods at " + clockText(floods));
    }

    // --- What can be done ---
    void say(const std::string& text) { message = text, messageLeft = 3.5f; }
    void tell() {
        if (changed) changed();
    }
    void mark(Sign with, vec2 pixel) {
        const vec2 dot = view.toSheet(pixel);
        if (!pixels(window).contains(pixel) || !sheet->onGround(dot)) return;
        if (!notes->add(with, sheet->toWorld(dot))) {
            say("No more room: rub out a mark first");
            return uiCue("ui_deny");
        }
        uiCue("ui_click");
        tell();
    }
    bool rub(vec2 pixel) {
        const float within = kFind * k / std::max(sheet->dots(1.0f) * view.scale(), 1e-3f);
        const int i = notes->nearest(world(pixel), within);
        if (i < 0) return false;
        notes->remove(static_cast<size_t>(i));
        uiCue("ui_back");
        tell();
        return true;
    }
    void put(float x) { preview = math::clamp(static_cast<double>((x - graph.pos.x) / graph.size.x) * s.length, s.raid ? s.seconds : 0.0, s.length); }
    void leave() {
        shut();
        if (closed) {
            const auto f = closed;
            f();
        }
    }
    void shut() {
        if (!open) return;
        open = false;
        drag = Drag::None;
        goal.reset();
        zoomLeft = 0.0f;
        uiCue("pack_close");
        ui->setFocus(nullptr);
        page->hide(UiTransition::Fade, 0.10f);
    }

    void step(Input& in, float dt);
    void mouse(Input& in, float dt);
    void gamepad(Input& in, float dt);
};

// --- Drawing ----------------------------------------------------------------------------------

struct ChartPage::Impl::Canvas : UiNode {
    explicit Canvas(Impl& owner) : m(&owner) {
        layout.absolute = true;
        setSize(percent(100), percent(100));
    }
    const char* typeName() const override { return "wrackline_chart"; }

    Impl* m;
    UiContext* c = nullptr;
    UiDrawList* l = nullptr;
    float k = 1.0f, alpha = 1.0f;

    enum Side { Left, Middle, Right };
    TextFormat format(float points, bool bold, Side side, float width) const {
        TextFormat f;
        f.font = bold ? c->boldFont() : c->font();
        f.bold = c->boldFont();
        f.size = points;
        f.rich = false;
        f.align = width <= 0.0f ? TextAlign::Left : side == Middle ? TextAlign::Center : side == Right ? TextAlign::Right : TextAlign::Left;
        return f;
    }
    // In pixels: `at` is the upper left, middle or right end of the line. Gives its width.
    float text(const std::string& t, vec2 at, float points, vec4 colour, Side side = Left, bool bold = false, float width = 0.0f) {
        if (t.empty()) return 0.0f;
        TextFormat f = format(points, bold, side, width);
        f.color = colour;
        const TextLayout laid = layoutText(t, f, width);
        const float w = laid.size.x * k;
        l->text(laid, glm::round(at - vec2(side == Middle ? 0.5f * w : side == Right ? w : 0.0f, 0.0f)), alpha, static_cast<size_t>(-1), k);
        return w;
    }
    vec2 measure(const std::string& t, float points, bool bold = false) const { return layoutText(t, format(points, bold, Left, 0.0f), 0.0f).size * k; }
    void disc(vec2 at, float radius, vec4 fill, float line = 0.0f, vec4 edge = vec4(0.0f)) { l->rect(at - radius, vec2(2.0f * radius), fade(fill, alpha), radius, line, fade(edge, alpha)); }
    void ring(vec2 at, float radius, float line, vec4 colour) { l->rect(at - radius, vec2(2.0f * radius), vec4(vec3(colour), 0.0f), radius, line, fade(colour, alpha)); }
    void icon(const TextureRef& t, vec2 at, float size, vec4 tint) { drawPicture(*l, t, {at - 0.5f * size, vec2(size)}, tint, alpha); }
    void dashed(vec2 a, vec2 b, float dash, float gap, float thick, vec4 colour) {
        const float length = glm::length(b - a);
        if (length < 1.0f) return;
        const vec2 way = (b - a) / length;
        for (float d = 0.0f; d < length; d += dash + gap) l->line(a + way * d, a + way * std::min(d + dash, length), fade(colour, alpha), thick);
    }

    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override {
        if (!m->sheet) return;
        c = &ctx;
        l = &list;
        k = m->k;
        alpha = paint.opacity;
        const UiRect all = paint.rect;
        list.rect(all.pos, all.size, fade({0.018f, 0.023f, 0.028f, m->s.raid ? 0.62f : 1.0f}, alpha));
        if (!m->s.raid) tiled(list, art("chart.png"), all, 0.9f * k, {0.80f, 0.92f, 1.0f, 0.05f * alpha}, vec2(0.0f));
        const float t = math::saturate(m->age / kUnfold);
        sheet(t);
        const UiRect window = m->pixels(m->window);
        if (const float shown = math::saturate((m->age - 0.08f) / 0.14f); shown > 0.0f) { // the paper opens round what counts
            const float wide = window.size.x * std::sin(t * 0.5f * math::kPi);
            list.pushClip({window.center().x - 0.5f * wide, window.pos.y}, {wide, window.size.y});
            const float before = alpha;
            alpha *= shown;
            onSheet();
            alpha = before;
            list.popClip();
        }
        if (t >= 1.0f) gridEdges(window), banner(window);
        column();
        if (t >= 1.0f) readout(window);
        if (m->pad && m->known) { // the pad's pointer
            for (const auto& [thick, colour] : {std::pair(4.5f * k, vec4(0.0f, 0.0f, 0.0f, 0.55f)), std::pair(2.0f * k, kCream)}) {
                for (const vec2 way : {vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1)}) list.line(m->cursor + way * 6.0f * k, m->cursor + way * 17.0f * k, fade(colour, alpha), thick);
            }
        }
    }

    // Another time than now must not be taken for now.
    void banner(const UiRect& window) {
        const ChartState& s = m->s;
        if (!m->preview || !s.times || (s.raid && *m->preview - s.seconds < 1.0)) return;
        const std::string says = s.raid ? "The sea in " + clockText(*m->preview - s.seconds) : "The sea at " + clockText(*m->preview);
        const vec2 e = measure(says, 24.0f, true) + vec2(36.0f, 14.0f) * k, at(window.center().x - 0.5f * e.x, std::min(window.max().y, m->view.sheet().max().y) - e.y - 84.0f * k);
        l->shadow(at + vec2(0.0f, 3.0f * k), e, {0.0f, 0.0f, 0.0f, 0.45f * alpha}, 4.0f * k, 10.0f * k);
        l->rect(at, e, fade({0.035f, 0.045f, 0.05f, 0.95f}, alpha), 4.0f * k, 1.5f * k, fade(kSea, alpha));
        text(says, at + vec2(0.5f * e.x, 6.0f * k), 24.0f, kCream, Middle, true);
    }

    UiDrawList::Level look() const {
        const ChartSheet& s = *m->sheet;
        const double t = m->now();
        UiDrawList::Level v;
        v.level = s.level(m->water(t));
        v.next = m->s.times ? s.level(m->water(std::min(t + kAhead, m->s.length))) : v.level;
        v.fill = fade(kWater, alpha);
        v.edge = fade(kShore, alpha);
        v.unit = k * math::lerp(0.8f, 1.25f, math::saturate((m->view.zoom() - 1.0f) / 2.0f));
        return v;
    }

    // The paper with the sea on it. While it unfolds its four panels stand at an angle, one towards you and one away.
    void sheet(float t) {
        const UiRect r = m->view.sheet(), window = m->pixels(m->window);
        const float open = std::sin(t * 0.5f * math::kPi);
        const UiRect seen = r.intersect(window);
        const float width = seen.size.x * open;
        l->shadow({seen.center().x - 0.5f * width, seen.pos.y + 10.0f * k}, {width, seen.size.y}, {0.0f, 0.0f, 0.0f, 0.6f * alpha}, 2.0f * k, 26.0f * k);
        l->pushClip(window.pos, window.size);
        if (t >= 1.0f) {
            if (loaded(m->paper)) l->image(m->paper.get(), r.pos, r.size, {1.0f, 1.0f, 1.0f, alpha});
            else l->rect(r.pos, r.size, fade(kPaper, alpha));
            if (m->s.tide && loaded(m->levels)) {
                l->levels(m->levels.get(), r.pos, r.size, look());
                if (m->s.raid && m->preview) { // where it stands now
                    UiDrawList::Level now = look();
                    now.level = now.next = m->sheet->level(m->water(m->s.seconds));
                    now.fill.a = 0.0f;
                    now.edge.a *= 0.55f;
                    l->levels(m->levels.get(), r.pos, r.size, now);
                }
            }
        } else {
            for (int i = 0; i < kFolds; ++i) {
                const float a = static_cast<float>(i) / kFolds, b = static_cast<float>(i + 1) / kFolds;
                const float from = seen.center().x + (r.pos.x + a * r.size.x - seen.center().x) * open, to = seen.center().x + (r.pos.x + b * r.size.x - seen.center().x) * open;
                const vec2 at(from, r.pos.y), size(to - from, r.size.y);
                if (loaded(m->paper)) l->image(m->paper.get(), at, size, {1.0f, 1.0f, 1.0f, alpha}, {a, 0.0f}, {b, 1.0f});
                else l->rect(at, size, fade(kPaper, alpha));
                if (m->s.tide && loaded(m->levels)) l->levels(m->levels.get(), at, size, look(), {a, 0.0f}, {b, 1.0f});
                l->rect(at, size, i % 2 ? vec4(0.0f, 0.0f, 0.0f, 0.55f * (1.0f - open) * alpha) : vec4(1.0f, 1.0f, 1.0f, 0.16f * (1.0f - open) * alpha));
            }
        }
        l->popClip();
    }

    // The letters and figures of the squares stay in sight when the edge of the sheet doesn't.
    void gridEdges(const UiRect& window) {
        const ChartSheet& s = *m->sheet;
        const UiRect ground{m->view.toScreen(s.ground.pos), s.ground.size * m->view.scale()};
        const float step = s.dots(s.square) * m->view.scale();
        const bool top = ground.pos.y < window.pos.y - 2.0f * k, left = ground.pos.x < window.pos.x - 2.0f * k;
        const int n = static_cast<int>(std::lround(s.world.size.x / s.square));
        const auto put = [&](const std::string& t, vec2 at) {
            l->rect(at - vec2(11.0f, 12.0f) * k, vec2(22.0f, 24.0f) * k, fade(kPaper, 0.86f * alpha), 3.0f * k);
            text(t, at - vec2(0.0f, 0.5f * measure(t, 18.0f, true).y), 18.0f, kPaperInk, Middle, true);
        };
        for (int i = 0; i < n; ++i) {
            const vec2 mid = ground.pos + step * (static_cast<float>(i) + 0.5f);
            if (top && mid.x > window.pos.x + 20.0f * k && mid.x < window.max().x - 14.0f * k) put(std::string(1, static_cast<char>('A' + i)), {mid.x, window.pos.y + 17.0f * k});
            if (left && mid.y > window.pos.y + 20.0f * k && mid.y < window.max().y - 14.0f * k) put(std::to_string(i + 1), {window.pos.x + 16.0f * k, mid.y});
        }
    }

    // A few words on the paper, on a slip of it, so they can be read over whatever is printed there. They come after all
    // the signs, and go beside, under or over theirs, wherever nothing is yet. Those that find no room are left out, unless
    // they must be there.
    struct Slip {
        std::string text;
        vec2 at;      // the middle of the sign
        float radius; // of it
        vec4 colour;
        bool must;
    };
    std::vector<Slip> m_slips;
    std::vector<UiRect> m_taken;
    void taken(vec2 at, float radius) { m_taken.push_back({at - radius, vec2(2.0f * radius)}); }
    void slip(const std::string& t, vec2 at, float radius, vec4 colour, bool must = false) { m_slips.push_back({t, at, radius, colour, must}); }
    // A place for a sign that would lie on another one: next to it.
    vec2 beside(vec2 at, float r) const {
        for (const vec2 way : {vec2(0.0f), vec2(1.0f, -0.35f), vec2(-1.0f, -0.35f), vec2(1.0f, 0.5f), vec2(-1.0f, 0.5f)}) {
            const vec2 p = at + way * 3.0f * r;
            const UiRect box{p - r, vec2(2.0f * r)};
            if (std::none_of(m_taken.begin(), m_taken.end(), [&](const UiRect& t) { return t.pos.x < box.max().x && box.pos.x < t.max().x && t.pos.y < box.max().y && box.pos.y < t.max().y; })) return p;
        }
        return at;
    }
    void putSlips() {
        std::stable_sort(m_slips.begin(), m_slips.end(), [](const Slip& a, const Slip& b) { return a.must > b.must; });
        for (const Slip& s : m_slips) {
            const vec2 e = measure(s.text, 18.0f, true) + vec2(12.0f, 2.0f) * k;
            const float gap = s.radius + 3.0f * k, far = gap + e.y;
            const vec2 places[] = {{-0.5f * e.x, gap}, {gap, -0.5f * e.y}, {-gap - e.x, -0.5f * e.y}, {-0.5f * e.x, -gap - e.y}, {-0.5f * e.x, far}, {far, -0.5f * e.y}, {-far - e.x, -0.5f * e.y}};
            const auto free = [&](const UiRect& r) { return std::none_of(m_taken.begin(), m_taken.end(), [&](const UiRect& o) { return !r.intersect(o).empty(); }); };
            auto place = std::find_if(std::begin(places), std::end(places), [&](vec2 p) { return free({s.at + p + 3.0f * k, e - 6.0f * k}); });
            if (place == std::end(places)) {
                if (!s.must) continue;
                place = std::begin(places);
            }
            const UiRect box{s.at + *place, e};
            m_taken.push_back(box);
            l->rect(box.pos, box.size, fade(kPaper, 0.9f * alpha), 3.0f * k);
            text(s.text, box.pos + vec2(0.5f * e.x, 1.0f * k), 18.0f, s.colour, Middle, true);
        }
    }

    void onSheet() {
        const ChartState& s = m->s;
        const Find under = m->find();
        const bool names = m->view.zoom() > 1.55f;
        const float big = math::lerp(1.0f, 1.25f, math::saturate((m->view.zoom() - 1.0f) / 2.0f)) * k;

        // Where you walked, the older the paler.
        const auto& trail = m->notes->trail();
        if (s.raid && !trail.empty()) {
            vec2 last = m->at(trail.back());
            for (size_t i = trail.size(); i-- > 0;) {
                const vec2 p = m->at(trail[i]);
                if (i + 1 < trail.size() && glm::length(p - last) < 6.5f * k) continue;
                last = p;
                const float old = static_cast<float>(trail.size() - 1 - i) / static_cast<float>(ChartNotes::kTrail);
                const float seen = math::lerp(1.0f, 0.4f, math::saturate(old * 2.0f));
                disc(p, 3.2f * big, fade(kPaper, 0.55f * seen)); // a pale edge, or the sea swallows it
                disc(p, 2.0f * big, fade(kInkBlue, seen));
            }
        }
        const vec2 you = m->at(s.you);
        m_slips.clear();
        m_taken.clear();
        // The printed names stay free.
        for (const UiRect& r : m->sheet->names) m_taken.push_back({m->view.toScreen(r.pos), r.size * m->view.scale()});
        taken(you, 17.0f * big);
        if (const auto course = m->notes->course()) {
            l->line(you, m->at(*course), fade(kPaper, 0.45f * alpha), 4.6f * k);
            dashed(you, m->at(*course), 11.0f * k, 7.0f * k, 2.4f * k, kPencil);
        }

        for (size_t i = 0; i < s.machines.size(); ++i) {
            const ChartState::Machine& a = s.machines[i];
            const vec2 p = m->at(a.at);
            const bool found = under.what == Find::What::Machine && under.index == i;
            taken(p, 13.0f * big);
            if (a.heard) { // somewhere in there
                const float r = m->sheet->dots(60.0f) * m->view.scale();
                ring(p, r, 2.2f * k, fade(kRust, 0.75f));
                ring(p, r * (0.4f + 0.6f * std::fmod(m->time * 0.4f, 1.0f)), 1.6f * k, fade(kRust, 0.5f * (1.0f - std::fmod(m->time * 0.4f, 1.0f))));
            }
            l->imageTurned(nullptr, p, vec2(23.0f * big), 0.25f * math::kPi, fade(kPaper, alpha));
            l->imageTurned(nullptr, p, vec2(19.5f * big), 0.25f * math::kPi, fade(kRust, alpha));
            icon(wl::sign("machine"), p, 18.0f * big, kPaper);
            if (names || found || a.heard) slip(a.heard ? a.name + " heard" : a.name, p, 15.0f * big, kRust, found || a.heard);
        }
        for (const ChartState::News& n : s.news) {
            for (size_t i = 1; i < n.way.size(); ++i) dashed(m->at(n.way[i - 1]), m->at(n.way[i]), 9.0f * k, 6.0f * k, 3.0f * k, kRust);
            const vec2 p = m->at(n.at ? *n.at : n.way.front());
            const float r = 13.0f * big, beat = std::fmod(m->time * 0.7f, 1.0f);
            ring(p, r * (1.0f + 1.2f * beat), 2.4f * k, fade(kRust, 1.0f - beat));
            ring(p, r, 4.5f * k, kPaper);
            ring(p, r, 2.6f * k, kRust);
            slip(n.name + ": " + n.line, p, r, kRust, true);
            if (n.way.size() > 1) { // which way it goes
                const vec2 end = m->at(n.way.back()), before = m->at(n.way[n.way.size() - 2]);
                if (const float far = glm::length(end - before); far > 1.0f) {
                    const vec2 d = (end - before) / far, side(-d.y, d.x);
                    l->line(end, end - (d * 11.0f + side * 7.0f) * k, fade(kRust, alpha), 3.0f * k);
                    l->line(end, end - (d * 11.0f - side * 7.0f) * k, fade(kRust, alpha), 3.0f * k);
                }
            }
        }
        const int nearest = m->nearest();
        for (size_t i = 0; i < s.ways.size(); ++i) {
            const ChartState::Way& w = s.ways[i];
            const vec2 p = m->at(w.at);
            const bool found = under.what == Find::What::Way && under.index == i, open = m->usable(w);
            const float r = 15.0f * big;
            taken(p, r);
            if (w.now) ring(p, r * (1.0f + 1.1f * std::fmod(m->time, 1.0f)), 2.5f * k, fade(kInkBlue, 1.0f - std::fmod(m->time, 1.0f)));
            if (found || static_cast<int>(i) == nearest) {
                ring(p, r + 8.5f * k, 5.5f * k, fade(kPaper, 0.85f));
                ring(p, r + 7.5f * k, 3.0f * k, kInkBlue);
            }
            disc(p, r + 2.0f * k, kPaper);
            disc(p, r, open ? kInkBlue : w.used ? fade(kPaperInk, 0.45f) : kPaperInk);
            icon(wl::sign(exitSign(w.kind)), p, 1.32f * r, open ? vec4(1.0f) : fade(kPaper, 0.85f));
            if (const size_t n = w.name.size(); !names && !found && n > 2 && w.name[n - 2] == ' ') { // A, B or C, to find it in the list
                const vec2 at = p + vec2(0.95f, 0.85f) * r;
                disc(at, 8.5f * k, kPaper);
                text(w.name.substr(n - 1), at - vec2(0.0f, 9.5f * k), 15.0f, open ? kInkBlue : kPaperInk, Middle, true);
            }
            if (w.used) l->line(p + vec2(-r, r) * 0.95f, p + vec2(r, -r) * 0.95f, fade(kPaperInk, alpha), 2.6f * k);
            if (names || found) slip(w.name, p, r, open ? kInkBlue : kPaperInk, found);
        }
        if (s.pack) {
            const vec2 lies = m->at(*s.pack), p = beside(lies, 17.0f * big);
            if (p != lies) {
                l->line(lies, p, fade(kPaper, alpha), 5.0f * k);
                l->line(lies, p, fade(kInkBlue, alpha), 2.4f * k);
            }
            disc(p, 17.0f * big, kPaper);
            disc(p, 15.0f * big, kInkBlue);
            icon(wl::sign("pack"), p, 21.0f * big, vec4(1.0f));
            taken(p, 16.0f * big);
            slip("Your lost pack", p, 16.0f * big, kInkBlue, true);
        }
        for (size_t i = 0; i < m->notes->marks().size(); ++i) {
            const ChartNotes::Mark& a = m->notes->marks()[i];
            const bool found = under.what == Find::What::Mark && under.index == i;
            const float e = (found ? 40.0f : 34.0f) * big;
            vec2 p = m->at(a.at);
            if (a.sign == Sign::Course) {
                for (const ChartState::Way& w : s.ways)
                    if (glm::length(m->at(w.at) - p) < 15.0f * big) p = m->at(w.at) + vec2(0.75f, -0.75f) * 17.0f * big; // on its rim, not across it
                p += vec2(0.18f, -0.40f) * e; // its foot stands on the place
            }
            const TextureRef& t = m->signs[static_cast<size_t>(a.sign)];
            // Pressed in and rubbed on: a pale halo of the paper keeps it off the print.
            for (const vec2 d : {vec2(1.3f, 0.0f), vec2(-1.3f, 0.0f), vec2(0.0f, 1.3f), vec2(0.0f, -1.3f)}) icon(t, p + d * k, e, fade(kPaper, 0.7f));
            icon(t, p, e, kPencil);
        }

        // You: the way you look, and an arrow that is never lost under anything.
        if (s.raid) {
            const float angle = -s.yaw;
            l->imageTurned(m->look.get(), you, vec2(190.0f * big), angle, m->look ? fade(kInkBlue, 0.42f * alpha) : vec4(0.0f));
            if (m->age < kUnfold + 1.5f) {
                const float t = math::saturate((m->age - kUnfold) / 1.5f);
                ring(you, math::lerp(90.0f, 20.0f, ease(t)) * k, 3.0f * k, fade(kInkBlue, 1.0f - t));
            }
            if (m->arrow) l->imageTurned(m->arrow.get(), you, vec2(46.0f * big), angle, vec4(1.0f, 1.0f, 1.0f, alpha));
            else disc(you, 9.0f * big, kInkBlue, 3.0f * k, kPaper);
        } else {
            ring(you, 25.0f * big, 5.0f * k, kPaper); // round whatever way out is there as well
            ring(you, 24.0f * big, 3.0f * k, kInkBlue);
            slip("You start here", you, 25.0f * big, kInkBlue, true);
        }
        putSlips();
    }

    // --- Beside the sheet ---
    void column() {
        const ChartState& s = m->s;
        const UiRect& r = m->column;
        const float x = r.pos.x + kInset, w = r.size.x - 2.0f * kInset;
        drawPane(*l, m->pixels(r), k, alpha);
        text(s.head, vec2(x, r.pos.y + 16.0f) * k, 42.0f, kCream, Left, true);
        const bool other = s.raid && m->preview && *m->preview - s.seconds >= 1.0;
        text(other ? "The map shows the sea in " + clockText(*m->preview - s.seconds) : s.line, vec2(x, r.pos.y + 68.0f) * k, 20.0f, other ? kPlayer : kSoft, Left, other, w);
        if (s.security) {
            const auto row = [&](float down, const char* place, bool done, const char* before, const char* after) {
                const vec2 pos = m->graph.pos + vec2(0, down);
                text(place, pos * k, 21.0f, kCream, Left, true);
                text(done ? after : before, (pos + vec2(w, 0)) * k, 19.0f, done ? kPlayer : kSoft, Right);
            };
            text("OPTIONAL TASKS", m->graph.pos * k, 17.0f, kSoft, Left, true);
            row(32, "Field Lab archive", s.security->archive, "Outstanding", "Secure");
            row(68, "Rolling Mill relay", s.security->relay, "Offline", "Online");
            text("WAYS OUT", (m->graph.pos + vec2(0, 152)) * k, 17.0f, kSoft, Left, true);
        } else if (s.tide) s.times ? tide() : waters();
        ways();
        if (s.raid && s.tide) {
            if (m->arrow) l->imageTurned(m->arrow.get(), (m->here.pos + vec2(10.0f, 12.0f)) * k, vec2(27.0f * k), 0.0f, {1.0f, 1.0f, 1.0f, alpha});
            std::string sea = m->sea(m->sheet->height(s.you));
            if (!sea.empty()) sea[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(sea[0])));
            text("Here: " + sea, (m->here.pos + vec2(30.0f, 0.0f)) * k, 19.0f, kCream);
        }
        if (m->messageLeft > 0.0f) text(m->message, m->course.pos * k, 19.0f, kCream, Left, true);
        else if (const auto to = m->notes->course()) {
            icon(m->signs[static_cast<size_t>(Sign::Course)], (m->course.pos + vec2(10.0f, 12.0f)) * k, 24.0f * k, kCream);
            const std::string water = m->sea(m->sheet->height(*to));
            text(wayText(s.you, *to) + (water.empty() ? "" : ". " + water), (m->course.pos + vec2(30.0f, 0.0f)) * k, 19.0f, kCream);
        } else text("No course set", m->course.pos * k, 19.0f, fade(kSoft, 0.8f));

        for (size_t i = 0; i + 1 < kSigns; ++i) { // the course has its own key
            const UiRect b = m->pixels(m->signBox(i));
            const bool on = m->sign == static_cast<Sign>(i), over = m->known && b.contains(m->cursor);
            drawSlice(*l, on ? "plate.png" : "slot.png", on ? 22.0f : 16.0f, 0.5f * k, b, {1.0f, 1.0f, 1.0f, (on ? 1.0f : over ? 1.0f : 0.75f) * alpha}, fade(on ? kCeramic : kTrack, alpha));
            icon(m->signs[i], b.center(), 36.0f * k, on ? kPencil : over ? kCream : kSoft);
        }
        size_t named = static_cast<size_t>(m->sign);
        for (size_t i = 0; i + 1 < kSigns; ++i)
            if (m->known && m->pixels(m->signBox(i)).contains(m->cursor)) named = i;
        text(std::string("Mark: ") + signText(static_cast<Sign>(named)), (m->palette.pos - vec2(0.0f, 29.0f)) * k, 19.0f, kSoft);
    }

    // The sea from the start to the end, and now.
    void tide() {
        const ChartState& s = m->s;
        const UiRect g = m->pixels(m->graph);
        const float low = -10.0f, high = 8.0f;
        const auto y = [&](float h) { return g.max().y - g.size.y * (h - low) / (high - low); };
        const float now = m->timeX(m->now()) * k;
        l->rect(g.pos, g.size, {0.0f, 0.0f, 0.0f, 0.34f * alpha}, 3.0f * k);
        l->pushClip(g.pos, g.size);
        const int n = static_cast<int>(m->graph.size.x / 2.0f);
        vec2 last(0.0f);
        for (int i = 0; i <= n; ++i) {
            const double t = s.length * i / n;
            const vec2 p(g.pos.x + g.size.x * static_cast<float>(i) / static_cast<float>(n), y(m->water(t)));
            if (i > 0) {
                const float a = std::round(last.x), b = std::round(p.x);
                l->rect({a, p.y}, {b - a, g.max().y - p.y}, fade(kSea, (p.x <= now ? 0.40f : 0.20f) * alpha));
                l->line(last, p, fade(kSea, alpha), 2.2f * k);
            }
            last = p;
        }
        l->popClip();
        // When the water is back at each site, by its number on the sheet.
        float free = -1.0e9f;
        for (size_t i = s.sites.size(); i-- > 0;) {
            const double t = s.tide->reaches(s.sites[i].height, s.floodFrom);
            if (t >= s.length) continue;
            const vec2 p(m->timeX(t) * k, y(s.sites[i].height));
            const float x = std::max(p.x, free + 21.0f * k);
            free = x;
            disc(p, 3.0f * k, kCream);
            const vec2 at(x - 13.0f * k, p.y - 13.0f * k);
            text(std::to_string(i + 1), at - vec2(0.0f, 10.0f * k), 17.0f, kCream, Middle, true);
        }
        // The scale: what the clock above will say then, or in town the time from the start.
        for (int minute = 0; minute * 60.0 <= s.length + 1.0; minute += 5) {
            const double t = s.raid ? s.length - minute * 60.0 : minute * 60.0;
            const float x = m->timeX(t) * k;
            l->line({x, g.max().y}, {x, g.max().y + 5.0f * k}, fade(kSoft, 0.7f * alpha), 1.4f * k);
            const bool last = t > s.length - 30.0;
            text(std::to_string(minute) + (last ? " min" : ""), {x, g.max().y + 6.0f * k}, 16.0f, kSoft, t < 30.0 ? Left : last ? Right : Middle);
        }
        // Now, through the ways out as well: what it crosses is open.
        const float foot = m->rows.max().y * k, live = m->timeX(s.seconds) * k;
        if (s.raid && m->preview) l->line({live, g.pos.y}, {live, g.max().y}, fade(kCream, 0.35f * alpha), 1.4f * k);
        l->line({now, g.max().y}, {now, foot}, fade(kCream, 0.16f * alpha), 1.4f * k); // faint behind the words, and a mark on each bar
        l->line({now, g.pos.y - 5.0f * k}, {now, g.max().y}, fade(kCream, 0.85f * alpha), 1.8f * k);
        l->rect({now - 6.0f * k, g.pos.y - 12.0f * k}, vec2(12.0f, 14.0f) * k, fade(kCream, alpha), 3.0f * k);
        // What it says there.
        const double t = m->now();
        const float water = m->water(t), later = m->water(std::min(t + 5.0, s.length));
        std::string says = "Water at " + metres(water) + (s.raid && !m->preview ? "" : later > water + 0.002f ? ", rising" : later < water - 0.002f ? ", falling" : "");
        if (m->preview) says = (s.raid ? "In " + clockText(t - s.seconds) : clockText(t)) + ": " + says;
        text(says, {g.pos.x, g.pos.y - 32.0f * k}, 18.0f, m->preview ? kCream : kSoft);
        if (std::string next = nextFlood(); !next.empty()) text(next, {g.max().x, g.pos.y - 32.0f * k}, 18.0f, kSoft, Right);
    }

    // The numbers on the curve: which is the next.
    std::string nextFlood() const {
        const ChartState& s = m->s;
        if (m->preview || s.sites.empty()) return {};
        if (!s.raid) return "1 to " + std::to_string(s.sites.size()) + ": the sites flood";
        for (size_t i = s.sites.size(); i-- > 0;)
            if (const double t = s.tide->reaches(s.sites[i].height, std::max(s.floodFrom, s.seconds)); t < s.length && (s.seconds < s.floodFrom || m->water(s.seconds) < s.sites[i].height)) return "Site " + std::to_string(i + 1) + " floods in " + clockText(t - s.seconds);
        return {};
    }

    // Without a Radio room: only what the tide table on the wall says.
    void waters() {
        const UiRect g = m->pixels(m->graph);
        text(m->s.untimed, g.pos, 19.0f, kSoft, Left, false, m->graph.size.x);
        for (int i = 0; i < 3; ++i) {
            const UiRect b = m->pixels(waterBox(*m, i));
            const bool on = std::abs(m->now() - waterTime(*m, i)) < 1.0, over = m->known && b.contains(m->cursor);
            drawSlice(*l, on ? "plate.png" : "button.png", on ? 22.0f : 20.0f, 0.5f * k, b, {1.0f, 1.0f, 1.0f, (on || over ? 1.0f : 0.8f) * alpha}, fade(on ? kCeramic : kTrack, alpha));
            static constexpr const char* kNames[] = {"At the start", "Low water", "High water"};
            text(kNames[i], b.center() - vec2(0.0f, 12.0f * k), 19.0f, on ? kInk : kCream, Middle, true);
        }
    }
    static UiRect waterBox(const Impl& m, int i) {
        const float w = m.graph.size.x / 3.0f;
        return {{m.graph.pos.x + w * static_cast<float>(i), m.graph.max().y - 38.0f}, {w - 6.0f, 42.0f}};
    }
    static double waterTime(const Impl& m, int i) { return i == 0 ? 0.0 : i == 1 ? 0.5 * (m.s.slackFrom + m.s.floodFrom) : m.s.length; }

    void ways() {
        const ChartState& s = m->s;
        if (s.ways.empty()) return;
        const Find under = m->find();
        const float high = m->rows.size.y / static_cast<float>(s.ways.size());
        const int nearest = m->nearest();
        for (size_t i = 0; i < s.ways.size(); ++i) {
            const ChartState::Way& w = s.ways[i];
            const vec2 at = (m->rows.pos + vec2(0.0f, high * static_cast<float>(i))) * k;
            const bool open = m->usable(w), found = under.what == Find::What::Way && under.index == i;
            const bool near = static_cast<int>(i) == nearest;
            if (found || near) l->rect(at - vec2(8.0f, 2.0f) * k, vec2(m->rows.size.x + 16.0f, high - 1.0f) * k, near ? fade(kPlayer, (found ? 0.30f : 0.20f) * alpha) : vec4(1.0f, 1.0f, 1.0f, 0.09f * alpha), 3.0f * k);
            const vec4 ink = open ? kPlayer : w.used ? fade(kSoft, 0.55f) : kSoft;
            icon(wl::sign(exitSign(w.kind)), at + vec2(11.0f, 14.0f) * k, 21.0f * k, ink);
            text(w.name, at + vec2(30.0f, 1.0f) * k, 19.0f, open || w.now ? kCream : kSoft, Left, open || w.now);
            const std::string status = m->statusThen(w);
            if (!w.used) {
                const std::string bearing = wayText(s.you, w.at);
                const float offset = 38.0f * k + measure(w.name, 19.0f, open || w.now).x;
                // A long boarding notice takes priority. Pointing at the row still shows the bearing.
                if (!s.security || offset + measure(bearing, 16.0f).x + measure(status, 18.0f).x <= (m->rows.size.x - 8.0f) * k)
                    text(bearing, at + vec2(offset, 3.0f * k), 16.0f, near ? kCream : kSoft);
            }
            text(status, at + vec2(m->rows.size.x, 1.0f) * k, 18.0f, open || w.now ? kPlayer : kSoft, Right);
            if (!s.times) continue;
            const float y = at.y + std::min(28.0f, high - 7.0f) * k, h = 5.0f * k;
            l->rect({at.x, y}, {m->rows.size.x * k, h}, {1.0f, 1.0f, 1.0f, 0.10f * alpha}, 2.0f * k);
            const auto mark = [&] { l->rect({m->timeX(m->now()) * k - 1.0f * k, y - 3.0f * k}, vec2(2.0f, 11.0f) * k, fade(kCream, alpha)); };
            if (w.from >= kNever || w.used) {
                mark();
                continue;
            }
            const float a = m->timeX(w.from) * k, b = m->timeX(std::min(w.to, s.length)) * k;
            l->rect({a, y}, {std::max(b - a, 2.0f * k), h}, fade(w.kind == ExitKind::Hatch && !w.open ? kSoft : kPlayer, (open ? 1.0f : 0.62f) * alpha), 2.0f * k);
            mark();
        }
    }

    // What is under the hand, beside it.
    void readout(const UiRect& window) {
        if (!m->known || m->drag == Drag::Sheet || m->drag == Drag::Time || m->rest < 0.12f || !m->overSheet()) return;
        const ChartState& s = m->s;
        const Find f = m->find();
        vec2 where = m->world(m->cursor);
        std::string head;
        switch (f.what) {
        case Find::What::Way: where = s.ways[f.index].at, head = s.ways[f.index].name + (s.ways[f.index].status.empty() ? "" : ": " + m->statusThen(s.ways[f.index])); break;
        case Find::What::Mark: where = m->notes->marks()[f.index].at, head = signText(m->notes->marks()[f.index].sign); break;
        case Find::What::Pack: where = *s.pack, head = "Your lost pack"; break;
        case Find::What::Machine: where = s.machines[f.index].at, head = s.machines[f.index].name + (s.machines[f.index].heard ? ", about here" : ", on patrol"); break;
        case Find::What::You: where = s.you, head = s.raid ? "You" : "You start here"; break;
        default: break;
        }
        const float ground = m->sheet->height(where);
        std::vector<std::string> lines;
        if (!head.empty()) lines.push_back(head);
        std::string at = m->sheet->squareOf(where) + ", ground at " + metres(ground);
        lines.push_back(at);
        if (const std::string sea = m->sea(ground); !sea.empty()) lines.push_back(sea);
        if (f.what != Find::What::You) lines.push_back(wayText(s.you, where) + (s.raid ? " of you" : " of the start"));
        float w = 0.0f;
        for (size_t i = 0; i < lines.size(); ++i) w = std::max(w, measure(lines[i], 18.0f, i == 0).x);
        const vec2 e(w + 24.0f * k, (static_cast<float>(lines.size()) * 23.0f + 14.0f) * k);
        vec2 p = m->cursor + vec2(22.0f, 20.0f) * k;
        if (p.x + e.x > window.max().x) p.x = m->cursor.x - 18.0f * k - e.x;
        if (p.y + e.y > window.max().y) p.y = m->cursor.y - 16.0f * k - e.y;
        l->shadow(p + vec2(0.0f, 3.0f * k), e, {0.0f, 0.0f, 0.0f, 0.4f * alpha}, 4.0f * k, 9.0f * k);
        l->rect(p, e, fade({0.035f, 0.045f, 0.05f, 0.93f}, alpha), 4.0f * k, std::max(1.0f, k), {1.0f, 1.0f, 1.0f, 0.16f * alpha});
        for (size_t i = 0; i < lines.size(); ++i) text(lines[i], p + vec2(12.0f, 6.0f + 23.0f * static_cast<float>(i)) * k, 18.0f, i == 0 ? kCream : kSoft, Left, i == 0);
    }
};

// The whole screen: it keeps the mouse from the game.
struct ChartPage::Impl::Page : UiNode {
    explicit Page(Impl& m) {
        layout.absolute = true;
        setSize(percent(100), percent(100)).setModal(true).setBlocksInput(true);
        onBack([&m] {
            if (m.open) m.leave();
            return true;
        });
        setVisible(false);
    }
    const char* typeName() const override { return "chart_page"; }
};

// --- The hand ---------------------------------------------------------------------------------

void ChartPage::Impl::mouse(Input& in, float dt) {
    const vec2 p = in.mousePosition();
    if (p != hand || in.mouseDelta() != vec2(0.0f) || in.rawPressed(MouseButton::Left) || in.rawPressed(MouseButton::Right)) { // it shows nothing until you move it
        if (glm::length(p - cursor) > 0.5f) rest = 0.0f;
        known = true;
        cursor = hand = p;
    }
    rest += dt;
    if (in.rawWheelDelta() != 0.0f && pixels(window).contains(p)) {
        zoomLeft += in.rawWheelDelta() * 0.24f;
        goal.reset();
    }
    const UiRect scale{graph.pos - vec2(8.0f, 16.0f), {graph.size.x + 16.0f, graph.size.y + 44.0f}};
    if (in.rawPressed(MouseButton::Left)) {
        from = last = p;
        drag = Drag::Press;
        for (size_t i = 0; i + 1 < kSigns; ++i)
            if (pixels(signBox(i)).contains(p)) sign = static_cast<Sign>(i), uiCue("ui_click");
        if (s.tide && s.times && pixels(scale).contains(p)) drag = Drag::Time;
        if (s.tide && !s.times)
            for (int i = 0; i < 3; ++i)
                if (pixels(Canvas::waterBox(*this, i)).contains(p)) preview = Canvas::waterTime(*this, i), uiCue("ui_click");
        if (const int r = row(); r >= 0) goal = sheet->toSheet({s.ways[static_cast<size_t>(r)].at.x, 0.0f, s.ways[static_cast<size_t>(r)].at.y});
    }
    if (drag == Drag::Time) put(p.x / k);
    if (drag == Drag::Press && pixels(window).contains(from) && glm::length(p - from) > kClick * k) drag = Drag::Sheet;
    if (drag == Drag::Sheet) {
        view.pan(p - last);
        goal.reset();
    }
    last = p;
    if (!in.rawHeld(MouseButton::Left)) {
        if (drag == Drag::Press && pixels(window).contains(from) && pixels(window).contains(p)) mark(sign, p);
        if (drag == Drag::Time && s.raid) preview.reset(); // back to what is
        drag = Drag::None;
    }
    if (in.rawPressed(MouseButton::Right) && pixels(window).contains(p) && !rub(p)) mark(Sign::Course, p);
}

void ChartPage::Impl::gamepad(Input& in, float dt) {
    if (!known) cursor = raid ? at(s.you) : pixels(window).center();
    known = true;
    const vec2 stick = in.leftStick();
    const float push = glm::length(stick);
    const UiRect w = pixels(window);
    vec2 to = cursor + stick * push * (720.0f * k * dt);
    const vec2 kept = glm::clamp(to, w.pos + 24.0f * k, w.max() - 24.0f * k);
    if (to != kept) view.pan(kept - to); // at the edge the sheet moves on
    if (push > 0.0f) rest = 0.0f, goal.reset();
    cursor = kept;
    if (const vec2 pan = in.rightStick(); glm::length(pan) > 0.0f) view.pan(-pan * (900.0f * k * dt)), goal.reset();
    const float zoom = in.rightTrigger() - in.leftTrigger();
    if (std::abs(zoom) > 0.05f) zoomLeft += zoom * 2.2f * dt;
    rest += dt;
    if (in.pressed(SDL_GAMEPAD_BUTTON_SOUTH)) mark(sign, cursor);
    if (in.pressed(SDL_GAMEPAD_BUTTON_WEST)) rub(cursor);
    if (in.pressed(SDL_GAMEPAD_BUTTON_NORTH)) mark(Sign::Course, cursor);
    const int turn = (in.pressed(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? 1 : 0) - (in.pressed(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) ? 1 : 0);
    if (turn != 0) sign = static_cast<Sign>((static_cast<int>(sign) + turn + static_cast<int>(kSigns) - 1) % (static_cast<int>(kSigns) - 1)), uiCue("ui_move");
    const float time = (in.held(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ? 1.0f : 0.0f) - (in.held(SDL_GAMEPAD_BUTTON_DPAD_LEFT) ? 1.0f : 0.0f);
    if (s.tide && s.times && time != 0.0f) preview = math::clamp(now() + static_cast<double>(time * dt) * 240.0, s.raid ? s.seconds : 0.0, s.length);
    if (s.tide && !s.times && (in.pressed(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || in.pressed(SDL_GAMEPAD_BUTTON_DPAD_LEFT))) {
        int i = 0;
        for (int n = 0; n < 3; ++n)
            if (std::abs(now() - Canvas::waterTime(*this, n)) < 1.0) i = n;
        preview = Canvas::waterTime(*this, math::clamp(i + static_cast<int>(time), 0, 2));
    }
    if (in.pressed(SDL_GAMEPAD_BUTTON_DPAD_UP)) goal = sheet->toSheet({s.you.x, 0.0f, s.you.y}), cursor = w.center();
}

void ChartPage::Impl::step(Input& in, float dt) {
    raid = s.raid;
    const bool padNow = in.lastDevice() == InputDevice::Gamepad;
    if (padNow != pad) known = false, drag = Drag::None;
    pad = padNow;
    arrange();
    age += dt;
    time += dt;
    messageLeft = std::max(messageLeft - dt, 0.0f);
    if (preview && s.raid && *preview < s.seconds) preview = s.seconds; // it can't show what has been
    if (pad) gamepad(in, dt);
    else mouse(in, dt);
    for (size_t i = 0; i + 1 < kSigns; ++i)
        if (in.pressed(static_cast<Key>(SDL_SCANCODE_1 + static_cast<int>(i)))) sign = static_cast<Sign>(i), uiCue("ui_move");
    if (in.pressed(SDL_SCANCODE_SPACE)) goal = sheet->toSheet({s.you.x, 0.0f, s.you.y});
    if (std::abs(zoomLeft) > 1e-4f) {
        const float part = zoomLeft * (1.0f - std::exp(-16.0f * dt));
        zoomLeft -= part;
        view.zoomAt(pixels(window).contains(cursor) && known ? cursor : pixels(window).center(), std::exp(part));
    }
    if (goal) {
        const vec2 mid = view.toSheet(view.window().center());
        view.centre(mid + (*goal - mid) * (1.0f - std::exp(-12.0f * dt)));
        const vec2 there = view.toSheet(view.window().center());
        if (glm::length(there - mid) < 0.25f) goal.reset(); // there, or as near as the edge lets it
    }
    setText(*hints, pad && !s.tide ? "A  mark     X  erase     Y  course\nTriggers  zoom     LB RB  pick a mark\nB  close" : pad ? "A  mark     X  erase     Y  course\nTriggers  zoom     LB RB  pick a mark\nD-pad  tide, you     B  close"
                        : "Click  mark     Right click  course, erase\nDrag, wheel  move, zoom     Space  find you\n1 to 6  pick a mark     M or Esc  close");
}

// --- From outside -----------------------------------------------------------------------------

void ChartPage::build(Scene& scene, ChartNotes& notes, std::function<void()> closed, std::function<void()> changed) {
    m = std::make_shared<Impl>();
    m->ui = &scene.ui();
    m->notes = &notes;
    m->closed = std::move(closed);
    m->changed = std::move(changed);
    m->page = &scene.ui().root().add<Impl::Page>(*m);
    m->page->add<Impl::Canvas>(*m);
    m->hints = &m->page->add<KeyHints>();
    m->hints->size = 17.0f;
    for (size_t i = 0; i < kSigns; ++i) m->signs[i] = art(std::string("map/mark_") + signFile(static_cast<Sign>(i)) + ".png");
    m->arrow = art("map/you.png");
    m->look = art("map/look.png");
}

void ChartPage::prepare(std::shared_ptr<const ChartSheet> sheet, Renderer& renderer) {
    m->sheet = std::move(sheet);
    if (!m->sheet) return;
    m->paper = renderer.loadTextureAsync("ui/" + m->sheet->picture());
    m->levels = renderer.loadTextureAsync("ui/" + m->sheet->levels(), false);
}

void ChartPage::show(std::shared_ptr<const ChartSheet> sheet) { m->sheet = std::move(sheet); }

bool ChartPage::ready() const { return m && m->sheet; }
bool ChartPage::visible() const { return m && m->open; }

void ChartPage::open(bool atOnce) {
    if (!ready() || m->open) return;
    m->open = true;
    m->age = atOnce ? 10.0f : 0.0f;
    m->known = false;
    m->rest = 0.0f;
    m->drag = Impl::Drag::None;
    m->messageLeft = 0.0f;
    m->arrange();
    m->ui->setFocus(nullptr);
    m->page->show(UiTransition::Fade, atOnce ? 0.0f : 0.08f);
    uiCue("pack_open");
}

void ChartPage::close() {
    if (m) m->shut();
}

void ChartPage::update(Input& input, const ChartState& s, float dt) {
    if (!visible()) return;
    m->s = s;
    if (!s.raid && !s.times && !m->preview) m->preview = 0.0;
    m->step(input, dt);
}

ChartView& ChartPage::view() { return m->view; }
const std::shared_ptr<const ChartSheet>& ChartPage::sheet() const { return m->sheet; }
void ChartPage::preview(std::optional<double> seconds) { m->preview = seconds; }
std::optional<double> ChartPage::previewed() const { return m->preview; }
UiRect ChartPage::timeline() const { return m->pixels(m->graph); }
void ChartPage::point(vec2 pixel) {
    m->cursor = pixel;
    m->known = true;
    m->rest = 1.0f;
}

} // namespace wl
