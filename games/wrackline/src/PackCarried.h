#pragma once
// The real pack as a raid sees it, in place of StandInPack: what you wear and hold, the bag and the dry pouch.
// The lists the raid passes round are those of toJson(Things), so each thing knows where it was, whose it is and
// what is fitted to it.
#include "Pack.h"
#include "RaidParts.h"
#include <optional>

namespace wl {

class PackCarried : public Carried {
public:
    // Both must outlive it. The pack stays yours to change: Loot's own, say.
    PackCarried(Pack& pack, const LootData& data) : m_pack(pack), m_data(data) {}

    void clear() override;
    bool useUp(const std::string& id) override;
    int count(const std::string& id) const override { return m_pack.count(id); }
    // Back in its places where those are free, else wherever it goes, up to the slots and the weight.
    Json add(const Json& things) override;
    Json takeHome(Keeps keeps) override;
    Json rest() override;
    std::vector<std::string> describe(const Json& things) const override; // "Bolts x 7", one line for each item
    struct Line {
        std::string text, item; // the same, and what it is, for its picture
    };
    std::vector<Line> lines(const Json& things) const;
    bool readable(const Json& things) const override { return read(things).has_value(); }
    Json save() const override;
    bool load(const Json& j) override;

    // The raid's list as things, for Home::comeBack. Empty when it can't be read. An item the game no longer has is
    // left out.
    std::optional<Things> read(const Json& things) const;

private:
    Pack& m_pack;
    const LootData& m_data;
};

} // namespace wl
