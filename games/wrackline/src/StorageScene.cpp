#include "StorageScene.h"
#include "ItemUi.h"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace wl {

namespace {
constexpr const char* kFile = "storage-test"; // not the file of the real home

void press(SDL_Scancode key, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = key;
    e.key.down = down;
    SDL_PushEvent(&e);
}
} // namespace

void StorageScene::onEnter() {
    app().setDebugOverlayVisible(false); // F3 brings the engine stats back
    std::string error;
    if (!m_data.load(&error)) throw std::runtime_error("the loot files: " + error);
    loadTuning(m_tuning);
    useArt(*this);
    applyUiLook(ui(), "fonts");
    useUiSounds(*this, m_tuning.controls.volume);
    m_rooms.load();
    UiNode& back = ui().root().add<UiNode>();
    back.layout.absolute = true;
    back.setSize(percent(100), percent(100));
    flat(back, color::hex(0x1b2226, 1.0f), 0.0f);
    backdrop(back, "scenes/ferry.jpg", {0.5f, 0.45f});
    shade(back, 0.80f);

    m_home = std::make_unique<Home>(m_data);
    m_file = std::make_unique<HomeFile>(app().saves(), kFile);
    m_file->add(*m_home);
    const bool staged = m_loot.storageShot > 0;
    if (staged || (m_options.selftest && m_loot.part == 0)) {
        sampleThings(); // the same every time
        if (!staged) save();
    } else if (!m_file->exists()) {
        sampleThings();
        save();
    } else if (!m_file->load(&error)) {
        m_home->notice = "Your storage could not be read, and is left as it is: " + error;
    } else if (!error.empty()) {
        m_home->notice = error;
    }
    if (m_home->out() && m_back && m_home->comeBack(m_back->raid, m_back->home)) {
        m_home->notice = m_back->gotOut ? "Home. What you found is in the storage." : "You went down. Only what was in the dry pouch came home.";
        save();
    } else if (m_home->out() && m_home->callOff()) {
        m_home->notice = "That raid was cut short. You have what you set out with.";
        save();
    }

    m_screen.build(*this, *m_home, m_tuning, nullptr, &app().renderer());
    m_screen.changed = [this] { save(); };
    m_screen.closed = [this] { m_screen.open(); }; // there is nothing behind it here
    m_screen.left = [this] { return m_hadFocus && (SDL_GetWindowFlags(app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) == 0; };
    m_go = &button(m_screen.corner(), "Set out to the yard", 23.0f);
    m_go->setId("storage_set_out");
    m_go->onClick([this] { setOut(); });
    button(m_screen.corner(), "Quit", 18.0f).onClick([this] { app().quit(); });
    label(m_screen.corner(), "The yard stands in for a raid. F10 there brings you home with all you have; going down costs everything but the pouch. F8 here starts over with sample things.", 16.0f, kSoft);
    m_screen.open();
    app().window().setRelativeMouse(false);

    for (const char* file : {"data/items.json", "data/containers.json", "data/loot.json"})
        m_watches.push_back(app().assetWatcher().watch(file, [this, file] {
            LootData next;
            std::string why;
            if (next.load(&why)) {
                m_data = std::move(next);
                m_home->fit();
                m_screen.dataChanged();
                m_home->notice = std::string(file) + " loaded";
            } else {
                m_home->notice = std::string(file) + " has a mistake: " + why;
            }
        }));
    if (staged) stage();
}

void StorageScene::onExit() {
    m_rooms.stop(app().audio());
    for (const WatchId id : m_watches) app().assetWatcher().unwatch(id);
}

void StorageScene::save() {
    if (m_loot.storageShot > 0) return;
    if (std::string error; !m_file->save(&error)) m_home->notice = "Not saved: " + error;
}

// Something of everything, to have a storage worth sorting.
void StorageScene::sampleThings() {
    m_file->startNew();
    for (const ItemDef& d : m_data.items) {
        const int n = d.kind == ItemKind::Ammo ? d.stack * 2 : d.kind == ItemKind::Scrap || d.kind == ItemKind::Goods ? d.stack + 1 : d.stack > 1 ? d.stack : 1;
        m_home->add(d.id, n);
    }
    m_home->add("halyard", 1);
}

void StorageScene::setOut() {
    if (m_home->out()) return;
    m_screen.close();
    LootOptions next = m_loot;
    next.on = true;
    ++next.part;
    next.trip = std::make_shared<Trip>();
    next.trip->pack = m_home->setOut();
    next.trip->raid = m_home->raid();
    std::string error;
    if (!m_file->save(&error)) { // home has to know first that these things are out
        m_home->callOff();
        m_home->notice = "Not set out, because nothing can be saved: " + error;
        m_screen.open();
        return;
    }
    Options yard = m_options;
    yard.area = 0;
    app().setScene(std::make_unique<LootScene>(yard, next));
}

void StorageScene::update(float dt) {
    Input& in = app().input();
    if (m_options.selftest) selftestStep();
    if (in.pressed(SDL_SCANCODE_F8)) {
        sampleThings();
        save();
    }
    if (m_loot.storageShot == 4 && m_frame <= 13) { // salvage, where the cores are first
        if (m_frame == 10) press(SDL_SCANCODE_4, true);
        if (m_frame == 13) press(SDL_SCANCODE_4, false);
        ++m_frame;
    }
    m_screen.update(in, dt);
    m_rooms.update(app().audio(), "Storage", false, m_tuning.controls.volume, dt);
    m_hadFocus = (SDL_GetWindowFlags(app().window().handle()) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

// --- Screenshots ----------------------------------------------------------------------------

void StorageScene::stage() {
    const auto slotOf = [this](const char* item) {
        const auto& s = m_home->storage.slots;
        const auto at = std::find_if(s.begin(), s.end(), [&](const Stack& x) { return x.item == item && !x.empty(); });
        return Slot{Where::Storage, at == s.end() ? -1 : static_cast<int>(at - s.begin())};
    };
    if (m_loot.storageShot == 1 || m_loot.storageShot == 4) {
        m_home->freeKit();
        return;
    }
    for (const char* part : {"halyard_barrel_long", "halyard_sight_open"}) m_home->move(slotOf(part), slotOf("halyard"), 1);
    for (const char* item : {"pack", "halyard", "bodkin", "line_gun", "bandage", "decoy_bell", "vest_50", "quiet_boots"}) m_home->send(slotOf(item), 3);
    m_home->moveAny(slotOf("halyard_round"), Where::Pack, 60);
    m_home->moveAny(slotOf("bodkin_round"), Where::Pack, 40);
    m_home->moveAny(slotOf("hatch_key"), Where::Pouch, 2);
    m_home->notice.clear();
    if (m_loot.storageShot == 3) m_home->tidyStorage(Order::Weight);
}

// --- Self-test ------------------------------------------------------------------------------

// Real keys, through the storage, the yard and back, twice: getting out, then going down.
void StorageScene::selftestStep() {
    const int t = m_frame++;
    if (t == 0) // what the scene before this one had no time to let go of
        for (const SDL_Scancode key : {SDL_SCANCODE_RETURN, SDL_SCANCODE_F10}) press(key, false);
    const auto tap = [&](int at, SDL_Scancode key) {
        if (t == at) press(key, true);
        if (t == at + 3) press(key, false);
    };
    const auto check = [&](bool ok, const char* what) {
        if (ok) SD_INFO("selftest: ok      {}", what);
        else SD_ERROR("selftest: FAILED  {}", what);
        if (!ok) ++m_loot.failures;
    };
    // What the file on the disk says.
    const auto onDisk = [&](const char* item) {
        Home h(m_data);
        HomeFile f(app().saves(), kFile);
        f.add(h);
        return f.load() ? h.storage.count(item) + h.pack.count(item) : -1;
    };
    const std::string gun = m_home->pack.kit.slots[Pack::kGuns].item;
    if (t == 300) { // a scene that should have ended by now
        check(false, "the button sets out");
        app().quit(g_exitCode = 1);
    }
    switch (m_loot.part) {
    case 0:
        if (t == 10) check(m_screen.visible() && m_home->storage.count("halyard") == 2, "the storage opens with things in it");
        tap(10, SDL_SCANCODE_2); // guns only
        tap(20, SDL_SCANCODE_E); // the first of them
        if (t == 30) check(!gun.empty() && onDisk(gun.c_str()) > 0, "E puts a gun in its place, and it is saved");
        if (t == 30) m_loot.count = m_home->storage.count("wheel_motor");
        if (t == 35) ui().setFocus(m_go);
        tap(40, SDL_SCANCODE_RETURN);
        break;
    case 2:
        if (t == 10) {
            check(m_home->storage.count("wheel_motor") == m_loot.count + 1, "what was found is in the storage");
            check(!gun.empty() && m_home->pack.kit.slots[Pack::kGuns].own == 0, "the gun is ready again");
            check(!m_home->out() && onDisk("wheel_motor") == m_loot.count + 1, "and it is saved");
            m_loot.count = m_home->storage.count("medicine") + m_home->pack.count("medicine");
        }
        if (t == 15) ui().setFocus(m_go);
        tap(20, SDL_SCANCODE_RETURN);
        break;
    case 4:
        if (t == 10) {
            check(gun.empty() && m_home->pack.empty(), "going down costs the kit");
            check(m_home->storage.count("medicine") == m_loot.count + 2, "the pouch came home");
            check(onDisk("medicine") == m_loot.count + 2, "and that is saved");
            m_home->freeKit();
            m_home->send({Where::Storage, 0}, 1);
            m_loot.count = m_home->pack.count("bodkin");
            m_home->setOut();
            save();
            ++m_loot.part;
            app().setScene(std::make_unique<StorageScene>(m_options, m_loot)); // as after a crash in the middle of a raid
        }
        break;
    case 5:
        if (t == 10) {
            check(!m_home->out() && m_home->pack.count("bodkin") == m_loot.count, "after a crash you have what you set out with");
            g_exitCode = m_loot.failures ? 1 : 0;
            SD_INFO("selftest: {}", m_loot.failures ? "FAILED" : "all passed");
            app().quit(g_exitCode);
        }
        break;
    default: break;
    }
}

} // namespace wl
