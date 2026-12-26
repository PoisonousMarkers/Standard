// WRACKLINE (working title), on the Standard engine: High Staithe, raids, and the test areas.
//
//   wrackline                   the main menu: the game (Campaign.h), and the test areas
//   --game --selftest           plays the whole game with real keys: menu, town, raids, report, stop and go on (LoopTest.h)
//   --game --first --selftest   the four raids that teach it, on foot and with real keys (FirstTest.h), with --screenshot FOLDER/ in pictures
//   --area N                    straight into an area: 0 course, 1 water, 2 firing lane, 3 Drover pen, 4 arena, 5 Bulwark ground, 6 the models side by side, 7 the Locker's lane
//   --shot N                    a staged moment for screenshots, 1..35 (with --frames / --capture), 0 = the menu
//   --beside DEG                with --shot or --raid-shot 32 and 33: the player seen from this far round them, 0 from behind
//   --pass-02                   the robot models before Stage 03 (assets/models instead of assets/models/stage-03)
//   --gadgets                   decoy bell, fog pot, limpet charge, the line gun, things to break, and the rules for what machines hear
//   --grey-player               boxes instead of the player's model
//   --fit N [--outlines] [--steps N]  a robot, or the player with a gun, held in a pose (1 to 68), with what bullets hit drawn over it (FitScene.h)
//   --model FILE [...]         any robot file by itself, before there is code that plays it (ModelScene.h)
//   --reel <folder> [--old] [--side] [--reloads] [--every N] [--part N]  the same short run every time, every picture of it saved there (ReelScene.h, tools/reel.sh)
//   --fx <folder> [--part N]    every effect by itself, with pictures of it at set times saved there (FxScene.h, tools/fx_sheet.py)
//   --reel <folder> --openings [--side] [--every N] [--part N]  cases, wrecks and a bag opened and searched (OpeningReel.h)
//   --fight KIND[,KIND] --film <folder> [...]  films a fight with machines of the second set in the yard's arena (MachineScene.h)
//   --tide [--tide-creeks] [--measure]  the tide on a grey 900 m test ground, by itself (TideScene.h; also takes --shot and --selftest)
//   --locker N [--steps N]      a picture of the Locker's fight, played by the real rules and then held (1 to 9, LockerScene.h)
//   --gantry N [--steps N]      the same of the Gantry fight, on the ground of the raid (1 to 10, GantryScene.h)
//   --looks SLOT=ID,SLOT=ID     how the player looks (assets/data/looks.json), for --fit, the yard and --raid: "helmet=runner,plates=rust"
//   --mods ID,ID                start with these gun mods fitted (the ids in gun_mods.json; with --fit and --bench also a gun, "longshore"); --bench opens the parts of the gun at once,
//                               and --swap ID then puts that one on
//   --raid                      a raid on the grey ground instead of the yard (RaidScene.h); with --selftest, its own self-test
//   --skills 8,5,3              for --raid and --flats: with these steps of Mobility, Tech and Combat
//   --guns ID,ID:3              for --raid: with these guns at home, the second one at level III (ids in items.json)
//   --flats                     a raid on the real Long Flats (assets/sites, ENVIRONMENTS.md); with --selftest, a whole raid
//                               there on foot and every way out once (FlatsTest.h), with --screenshot FOLDER/ in pictures
//   --robots skua,mantlet     with --raid or --flats: these of the second set take over the posts that suit them, four kinds at most (Roster.h)
//   --set-out                   with --raid or --flats: past the start page, on with the raid you are in or a new one with the free kit
//   --site-shot SITE:NAME       a picture that a site's file asks for, "cable-halls:yard"; a wrong name lists them all.
//                               Several in one run: "cable-halls:yard,flats:giant", "cable-halls" (all of that site's) or
//                               "all", with --screenshot FOLDER/, where they are called cable-halls_yard.png and so on
//   --view "X Y Z X Y Z FOV MINUTE"  such a picture from anywhere on the Flats: the eye, what it looks at, degrees, and the minute
//                               of the raid; several with commas between. --drawn N draws the last N frames of each (2), for smooth edges
//   --view-speed MPS           with --view: move horizontally along the view at this many metres per second (60 frames/s)
//   --view-bob METRES          with --view: rock forward and back twice per second, added to --view-speed (default speed 0)
//   --fx-at "shell, splash"     with either of those: plays these moments where the picture looks, with pictures 1, 3, 6 ... 240 frames
//                               later, called view_1_shell_003.png: shell, rocket, shots, splash, fall, steps, fog, land
//   --screenshot FILE           saves what it looks like after some frames and ends: --frames 40 --capture FILE
//   --raid-shot N               a staged moment of a raid, 1..31; 13..19 are the seven sites from above, 26..29 wrecks, 30 and 31 a hall without sky, 32..35 the wrecks of 26..29 searched,
//                               36 a part going on a gun, 40..42 marks and tracks, 50..53 what the ears hear, 54, 55 the end of a raid (with --skills),
//                               with --flats 37 a slide down a line and 38 aiming the line gun, 60..69 the map, 70..79 what happens in a raid (NewsShots.cpp),
//                               90..93 the ways out; 110..119 the first raids of a game: a hint of each at its place, 112 a report
//                               150..165 you on the real ground, at each site, at a way out, a case, a machine, your lost pack
//   --deal N                    --flats as raid N of a game is dealt: its own machines, loot, ways out and happenings (RaidDeal.h)
//   --weather N [--sky-at S]    this weather for a picture: 0 overcast, 1 clear haze, 2 drizzle, 3 squall, 4 sea mist, S from 0 to 1: as at that share of a raid
//   --size W H                  window size
//   --panel                     start with the slider panel open (F1 opens it too)
//   --seed N                    of a new game: its stock, contracts and raids
//   --loot [--seed N]           the yard with containers to open, things to pick up and the pack (LootScene.h)
//   --loot-shot N               a staged moment of that for screenshots, 1..9 (9 a Picker wreck); 20 all kinds of containers in a row, 21 half open,
//                               22 open; 30 + k: kind k of containers.json by itself, which opens after half a second (ContainerShots.cpp)
//   --storage                   what you own at home, what you take along, and the way out to the yard and back (StorageScene.h)
//   --storage-shot N            a staged moment of that for screenshots, 1..4
//   --home [--seed N]           High Staithe between raids: storage, traders, contracts, workshops, building (HomeScene.h)
//   --home-shot N               a staged moment of that for screenshots, 1..29; from 12 on of the real game, 16 and 17 its map, 18 and 19 the looks,
//                               20 walking in the town, 21 with all of it built, 22 and 23 the parts of a gun, 24..29 the skills, 30 and on in front of each place, 50 and on its page;
//                               100 and on the ledger, 200 and on each of the people of the town from 2 m, 230 and on from behind,
//                               260 and on you in front of them and what they say,
//                               300..303 the pages before the first four raids
//   --quality Q                 low, medium, high or ultra for this start, whatever is in the settings; for screenshots too
//   --scale N                   with it: the picture's size, 0.5 to 1
//   --focus-blur                focus down the sight and behind menus
//   --dof-percent N             depth of field strength, 0 to 100
//   --motion-blur               use motion vectors to blur moving objects
//   --no-robot-shade            omit robot undersides from ambient occlusion
//   --screen NAME               a screen effect held for a picture: hit, low, down, under, wet or blast (with --shot or --raid-shot)
//   --graphics-page             opens the graphics page: --shot 0 in the main menu, --shot N in the pause menu, --raid-shot 9 in a raid's
//   --bench-graphics [file]     what a frame costs here, to a table and a JSON (GraphicsBench.h), at --quality or at all four;
//                               --bench-frames N (200), --bench-short leaves out the single features. Esc stops it.
//   --bench-flats [file]        the same for a raid on the real Flats: loading, memory, hitches, every site (FlatsBench.h);
//                               --bench-stops N for only the first N places, --bench-at NAME for only that one ("Fight")
//   --bake-ways FOLDER          writes the machines' ways over the Flats as the assets have them now, for assets/sites/ways
//                               (ENVIRONMENTS.md); shows nothing
//   --ui-font N                 Barlow, Inter, Jost, Routed Gothic (1..4); --ui-font-named includes the card
//   --picture-look N or NAME    starts with a picture filter (PictureLooks.h); --picture-look-named
//                               shows its name too, also in a picture
//   --every-look FOLDER         with --shot, --raid-shot, --view and the like: a picture of that in every look
//   --selftest                  presses real keys on the real scene; exits 0 / 1
// Plus the engine's own options (--frames, --capture, --hidden, --novsync ...).
#include "Campaign.h"
#include "FirstTest.h"
#include "FitScene.h"
#include "GantryScene.h"
#include "FightFilm.h"
#include "FlatsBench.h"
#include "FlatsTest.h"
#include "FxScene.h"
#include "GraphicsBench.h"
#include "HomeScene.h"
#include "LockerScene.h"
#include "LoopTest.h"
#include "LootScene.h"
#include "MachineScene.h"
#include "ModelScene.h"
#include "OpeningReel.h"
#include "PictureLooks.h"
#include "UiFonts.h"
#include "RaidScene.h"
#include "ReelScene.h"
#include "HudStage.h"
#include "SessionLog.h"
#include "StorageScene.h"
#include "TideScene.h"
#include "YardScene.h"
#if WL_TUNING_PANEL
#include "TuningPanel.h"
#endif
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_messagebox.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if WL_TUNING_PANEL
namespace {

// A frame's weather and screen effects replace the scene's settings just before
// rendering. Apply the preview to the final copy. Never bind a campaign's Tuning.
void addPicturePreview(sd::TuningPanel& panel, wl::LookSwitch& looks) {
    struct Preview {
        bool enabled = true;
        float exposure = 0, contrast = 1, saturation = 1, temperature = 0;
        float bloom = 0, vignette = 0, grain = 0, sharpen = 0;
    };
    static const sd::ComponentInfo info = [] {
        sd::ComponentInfo i;
        i.name = "Picture preview";
        sd::ComponentBuilder<Preview>(i)
            .field("Enabled", &Preview::enabled)
            .field("Exposure (EV)", &Preview::exposure, {.min = -3, .max = 3})
            .field("Contrast scale", &Preview::contrast, {.min = 0.5f, .max = 2})
            .field("Saturation scale", &Preview::saturation, {.min = 0, .max = 2})
            .field("Temperature offset", &Preview::temperature, {.min = -1, .max = 1})
            .field("Bloom offset", &Preview::bloom, {.min = -0.5f, .max = 0.5f})
            .field("Vignette offset", &Preview::vignette, {.min = -1, .max = 1})
            .field("Film grain offset", &Preview::grain, {.min = -0.1f, .max = 0.1f})
            .field("Sharpen offset", &Preview::sharpen, {.min = -1, .max = 1});
        return i;
    }();
    auto v = std::make_shared<Preview>();
    panel.add({.name = "Picture (this session)", .info = &info, .object = [v] { return v.get(); }, .open = true, .sessionOnly = true});
    looks.preview = [v](sd::PostProcess& p) {
        if (!v->enabled) return;
        p.exposure += v->exposure;
        p.contrast *= v->contrast;
        p.saturation *= v->saturation;
        if (v->temperature != 0) p.temperature = std::clamp(p.temperature + v->temperature, -1.0f, 1.0f);
        if (v->bloom != 0) p.bloomIntensity = std::clamp(p.bloomIntensity + v->bloom, 0.0f, 2.0f);
        if (v->vignette != 0) p.vignette = std::clamp(p.vignette + v->vignette, 0.0f, 1.0f);
        if (v->grain != 0) p.filmGrain = std::clamp(p.filmGrain + v->grain, 0.0f, 1.0f);
        if (v->sharpen != 0) p.sharpen = std::clamp(p.sharpen + v->sharpen, 0.0f, 2.0f);
    };
}

std::unique_ptr<sd::TuningPanel> makePanel(sd::Application& app, const sd::AppConfig& game, bool open, wl::LookSwitch* looks) {
    sd::TuningPanel::Config cfg;
    cfg.visible = open;
    if (char* pref = SDL_GetPrefPath(game.orgName.c_str(), game.appName.c_str())) {
        cfg.file = std::string(pref) + "tuning.json";
        SDL_free(pref);
    }
    const auto scene = [&app] { return dynamic_cast<wl::YardScene*>(app.scene()); };
    cfg.gameWantsMouse = [&app, scene] {
        if (auto* home = dynamic_cast<wl::HomeScene*>(app.scene())) return home->walking();
        return scene() && scene()->wantsMouse();
    };
    auto panel = std::make_unique<sd::TuningPanel>(std::move(cfg));
    if (looks) addPicturePreview(*panel, *looks);
    wl::Tuning names;
    const auto sections = wl::tuningSections(names);
    for (size_t i = 0; i < sections.size(); ++i) {
        const auto values = [scene, i]() -> void* {
            wl::Tuning* t = scene() ? scene()->tuning() : nullptr;
            return t ? wl::tuningSections(*t)[i].data : nullptr;
        };
        // The settings page changes these, and keeps them itself.
        panel->add({.name = sections[i].name, .info = sections[i].info, .object = values, .except = wl::settingNames(), .open = i == 0});
    }
    return panel;
}

} // namespace
#endif

int main(int argc, char** argv) {
    wl::Options opt;
    wl::LootOptions loot;
    wl::HomeOptions home;
    [[maybe_unused]] bool openPanel = false;
    bool tide = false, raid = false, storage = false, game = false, firsts = false;
    std::string guns, robots, skills;
    wl::TideOptions tideOptions;
    bool previewProfile = false, uplands = false, flats = false, setOut = false;
    std::string siteShot, views, fxAt, bakeWays;
    int font = -1;
    bool fontNamed = false;
    float viewSpeed = 0.0f, viewBob = 0.0f;
    int look = 0;
    bool lookNamed = false;
    std::string everyLook;
    int drawn = 2;
    bool film = false;
    int fit = 0, locker = 0, gantry = 0, steps = 0, raidShot = 0, deal = 0;
    bool outlines = false;
    wl::FitScene::View view;
    wl::ModelOptions model;
    std::string reel, effects;
    wl::MachineScene::Options fight;
    wl::ReelScene::Options reelHow;
    wl::HudStageOptions hud;
    std::optional<wl::BenchOptions> bench;
    wl::BenchOptions benchHow;
    std::optional<wl::FlatsBenchOptions> flatsBench;
    wl::FightFilmOptions fightFilm;
    bool sized = false;
    int benchStops = 0;
    std::string benchAt;
    float scale = 0.0f;
    float focusBlur = -1.0f;
    bool motionBlur = false, robotShade = true;
    bool openings = false;
    bool windowReview = false;
    bool scripted = false; // nobody there to close a message box
    sd::AppConfig cfg;
    cfg.window.title = "WRACKLINE";
    cfg.window.width = 1600;
    cfg.window.height = 900;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool more = i + 1 < argc;
        if (!std::strcmp(a, "--selftest")) opt.selftest = true;
        else if (!std::strcmp(a, "--window-review")) windowReview = true;
        else if (!std::strcmp(a, "--panel")) openPanel = true;
        else if (!std::strcmp(a, "--tide")) tide = true;
        else if (!std::strcmp(a, "--tide-creeks")) tideOptions.creeksFirst = true;
        else if (!std::strcmp(a, "--measure")) tideOptions.measure = true;
        else if (!std::strcmp(a, "--pass-02")) opt.pass02 = true;
        else if (!std::strcmp(a, "--gadgets")) opt.gadgets = true;
        else if (!std::strcmp(a, "--grey-player")) opt.greyPlayer = true;
        else if (!std::strcmp(a, "--hidden") || !std::strcmp(a, "--frames")) scripted = true;
        else if (!std::strcmp(a, "--area") && more) opt.area = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--shot") && more) opt.shot = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--beside") && more) opt.beside = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--game")) game = true;
        else if (!std::strcmp(a, "--first")) firsts = true;
        else if (!std::strcmp(a, "--raid")) raid = true;
        else if (!std::strcmp(a, "--guns") && more) guns = argv[++i];
        else if (!std::strcmp(a, "--robots") && more) robots = argv[++i];
        else if (!std::strcmp(a, "--skills") && more) skills = argv[++i];
        else if (!std::strcmp(a, "--raid-shot") && more) raid = true, raidShot = std::max(std::atoi(argv[++i]), 1);
        else if (!std::strcmp(a, "--preview-profile")) previewProfile = true;
        else if (!std::strcmp(a, "--uplands")) raid = uplands = true;
        else if (!std::strcmp(a, "--flats")) raid = flats = true;
        else if (!std::strcmp(a, "--set-out")) setOut = true;
        else if (!std::strcmp(a, "--deal") && more) raid = flats = setOut = true, deal = std::max(std::atoi(argv[++i]), 1);
        else if (!std::strcmp(a, "--site-shot") && more) raid = true, raidShot = 1, siteShot = argv[++i];
        else if (!std::strcmp(a, "--view") && more) raid = true, raidShot = 1, views = argv[++i];
        else if (!std::strcmp(a, "--view-speed") && more) viewSpeed = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--view-bob") && more) viewBob = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--fx-at") && more) fxAt = argv[++i];
        else if (!std::strcmp(a, "--ui-font") || !std::strcmp(a, "--ui-font-named")) {
            fontNamed = !std::strcmp(a, "--ui-font-named");
            if (!more || (font = wl::uiFontOf(argv[++i])) < 0) {
                std::fprintf(stderr, "%s needs a font from 1 to %d\n", a, wl::kUiFamilyCount);
                return 2;
            }
        } else if ((!std::strcmp(a, "--picture-look") || !std::strcmp(a, "--picture-look-named")) && more) {
            lookNamed = a[14] != '\0';
            if (look = wl::pictureLookOf(argv[++i]); look < 0) {
                std::fprintf(stderr, "%s: '%s' is none of these:\n", a, argv[i]);
                for (int k = 0; k < wl::pictureLooks(); ++k) std::fprintf(stderr, "  %2d  %s\n", k + 1, wl::pictureLook(k).name);
                return 2;
            }
        } else if (!std::strcmp(a, "--every-look") && more) everyLook = argv[++i], cfg.maxFrames = 1 << 30, scripted = true;
        else if (!std::strcmp(a, "--drawn") && more) drawn = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--capture-from")) film = true; // the engine's own; the scene stays at its first picture then
        else if (!std::strcmp(a, "--screenshot") && more) cfg.capturePath = argv[++i], cfg.maxFrames = 40, scripted = true;
        else if (!std::strcmp(a, "--bake-ways") && more) bakeWays = argv[++i];
        else if (!std::strcmp(a, "--loot")) loot.on = true;
        else if (!std::strcmp(a, "--seed") && more) loot.seed = home.seed = opt.seed = std::strtoull(argv[++i], nullptr, 10);
        else if (!std::strcmp(a, "--loot-shot") && more) loot.on = true, loot.shot = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--storage")) storage = true;
        else if (!std::strcmp(a, "--storage-shot") && more) storage = true, loot.storageShot = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--home")) home.on = true;
        else if (!std::strcmp(a, "--home-shot") && more) home.on = true, home.shot = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--fit") && more) fit = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--wears") && more) view.wears = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--looks") && more) opt.looks = view.looks = argv[++i];
        else if (!std::strcmp(a, "--locker") && more) locker = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--gantry") && more) gantry = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--steps") && more) steps = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--hud") && more) hud.situation = std::max(std::atoi(argv[++i]), 1), scripted = true;
        else if (!std::strcmp(a, "--hud-back") && more) hud.back = argv[++i];
        else if (!std::strcmp(a, "--hud-bare")) hud.bare = true;
        else if (!std::strcmp(a, "--outlines")) outlines = true;
        else if (!std::strcmp(a, "--no-shadows")) view.shadows = false;
        else if ((!std::strcmp(a, "--eye") || !std::strcmp(a, "--look")) && i + 3 < argc) {
            sd::vec3& to = a[2] == 'e' ? view.eye : view.look;
            for (int k = 0; k < 3; ++k) to[k] = static_cast<float>(std::atof(argv[++i]));
            if (view.fov <= 0.0f) view.fov = 30.0f;
        } else if (!std::strcmp(a, "--fov") && more) view.fov = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--model") && more) model.file = argv[++i];
        else if (!std::strcmp(a, "--turn") && more) model.turn = argv[++i];
        else if (!std::strcmp(a, "--spin") && more) model.spin = argv[++i];
        else if (!std::strcmp(a, "--hide") && more) model.hide = argv[++i];
        else if (!std::strcmp(a, "--break") && more) model.breaks = argv[++i];
        else if (!std::strcmp(a, "--scars") && more) model.scars = argv[++i];
        else if (!std::strcmp(a, "--beside") && more) model.beside = argv[++i];
        else if (!std::strcmp(a, "--pose") && more) model.pose = argv[++i];
        else if (!std::strcmp(a, "--glow") && more) model.glow = argv[++i];
        else if (!std::strcmp(a, "--drive") && more) model.drive = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--lift") && more) model.lift = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--reel") && more) reel = argv[++i];
        else if (!std::strcmp(a, "--fx") && more) effects = argv[++i];
        else if (!std::strcmp(a, "--old")) reelHow.old = true;
        else if (!std::strcmp(a, "--fight") && more) fight.kinds = argv[++i];
        else if (!std::strcmp(a, "--film") && more) reel = fight.folder = argv[++i];
        else if (!std::strcmp(a, "--from") && more) fight.from = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--seconds") && more) fight.seconds = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--near") && more) fight.near = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--cam") && more) fight.cam = argv[++i];
        else if (!std::strcmp(a, "--shoot") && more) fight.shoot = argv[++i];
        else if (!std::strcmp(a, "--strafe")) fight.strafe = true;
        else if (!std::strcmp(a, "--calm")) fight.calm = true;
        else if (!std::strcmp(a, "--side")) reelHow.side = true;
        else if (!std::strcmp(a, "--reloads")) reelHow.reloads = true;
        else if (!std::strcmp(a, "--openings")) openings = true;
        else if (!std::strcmp(a, "--part") && more) reelHow.only = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--every") && more) reelHow.every = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--bench")) opt.bench = true;
        else if (!std::strcmp(a, "--mods") && more) opt.mods = argv[++i];
        else if (!std::strcmp(a, "--swap") && more) opt.swap = argv[++i];
        else if (!std::strcmp(a, "--weather") && more) opt.weather = std::atoi(argv[++i]);
        else if (!std::strcmp(a, "--sky-at") && more) opt.skyAt = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--quality") && more) {
            const auto q = wl::qualityOf(argv[++i]);
            if (!q) {
                std::fprintf(stderr, "--quality: '%s' is not low, medium, high or ultra\n", argv[i]);
                return 2;
            }
            opt.graphics = wl::withQuality({}, *q);
            benchHow.qualities = {*q};
        } else if (!std::strcmp(a, "--scale") && more) scale = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.5f, 1.0f);
        else if (!std::strcmp(a, "--focus-blur")) focusBlur = 1.0f;
        else if (!std::strcmp(a, "--dof-percent") && more) focusBlur = std::clamp(std::atoi(argv[++i]), 0, 100) / 100.0f;
        else if (!std::strcmp(a, "--motion-blur")) motionBlur = true;
        else if (!std::strcmp(a, "--no-robot-shade")) robotShade = false;
        else if (!std::strcmp(a, "--screen") && more) opt.screen = argv[++i];
        else if (!std::strcmp(a, "--graphics-page")) opt.graphicsPage = true;
        else if (!std::strcmp(a, "--bench-graphics")) {
            bench.emplace();
            if (more && argv[i + 1][0] != '-') benchHow.file = argv[++i];
        } else if (!std::strcmp(a, "--bench-flats")) {
            flatsBench.emplace();
            if (more && argv[i + 1][0] != '-') flatsBench->file = argv[++i];
        } else if (!std::strcmp(a, "--fight-film") && more) fightFilm.folder = argv[++i];
        else if (!std::strcmp(a, "--film-at") && more) fightFilm.site = argv[++i];
        else if (!std::strcmp(a, "--film-plan") && more) fightFilm.plan = argv[++i];
        else if (!std::strcmp(a, "--film-seconds") && more) fightFilm.seconds = static_cast<float>(std::atof(argv[++i]));
        else if (!std::strcmp(a, "--film-every") && more) fightFilm.every = std::max(std::atoi(argv[++i]), 1);
        else if (!std::strcmp(a, "--film-eyes")) fightFilm.eyes = true;
        else if (!std::strcmp(a, "--bench-stops") && more) benchStops = std::max(std::atoi(argv[++i]), 0);
        else if (!std::strcmp(a, "--bench-at") && more) benchAt = argv[++i];
        else if (!std::strcmp(a, "--bench-frames") && more) benchHow.frames = std::clamp(std::atoi(argv[++i]), 1, 100000);
        else if (!std::strcmp(a, "--bench-short")) benchHow.features = false;
        else if (!std::strcmp(a, "--size") && i + 2 < argc) {
            sized = true;
            cfg.window.width = std::atoi(argv[++i]);
            cfg.window.height = std::atoi(argv[++i]);
        }
    }
    if (scale > 0.0f || focusBlur >= 0.0f || motionBlur) {
        if (!opt.graphics) opt.graphics.emplace();
        if (scale > 0.0f) opt.graphics->renderScale = scale;
        if (focusBlur >= 0.0f) opt.graphics->focusBlur = focusBlur;
        opt.graphics->motionBlur = motionBlur;
    }
    if (bench) {
        benchHow.warmUp = std::min(benchHow.warmUp, benchHow.frames * 2); // a short run is short
        bench = benchHow;
        cfg.vsync = false;
        cfg.maxFrames = 1 << 30;
        cfg.window.title = "WRACKLINE measures";
        cfg.window.resizable = false; // the numbers are of the size asked for, whatever puts windows in their places here
        if (!sized) cfg.window.width = 1920, cfg.window.height = 1080;
        scripted = true;
    }
    if (flatsBench) { // a raid of its own, with its own saves, that nobody plays
        raid = flats = setOut = scripted = true;
        flatsBench->frames = benchHow.frames;
        flatsBench->settle = std::min(flatsBench->settle, benchHow.frames);
        flatsBench->stops = benchStops, flatsBench->only = benchAt;
        cfg.vsync = false;
        cfg.window.resizable = false;
        cfg.maxFrames = 1 << 30;
        if (!sized) cfg.window.width = 1920, cfg.window.height = 1080;
        if (!opt.graphics) opt.graphics = wl::withQuality({}, sd::Quality::High);
    }
    const bool filming = !fightFilm.folder.empty();
    if (filming) { // the same: nobody plays it
        raid = flats = setOut = scripted = true;
        cfg.vsync = false;
        cfg.maxFrames = 1 << 30;
    }
    if (uplands && flats) {
        std::fprintf(stderr, "--uplands cannot be combined with --flats, --deal, --bench-flats or --fight-film\n");
        return 2;
    }
    if (!bakeWays.empty()) {
        sd::assets::setRoot(sd::assets::baseDir() + "wrackline_assets/");
        const bool ok = wl::FlatsLand::bakeWays(bakeWays, uplands);
        std::printf("%s %s\n", ok ? "the ways are in" : "the ways could not be written to", bakeWays.c_str());
        return ok ? 0 : 1;
    }
    firsts &= game && opt.selftest;
    const bool loop = game && opt.selftest && !firsts, walk = (flats || firsts) && opt.selftest; // the scenes play as always, and LoopTest, FirstTest or FlatsTest is at the keys
    wl::Campaign::teaches = loop || firsts;
    if (loop || walk) opt.selftest = false, opt.gadgets = true, opt.seed = 1, cfg.maxFrames = 1 << 30;
    // Counted frames last a sixtieth of a second each, however slow they are drawn. The reel and the self-test end by themselves.
    if (!reel.empty() || !effects.empty() || ((loot.on || storage || raid) && opt.selftest)) cfg.maxFrames = 1 << 30;
    // The demo has the gadgets everywhere; --pass-02 stays as it was.
    if (!opt.selftest && opt.shot < 0 && !opt.pass02 && !loot.on && !storage) opt.gadgets = true;
    if (loot.on && opt.area < 0) opt.area = 0;   // straight into the yard
    if ((loot.on && loot.shot > 0) || loot.storageShot > 0 || home.shot > 0) opt.shot = 0; // as for any screenshot: the same every time, and no mouse
    cfg.assetsFolder = "wrackline_assets"; // bin/ is shared by every app
    cfg.orgName = "Standard";
    cfg.appName = opt.selftest ? "Wrackline-selftest" : "Wrackline";
    if (previewProfile || uplands) cfg.appName = "Wrackline-Uplands-preview";
    if (raid && opt.selftest) cfg.appName = "Wrackline-raid-selftest";
    if (loop) cfg.appName = "Wrackline-game-selftest";
    if (walk) cfg.appName = firsts ? "Wrackline-first-selftest" : "Wrackline-flats-selftest";
    if (windowReview) cfg.appName = "Wrackline-window-review"; // isolated preferences for interactive F11 checks
    if (flatsBench) cfg.appName = "Wrackline-bench";
    if (filming) cfg.appName = "Wrackline-film"; // Never remove a player raid when resetting a capture.
#if WL_TUNING_PANEL
    // Screenshots and the self-test show the shipped values, not the ones being tried out.
    opt.panel = (openPanel || (!opt.selftest && !loop && !walk && opt.shot < 0 && fit == 0 && locker == 0 && gantry == 0 && reel.empty() && effects.empty() && !tide && raidShot == 0 && hud.situation == 0 && !bench && !flatsBench && !filming));
    cfg.srgbSwapchain = false; // the panel draws straight to it
#endif
    // session.log says when and why the game closed. Not for scripted runs.
    std::string logPath;
    if (!opt.selftest && !loop && !walk && opt.shot < 0 && fit == 0 && locker == 0 && gantry == 0 && reel.empty() && effects.empty() && raidShot == 0 && hud.situation == 0 && !bench && !flatsBench && !filming)
        if (char* pref = SDL_GetPrefPath(cfg.orgName.c_str(), cfg.appName.c_str())) {
            logPath = std::string(pref) + "session.log";
            SDL_free(pref);
        }
    std::string picturesTo;
    if ((!siteShot.empty() || !views.empty()) && !cfg.capturePath.empty() && !film) picturesTo = std::exchange(cfg.capturePath, {}), cfg.maxFrames = 1 << 30; // the scene takes them
    if (walk) picturesTo = std::exchange(cfg.capturePath, {});
    wl::SessionLog log(logPath);
    try {
        sd::Application app(cfg, argc, argv);
        if (!robotShade) app.renderer().setSettingsOverride([](sd::RenderSettings& s) { s.undersideShade = false; });
        [[maybe_unused]] wl::LookSwitch* picture = nullptr;
        if (!tide) { // whose own L is something else
            auto& looks = static_cast<wl::LookSwitch&>(*app.attachLayer(std::make_unique<wl::LookSwitch>(look, fontNamed || lookNamed || (everyLook.empty() && cfg.capturePath.empty() && picturesTo.empty()))));
            picture = &looks;
            if (lookNamed) looks.show(look);
            looks.startFonts(font, font < 0 && !scripted && !logPath.empty() && cfg.capturePath.empty() && picturesTo.empty(), fontNamed);
            if (!everyLook.empty()) looks.takeAll(everyLook);
        }
        wl::LoopTest* test = nullptr; // before the first scene, which looks for a saved game
        if (loop) test = static_cast<wl::LoopTest*>(app.attachLayer(std::make_unique<wl::LoopTest>()));
        if (flatsBench) {
            app.saves().remove(wl::RaidStore::kSlot); // the raid of the last time
            app.attachLayer(wl::makeFlatsBench(*flatsBench));
        }
        if (filming) {
            app.saves().remove(wl::RaidStore::kSlot);
            app.attachLayer(wl::makeFightFilm(fightFilm));
        }
        wl::FlatsTest* walker = nullptr;
        if (firsts) walker = static_cast<wl::FlatsTest*>(app.attachLayer(std::make_unique<wl::FirstTest>(picturesTo)));
        else if (walk) walker = static_cast<wl::FlatsTest*>(app.attachLayer(std::make_unique<wl::FlatsTest>(picturesTo)));
        tideOptions.selftest = opt.selftest;
        tideOptions.shot = opt.shot;
        if (bench) {
            app.attachLayer(wl::makeGraphicsBench(*bench));
            app.setScene(wl::firstBenchScene(*bench));
        } else if (hud.situation > 0) app.setScene(std::make_unique<wl::HudStage>(hud));
        else if (tide) app.setScene(std::make_unique<wl::TideScene>(tideOptions));
        else if (!model.file.empty()) model.outlines = outlines, model.steps = steps, model.view = view, app.setScene(std::make_unique<wl::ModelScene>(model));
        else if (fit > 0) app.setScene(std::make_unique<wl::FitScene>(fit, outlines, steps, opt.pass02, view, opt.mods, opt.swap));
        else if (!fight.kinds.empty() && !reel.empty()) fight.every = reelHow.every > 1 ? reelHow.every : fight.every, app.setScene(std::make_unique<wl::MachineScene>(fight));
        else if (!reel.empty() && openings) app.setScene(std::make_unique<wl::OpeningReel>(reel, reelHow));
        else if (!reel.empty()) reelHow.mods = opt.mods, app.setScene(std::make_unique<wl::ReelScene>(reel, reelHow));
        else if (!effects.empty()) app.setScene(std::make_unique<wl::FxScene>(effects, reelHow.only));
        else if (locker > 0) app.setScene(std::make_unique<wl::LockerScene>(locker, steps, opt.pass02));
        else if (gantry > 0) app.setScene(std::make_unique<wl::GantryScene>(gantry, steps));
        else if (raid) {
            const bool movingView = !views.empty() && siteShot.empty() && (viewSpeed != 0.0f || viewBob != 0.0f);
            auto scene = std::make_unique<wl::RaidScene>(wl::RaidOptions{.selftest = opt.selftest, .shot = raidShot, .panel = opt.panel, .robots = robots, .guns = guns, .skills = skills, .uplands = uplands, .flats = flats, .siteShot = siteShot, .view = views, .fxAt = fxAt, .drawn = drawn, .picturesTo = walk ? std::string() : picturesTo, .now = setOut, .weather = opt.weather, .beside = opt.beside, .skyAt = opt.skyAt, .graphics = opt.graphics, .screen = opt.screen, .looks = opt.looks, .graphicsPage = opt.graphicsPage, .deal = deal, .seed = flatsBench || filming || movingView ? 1u : 0u});
            if (movingView) scene->watch = [&app, viewSpeed, viewBob](sd::Camera& camera) {
                auto ahead = camera.forward();
                ahead.y = 0.0f;
                const float frame = static_cast<float>(app.timing().frameIndex);
                const float travel = viewSpeed * frame / 60.0f + viewBob * std::sin(sd::math::kTau * frame / 30.0f);
                if (glm::length(ahead) > 1.0e-4f) camera.position += glm::normalize(ahead) * travel;
            };
            app.setScene(std::move(scene));
        } else if (home.on) app.setScene(std::make_unique<wl::HomeScene>(opt, home));
        else if (storage) app.setScene(std::make_unique<wl::StorageScene>(opt, loot));
        else if (loot.on) app.setScene(std::make_unique<wl::LootScene>(opt, loot));
        else app.setScene(std::make_unique<wl::YardScene>(opt));
#if WL_TUNING_PANEL
        if (opt.panel) app.attachLayer(makePanel(app, cfg, openPanel, picture));
#endif
        const int code = app.run();
        if (test) return test->finish();
        if (walker) return walker->finish();
        return code != 0 ? code : wl::g_exitCode;
    } catch (const std::exception& e) {
        SD_ERROR("WRACKLINE stopped: {}", e.what());
        log.failed(e.what());
        if (!logPath.empty() && !scripted) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "WRACKLINE stopped", e.what(), nullptr);
        return 1;
    }
}
