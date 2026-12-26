#include "Campaign.h"
#include "DemoAccount.h"
#include "save/SaveSystem.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <random>
#include <set>

namespace wl {

namespace {
// Raised guns by item and level. The free kit's are never raised.
using Raised = std::map<std::pair<std::string, int>, int>;
void count(Raised& n, const Things& things, int each) {
    for (const Thing& t : things)
        if (t.stack.level > 1) n[{t.stack.item, t.stack.level}] += each * t.stack.count;
}
} // namespace

bool Campaign::Data::load(std::string* error) {
    loadRaidRules(rules);
    if (!items.load(error) || !market.load(items, error) || !looks.load(error) || !skills.load(error) || !story.load(market, error)) return false;
    const auto text = assets::readText("data/first_raids.json");
    if (text) return firsts.parse(*text, items, error);
    if (error) *error = "data/first_raids.json is missing";
    return false;
}

Campaign::Campaign(SaveSystem& saves, Data all, std::string slot)
    : data(std::move(all)), home(data.items), holdings(home), town(data.market, data.items, holdings), story(data.story, town, holdings), wardrobe(data.looks), skills(data.skills), first(data.firsts), m_saves(saves), m_slot(slot),
      m_file(saves, std::move(slot), {kVersion, 1, kVersion}) {
    m_file.add(home);
    m_file.add(townSection(town, [this] { return seed ? seed : (static_cast<u64>(std::random_device{}()) << 32 | std::random_device{}()); }));
    m_file.add(storySection(story));
    m_file.add(wardrobe.section());
    m_file.add(skillSection(skills));
    m_file.add({"raid",
                [this] {
                    Json j = profile.toJson();
                    j["boat"] = boat;
                    j["first"] = first.save();
                    return j;
                },
                [this](const Json& j, std::string* error) {
                    RaidProfile p;
                    std::string where;
                    if (!j.is_null() && (!RaidProfile::fromJson(j, p) || !fromSave(j, "boat", where))) {
                        if (error) *error = "the raid is damaged";
                        return false;
                    }
                    if (j.is_null()) first.startOver();
                    else if (!first.load(j.contains("first") ? j["first"] : Json())) {
                        if (error) *error = "the first raids are damaged";
                        return false;
                    }
                    p.home = Json::array();
                    profile = std::move(p);
                    boat = std::move(where);
                    return true;
                }});
}

// --- The file ---------------------------------------------------------------------------------

Campaign::File Campaign::open(std::string* note) {
    if (!m_file.exists()) return m_state = File::None;
    m_state = m_file.load(note) ? File::Read : File::Refused;
    if (m_state == File::Read) settle();
    return m_state;
}

void Campaign::settle() {
    // Every save writes both, so they agree. Should they ever not, what is at home counts, and it counts once.
    if (home.out() == profile.inRaid()) return;
    SD_WARN("the game's file has {}", home.out() ? "you out without a raid" : "a raid while you are at home");
    callOff();
}

bool Campaign::startNew(std::string* error) {
    if (m_state == File::Refused) {
        // The save after the next would write over the backup too, so this one goes where nothing touches it.
        namespace fs = std::filesystem;
        const std::string path = m_saves.pathOf(m_slot);
        std::string to = path + ".kept";
        std::error_code ec;
        for (int n = 2; fs::exists(to, ec); ++n) to = path + ".kept" + std::to_string(n);
        if (fs::exists(path, ec) && !fs::copy_file(path, to, ec)) {
            if (error) *error = "The old file can't be put aside, so there is no new game: " + ec.message();
            return false;
        }
    }
    if (!startEmpty(error)) return false;
    if (m_slot == kDemoSlot) {
        first.skip();
        stockDemoAccount(*this);
    }
    m_state = File::Read;
    return save(error);
}

bool Campaign::save(std::string* error, JobSystem* later) {
    m_file.summary = where();
    if (std::string why; !m_file.save(&why, later)) {
        if (error) *error = "Not saved: " + why;
        return false;
    }
    return true;
}

std::string Campaign::where() const {
    if (!profile.inRaid() && m_slot == kDemoSlot) return "High Staithe, " + town.coins(town.money());
    if (!profile.inRaid()) return "High Staithe, " + (town.raids() == 0 ? std::string("before the first raid") : "after " + std::to_string(town.raids()) + (town.raids() == 1 ? " raid" : " raids")) + ", " + town.coins(town.money());
    std::string text = "In raid " + std::to_string(profile.raids);
    int d = 0;
    double seconds = 0.0, length = 0.0;
    const Json raid = profile.raid.is_object() ? profile.raid.value("raid", Json()) : Json();
    if (raid.is_object() && fromSave(raid, "difficulty", d) && d >= 0 && d < static_cast<int>(kDifficulties) && fromSave(raid, "seconds", seconds) && fromSave(raid, "length", length))
        text += ", " + (profile.ground == kUplands ? std::string("Uplands, ") + kSecurityNames[static_cast<size_t>(d)]
                                                : rules().rules(static_cast<Difficulty>(d)).name) + ", " + clockText(length - seconds) + " left";
    return text;
}

// --- Out and back -----------------------------------------------------------------------------

Pack Campaign::ready() const {
    if (const FirstRaid* f = first.due(); f && f->safe) return first.kit(data.items);
    return home.pack.empty() ? RaidGame::freeKit(data.items) : home.pack;
}

RaidRules Campaign::rules() const {
    RaidRules r = data.rules;
    r.times.boatWait = town.number("Boat Wait", r.times.boatWait);
    return first.rules(std::move(r));
}

TownHelp Campaign::help() const {
    TownHelp h;
    if (town.number("Waiting Boat", 0.0f) > 0.0f) h.boat = boat;
    h.heavyPatrols = town.number("Heavy Patrols", 0.0f) > 0.0f;
    h.hearGantry = town.number("Hear Gantry", 0.0f) > 0.0f;
    h.lineLength = town.number("Line Length", 0.0f);
    h.winchTime = town.number("Winch Time", 0.0f);
    h.lines = static_cast<int>(town.number("Lines", 0.0f));
    h.skills = skills.effects();
    h.practice = data.skills.rules;
    return h;
}

u32 Campaign::raidSeed() const { return static_cast<u32>(Dice(town.save()["seed"].get<u64>(), "raid " + std::to_string(home.raid() + (home.out() ? 0 : 1))).next()); }

std::optional<RaidDeal> Campaign::deal(const RaidLand& land) const {
    if (land.key() == std::string(kUplands) || !deals || first.due()) return {}; // the first raids are as they are written
    std::string error;
    const auto pool = DealPool::load(land, &error);
    if (!error.empty()) SD_WARN("what raids are dealt from can't be read: {}", error);
    if (!pool) return {};
    const int number = home.raid() + (home.out() ? 0 : 1);
    return dealRaid(land, *pool, {.seed = raidSeed(), .game = town.save()["seed"].get<u64>(), .number = number, .length = 60.0 * static_cast<double>(data.rules.rules(profile.difficulty).minutes)});
}

void Campaign::goOut(RaidGame& game) {
    const bool lent = first.due() && first.due()->safe;
    if (!lent && home.pack.empty()) home.freeKit(); // nobody goes out with nothing
    const u32 raid = raidSeed();
    game.help = help();
    first.begin();
    prepare(game);
    const std::optional<RaidDeal> today = deal(game.written());
    Pack pack = ready();
    if (lent) home.setOutLent(); // what is yours stays here
    else pack = home.setOut();
    game.begin(profile, std::move(pack), raid, today ? &*today : nullptr);
    keep(game);
}

bool Campaign::resume(RaidGame& game, std::string* error) {
    game.help = help();
    prepare(game);
    if (game.resume(profile, error)) return true;
    callOff();
    return false;
}

void Campaign::callOff() {
    home.callOff();
    profile.callOff();
}

RaidReport Campaign::finish(const RaidGame& game) {
    RaidReport report;
    const RaidResult& r = game.raid()->result();
    report.result = r;
    report.machines = game.machinesBroken();
    report.cases = game.casesOpened();
    if (!home.out()) return report; // told twice
    report.freeKit = RaidGame::withFreeKit(data.items, profile);
    std::optional<Things> things = game.carried().read(r.home);
    if (!things) SD_ERROR("what came home from the raid can't be read");

    // Raised guns that went out or lay out there, and are neither home nor in a pack that waits: lost for good.
    Raised gone;
    const auto read = [&](const std::optional<LostPack>& p) { return p ? game.carried().read(p->things).value_or(Things{}) : Things{}; };
    if (Pack out; PackCarried(out, data.items).load(profile.setOut)) count(gone, out.all(), 1);
    count(gone, read(profile.packThen), 1);
    count(gone, read(r.pack), -1);
    count(gone, things.value_or(Things{}), -1);
    for (const auto& [gun, n] : gone) {
        if (n <= 0) continue;
        for (int i = 0; i < n; ++i) town.gunLost(gun.first, gun.second);
        Stack s{gun.first, n};
        s.level = gun.second;
        report.lostGuns.push_back(s);
    }

    if (first.due()) {
        Things came = things.value_or(Things{});
        report.first = first.finish(r, came);
        things = std::move(came);
    }
    home.comeBack(home.raid(), things.value_or(Things{}));
    profile.finish(r);
    profile.home = Json::array();
    town.raidOver();
    if (report.first && report.first->met) {
        town.earn(report.first->money);
        for (const KitItem& k : report.first->gives) {
            const ItemDef* d = data.items.find(k.id);
            for (int n = k.count; d && n > 0; n -= d->stack) home.giveBack({k.id, std::min(n, d->stack)});
        }
        // The next is with your own things: who has never packed any would go out with a gun and no rounds.
        if (const FirstRaid* next = first.due(); next && !next->safe)
            for (const bool packs : {true, false}) // a pack first: the others go into it
                for (const KitItem& k : report.first->gives)
                    if (const ItemDef* d = data.items.find(k.id); d && (d->kind == ItemKind::Pack) == packs) home.packUp(k.id, k.count);
    }
    // Home without its goal: you try again with what you had, rounds and all, unless you pack something else.
    if (report.first && !report.first->met && !report.first->safe && r.how == RaidEnd::Left) home.sameAgain(), home.notice.clear();
    report.skills = skills.earn(game.work().deeds(), r.how == RaidEnd::Left);
    const int before = story.pages();
    story.collect();
    report.pages = story.pages() - before;

    std::set<std::string> found;
    double worth = 0.0;
    for (const Thing& t : things.value_or(Things{}))
        if (const int n = t.stack.found(); n > 0) {
            found.insert(t.stack.item);
            worth += static_cast<double>(n * data.market.worthOf(t.stack.item)) * data.market.rules.pay;
        }
    report.worth = std::llround(worth);
    for (const std::string& id : town.contracts()) {
        const Contract* c = data.market.contract(id);
        if (c && town.canDeliver(id) && std::any_of(c->wants.begin(), c->wants.end(), [&](const Amount& a) { return found.count(a.item) > 0; })) report.contracts.push_back(c->name);
    }
    return report;
}

} // namespace wl
