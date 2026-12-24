#include "Compare.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wl {

namespace {
std::string say(const char* format, double v) {
    char b[48];
    std::snprintf(b, sizeof(b), format, v);
    return b;
}
} // namespace

std::vector<Fact> facts(const LootData& data, const Tuning& tuning, const Stack& s, const GunLevels* levels, const GunModCatalog* parts) {
    std::vector<Fact> out;
    const ItemDef* d = data.find(s.item);
    if (!d || s.empty()) return out;
    const auto add = [&](const char* name, const char* format, float v, int better) { out.push_back({name, say(format, v), v, better}); };
    if (d->kind == ItemKind::Gun) {
        if (const int id = weaponOf(d->id); id >= 0) {
            WeaponTuning w = tuning.weapons[static_cast<size_t>(id)];
            const bool raised = levels && levels->ready() && s.level > 1, changed = parts && !s.mods.empty();
            if (raised || changed) {
                GunLoadout it(tuning);
                if (raised) it.setLevels(*levels), it.setLevel(id, s.level);
                if (changed) it.setCatalog(*parts);
                for (const std::string& m : s.mods)
                    if (const GunMod* mod = it.catalog().find(m)) it.fit(id, mod->slot, m);
                w = it.weapon(id);
            }
            const float shot = w.damage * static_cast<float>(w.pellets), rate = 60.0f / static_cast<float>(std::max(w.stepsBetweenShots, 1));
            out.push_back({"Damage", w.pellets > 1 ? say("%.0f x ", w.pellets) + say("%.0f", w.damage) : say("%.0f", shot), shot, 1});
            add("Shots a second", "%.1f", rate, 1);
            add("On plates", "%.0f%%", w.plateDamage * 100.0f, 1);
            add("Full damage to", "%.0f m", w.falloffStart, 1);
            add("Magazine", "%.0f", static_cast<float>(w.magazine), 1);
            // The time for all of it, so that shell by shell can be compared.
            add("Reload", "%.1f s", w.shellByShell ? w.reload * static_cast<float>(w.magazine) : w.reload, -1);
            add("Heard from", "%.0f m", w.noise, -1);
        }
        add("Parts fitted", "%.0f", static_cast<float>(s.mods.size()), 0);
    } else if (d->kind == ItemKind::Pack) {
        add("Slots", "%.0f", static_cast<float>(d->slots), 1);
        add("Takes", "%.0f kg", d->most, 1);
    } else {
        if (!d->gain.empty()) out.push_back({d->kind == ItemKind::Mod ? "Gives" : "Does", d->gain, 0.0f, 0});
        if (!d->cost.empty()) out.push_back({"Costs", d->cost, 0.0f, 0});
        if (d->kind == ItemKind::Mod) {
            add("On the gun", "%+.1f kg", d->fittedKg, -1);
            return out;
        }
    }
    Stack one = s;
    one.count = 1;
    add("Weight", kgOf(data, one) < 0.095f ? "%.2f kg" : "%.1f kg", kgOf(data, one), -1);
    return out;
}

std::vector<Compared> compare(const std::vector<Fact>& a, const std::vector<Fact>& b) {
    std::vector<Compared> out;
    const auto in = [](const std::vector<Fact>& l, const std::string& name) { return std::find_if(l.begin(), l.end(), [&](const Fact& f) { return f.name == name; }); };
    for (const Fact& f : a) {
        Compared c{f.name, f.text, {}, 0};
        if (const auto g = in(b, f.name); g != b.end()) {
            c.other = g->text;
            if (f.text != g->text && std::abs(f.value - g->value) > 1.0e-4f) c.verdict = f.value > g->value ? f.better : -f.better;
        }
        out.push_back(std::move(c));
    }
    for (const Fact& g : b)
        if (in(a, g.name) == a.end()) out.push_back({g.name, {}, g.text, 0});
    return out;
}

std::vector<Stack> rivals(const LootData& data, const Pack& pack, const Stack& s) {
    std::vector<Stack> out;
    const ItemDef* d = data.find(s.item);
    if (!d) return out;
    for (int i = 0; i < Pack::kKitSlots; ++i) {
        const Stack& k = pack.kit.slots[static_cast<size_t>(i)];
        const ItemDef* e = k.empty() ? nullptr : data.find(k.item);
        if (!e) continue;
        if (d->kind == ItemKind::Mod) {
            if (!d->isFor(e->id)) continue;
            for (const std::string& m : k.mods)
                if (const ItemDef* part = data.find(m); part && part->part == d->part) out.push_back({m, 1});
        } else if (d->kind == e->kind && (d->kind == ItemKind::Gun || d->kind == ItemKind::Pack || d->kind == ItemKind::Tool || (d->kind == ItemKind::Wear && d->part == e->part))) {
            out.push_back(k);
        }
    }
    std::stable_partition(out.begin(), out.end(), [&](const Stack& r) { return r.item == s.item; });
    return out;
}

} // namespace wl
