# The tide: clock, water, flooded ground and machines leaving

Branch `claude/project-thread-4ynkp8`, on top of the v3 demo `4329fd5`. Nothing was pushed or merged. Without `--tide` the game starts as before.

## 1. What works, and how to try it

Get the v3 demo from its two bundles first (see the shared brief), then:

```sh
git fetch wrackline-tide.bundle claude/project-thread-4ynkp8:wrackline-tide
git checkout wrackline-tide
# build the target "wrackline" as usual, then
wrackline --tide
```

You get 900 by 900 m of plain grey ground with the seven sites at their GDD heights and three boxes at each, standing in for a Drover, a Picker and a Bulwark. The keys are on the screen. The useful ones:

| Key | What it does |
|---|---|
| T | time at 1, 10 or 60 times speed |
| 1 to 5, `[` and `]` | jump to a moment of the raid, or a minute back or on |
| G, H, F | next site, home, fly |
| K | swap the creeks: as laid out, or filling first |
| N, O | show the navmesh, hide the sea |
| L, P, F5 and F9 | raid length, pause, save and load |

- **Tide clock** (`Tide.h`). Water height at any moment, and the time until a place floods or dries. It has no screen or engine parts in it. All seven sites dry and flood at the GDD's times. It stops when the game pauses and can be saved and restored.
- **The sea** (`TideWater`). One 900 m water volume that follows the clock.
- **Flooded ground.** The navmesh is cut into 1 m bands when it is built. As the water rises a band is switched off, and on the ebb it comes back exactly as it was. Nothing is rebuilt.
- **Machines leave** (`TideRetreat`). When water reaches a machine's hull it heads for the nearest ground that stays dry, waits there, and goes back when its post is dry. The rule only decides; each machine does its own walking. The real robots are not hooked up.

### Two findings to know about

**1. Slow Bulwarks get caught by the water.** The GDD says a machine leaves when water reaches its hull. On level ground the water then moves faster than a Bulwark walks. This is on my test ground, with the Bulwark's own speed:

| Raid and creeks | Leaves | Caught, of 21 machines |
|---|---|---|
| 25 min, creeks today | at the hull | 2 (Marigold, Keelyard) |
| 25 min, creeks fill first | at the hull | 4 (Marigold, Cable Halls, Keelyard, Outfall) |
| 20 min, creeks today | at the hull | 3 |
| 32 min, creeks today | at the hull | 2 |
| 25 min, creeks today | 60 seconds early | 0 |

Only Bulwarks were caught. Which ones depends on where they are on their round. The rule follows the GDD for now; see question 2.

**2. Deeper creeks alone don't cut off the way home.** The layout's creeks run the same way you walk home. Making them 4 m deep adds 6 seconds from the Outfall and 2 from Cable Halls. To make "creeks fill first" mean something I had to add one creek across the roads, with dry ground left at both ends. See question 1.

## 2. What was checked

**Tested automatically**
- The engine's 560 test cases and the game's 125 pass. 11 of the engine's and 18 of the game's cover the tide. One further test only prints the creek numbers and runs when asked for.
- They cover the GDD's flood times on the clock and again on the built ground, all three raid lengths, paths closing and coming back, machines leaving through whole raids, and a raid saved in the middle going on the same.
- A run of real key presses in the engine (`--tide --selftest`) passes, with a real pause and F5/F9.

**Seen in the engine:** still pictures only, on a software renderer.

**Not tested**
- Nobody has played it.
- A real graphics card, a Windows build, and the changed water shaders on Direct3D.
- Moving water as video. I looked at stills.
- Mouse look, flying, and the L, G, H, N, O and bracket keys.
- The real Bulwark needs wider paths than the stand-in, which uses the same navmesh as the others.

### What it costs

**These hold on a processor**, measured in the cloud:

| What | Time |
|---|---|
| Building the navmesh for 900 by 900 m, once | 2.3 to 3.8 s |
| Closing or opening a 1 m band | 0.02 ms, at worst 0.1 to 0.2 |
| Tide and leaving rule, 21 machines, each step | 0.004 ms |
| The sea itself, each step | under 0.01 ms |
| Each floating object | 0.012 to 0.018 ms |

**These need the PC.** There is no graphics card in the cloud, so whether the sea is fast enough is still unknown. On the software renderer at 1600 by 900 the sea's own pass was 66 ms of a 715 ms frame, about 9% of it. Seen from the shore in another scene it was a little under half as expensive as the lighting pass. Neither share can be carried over to a real card.

To measure on the PC, run `wrackline --tide --measure --novsync --size 1920 1080`. It writes the frame time and every pass to the log with the sea on, not drawn and gone, then closes. Look at the "Liquids" line and the difference in frame time.

### What I changed so water can be this big

At 900 m the engine drew the sea in 5.6 m squares, so its waves were missing. Distant water flickered, and flat shores had a hard brown line. All three are fixed for water over 160 m; a smaller pool rendered exactly as before. It is still one draw, with about 105,000 triangles instead of 51,200.

Two things still look off: from high up the waves show a regular pattern, because the engine adds up only six; and the shore foam is about 7 m wide on flat sand (`look.foam` makes it narrower).

## 3. Files changed outside my own, and what it depends on

New in the game: `Tide`, `TideWater`, `TideRetreat`, `TideGround`, `TideWay`, `TideScene` and three test files. New in the engine: `WaterGrid.h`, `test_navigation_flood.cpp`, `test_water_large.cpp`.

| Existing file | Change |
|---|---|
| `games/wrackline/src/main.cpp` | options `--tide`, `--tide-creeks`, `--measure` |
| `games/wrackline/README.md` | a section on the tide |
| `engine/.../Navigation.h`, `.cpp` | bands, `setFloodLevel`, `nearestHighGround`. Off unless a band height is set. Navmesh files are now version 3; older ones still load |
| `engine/.../FluidRenderer.cpp`, `FluidSystem.cpp` | the finer grid for large water; still objects no longer collected each step without need |
| `shaders/`: `water.vert`, `water.frag`, `water.hlsli`, `liquid.hlsli`, `fluid_composite.frag` | large water; three compiled shaders remade |
| `bench/bench_main.cpp` | a benchmark for large water |

**Joining the other tasks.** I tried a merge with each of the Raid, Loot, Gun mods and Locker bundles. Each conflicts only in `main.cpp`, and Gun mods also in `README.md`. I did not build a merged result.

**Raid** has a stand-in for the tide with the same curve. This takes its place. I compiled it against the raid branch, and over a whole raid the heights are the same and the flood times within 0.01 seconds:

```cpp
class RealTide : public RaidTide {
public:
    explicit RealTide(RaidLength length) : m_chart(length) {}
    float height(double s) const override { return m_chart.height(s); }
    double reaches(float level, double from) const override {
        const auto dry = m_chart.dry(level);
        if (!dry) return from; // the water never leaves it
        return dry->to == TideChart::kNever ? wl::kNever : std::max(from, static_cast<double>(dry->to));
    }
private:
    TideChart m_chart;
};
```

**The robots (demo task)** need, when the demo work is done: one `TideRetreat` each, a step that drives to its goal, and their navmesh built with `bandHeight = 1`. `TideRetreat.h` shows the code. The Bulwark's wider navmesh needs its own flood level.

**One thing to know:** ground stays walkable until the highest hull using the navmesh is under, so that a machine isn't left without ground while it leaves. A machine can therefore plan a path through water up to about 1.9 m deep.

## 4. Placeholders

- 20 and 32 minute raids stretch the whole curve evenly (`TideChart`).
- High ground must stay dry for 240 seconds, machines keep 4 m apart, and they look up to 1,200 m away (`RetreatNumbers`).
- Head start before water touches the hull: 0 seconds, which is the GDD's rule (`RetreatNumbers::early`).
- "Creeks fill first" is 4 m deep with one creek across, whose course I made up (`kCreeksFirst`).
- The test ground: site positions come from the layouts nobody has approved yet; cover blocks and patrol rounds are mine.
- The sea's colour, waves and foam are the engine's defaults.

## 5. Questions for Ryan

The first option is how it works now.

1. **Should the creeks fill first and cut off the straight way home?**
   a) No, as laid out. b) Yes, with a creek across the roads. c) Yes, and swimming costs something, such as stamina or a wet pack.

   | Leaving from | Way home at low water | Dry way closes, a | Dry way closes, b | Extra time in b, leaving as the site floods |
   |---|---|---|---|---|
   | Outfall | 174 s | 15:20 | 14:20 | 6 s |
   | Keelyard | 142 s | 16:40 | 15:45 | 18 s |
   | Cable Halls | 124 s | 17:45 | 16:30 | 17 s |

   The other four sites don't change. In all versions a player who swims gets home from anywhere until the raid ends, so b alone is a small detour. "Closes" means deeper than 1.2 m, where you start to swim. Jogging at 4.4 m/s, without cover in the way.
2. **What about Bulwarks that are too slow for the water?**
   a) They are caught. b) Slow machines leave about a minute early, and none is caught. c) They walk faster while leaving.
3. **What happens to a machine that is caught?**
   a) It stands still under water and works again when the water has gone. b) It shuts down and can be salvaged at low water. c) It is destroyed.
4. **Do machines fight while they leave or wait?**
   a) Left open: the rule only says where to go, and the boxes on the test ground never fight. b) Leaving comes first, they shoot only if you are close. c) They fight as usual.
5. **What happens to the tide in 20 and 32 minute raids?**
   a) Everything stretches evenly. b) Water rises at the same speed and only the low water in the middle is longer or shorter.
6. **How long should high ground stay dry for a machine to choose it?**
   a) Four minutes. In the tests a machine moved about twice a raid. b) Until the raid ends, so they move once but farther. c) Any dry ground, so they keep moving up ahead of the water.

Not part of this: the Gantry, which goes the other way at 20:00, and wet ground drying out (GDD board 11).
