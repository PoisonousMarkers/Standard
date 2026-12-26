#include "RaidGame.h"
#include "Machine.h"
#include "Gantry.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <utility>

namespace wl {

namespace {
struct DryGround final : RaidTide {
    float height(double) const override { return -1.0e9f; }
    double reaches(float, double) const override { return kNever; }
};
const DryGround kDry;
constexpr const char* kGadgetItems[kGadgetCount] = {"decoy_bell", "fog_pot", "limpet_charge"};
constexpr const char* kBandage = "bandage";
constexpr const char* kStim = "stim";
constexpr const char* kShellPlate = "shell_plate";
constexpr const char* kQuietBoots = "quiet_boots";

struct VestRepairTuning {
    static constexpr float pointsPerPlate = 25.0f;
};

const char* salvageOf(RobotKind k) { // as in loot.json
    switch (k) {
    case RobotKind::Lark: return "lark";
    case RobotKind::Picker: return "picker";
    case RobotKind::Drover: return "drover";
    case RobotKind::Locker: return "locker";
    case RobotKind::Bulwark: return "bulwark";
    case RobotKind::Gantry: return "gantry";
    // PLACEHOLDERS: the second set leaves what one of the first of about its weight does.
    case RobotKind::Lurcher:
    case RobotKind::Urchin: return "picker";
    case RobotKind::Rookery:
    case RobotKind::Gannet: return "drover";
    case RobotKind::Skua:
    case RobotKind::Heron:
    case RobotKind::Conger: return "locker";
    case RobotKind::Mantlet:
    case RobotKind::Bailiff: return "bulwark";
    default: return "";
    }
}

bool gear(ItemKind k) { // what you set out with; the rest is to sell and build with
    switch (k) {
    case ItemKind::Gun:
    case ItemKind::Ammo:
    case ItemKind::Aid:
    case ItemKind::Gadget:
    case ItemKind::Tool:
    case ItemKind::Key:
    case ItemKind::Pack:
    case ItemKind::Wear: return true;
    default: return false;
    }
}

// --- Uplands saves from when there were three ways out: the hills have changed since ---

// The other two ways out came together with the new hills, so their number tells which ones a save stood on.
bool onOlderHills(const Json& checkpoint, const RaidMap& map) {
    if (!map.lockdown || map.exits.size() != 5 || !checkpoint["raid"].contains("exits")) return false;
    const Json& exits = checkpoint["raid"]["exits"];
    return exits.is_array() && exits.size() == 3;
}

// Where feet put down at `at` come to rest, up to a step higher or lower. Nothing: no floor there, or no room.
std::optional<vec3> restsAt(const Sim& sim, const RaidLand& land, const vec3& at, float tall, bool saved) {
    constexpr float kOver = 0.03f; // m: set down, not into the floor
    constexpr float kRound = 0.28f, kStep = 0.5f; // m: a little slimmer than the body, so a wall it leans on is not in the way
    if (at.y < land.height(at.x, at.z) - 0.35f) return {}; // in the ground: what is under it is no floor
    const vec3 middle = at + vec3(0.0f, kStep + kRound, 0.0f);
    const RayHit floor = sim.physics().sphereCast(middle, kRound, -math::kUp, 2.0f * kStep, kLayerWorld);
    if (!floor || floor.distance <= 0.0f) return {};
    const float ground = middle.y - floor.distance - kRound;
    const float up = ground - at.y;
    const float feet = saved && up > -0.1f && up < kOver ? at.y : ground + kOver;
    // The floor cast covers the lower body. Check the rest up to the head at the final placement.
    const float head = feet + tall - kRound - middle.y;
    if (head > 0.0f && sim.physics().sphereCast(middle, kRound, math::kUp, head, kLayerWorld)) return {};
    return vec3(at.x, feet, at.z);
}

// The same place if one can still stand there, else the nearest open ground with a way to it from the start.
vec3 standAgain(Sim& sim, const RaidLand& land, const vec3& saved, float tall, const vec3& start) {
    if (const auto rests = restsAt(sim, land, saved, tall, true)) return *rests;
    const Navigation* nav = sim.context().nav;
    const float standing = sim.context().tuning->move.standHeight;
    constexpr int kRings = 32, kWays = 16;
    constexpr float kApart = 0.75f; // m
    for (int ring = 0; ring <= kRings; ++ring)
        for (int way = 0; way < (ring ? kWays : 1); ++way) {
            const float angle = math::kTau * static_cast<float>(way) / static_cast<float>(kWays), out = kApart * static_cast<float>(ring);
            vec3 at = saved + vec3(out * std::cos(angle), 0.0f, out * std::sin(angle));
            at.y = land.height(at.x, at.z);
            const auto rests = restsAt(sim, land, at, standing, false);
            if (!rests) continue;
            if (nav && nav->hasNavMesh()) {
                const auto on = nav->nearestPoint(*rests, vec3(0.3f, 1.0f, 0.3f));
                if (!on || !nav->isReachable(start, *on)) continue;
            }
            return *rests;
        }
    return start;
}
} // namespace

RaidGame::RaidGame(World& world, PhysicsWorld& physics, Navigation& nav, Tuning& tuning, const RaidRules& rules, const LootData& data, const Art& art, LandRef land)
    : m_tuning(tuning), m_base(tuning), m_rules(rules), m_data(data), m_written(std::move(land)), m_land(m_written), m_map(m_land->map()), m_sim(world, physics, nav, tuning, art, m_land->field()), m_loot(world, physics, art, data, m_land->ownObstacles() ? nullptr : &nav),
      m_carried(m_loot.pack, data) {
    m_sim.takePart = [this](int gun, GunSlot slot, const std::string& id, std::string* why) { return takePart(gun, slot, id, why); };
    m_loot.pack.worn = true;
    m_loot.pack.fit(data);
    m_sim.start(Area::Raid); // the machines stand on their rounds behind the first page
    supply();
}

// --- Kits -------------------------------------------------------------------------------------

Json RaidGame::firstHome(const LootData& data) {
    // PLACEHOLDER: enough to try every part of a raid once or twice.
    Things t;
    const auto give = [&](const char* id, int n) {
        const ItemDef* d = data.find(id);
        for (; d && n > 0; n -= d->stack) t.push_back({{Where::Storage, 0}, {id, std::min(n, d->stack), std::min(n, d->stack)}});
    };
    for (const auto& [id, n] : {std::pair<const char*, int>{"pack", 1}, {"halyard", 1}, {"scupper", 1}, {kBandage, 5}, {kStim, 2}, {"decoy_bell", 3}, {"fog_pot", 3}, {"limpet_charge", 3}, {"halyard_round", 180}, {"scupper_round", 48},
                                {"halyard_magazine_long", 1}, {"halyard_sight_magnified", 1}})
        give(id, n);
    return toJson(t);
}

Json RaidGame::withGuns(const LootData& data, const Json& home, const std::string& guns) {
    Things t;
    std::stringstream list(guns);
    for (std::string one; std::getline(list, one, ',');) {
        const size_t colon = one.find(':');
        const int level = colon == std::string::npos ? 1 : std::clamp(std::atoi(one.c_str() + colon + 1), 1, kMostLevel);
        const ItemDef* gun = data.find(one.substr(0, colon));
        if (!gun || gun->kind != ItemKind::Gun) {
            SD_WARN("--guns: there is no gun '{}'", one);
            continue;
        }
        t.push_back({{Where::Storage, 0}, {.item = gun->id, .count = 1, .level = level}});
        if (const ItemDef* r = data.ammoFor(gun->id))
            for (int i = 0; i < 2; ++i) t.push_back({{Where::Storage, 0}, {.item = r->id, .count = r->stack}});
    }
    Json all = toJson(t);
    for (const Json& j : home) all.push_back(j);
    return all;
}

Pack RaidGame::freeKit(const LootData& data, const std::vector<LootRules::KitItem>& things) {
    Pack p;
    p.worn = true;
    p.fit(data);
    Things t;
    for (const LootRules::KitItem& k : things) t.push_back({{Where::Kit, -1}, {k.item, k.count, 0, k.count}});
    p.put(data, t);
    p.fit(data);
    return p;
}

bool RaidGame::withFreeKit(const LootData& data, const RaidProfile& p) {
    Pack pack;
    if (!PackCarried(pack, data).load(p.setOut)) return false;
    const Things all = pack.all();
    return std::any_of(all.begin(), all.end(), [](const Thing& t) { return t.stack.free > 0; });
}

Pack RaidGame::ownKit(const LootData& data, const Json& home, Json* stays) {
    Pack p;
    p.worn = true;
    p.fit(data);
    Things take, stay;
    int lost = 0;
    Things all;
    try {
        all = thingsFrom(home, data, lost);
    } catch (const std::exception& e) {
        SD_WARN("what is at home can't be read: {}", e.what());
        if (stays) *stays = home;
        return p;
    }
    for (Thing& t : all) {
        const ItemDef* d = data.find(t.stack.item);
        // The parts of guns come along too: they can be changed on the way.
        const bool goes = d && (gear(d->kind) || d->kind == ItemKind::Mod);
        if (goes && t.slot.where == Where::Storage) t.slot = {Where::Kit, -1}; // to wherever it belongs
        (goes ? take : stay).push_back(std::move(t));
    }
    for (Thing& t : p.put(data, take)) stay.push_back(std::move(t));
    p.fit(data);
    p.mark();
    if (stays) *stays = toJson(stay);
    return p;
}

// --- Setting out ------------------------------------------------------------------------------

void RaidGame::plan(RaidPlan p) {
    m_control.reset();
    m_settle.reset();
    m_raid.reset(); // it refers to the map
    m_plan = std::move(p);
    lay();
}

// The ground with its deal, and what this raid changes of it. `more`: machines that came later.
void RaidGame::lay(const std::vector<Post>& more) {
    m_land = m_deal ? dealtLand(m_written, *m_deal) : m_written;
    m_map = m_land->map();
    if (!m_plan.exits.empty())
        std::erase_if(m_map.exits, [&](const ExitPlace& e) { return std::find(m_plan.exits.begin(), m_plan.exits.end(), e.name) == m_plan.exits.end(); });
    std::vector<Post> posts = m_plan.posts ? *m_plan.posts : m_land->field().posts;
    posts.insert(posts.end(), more.begin(), more.end());
    m_sim.plan(start(), std::move(posts));
}

void RaidGame::prepare(Difficulty d, std::optional<RaidDeal> deal, const std::vector<Post>& more) {
    m_control.reset();
    m_settle.reset();
    m_raid.reset(); // it refers to the tide
    if (deal || m_deal) { // else it is as it was
        m_deal = std::move(deal);
        lay(more);
    }
    if (expects)
        for (const Post& p : m_sim.field()->posts) expects(p.kind);
    m_happenings.start(m_deal ? m_deal->happenings : std::vector<Happening>{});
    Tuning t = tuningFor(m_base, m_rules.rules(d));
    t.controls = m_tuning.controls; // the menu's
    t.motion = m_tuning.motion;
    t.camera.fov = m_tuning.camera.fov;
    help.skills.on(t);
    m_tuning = t;
    m_loot.hands = {help.skills.openTime, help.skills.searchTime, help.skills.openHeard};
    m_work.start(help.practice);
    m_tide = m_map.lockdown ? nullptr : std::make_unique<RealTide>(m_rules, d);
    m_sim.start(Area::Raid);
    events.clear();
}

void RaidGame::follow(bool jump) {
    const double now = m_raid ? m_raid->seconds() : 0.0;
    if (m_tide) m_sim.setTide(m_tide->clock(now), jump);
}

void RaidGame::begin(RaidProfile& p, Kit kit, u32 seed, const RaidDeal* deal) {
    if (kit == Kit::Free) return begin(p, freeKit(m_data), seed, deal);
    Json stays;
    Pack own = ownKit(m_data, p.home, &stays);
    p.home = std::move(stays); // the rest goes with you
    begin(p, std::move(own), seed, deal);
}

void RaidGame::begin(RaidProfile& p, Pack pack, u32 seed, const RaidDeal* deal) {
    prepare(p.difficulty, deal ? std::optional(*deal) : std::nullopt);
    m_sim.reseed(seed);
    follow(true);
    std::vector<Loot::Site> sites = m_land->lootSites();
    std::vector<RaidThing> things = m_plan.things;
    if (m_plan.cases) std::erase_if(sites, [&](const Loot::Site& s) { return std::find(m_plan.cases->begin(), m_plan.cases->end(), s.id) == m_plan.cases->end(); });
    else for (RaidThing& t : m_land->things()) things.push_back(std::move(t));
    m_loot.start(seed, sites);
    for (const RaidPlan::Case& c : m_plan.more) m_loot.putCase(c.site, c.at, c.holds);
    for (const RaidThing& t : things) {
        if (m_data.find(t.item)) m_loot.place({t.item, t.count}, t.at + vec3(0, 0.3f, 0));
        else SD_WARN("raid: \"{}\" lies about, but is not an item", t.item);
    }
    if (auto at = p.packAt(*m_land, m_rules)) p.pack->at = *at;
    p.ground = m_land->key();
    m_loot.pack = std::move(pack);
    std::optional<LostPack> lost = p.begin(m_carried);
    m_raid = std::make_unique<Raid>(m_rules, p.difficulty, m_tide ? static_cast<const RaidTide&>(*m_tide) : kDry, m_map, m_carried, p.raids, std::move(lost));
    if (!m_map.lockdown && !help.boat.empty() && !m_raid->sendBoat(help.boat)) SD_WARN("no boat can wait at '{}'", help.boat);
    supply();
    for (const int key : {1, 0}) // the gun of the first place that has one
        if (const int g = m_sim.guns().onKey(key); g >= 0) m_sim.takeGun(g);
}

// --- Stopping and going on --------------------------------------------------------------------

std::vector<RaidPart> RaidGame::parts() const {
    auto* self = const_cast<RaidGame*>(this); // `load` is only called by resume()
    return {{"loot", [this] { return m_loot.save(); },
             [self](const Json& j) {
                 std::string error;
                 if (!self->m_loot.load(j, &error)) return false;
                 self->supply(); // the guns before what is in them
                 return true;
             }},
            {"game", [this] { return m_sim.save(); },
             [self](const Json& j) {
                 self->follow();
                 return self->m_sim.load(j);
             }},
            {"skills", [this] { return m_work.save(); }, [self](const Json& j) { return self->m_work.load(j); }, true}};
}

Json RaidGame::checkpoint() const {
    Json j = saveCheckpoint(*m_raid, m_carried, parts());
    if (m_deal) { // a raid keeps its own deal, whatever becomes of the files
        j["deal"] = m_deal->save();
        j["happenings"] = m_happenings.save();
    }
    return j;
}

bool RaidGame::resume(const RaidProfile& p, std::string* error) {
    m_control.reset();
    m_settle.reset();
    m_raid.reset();
    int d = -1;
    const Json& j = p.raid;
    if (!j.is_object() || !j.contains("raid") || !j["raid"].is_object() || !fromSave(j["raid"], "difficulty", d) || d < 0 || d >= static_cast<int>(Difficulty::Count)) {
        if (error) *error = "The saved raid can't be resumed: it is damaged";
        return false;
    }
    if (p.ground != m_land->key()) {
        if (error) *error = "The saved raid can't be resumed: it is on other ground";
        return false;
    }
    std::optional<RaidDeal> deal;
    Happenings happened;
    if (j.contains("deal")) { // none: it was saved before there were any, or it had none
        if (!RaidDeal::load(j["deal"], deal.emplace()) || deal->ground != m_written->key()) {
            if (error) *error = "The saved raid can't be resumed: what is in it can't be read";
            return false;
        }
        happened.start(deal->happenings);
        if (!j.contains("happenings") || !happened.load(j["happenings"])) {
            if (error) *error = "The saved raid can't be resumed: what happened in it can't be read";
            return false;
        }
    }
    prepare(static_cast<Difficulty>(d), std::move(deal), happened.arrived());
    m_happenings = std::move(happened);
    follow();
    m_raid = std::make_unique<Raid>(m_rules, static_cast<Difficulty>(d), m_tide ? static_cast<const RaidTide&>(*m_tide) : kDry, m_map, m_carried, p.raids);
    std::vector<RaidPart> all = parts();
    if (onOlderHills(j, m_map))
        for (RaidPart& part : all) {
            if (part.name != "game") continue;
            part.load = [this, load = part.load](const Json& saved) { // after the loot, which can be in the way
                Json game = saved;
                vec3 feet;
                bool crouched = false;
                if (game.is_object() && fromSave(game, "feet", feet) && fromSave(game, "crouched", crouched) && std::isfinite(feet.x + feet.y + feet.z))
                    game["feet"] = toSave(standAgain(m_sim, *m_land, feet, crouched ? m_tuning.move.crouchHeight : m_tuning.move.standHeight, start().position));
                return load(game);
            };
        }
    if (loadCheckpoint(j, *m_raid, m_carried, all, error)) return true;
    m_control.reset();
    m_settle.reset();
    m_raid.reset();
    m_loot.pack.clear();
    prepare(static_cast<Difficulty>(d), {});
    supply();
    return false;
}

void RaidGame::undo(RaidProfile& p) {
    p.undo(m_carried);
    supply();
}

// --- What goes from one to the other ----------------------------------------------------------

Stack* RaidGame::gunInKit(int gun) {
    for (int i = Pack::kGuns; i < Pack::kTool; ++i)
        if (Stack& s = m_loot.pack.kit.slots[static_cast<size_t>(i)]; !s.empty() && weaponOf(s.item) == gun) return &s;
    return nullptr;
}

Stack* RaidGame::vestOn(float* points) {
    Stack& s = m_loot.pack.kit.slots[Pack::kVest];
    const ItemDef* d = m_data.find(s.item);
    const bool valid = s.count == 1 && d && suits(Takes::Vest, *d);
    if (points) *points = valid ? d->points : 0.0f;
    return valid ? &s : nullptr;
}

VestRepair RaidGame::repairVest(bool apply) {
    Pack& pack = m_loot.pack;
    VestRepair result;
    result.plates = pack.count(kShellPlate);
    Stack* vest = vestOn(&result.maximum);
    if (!vest || !(vest->worn >= 0.0f && vest->worn <= result.maximum)) return result;
    result.current = result.maximum - vest->worn;
    if (!running() || m_raid->paused() || !m_sim.alive() || result.plates <= 0 || vest->worn == 0.0f) return result;

    if (apply && !pack.useUp(kShellPlate)) return result;
    result.restored = std::min(vest->worn, VestRepairTuning::pointsPerPlate);
    if (apply) {
        vest->worn -= result.restored;
        supply(); // the next hit and a save on this frame both see the repaired vest
    }
    return result;
}

void RaidGame::hurt(float damage, const vec3& from) {
    supply(); // the pack may have been changed on its page since
    m_sim.context().hurtPlayer(damage, from);
    useUp();
}

void RaidGame::supply() {
    const Pack& pack = m_loot.pack;
    Sim::Supplies s;
    for (int g = 0; g < kWeaponCount; ++g) {
        const Stack* gun = gunInKit(g);
        s.guns.guns[static_cast<size_t>(g)] = gun != nullptr; // one in the bag has to be put in your hands first
        m_sim.setMods(g, gun ? gun->mods : std::vector<std::string>{});
        m_sim.setLevel(g, gun ? gun->level : 1);
        // Guns that fire the same rounds have one supply, at the number of the first of them.
        const ItemDef* rounds = m_data.ammoFor(weaponItem(g));
        const int first = rounds ? std::max(weaponOf(rounds->gun), 0) : g;
        s.guns.shares[static_cast<size_t>(g)] = first;
        s.guns.rounds[static_cast<size_t>(first)] = rounds ? pack.count(rounds->id) : 0;
    }
    for (int i = 0; i < 2; ++i) // key 1 is the first place, key 2 the second. Two guns of a kind: the first one's
        if (const Stack& at = pack.kit.slots[static_cast<size_t>(Pack::kGuns + i)]; !at.empty())
            if (const int g = weaponOf(at.item); g >= 0 && s.guns.keys[0] != g) s.guns.keys[static_cast<size_t>(i)] = g;
    s.bandages = pack.count(kBandage);
    s.stims = pack.count(kStim);
    if (const Stack* vest = vestOn(&s.vestMost)) s.vest = std::max(s.vestMost - vest->worn, 0.0f);
    for (int g = 0; g < kGadgetCount; ++g) s.gadgets[static_cast<size_t>(g)] = pack.count(kGadgetItems[g]);
    m_sim.supply(s);
    m_given = s;
}

void RaidGame::useUp() {
    const Sim::Supplies left = m_sim.supplies();
    Pack& pack = m_loot.pack;
    for (int g = 0; g < kWeaponCount; ++g)
        if (const int n = m_given.guns.rounds[static_cast<size_t>(g)] - left.guns.rounds[static_cast<size_t>(g)]; n > 0) pack.useUp(m_data.ammoFor(weaponItem(g))->id, n);
    if (m_given.bandages > left.bandages) pack.useUp(kBandage, m_given.bandages - left.bandages);
    if (m_given.stims > left.stims) pack.useUp(kStim, m_given.stims - left.stims);
    // The wear is the vest's own: taken off, dropped or saved, it keeps it.
    if (Stack* vest = vestOn(); vest && left.vest < m_given.vest) vest->worn = left.vestMost - left.vest;
    for (int g = 0; g < kGadgetCount; ++g)
        if (const int n = m_given.gadgets[static_cast<size_t>(g)] - left.gadgets[static_cast<size_t>(g)]; n > 0) pack.useUp(kGadgetItems[g], n);
}

bool RaidGame::takePart(int gun, GunSlot slot, const std::string& id, std::string* why) {
    const auto no = [&](const char* text) {
        if (why) *why = text;
        return false;
    };
    Pack& pack = m_loot.pack;
    Stack* held = gunInKit(gun);
    if (!held) return no("You don't have that gun with you");
    if (held->free > 0) return no("The free kit's gun keeps its own parts");
    if (id.empty()) { // the standard part: the one that is on comes off
        const auto on = std::find_if(held->mods.begin(), held->mods.end(), [&](const std::string& m) {
            const GunMod* mod = m_sim.loadout().catalog().find(m);
            return mod && mod->slot == slot;
        });
        if (on == held->mods.end()) return true;
        Stack off{*on, 1, held->own};
        if (pack.bag.add(m_data, off) == 0) return no("No room in the pack for the part that comes off");
        held->mods.erase(on);
        return true;
    }
    for (Store* s : {&pack.bag, &pack.pouch, &pack.kit})
        for (size_t i = 0; i < s->slots.size(); ++i)
            if (!s->slots[i].empty() && s->slots[i].item == id) return fitPart(m_data, *s, static_cast<int>(i), pack.kit, static_cast<int>(held - pack.kit.slots.data()), why);
    return no("You don't have that part with you");
}

// --- Playing ----------------------------------------------------------------------------------

int RaidGame::machinesBroken() const {
    const auto& all = m_sim.robots();
    return static_cast<int>(std::count_if(all.begin(), all.end(), [](const auto& r) { return r->dead(); }));
}
int RaidGame::casesOpened() const {
    const auto& all = m_loot.cases();
    return static_cast<int>(std::count_if(all.begin(), all.end(), [](const Loot::Case& c) { return c.supply && !c.sealed; }));
}

std::string RaidGame::prompt() const { return running() && m_sim.alive() ? m_raid->prompt({m_sim.motor().feet(), true, false, m_sim.motor().crouched()}) : std::string(); }

void RaidGame::takeEvents() {
    for (RaidEvent& e : m_raid->events) {
        if (e.noise > 0.0f) m_sim.hearing().make(e.type == RaidFx::BellRung ? Sound::BellBuoy : Sound::Winch, e.at, e.noise); // heard in the next step
        events.push_back(std::move(e));
    }
    m_raid->events.clear();
    for (RaidEvent& e : m_happenings.events) {
        if (e.noise > 0.0f) m_sim.hearing().make(Sound::Breakage, e.at, e.noise);
        events.push_back(std::move(e));
    }
    m_happenings.events.clear();
}

void RaidGame::step(PlayerInput in, const RaidUse& use, float dt) {
    if (!running() || m_raid->paused()) return;
    supply(); // the pack may have been changed on its page since
    m_sim.motor().setLoad(m_loot.pack.load(m_data) - m_tuning.move.carried);
    m_sim.motor().setQuiet(m_loot.pack.kit.slots[Pack::kBoots].item == kQuietBoots);

    // One key for everything: first the raid's own, then what lies here, then a crate or a cable.
    PlayerMotor& motor = m_sim.motor();
    // Let go immediately on interruption. The hardware settles without owning the player's movement.
    if (m_settle && (m_settle->t -= 3.4f * dt) <= 0) m_settle.reset();
    const bool raids = m_control || !prompt().empty();
    const auto station = m_raid->deviceAt(motor.feet());
    const float health = m_sim.health();
    const bool walking = glm::length(in.move) > 0.06f;
    const bool usingTool = m_sim.gadgetInput.held;
    // Walk the capsule to the grip, including on a diagonal approach. Physics still owns walls and ledges.
    if (m_control && m_control->t == 0 && station == m_control->device && use.able && !use.pressed && !walking) {
        const vec3 to = m_control->anchor + vec3(0, 0, 0.75f) - motor.feet();
        const vec2 local(glm::dot(to, yawRight(in.yaw)), glm::dot(to, yawForward(in.yaw)));
        const float distance = glm::length(local);
        if (distance > 0.1f) {
            in.move = local * std::min(2.0f, 0.72f / distance);
            in.sprint = false;
            in.softly = true;
        }
    }
    const bool lies = m_loot.target().type != Loot::Target::Type::None;
    m_sim.gadgetInput.usePressed = use.pressed && use.able && !raids && !lies;

    m_sim.step(in, dt);
    useUp();

    const CameraPose c = m_sim.camera(1.0f);
    LootInput l;
    l.feet = motor.feet();
    l.eye = c.eye;
    l.forward = c.forward();
    l.use = use.pressed && !raids;
    l.looking = use.looking;
    l.afloat = motor.state() == MoveState::Swim;
    l.able = use.able && m_sim.alive() && (motor.state() == MoveState::Ground || l.afloat) && !m_sim.tending();
    m_loot.step(l, dt);
    m_sim.stepUp.at(m_loot, l.looking, l.feet, m_sim.physics(), dt);
    for (const Noise& n : m_loot.noises) m_sim.makeNoise(n);
    m_loot.noises.clear();

    // A machine that has come apart can be searched.
    const std::vector<Post>& posts = m_sim.field()->posts;
    for (const auto& r : m_sim.robots())
        if (r->finished()) {
            const vec3 at = r->position();
            m_loot.machineBroke({salvageOf(r->kind()), posts[static_cast<size_t>(r->id() - 1)].id, {at.x, std::max(at.y, m_sim.field()->ground(at)), at.z}, r->yaw(), r->kind() == RobotKind::Lark || Automaton::airborne(r->kind())});
        }

    const auto now = m_raid->deviceAt(motor.feet());
    bool apply = use.pressed && use.able && raids && now == station;
    std::optional<Device> finished;
    if (m_control || station) {
        const bool free = l.able && !l.afloat && !usingTool && !m_sim.gadgets().busy() &&
            !m_sim.guns().swapping() && !m_sim.guns().reloading() && m_sim.melee(1) >= 1 && m_sim.partProgress() >= 1 &&
            !walking && !in.crouchPressed && !in.fireHeld && !in.firePressed && !in.jumpPressed && !in.rollPressed &&
            !in.melee && !in.reloadPressed && !in.aim && in.selectWeapon < 0 && !in.cycleWeapon &&
            health <= m_sim.health() && station && station == now;
        if (m_control) {
            if (!free || apply || station != m_control->device || m_sim.health() < m_startHealth)
                m_settle = std::exchange(m_control, std::nullopt);
            apply = false;
        } else if (apply && (!free || m_raid->ready(*station))) {
            if (free) {
                m_settle.reset();
                m_control = m_raid->control(*station, true);
                m_startHealth = health;
                m_approach = 0;
            }
            apply = false;
        }
        // The raid owns the detent. A checkpoint mid-stroke restores the last latched state.
        if (m_control) {
            const vec3 delta = m_control->anchor + vec3(0, 0, 0.75f) - motor.feet();
            if (m_control->t == 0 && glm::length(vec2(delta.x, delta.z)) > 0.18f) {
                if ((m_approach += dt) > 1.1f) m_control.reset();
            } else if ((m_control->t += dt) >= m_control->duration()) {
                finished = m_control->device;
                m_control.reset();
                apply = true;
            }
        }
    }
    m_raid->step({motor.feet(), m_sim.alive(), apply, motor.crouched() && motor.state() == MoveState::Ground}, dt);
    if (finished == Device::Optics || finished == Device::Press) {
        // A full pack must never destroy the payout. Loose parts use normal physics and checkpoint storage.
        const auto& site = Raid::station(*finished);
        m_loot.place({*finished == Device::Optics ? "halyard_sight_magnified_3" : "halyard_barrel_long_3", 1},
                     site.anchor + vec3(0.49f, -0.42f, 0.62f));
    }
    if (!running()) m_control.reset();
    if (running()) m_happenings.step(m_sim, *m_raid, m_loot, dt);
    m_work.step(*this, dt);
    follow();
    takeEvents();
}

std::optional<vec3> RaidGame::gantryAt() const {
    for (const auto& r : m_sim.robots())
        if (r->gantry() && !r->dead() && r->gantry()->day() != Gantry::Day::Gone) return r->position();
    return std::nullopt;
}

void RaidGame::skipAhead(float seconds) {
    if (!running() || m_raid->paused()) return;
    for (float t = 0.0f; t < seconds && running(); t += 0.25f) {
        m_raid->step({m_sim.motor().feet(), m_sim.alive(), false}, 0.25f);
        if (running()) m_happenings.step(m_sim, *m_raid, m_loot, 0.25f);
        takeEvents();
    }
    follow(true);
}

} // namespace wl
