#include "Kit.h"

namespace wl::viewer {

void Kit::init() {
    loadTuning(m_tuning);
    GunModCatalog catalog;
    GunLevels levels;
    std::string error;
    if (!parseGunMods(catalog, assets::readText("data/gun_mods.json").value_or(""), &error)) SD_WARN("{}", error);
    if (!parseGunLevels(levels, assets::readText("data/gun_levels.json").value_or(""), &error)) SD_WARN("{}", error);
    m_loadout.setCatalog(std::move(catalog));
    m_loadout.setLevels(std::move(levels));
    m_options = {};
    m_options[Preset] = {{"Custom"}, {"Max Halyard"}, {"Market idle"}, {"Standard rifle"}, {"Light scout"}};
    m_options[Primary] = {{"Unarmed"}};
    m_options[Secondary] = {{"None"}};
    for (int gun = 0; gun < kWeaponCount; ++gun)
        for (int row : {Primary, Secondary}) m_options[row].push_back({weaponName(gun)});
    m_options[Armour] = {{"None"}, {"50 points"}, {"75 points"}};
    m_options[Backpack] = {{"None"}, {"Small"}, {"Standard"}, {"Big"}};
    m_options[Boots] = {{"Standard"}, {"Quiet"}};
    if (!m_looks.load(&error)) SD_WARN("{}", error);
    for (int row = Look; row < Rows; ++row) {
        for (const auto* c : m_looks.of(static_cast<LookSlot>(row - Look))) m_options[row].push_back({c->name, c->id});
        if (m_options[row].empty()) m_options[row].push_back({"Standard"});
    }
    preset(1);
}

int Kit::count() const { return Rows; }

const char* Kit::label(int row) const {
    static constexpr const char* names[] = {"Preset", "Primary", "Level", "Barrel", "Magazine", "Sight", "Stock",
        "Secondary", "Level 2", "Barrel 2", "Magazine 2", "Sight 2", "Stock 2", "Armour", "Backpack", "Boots"};
    static_assert(std::size(names) == Look);
    if (row < 0 || row >= Rows) return "";
    return row < Look ? names[row] : lookSlotName(static_cast<LookSlot>(row - Look));
}

int Kit::choices(int row) const {
    return row >= 0 && row < Rows ? static_cast<int>(m_options[row].size()) : 0;
}

std::string Kit::name(int row, int option) const {
    return option >= 0 && option < choices(row) ? m_options[row][option].name : "";
}

int Kit::selected(int row) const { return row >= 0 && row < Rows ? m_index[row] : 0; }

void Kit::weapon(int row) {
    const int gun = m_index[row] - 1;
    for (int r = row + 1; r <= row + 1 + static_cast<int>(kSlotCount); ++r) {
        Options& options = m_options[r];
        options.clear();
        m_index[r] = 0;
        if (gun < 0) options.push_back({"None"});
        else if (r == row + 1) {
            for (int level = 1; level <= kMostLevel; ++level) options.push_back({levelName(level)});
            m_index[r] = m_loadout.level(gun) - 1;
        } else {
            const auto slot = static_cast<GunSlot>(r - row - 2);
            options.push_back({m_loadout.catalog().has(gun, slot) ? "Standard" : "No slot"});
            for (const auto& mod : m_loadout.catalog().mods) {
                if (mod.slot != slot || !mod.isFor(gun)) continue;
                if (&mod == m_loadout.fitted(gun, slot)) m_index[r] = static_cast<int>(options.size());
                options.push_back({mod.title(), mod.id});
            }
        }
    }
}

void Kit::preset(int index) {
    m_index.fill(0);
    m_index[Preset] = index;
    for (int g = 0; g < kWeaponCount; ++g) {
        m_loadout.setLevel(g, 1);
        for (auto slot : m_loadout.catalog().slots[g]) m_loadout.fit(g, slot, "");
    }
    if (index == 1) {
        // The two guns packed by DemoAccount, including the long rear magazine.
        m_index[Primary] = kHalyard + 1;
        m_index[Secondary] = kKedge + 1;
        m_index[Armour] = 2;
        m_index[Backpack] = static_cast<int>(PlayerPose::Pack::Big);
        m_index[Boots] = 1;
        for (int gun : {kHalyard, kKedge}) m_loadout.setLevel(gun, kMostLevel);
        for (const char* id : {"halyard_barrel_brake_3", "halyard_magazine_long_3", "halyard_sight_magnified_3",
                               "kedge_barrel_far", "bodkin_magazine_long_3"}) {
            if (const auto* mod = m_loadout.catalog().find(id))
                for (int gun : {kHalyard, kKedge}) if (mod->isFor(gun)) m_loadout.fit(gun, mod->slot, id);
        }
    } else if (index == 3 || index == 4) {
        m_index[Primary] = 1 + (index == 3 ? kHalyard : kBodkin);
        m_index[Armour] = index == 3 ? 1 : 0;
        m_index[Backpack] = static_cast<int>(index == 3 ? PlayerPose::Pack::Standard : PlayerPose::Pack::Small);
    }
    weapon(Primary);
    weapon(Secondary);
}

void Kit::select(int row, int option) {
    if (option < 0 || option >= choices(row) || option == selected(row)) return;
    if (row == Preset && option != 0) return preset(option);
    m_index[Preset] = 0;
    const int previous = m_index[row];
    m_index[row] = option;
    if (row == Primary || row == Secondary) {
        // Pose has one frame per weapon ID. Exchange slots instead of drawing a duplicate.
        const int other = row == Primary ? Secondary : Primary;
        if (option && option == m_index[other]) m_index[other] = previous;
        if (m_index[Primary] == 0) {
            if (row == Primary) m_index[Secondary] = 0;
            else std::swap(m_index[Primary], m_index[Secondary]);
        }
        weapon(Primary);
        weapon(Secondary);
    } else if (row > Primary && row < Armour) {
        const int base = row < Secondary ? Primary : Secondary;
        const int gun = m_index[base] - 1;
        if (row == base + 1) m_loadout.setLevel(gun, option + 1);
        else m_loadout.fit(gun, static_cast<GunSlot>(row - base - 2), m_options[row][option].id);
    }
}

Dress Kit::appearance() const {
    Dress out;
    for (int row = Look; row < Rows; ++row) {
        if (m_options[row].empty()) continue;
        const size_t s = static_cast<size_t>(row - Look);
        const auto* choice = m_looks.find(static_cast<LookSlot>(s), m_options[row][m_index[row]].id);
        if (!choice) continue;
        if (s < kLookParts) {
            out.parts[s] = choice->model;
            out.trim[s] = choice->collection;
        } else out.colours[s - kLookParts] = choice->colour;
    }
    return out;
}

void Kit::apply(PlayerPose& p) const {
    p.has.fill(false);
    p.bare = m_index[Primary] == 0;
    p.gunLowered = p.bare;
    p.weapon = p.nextWeapon = primary();
    for (int row : {Primary, Secondary}) if (m_index[row]) p.has[m_index[row] - 1] = true;
    p.pack = static_cast<PlayerPose::Pack>(m_index[Backpack]);
    p.vest = p.vestMost = m_index[Armour] == 2 ? 75.0f : m_index[Armour] == 1 ? 50.0f : 0.0f;
    p.quietBoots = m_index[Boots] != 0;
    p.motion = m_tuning.motion;
    p.gun = gunLine(p.feet, p.crouch, p.yaw, p.pitch, p.side, p.weapon);
}

void Kit::bind(World& world, const Art& art, PlayerModel& model) {
    m_parts = GunParts{};
    m_parts.build(world, art, model);
}

void Kit::dress(PlayerModel& model) {
    model.setVisible(true);
    m_parts.setVisible(false); // clear stale attachments until the new pose
}

void Kit::parts(PlayerModel& model) {
    // Re-seat the inspected part, keeping the same loadout after the clip.
    const GunFrame& frame = model.gunFrame(primary());
    const auto* part = frame.change < 1.0f ? m_loadout.fitted(primary(), frame.changing) : nullptr;
    m_parts.pose(model, m_loadout, part ? part->id : "");
}

} // namespace wl::viewer
