#include "UpgradeScreen.h"
#include "Fittings.h"
#include "GunMods.h"
#include <algorithm>
#include <cctype>
#include <cstdio>

namespace wl {

namespace {
constexpr vec2 kGunSlot(172.0f, 132.0f);
constexpr float kSpace = 18.0f, kNumber = 150.0f;

UiLabel& column(UiNode& row, float size, vec4 colour, bool bold = false) {
    UiLabel& l = label(row, "", size, colour, bold);
    l.setAlign(TextAlign::Right).setWidth(px(kNumber));
    l.wrap = false;
    return l;
}
std::string withUnit(const SheetRow& r, float v) {
    char b[48];
    const bool close = r.unit.empty() || r.unit == "°" || r.unit == "%";
    std::snprintf(b, sizeof(b), "%.*f%s%s", r.decimals, static_cast<double>(v), close ? "" : " ", r.unit.c_str());
    return b;
}
} // namespace

struct UpgradeScreen::Impl {
    struct GunSlotBox : SlotBox { // the plate shows which one you look at
        bool chosen = false;
        GunSlotBox() : SlotBox(kGunSlot) {}
        const char* typeName() const override { return "gun_slot"; }
        void draw(UiContext& ctx, UiDrawList& list, const UiPaint& p) override {
            SlotBox::draw(ctx, list, p);
            if (chosen) list.rect(p.rect.pos, p.rect.size, vec4(0.0f), 6.0f * p.scale, 3.0f * p.scale, {vec3(kCream), p.opacity});
        }
    };
    struct Shelf { // guns beside each other under one heading
        UiLabel* head = nullptr;
        UiNode* row = nullptr;
        std::vector<GunSlotBox*> boxes;
        std::vector<Slot> slots;
    };
    struct Change {
        UiNode* row;
        UiLabel *name, *from, *to;
    };
    struct Price {
        UiNode* row;
        Picture* image;
        UiLabel *name, *count;
        std::string of;
    };

    UpgradeScreen* screen = nullptr;
    UiContext* ui = nullptr;
    Home* home = nullptr;
    Town* town = nullptr;
    std::unique_ptr<GunLoadout> gun; // works out the numbers, with the parts on it
    bool shown = false, wantFocus = false;
    Slot chosen{Where::Storage, -1};

    Shelf along, stored;
    UiLabel *none = nullptr, *what = nullptr, *head = nullptr, *now = nullptr, *then = nullptr, *costs = nullptr, *why = nullptr;
    ItemPlate plate;
    std::array<UiLabel*, kMostLevel> marks{};
    std::vector<Change> changes;
    std::vector<Price> prices;
    UiNode *changeBox = nullptr, *priceBox = nullptr, *some = nullptr;
    UiButton* act = nullptr;

    bool isGun(const Stack& s) const { return !s.empty() && weaponOf(s.item) >= 0; }
    Stack* at(const Slot& s) {
        Store* from = home->store(s.where);
        return from && from->valid(s.index) && isGun(from->slots[static_cast<size_t>(s.index)]) ? &from->slots[static_cast<size_t>(s.index)] : nullptr;
    }
    std::vector<Slot> gunsIn(std::initializer_list<Where> places) {
        std::vector<Slot> out;
        for (const Where w : places) {
            const Store& s = *home->store(w);
            for (size_t i = 0; i < s.slots.size(); ++i)
                if (isGun(s.slots[i])) out.push_back({w, static_cast<int>(i)});
        }
        return out;
    }

    // --- Doing it ---
    bool buysTable() const { return !town->hasTable() && town->data().gunLevels.ready(); }
    void run() {
        if (buysTable()) return done(town->buyTable());
        Stack* s = at(chosen);
        if (!s) return;
        Stack want = *s;
        ++want.level;
        const Can can = town->raise(*s);
        if (can) { // what was paid may have moved it
            const Stack* there = at(chosen);
            for (const Slot& o : gunsIn({Where::Kit, Where::Pack, Where::Storage}))
                if ((!there || !(*there == want)) && *at(o) == want) chosen = o, there = at(o);
        }
        done(can);
    }
    void done(const Can& can) {
        if (!can) {
            if (screen->say) screen->say(can.why);
        } else if (screen->changed) {
            screen->changed();
        }
        refresh();
    }

    // --- Showing it ---
    void showShelf(Shelf& shelf, std::vector<Slot> slots) {
        shelf.slots = std::move(slots);
        shelf.head->setVisible(!shelf.slots.empty());
        shelf.row->setVisible(!shelf.slots.empty());
        while (shelf.boxes.size() < shelf.slots.size()) {
            GunSlotBox& b = shelf.row->add<GunSlotBox>();
            const size_t i = shelf.boxes.size();
            b.onFocus([this, &shelf, i](bool on) {
                if (on && i < shelf.slots.size()) chosen = shelf.slots[i];
            });
            b.onClick([this, &shelf, i] {
                if (i < shelf.slots.size()) chosen = shelf.slots[i];
                ui->setFocus(act);
            });
            shelf.boxes.push_back(&b);
        }
        for (size_t i = 0; i < shelf.boxes.size(); ++i) {
            GunSlotBox& b = *shelf.boxes[i];
            b.setVisible(i < shelf.slots.size());
            if (i >= shelf.slots.size()) continue;
            b.show(home->data(), *at(shelf.slots[i]));
            b.chosen = shelf.slots[i] == chosen;
        }
    }
    GunNumbers numbers(const Stack& s, int level) {
        const int id = weaponOf(s.item);
        gun->setLevels(town->data().gunLevels); // the file may have been read again
        gun->setLevel(id, level);
        for (size_t slot = 0; slot < kSlotCount; ++slot) gun->fit(id, static_cast<GunSlot>(slot), "");
        for (const std::string& m : s.mods)
            if (const GunMod* mod = gun->catalog().find(m)) gun->fit(id, mod->slot, m);
        return gun->numbers(id);
    }
    void showChanges(const std::vector<SheetChange>& list) {
        for (size_t i = 0; i < std::max(list.size(), changes.size()); ++i) {
            if (i >= changes.size()) {
                UiNode& row = changeBox->add<UiNode>();
                row.row().setGap(10.0f);
                UiLabel& name = label(row, "", 20.0f, kCream);
                name.setWidth(fill());
                UiLabel &from = column(row, 20.0f, kSoft), &to = column(row, 20.0f, kCream, true);
                changes.push_back({&row, &name, &from, &to});
            }
            Change& c = changes[i];
            c.row->setVisible(i < list.size());
            if (i >= list.size()) continue;
            setText(*c.name, list[i].from.name);
            setText(*c.from, withUnit(list[i].from, list[i].from.value));
            setText(*c.to, withUnit(list[i].from, list[i].to));
        }
    }
    void showPrice(const GunLevels::Cost* cost) {
        size_t n = 0;
        const auto line = [&](const std::string& item, const std::string& name, i64 have, i64 want) {
            if (n >= prices.size()) {
                UiNode& row = priceBox->add<UiNode>();
                row.row().setAlign(UiAlign::Center).setGap(10.0f);
                Picture& image = picture(row, nullptr, vec2(32.0f));
                UiLabel& text = label(row, "", 19.0f, kCream);
                text.setWidth(fill());
                prices.push_back({&row, &image, &text, &column(row, 19.0f, kCream, true), {}});
            }
            Price& p = prices[n++];
            p.row->setVisible(true);
            if (p.of != name) {
                p.of = name;
                p.image->image = item.empty() ? sign("chits") : pictureOf(item);
                p.image->tint = item.empty() ? kSoft : vec4(1.0f);
            }
            setText(*p.name, name);
            setText(*p.count, std::to_string(have) + " / " + std::to_string(want));
            p.name->color = p.count->color = have >= want ? kCream : kSoft;
        };
        if (cost) {
            for (const Amount& a : cost->parts) {
                const ItemDef* d = home->data().find(a.item);
                line(a.item, d ? d->name : a.item, town->holdings().count(a.item), a.count);
            }
            std::string coins = town->data().rules.coins;
            if (!coins.empty()) coins[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(coins[0])));
            if (cost->money > 0) line("", coins, town->money(), cost->money);
        }
        for (; n < prices.size(); ++n) prices[n].row->setVisible(false);
    }
    void refresh() {
        const std::vector<Slot> with = gunsIn({Where::Kit, Where::Pack}), rest = gunsIn({Where::Storage});
        if (!at(chosen)) chosen = !with.empty() ? with.front() : !rest.empty() ? rest.front() : Slot{Where::Storage, -1};
        showShelf(along, with);
        showShelf(stored, rest);
        none->setVisible(with.empty() && rest.empty());

        const GunLevels& levels = town->data().gunLevels;
        const Stack* s = at(chosen);
        const bool table = buysTable();
        some->setVisible(s != nullptr || table);
        if (!s && !table) return;
        plate.box->setVisible(s != nullptr);
        if (s) plate.show(home->data().find(s->item), fullName(home->data(), *s), aboutItem(home->data(), *s), whatItDoes(home->data(), *s));
        for (int l = 1; l <= kMostLevel; ++l) {
            UiLabel& mark = *marks[static_cast<size_t>(l - 1)];
            mark.parent()->setVisible(s != nullptr);
            const bool on = s && l <= s->level;
            flat(mark, on ? kCream : kTrack, 4.0f);
            mark.color = on ? kInk : kSoft;
        }

        const bool top = s && s->level >= kMostLevel;
        std::vector<SheetChange> list;
        if (s && levels.ready()) list = top ? compare(numbers(*s, 1), numbers(*s, s->level)) : compare(numbers(*s, s->level), numbers(*s, s->level + 1));
        setText(*head, !s ? "" : top ? "What its levels brought" : std::string("Level ") + levelName(s->level + 1) + " brings");
        setText(*now, !s ? "" : top ? "Level I" : "Now");
        setText(*then, !s ? "" : std::string("Level ") + levelName(top ? s->level : s->level + 1));
        showChanges(list);

        const bool gunCost = s && !top && s->free == 0 && levels.ready();
        const GunLevels::Cost* cost = table ? &levels.table : gunCost ? &levels.cost(weaponOf(s->item), s->level + 1) : nullptr;
        setText(*costs, table ? "First the upgrade table itself. It is bought once" : cost ? "What it costs" : "");
        showPrice(cost);
        const Can can = table ? town->canBuyTable() : town->canRaise(*s);
        setText(*act, table ? "Buy the upgrade table" : top ? "Highest level" : std::string("Raise to level ") + levelName(s->level + 1));
        act->style.normal.text = act->style.hover.text = act->style.focused.text = act->style.pressed.text = can ? kInk : kInkSoft;
        setText(*why, can.why);
    }

    void build(UiNode& body) {
        UiNode& all = body.add<Coupled>();
        all.row().setGap(kSpace).setHeight(fill());

        UiPanel& left = all.add<UiPanel>();
        left.setPadding(UiEdges(26.0f, 18.0f)).setGap(12.0f).setWidth(fill()).setHeight(percent(100));
        panelLook(left);
        what = &label(left, "A level belongs to one gun: it goes where the gun goes, and is lost with it. Its parts have nothing to do with it.", 19.0f, kSoft);
        none = &label(left, "You have no gun at home. The Gun bench builds them, and the gunsmith sells one now and then.", 20.0f, kCream);
        UiScrollView& view = left.add<UiScrollView>();
        flat(view, vec4(0.0f), 0.0f);
        view.setHeight(fill()).setGap(10.0f);
        const auto shelf = [&](Shelf& s, const char* name) {
            s.head = &label(view, name, 20.0f, kCream, true);
            s.row = &view.add<UiNode>();
            s.row->row().setWrap().setGap(kGap);
        };
        shelf(along, "You take along");
        shelf(stored, "In the storage");

        UiPanel& right = all.add<UiPanel>();
        right.setPadding(UiEdges(26.0f, 18.0f)).setWidth(percent(46.0f)).setHeight(percent(100));
        panelLook(right);
        some = &right.add<UiNode>();
        some->setGap(9.0f).setHeight(fill());
        plate.build(*some, 150.0f, 28.0f, 18.0f);
        UiNode& row = some->add<UiNode>();
        row.row().setGap(8.0f);
        for (int l = 1; l <= kMostLevel; ++l) {
            UiLabel& mark = label(row, levelName(l), 19.0f, kSoft, true);
            mark.setAlign(TextAlign::Center).setPadding(UiEdges(4.0f, 3.0f)).setWidth(px(58.0f));
            marks[static_cast<size_t>(l - 1)] = &mark;
        }
        UiNode& title = some->add<UiNode>();
        title.row().setAlign(UiAlign::End).setGap(10.0f);
        head = &label(title, "", 21.0f, kCream, true);
        head->setWidth(fill());
        now = &column(title, 17.0f, kSoft);
        then = &column(title, 17.0f, kSoft);
        changeBox = &some->add<UiNode>();
        changeBox->setGap(4.0f);
        some->add<UiNode>().setHeight(fill());
        costs = &label(*some, "", 20.0f, kCream, true);
        priceBox = &some->add<UiNode>();
        priceBox->setGap(4.0f);
        act = &button(*some, "", 23.0f);
        ceramicLook(act->style);
        act->setId("home_raise");
        act->onClick([this] { run(); });
        act->onBack([this] { // a step back, to the gun
            for (Shelf* s : {&along, &stored})
                for (size_t i = 0; i < s->slots.size(); ++i)
                    if (s->slots[i] == chosen) return ui->setFocus(s->boxes[i]), true;
            return false;
        });
        why = &label(*some, "", 19.0f, kSoft);
        why->setHeight(px(24.0f));
    }
};

void UpgradeScreen::build(Scene& scene, Home& home, Town& town, const Tuning& tuning, UiNode& parent) {
    m = std::make_shared<Impl>();
    m->screen = this;
    m->ui = &scene.ui();
    m->home = &home;
    m->town = &town;
    m->gun = std::make_unique<GunLoadout>(tuning);
    GunModCatalog parts;
    std::string error;
    if (parseGunMods(parts, assets::readText("data/gun_mods.json").value_or(std::string()), &error)) m->gun->setCatalog(std::move(parts));
    else SD_WARN("{}", error);
    m->build(parent);
}

void UpgradeScreen::show(bool shown) {
    if (!m) return;
    m->shown = m->wantFocus = shown;
    if (shown) m->refresh();
}

void UpgradeScreen::update() {
    if (!m || !m->shown) return;
    m->refresh();
    if (!std::exchange(m->wantFocus, false)) return; // once the layout knows where things are
    for (Impl::Shelf* s : {&m->along, &m->stored})
        for (size_t i = 0; i < s->slots.size(); ++i)
            if (s->slots[i] == m->chosen) return m->ui->setFocus(s->boxes[i]);
    m->ui->setFocus(m->act);
}

} // namespace wl
