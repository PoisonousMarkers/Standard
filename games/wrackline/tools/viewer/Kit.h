#pragma once
#include "GunParts.h"
#include "Looks.h"

namespace wl::viewer {

// Preview only. No campaign, ownership, or save data.
class Kit {
public:
    Kit() = default;
    Kit(const Kit&) = delete; // GunLoadout references our local tuning
    Kit& operator=(const Kit&) = delete;
    void init();
    int count() const;
    const char* label(int row) const;
    int choices(int row) const;
    std::string name(int row, int option) const;
    int selected(int row) const;
    void select(int row, int option);

    const Tuning& tuning() const { return m_tuning; }
    const GunLoadout& loadout() const { return m_loadout; }
    int primary() const { return std::max(0, m_index[Primary] - 1); }
    Dress appearance() const;
    void bind(World& world, const Art& art, PlayerModel& model);
    void apply(PlayerPose& p) const;
    void dress(PlayerModel& model);
    void parts(PlayerModel& model);

private:
    enum Row { Preset, Primary, Level, Barrel, Magazine, Sight, Stock,
               Secondary, Level2, Barrel2, Magazine2, Sight2, Stock2,
               Armour, Backpack, Boots, Look };
    static constexpr int Rows = Look + static_cast<int>(kLookSlots);
    struct Option { std::string name, id; };
    using Options = std::vector<Option>;
    std::array<Options, Rows> m_options;
    std::array<int, Rows> m_index{};
    LookData m_looks;
    Tuning m_tuning;
    GunLoadout m_loadout{m_tuning};
    GunParts m_parts;
    void preset(int index);
    void weapon(int row);
};

} // namespace wl::viewer
