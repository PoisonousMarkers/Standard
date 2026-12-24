#include "LedgerScreen.h"
#include "Fittings.h"
#include "Sheet.h"
#include "UiSounds.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace wl {

namespace {
constexpr const char* kForm = "form";
constexpr float kSpace = 18.0f;
constexpr float kReadAfter = 0.5f;               // s that a sheet is in front of you before it counts as read
constexpr float kRoll = 900.0f, kPageKey = 0.8f; // units a second with the stick; of what can be seen, for a key

// A sheet in the list. A blue dot: not read yet.
struct Entry : UiButton {
    std::string of;
    bool fresh = false, chosen = false;
    UiLabel *name, *from;
    Entry() {
        setPadding(UiEdges(18.0f, 7.0f, 34.0f, 8.0f));
        name = &label(*this, "", 21.0f, kCream);
        from = &label(*this, "", 16.0f, kSoft);
        name->wrap = from->wrap = false;
    }
    const char* typeName() const override { return "ledger_entry"; }
    void applyTheme(const UiTheme& theme) override {
        UiButton::applyTheme(theme);
        look();
    }
    void look() {
        chosen ? ceramicLook(style) : buttonLook(style);
        name->color = chosen ? kInk : kCream;
        from->color = chosen ? kInkSoft : kSoft;
    }
    void set(bool isChosen, bool isFresh) {
        fresh = isFresh;
        if (chosen != isChosen) chosen = isChosen, look();
    }
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
        UiButton::draw(ctx, list, p);
        const float s = p.scale;
        if (fresh) list.rect(p.rect.pos + vec2(p.rect.size.x - 25.0f * s, 0.5f * p.rect.size.y - 5.5f * s), vec2(11.0f * s), {vec3(kPlayer), p.opacity}, 5.5f * s, 1.5f * s, {vec3(kInk), p.opacity});
    }
};

// What can be written on the last sheet.
struct Choice : UiButton {
    const StoryEnding* of = nullptr;
    UiLabel *name, *gains, *costs, *state;
    Choice() {
        setPadding(UiEdges(18.0f, 13.0f)).setGap(5.0f);
        name = &label(*this, "", 23.0f, kCream, true);
        gains = &label(*this, "", 18.0f, kCream);
        costs = &label(*this, "", 18.0f, kCream);
        add<UiNode>().setHeight(fill());
        state = &label(*this, "", 17.0f, kSoft, true);
    }
    const char* typeName() const override { return "ledger_choice"; }
    void applyTheme(const UiTheme& theme) override {
        UiButton::applyTheme(theme);
        buttonLook(style);
    }
};

struct Dots : UiNode { // how far it is told
    size_t at = 0, of = 0;
    Dots() { setHeight(px(10.0f)).setBlocksInput(false); }
    const char* typeName() const override { return "dots"; }
    void draw(UiContext&, UiDrawList& list, const UiPaint& p) override {
        const float s = p.scale;
        for (size_t i = 0; i < of; ++i) list.rect(p.rect.pos + vec2(static_cast<float>(i) * 34.0f * s, 3.0f * s), vec2(26.0f, 4.0f) * s, {vec3(kCream), (i <= at ? 0.9f : 0.25f) * p.opacity}, 2.0f * s);
    }
};
} // namespace

struct LedgerScreen::Impl {
    LedgerScreen* screen = nullptr;
    UiContext* ui = nullptr;
    Story* story = nullptr;

    // --- The list ---
    UiScrollView* list = nullptr;
    std::string listed; // what the rows were made for
    std::vector<Entry*> entries;
    UiLabel* todo = nullptr;
    // --- The sheet ---
    UiLabel *heading = nullptr, *from = nullptr;
    UiScrollView* view = nullptr;
    SheetView* sheet = nullptr;
    UiNode* choices = nullptr;
    std::vector<Choice*> buttons;
    KeyHints* hints = nullptr;

    bool shown = false, wantFocus = false, pad = false;
    std::string now; // the id of what is in front of you
    float looked = 0.0f;
    const StoryEnding* sure = nullptr; // pressed once

    // --- An ending, over everything ---
    struct Telling {
        UiNode* all = nullptr;
        Picture* scene = nullptr;
        Title* title = nullptr;
        UiLabel* text = nullptr;
        UiNode* row = nullptr; // the last line of the register
        SheetView* last = nullptr;
        Dots* dots = nullptr;
        UiButton* on = nullptr;
        KeyHints* keys = nullptr;
        const StoryEnding* ending = nullptr;
        std::vector<std::string> steps;
        size_t at = 0;
        float time = 0.0f, since = 0.0f;
    } tale;

    Entry* entryOf(const std::string& id) const {
        for (Entry* e : entries)
            if (e->of == id) return e;
        return nullptr;
    }
    std::string sheetName(const std::string& id) const {
        const StorySheet* s = story->data().sheet(id);
        return s ? s->title : id == kForm ? story->data().form.title : "";
    }

    // All that lies on the table, in the order of the list: the last sheet, the register by its acts, then the notes.
    struct Group {
        std::string title, count;
        std::vector<std::string> ids;
    };
    std::vector<Group> groups() const {
        const StoryData& d = story->data();
        std::vector<Group> out;
        if (story->canSign()) out.push_back({"The last sheet", "", {kForm}});
        const auto have = [&](const std::string& id) { return std::find(story->sheets().begin(), story->sheets().end(), id) != story->sheets().end(); };
        // The act you are in is the one you look for.
        for (int act = std::min(story->act(), static_cast<int>(d.acts.size())); act >= 1; --act) {
            Group g{"Part " + std::to_string(act) + ":  " + d.acts[static_cast<size_t>(act - 1)], "", {}};
            int all = 0;
            for (const StorySheet& p : d.pages)
                if (p.act == act) {
                    ++all;
                    if (have(p.id)) g.ids.push_back(p.id);
                }
            g.count = std::to_string(g.ids.size()) + " of " + std::to_string(all);
            out.push_back(std::move(g));
        }
        Group notes{"Left on your table", "", {}};
        for (auto it = story->sheets().rbegin(); it != story->sheets().rend(); ++it)
            if (const StorySheet* s = d.sheet(*it); s && s->act == 0) notes.ids.push_back(*it);
        // Above the register: a note answers what you have just read, and would be missed under twenty-four pages.
        if (!notes.ids.empty()) out.insert(out.begin() + (story->canSign() ? 1 : 0), std::move(notes));
        return out;
    }
    void fillList() {
        const std::vector<Group> all = groups();
        std::string key;
        for (const Group& g : all) {
            key += g.title + g.count + "|";
            for (const std::string& id : g.ids) key += id + sheetName(id) + ",";
        }
        if (key == listed) return;
        listed = key;
        const Entry* had = nullptr;
        for (const Entry* e : entries)
            if (ui->focused() == e) had = e;
        list->clearChildren();
        entries.clear();
        for (const Group& g : all) {
            UiNode& head = list->add<UiNode>();
            head.row().setAlign(UiAlign::Center).setGap(10.0f).setMargin(UiEdges(4.0f, entries.empty() ? 0.0f : 14.0f, 6.0f, 2.0f));
            label(head, g.title, 19.0f, kCream, true).setWidth(fill());
            if (!g.count.empty()) label(head, g.count, 17.0f, kSoft).wrap = false;
            if (g.ids.empty()) label(*list, "Nothing yet.", 17.0f, kSoft).setMargin(UiEdges(4.0f, 0.0f, 0.0f, 4.0f));
            for (const std::string& id : g.ids) {
                const StorySheet* s = story->data().sheet(id);
                const StoryHand* h = s ? story->data().hand(s->by) : nullptr;
                Entry& e = list->add<Entry>();
                e.of = id;
                e.setId("ledger_" + id);
                wl::setText(*e.name, sheetName(id));
                wl::setText(*e.from, !s ? story->data().form.from : s->act > 0 ? s->from : h ? "From " + h->name : "");
                e.onFocus([this, id](bool on) {
                    if (on) lookAt(id);
                });
                e.onClick([this, id] { press(id); });
                entries.push_back(&e);
            }
        }
        if (had) ui->setFocus(entryOf(now));
    }

    void lookAt(const std::string& id) {
        if (now == id) return;
        now = id;
        looked = 0.0f;
        sure = nullptr;
        view->setScroll(0.0f);
    }
    // Enter on a sheet: on to one you have not read. On the last: to what can be written.
    void press(const std::string& id) {
        const bool here = now == id;
        lookAt(id);
        if (id == kForm) {
            if (!buttons.empty() && ui->focusVisible()) ui->setFocus(buttons.front());
            return;
        }
        if (!here || !ui->focusVisible()) return;
        story->read(id);
        if (const std::string next = firstUnread(); !next.empty()) ui->setFocus(entryOf(next));
        else if (story->canSign() && story->signedAs().empty()) ui->setFocus(entryOf(kForm));
        if (screen->changed) screen->changed();
    }
    std::string firstUnread() const {
        for (const std::string& id : story->sheets())
            if (story->unread(id)) return id;
        return {};
    }
    void choose(size_t i) {
        const StoryEnding* e = buttons[i]->of;
        if (!e) return;
        if (sure != e) {
            sure = e;
            uiCue("ui_move");
            return;
        }
        sure = nullptr;
        if (!story->sign(e->id)) return;
        if (screen->changed) screen->changed();
        begin(*e, 0);
    }

    // What there is to do next, in one or two lines.
    std::string next() const {
        const StoryData& d = story->data();
        const Town& town = story->town();
        if (story->canSign()) return story->signedAs().empty() ? "The count is open until you write on the last sheet." : "Signed. The town waits for the morning, and you can still write it again.";
        const int act = story->act(), missing = d.pagesUpTo(act) - story->pages();
        const Contract* on = nullptr;
        for (const Contract& c : town.data().contracts)
            if (c.opens == act + 1) on = &c;
        const Townsperson* who = on ? d.person(on->from) : nullptr;
        std::string text;
        if (missing > 0) text = "Still out there: " + std::to_string(missing) + (missing == 1 ? " page" : " pages") + " of this part. Look in safes, strongboxes, chart drawers and offices.";
        if (on && town.met(on->needs)) text += (text.empty() ? "" : "\n") + (who ? who->name : std::string("Somebody")) + " asks for something: the contract \"" + on->name + "\".";
        if (const int n = story->waiting(); n > 0) text += (text.empty() ? "" : "\n") + std::to_string(n) + (n == 1 ? " more page lies" : " more pages lie") + " in your storage. You can't make sense of " + (n == 1 ? "it" : "them") + " before that.";
        return text;
    }

    void refresh() {
        fillList();
        if (!now.empty() && !entryOf(now)) now.clear();
        if (now.empty() && !entries.empty()) {
            const std::string unread = firstUnread();
            lookAt(!unread.empty() ? unread : story->canSign() ? kForm : story->sheets().empty() ? entries.front()->of : story->sheets().back());
        }
        for (Entry* e : entries) e->set(e->of == now, e->of == kForm ? story->signedAs().empty() : story->unread(e->of));
        setText(*todo, next());

        const StoryData& d = story->data();
        const StorySheet* s = d.sheet(now);
        const StoryHand* by = s ? d.hand(s->by) : nullptr;
        const bool form = now == kForm;
        setText(*heading, sheetName(now));
        setText(*from, s ? (s->act > 0 ? s->from : by ? by->name : "") : form ? d.form.from : "");
        sheet->setVisible(!now.empty());
        sheet->of = form ? "" : now;
        sheet->least = std::max(view->rect().size.y - 26.0f, 100.0f);

        choices->setVisible(form);
        if (!form) sure = nullptr;
        const StoryEnding* about = nullptr;
        for (size_t i = 0; i < d.endings.size(); ++i) {
            while (buttons.size() <= i) {
                Choice& c = choices->add<Choice>();
                const size_t n = buttons.size();
                c.setWidth(fill()).setId("ledger_choice_" + std::to_string(n));
                c.onClick([this, n] { choose(n); });
                c.onBack([this] {
                    if (sure) return sure = nullptr, true;
                    ui->setFocus(entryOf(kForm));
                    return true;
                });
                buttons.push_back(&c);
            }
            Choice& c = *buttons[i];
            const StoryEnding& e = d.endings[i];
            c.of = &e;
            setText(*c.name, e.button);
            setText(*c.gains, e.gains);
            setText(*c.costs, e.costs);
            setText(*c.state, sure == &e ? (pad ? "A again, and Rhoda signs it" : "Press again, and Rhoda signs it") : story->signedAs() == e.id ? "This is what it says now" : story->seen(e.id) ? "You have written this before" : "");
            c.state->color = sure == &e ? kPlayer : kSoft;
            if (sure == &e || (!sure && (c.focused() || c.hovered()))) about = &e;
        }
        for (size_t i = 0; i < buttons.size(); ++i) {
            if (i >= d.endings.size()) buttons[i]->of = nullptr;
            buttons[i]->setVisible(i < d.endings.size());
        }
        const StoryEnding* was = d.ending(story->signedAs());
        sheet->line = form ? (about ? about->line : was ? was->line : "") : "";
        sheet->isSigned = form && was && (!about || about == was);

        const bool rolls = view->maxScroll() > 1.0f;
        std::string keys;
        if (form) keys = pad ? "A  choose" : "Enter  choose";
        else if (!firstUnread().empty()) keys = pad ? "A  next one you have not read" : "Enter  next one you have not read";
        if (rolls) keys += (keys.empty() ? "" : "     ") + std::string(pad ? "Right stick  roll the sheet" : "Page Down  roll the sheet");
        setText(*hints, keys);
    }

    // --- An ending ---
    void begin(const StoryEnding& e, size_t step) {
        Telling& t = tale;
        t.ending = &e;
        t.steps = story->steps(e);
        t.at = std::min(step, t.steps.size());
        t.time = 0.0f;
        t.scene->image = art(e.picture);
        t.title->setText(e.line);
        t.all->show(UiTransition::Fade, 0.7f);
        showStep();
        ui->setFocus(t.on);
    }
    void showStep() {
        Telling& t = tale;
        const bool end = t.at >= t.steps.size();
        t.since = 0.0f;
        setText(*t.text, end ? "" : t.steps[t.at]);
        t.text->setVisible(!end);
        t.row->setVisible(end);
        t.last->ending = t.ending;
        t.dots->at = t.at;
        t.dots->of = t.steps.size() + 1;
        setText(*t.on, end ? "Back to High Staithe" : "Go on");
    }
    void onward() {
        Telling& t = tale;
        if (t.since < 0.25f) return; // two presses for one
        if (t.at >= t.steps.size()) return finish();
        ++t.at;
        showStep();
    }
    void finish() {
        tale.all->hide(UiTransition::Fade, 0.4f);
        tale.ending = nullptr;
        ui->setFocus(nullptr);
        wantFocus = shown;
        if (screen->say) screen->say("Nothing is posted until the morning.");
    }
    void buildTelling() {
        Telling& t = tale;
        t.all = &ui->root().add<UiNode>();
        t.all->layout.absolute = true;
        t.all->setSize(percent(100), percent(100)).setModal(true).setBlocksInput(true).setId("ledger_ending");
        flat(*t.all, color::hex(0x0c1012, 1.0f), 0.0f);
        t.scene = &backdrop(*t.all, "", {0.5f, 0.5f});
        shade(*t.all, 0.60f); // enough for the words, and the picture stays a picture
        shade(*t.all, 0.80f, true);
        UiNode& side = t.all->add<UiNode>();
        side.anchorTo(anchor::BottomLeft, vec2(96.0f, -84.0f)).setWidth(px(1080.0f)).setGap(26.0f);
        t.title = &title(side, "", 40.0f, kCream);
        UiNode& words = side.add<UiNode>();
        words.setHeight(px(236.0f));
        t.text = &label(words, "", 28.0f, kCream);
        t.text->setWidth(px(860.0f));
        t.row = &words.add<UiNode>();
        t.row->setGap(14.0f);
        label(*t.row, "The last line of the register", 21.0f, kCream, true);
        t.last = &t.row->add<SheetView>();
        t.last->story = story;
        t.last->setWidth(percent(100));
        UiNode& foot = side.add<UiNode>();
        foot.row().setAlign(UiAlign::Center).setGap(24.0f);
        t.on = &button(foot, "", 23.0f);
        ceramicLook(t.on->style);
        t.on->setWidth(px(280.0f)).setId("ledger_on");
        t.on->onClick([this] { onward(); });
        t.dots = &foot.add<Dots>();
        t.dots->setWidth(fill());
        t.all->onBack([this] { // to the last line, and then out
            if (tale.at < tale.steps.size()) tale.at = tale.steps.size(), showStep();
            else finish();
            return true;
        });
        t.keys = &t.all->add<KeyHints>();
        t.keys->anchorTo(anchor::BottomRight, vec2(-28.0f, -22.0f));
        t.all->setVisible(false);
    }
    void updateTelling(float dt) {
        Telling& t = tale;
        t.time += dt;
        t.since += dt;
        // The picture comes nearer, too slowly to be seen moving.
        t.scene->scale = 1.0f + 0.05f * (1.0f - std::exp(-t.time / 60.0f));
        const float in = math::clamp((t.since - 0.05f) / 0.6f, 0.0f, 1.0f);
        t.text->opacity = t.row->opacity = in * in * (3.0f - 2.0f * in);
        setText(*t.keys, pad ? "A  go on     B  to the last line" : "Enter  go on     Esc  to the last line");
        if (ui->focused() != t.on) ui->setFocus(t.on);
    }

    void build(UiNode& body) {
        UiNode& all = body.add<Coupled>();
        all.row().setGap(kSpace).setHeight(fill());

        UiPanel& left = all.add<UiPanel>();
        left.setPadding(UiEdges(18.0f, 16.0f)).setGap(12.0f).setWidth(percent(30.0f)).setHeight(percent(100));
        panelLook(left);
        list = &left.add<UiScrollView>();
        flat(*list, vec4(0.0f), 0.0f);
        list->style.normal.accent = vec4(vec3(kCream), 0.35f);
        list->style.hover = list->style.pressed = list->style.focused = list->style.disabled = list->style.normal;
        list->setPadding(UiEdges(0.0f, 0.0f, 14.0f, 0.0f)).setGap(5.0f).setHeight(fill());
        todo = &label(left, "", 18.0f, kSoft);
        todo->setWidth(fill());

        UiPanel& right = all.add<UiPanel>();
        right.setPadding(UiEdges(24.0f, 16.0f)).setGap(12.0f).setWidth(fill()).setHeight(percent(100));
        panelLook(right);
        UiNode& head = right.add<UiNode>();
        head.row().setAlign(UiAlign::Center).setGap(18.0f);
        heading = &label(head, "", 27.0f, kCream, true);
        heading->wrap = false;
        from = &label(head, "", 19.0f, kSoft);
        from->setWidth(fill());
        hints = &head.add<KeyHints>();
        view = &right.add<UiScrollView>();
        flat(*view, vec4(0.0f), 0.0f);
        view->style.normal.accent = vec4(vec3(kCream), 0.45f);
        view->style.hover = view->style.pressed = view->style.focused = view->style.disabled = view->style.normal;
        view->setPadding(UiEdges(12.0f, 6.0f, 22.0f, 20.0f)).setHeight(fill());
        view->wheelSpeed = 90.0f;
        sheet = &view->add<SheetView>();
        sheet->story = story;
        choices = &right.add<UiNode>();
        choices->row().setGap(14.0f);
        choices->setVisible(false);
        buildTelling();
    }
};

void LedgerScreen::build(Scene& scene, Story& story, UiNode& parent) {
    m = std::make_shared<Impl>();
    m->screen = this;
    m->ui = &scene.ui();
    m->story = &story;
    m->build(parent);
}

void LedgerScreen::show(bool shown) {
    if (!m) return;
    m->shown = m->wantFocus = shown;
    m->sure = nullptr;
    if (!shown) return;
    // What is new comes first; else where you were.
    if (const std::string unread = m->firstUnread(); !unread.empty()) m->now.clear();
    m->refresh();
}

void LedgerScreen::update(Input& in, float dt) {
    if (!m) return;
    Impl& i = *m;
    i.pad = in.lastDevice() == InputDevice::Gamepad;
    if (telling()) return i.updateTelling(dt);
    if (!i.shown) return;
    i.refresh();
    if (std::exchange(i.wantFocus, false)) i.ui->setFocus(i.entryOf(i.now));

    const float seen = i.view->rect().size.y, stick = in.rightStick().y;
    float roll = std::abs(stick) > 0.15f ? stick * kRoll * dt : 0.0f;
    if (in.pressed(SDL_SCANCODE_PAGEDOWN)) roll += kPageKey * seen;
    if (in.pressed(SDL_SCANCODE_PAGEUP)) roll -= kPageKey * seen;
    if (roll != 0.0f) i.view->setScroll(math::clamp(i.view->scroll() + roll, 0.0f, i.view->maxScroll()));

    i.looked += dt;
    if (i.looked >= kReadAfter && i.story->unread(i.now)) {
        i.story->read(i.now);
        if (changed) changed();
    }
}

void LedgerScreen::dataChanged() {
    if (!m) return;
    m->listed.clear();
    for (Choice* b : m->buttons) b->of = nullptr;
    m->sure = nullptr;
    if (telling()) m->finish();
    m->tale.all->hide(UiTransition::None); // now, also if it was fading: its last line shows an ending that is gone
    m->tale.last->ending = nullptr;
}

bool LedgerScreen::telling() const { return m && m->tale.ending != nullptr; }
void LedgerScreen::tell(const std::string& ending, int step) {
    if (const StoryEnding* e = m ? m->story->data().ending(ending) : nullptr) m->begin(*e, static_cast<size_t>(std::max(step, 0)));
}
const std::string& LedgerScreen::reading() const {
    static const std::string none;
    return m ? m->now : none;
}
void LedgerScreen::read(const std::string& id) {
    if (m) m->lookAt(id), m->wantFocus = true;
}

} // namespace wl
