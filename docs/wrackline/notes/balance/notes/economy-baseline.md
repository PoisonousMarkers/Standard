# The economy before the balance pass

Measured on 23 December 2026 with `wrackline_market_sim`, branch `balance-raid`, commit ef6c0c3, on the numbers then in
`assets/data`. Nothing in `assets/data` was changed. This is the "before" to compare with.

"Pay" is what traders give (half of what they ask), "ask" what they ask. All sums are chits.

## The short answer

1. **The 18 against 789 was the test raid, not the game.** 789 is the test kit at pay, less the rounds fired. The game itself
   starts with a free kit, at risk 0. 18 is one or two small boxes at pay. A real first raid brings home about 90 (slow),
   145 (usual) or 190 (good), those that go down included; a usual raider who gets home has 199 in the middle case.
2. **Going down costs almost nothing.** The pack lies on the safe bank, 34 to 239 m from the start, and 98 to 99% are fetched.
   A usual raider takes out kit for 626 and in the end loses about 6 of it a raid.
3. **Kit does not pay.** In the late story a usual raider takes out 853 and brings home 230. With a Bodkin and an own pack one
   brings home as much as with a Halyard, a vest of 75 and a bigger pack (279 and 289).
4. **The story stops on one part.** 58% of the usual raider's raids without anything new lack ceramic plate. Nobody sells it. Slow raiders sit
   on 2,900 chits at raid 65 with nothing to buy.
5. **The pack is full after 8 minutes of 25.** The sea hardly takes anybody: under 1 raid in 1,000. One site a raid is enough.
6. **Far is hardly better than near.** From the lightship to the Outfall a minute brings 32 to 48, the Outfall 43. The Outfall holds less
   than the Keelyard.

## What this rests on

From the game itself: the map, every place, what is in it, wrecks, prices, tide, ways out, pack, weight, speeds, the town.

Made up (all in `src/WalkedRaid.h` and the top of `WalkedRaid.cpp`):

- **Survival is set, not found.** `Walker::caught` = 1.4: a raid costs 1.4 good hits a fight more than a duel does. That one
  number for all three raiders gives 48% home for the slow on a first raid with the free kit, 70% for the usual and 85% for
  the good over the story. So "how many come home" is no result. How that *changes* when you change robots, guns or loot is.
- **Duels** are a first run of `wrackline_fight_sim` (40 fights each, level I). Its player is made up too. Use a new run
  after any change to weapons or robots: `--bandages 0 --skill all --csv fights.csv`, then `--fights fights.csv` here.
- How easily machines notice you (0.022 a second close by), 13 s to look round each place, who goes for which machine.
- **Detours** inside a site (x1.35 to 2.2). Measured on the machines' ways, but 4 places in 10 can't be reached on those (a climb or a roof), and
  those are guessed. Between sites x1.07, measured.

How much the main guess matters: with `--caught` 1.0 and 1.8 instead of 1.4, 77 and 66% of the usual raider's raids end at home, and
there are 1.15 and 0.64 new things per two raids, so the pace of point 4 is no better known than that. Points 1 to 5 stay as they are. Point 6
does for the slow and the usual raider.

## The complaint: 18 chits found, 789 of kit

The page after a raid counts both sides at **pay**. The kit was `RaidGame::firstHome`, which only the test raid hands out:

| | ask |
|---|---|
| Halyard 300, Scupper 180, 2 gun parts 180 | 660 |
| 180 rifle rounds 360, 48 shells 96 | 456 |
| 3 limpets 135, 3 bells 90, 3 fog pots 90 | 315 |
| pack 70, 5 bandages 60, 2 stims 36 | 166 |
| **all** | **1,597** |

Half of that is 798; less a few rounds, 789. More than a quarter of it is rounds, which no trader takes back.

The 18: the boxes nearest the start hold bolts, wiring and plates. Opening only the first ones you come to brings, in all, 15 for
one, 34 for two, 60 for three, 110 for five. So 18 is somebody who opened one or two and left, not bad luck.

```
THE FIRST RAID, 1000 times each. Nobody knows the map yet. "pay": what traders give, half of what they ask

With the free kit: 0 chits at what traders ask, 0 at what they pay (which is what the page after a raid counts)
  raider     home   down    sea minutes   cases machines turned up came home  used up      net   of those home: worst tenth, median, best tenth (pay)
  slow        48%    52%   0.0%     7.6     2.8      2.5       155        91        0       91   34, 149, 280
  usual       70%    30%   0.0%     6.9     3.6      3.4       207       144        0      144   58, 199, 312
  good        82%    18%   0.0%     5.9     4.5      3.7       253       190        0      190   84, 228, 330

With the first kit of the test raid (RaidGame::firstHome): 1597 chits at what traders ask, 798 at what they pay (which is what the page after a raid counts)
  raider     home   down    sea minutes   cases machines turned up came home  used up      net   of those home: worst tenth, median, best tenth (pay)
  slow        39%    61%   0.0%     8.7     3.5      4.9       232       132      257     -947   204, 276, 366
  usual       75%    25%   0.0%     7.8     4.5      5.5       295       214      189     -324   199, 264, 360
  good        86%    14%   0.0%     6.6     4.8      5.4       314       234      147     -114   194, 257, 354

Opening only the first places one comes to, all of it brought home (pay): 1: 15, 2: 34, 3: 60, 4: 69, 5: 110, 6: 124, 7: 135, 8: 147
```

With the test kit the net is far below 0 because one raid can't fetch the pack: it is lost here for good.

What to do about the page, whatever the prices: do not set the kit that came home against the finds. Show what was found, what was used up, and
what was lost. That is a change to the page, not made here.

## What is wrong with today's numbers

**Risk and reward**

1. *Losing is free* (see above). Either fewer packs should come back, or fetching should cost something: a pack lower on the
   shore, a machine near it, part of it gone. No price can make a kit feel at risk as long as this holds.
2. *Better kit brings no more.* Usual raider who knows the map, 400 raids each, one stack of rounds:

   | kit | home | brought home, all raids (pay) | left for want of rounds |
   |---|---|---|---|
   | Bodkin, small pack | 84% | 207 | 10% |
   | Bodkin, pack | 81% | 279 | 13% |
   | Scupper, pack | 80% | 197 | 50% |
   | Halyard, pack | 84% | 265 | 26% |
   | Halyard, pack, vest 50 | 85% | 263 | 33% |
   | Halyard, bigger pack, vest 75 | 86% | 289 | 41% |
   | Longshore, bigger pack, vest 75 | 87% | 219 | 65% |

   Two reasons. In the duels a tier 4 gun breaks a Drover in 10 s and the free Bodkin in 15 s, for the same damage taken. Also, one stack
   of shells (24) or long rounds (30) is not enough for a raid. The pack (70 chits) is the only thing that clearly pays.
3. *Haul against kit* on a raid that ends at home, late story, usual raider: about 340 at pay against 853. `references.md`
   has 0.8 to 1.7 for dear kits in other games; here it is 0.4.
4. *The wrong machines pay.* Chits for each percent of going down, usual raider: Picker 11.6, Lark 8.2, Locker 2.7, Drover 1.2, Bulwark 0.7.
   A Drover's wreck (29) is worth hardly more than a Picker's (20) and is the most common way to go down. The Gantry
   (225) looks easy in the duels, 25 s with a Bodkin; check that in the game before trusting it.

**Loot**

5. *Tier 2 cases are hardly better than tier 1*: 36 to 67 against 30 to 63. Tier 3: 65 to 128. Furniture: 12 to 39.
6. *The Outfall*, farthest (715 m), driest last (3:16) and flooded first (14:49), holds 646. The Keelyard holds 800.
   The Outfall's tier 3 cases are worth 94, the Keelyard's 128.
7. *Wrecks and gun parts carry the economy*: wrecks are 32% of what comes home, cases of all tiers together 35%. Gun parts are a quarter of the income.
8. *Goods, aid and scrap don't matter*: together 12% of what comes home. Scrap also loses to rounding: wiring 3 pays 1, copper cable 5 pays 2.
9. *The pack is what ends a raid* (52% of the usual raider's), after one site. Late in the raid, the tide and the last boat hardly come up.

**Progress**

10. *Ceramic plate, gun barrels and gun coils are the wall.* No trader sells ceramic plate. It comes from Bulwarks, which most
    raiders can't take on, and from luck in cases. The vest that would help against Bulwarks needs two of them.
11. *New things*: usual raider 0.87 per two raids against the 1 asked for; 1.44 in raids 1 to 10, 0.62 in 41 to 65. Slow 0.44 and 0.09
    at the end. The bigger pack, vest 75, quiet boots and the Keelson come after raid 80 for the usual raider.
12. *Money runs short, then is no use.* Until raid 40 the usual raider has under 300. The slow one, stuck on parts, has 2,900 at raid 65.
13. *Dearer to build than they are worth*: bigger pack 166%, vest 75 158%, Keelson 149%, quiet boots 149%, vest 50 128%. Scupper, Gaff, Fid, pack and
    line gun cost 61 to 66%.
14. *The line gun* (260) has no use the simulated raider knows; it stays at home.

**Money loops** (every recipe, trader and contract tried)

15. Nothing can be bought or built and sold on at a profit.
16. Three contracts can be filled from the traders' shelves at a profit, whenever they come up: lamps +29, deck repairs +21, carpenter +13.
    Small, held back by stock and by three open contracts at a time. Raise the price of the parts or lower the pay a little.
17. Contracts pay 2.3 to 4.1 times what the same things sell for, the feast 1.1.
18. Building found parts into something to sell gains at most 14 (Scupper). Harmless.

```
LOOPS
1. Bought or built with money alone, then sold to a trader:
   none
2. Contracts filled with money alone, for a profit:
   deck_repairs   pays  65 for 4 shell_plate, 10 bolts, which costs 44: +21 and 1 morale, again and again
   carpenter      pays  45 for 2 tools, which costs 32: +13 and 1 morale, again and again
   lamps          pays  80 for 5 wiring, 4 copper_cable, 1 battery, which costs 51: +29 and 2 morale, again and again
3. Contracts against selling the same things to the traders (pay, sale, how many times as much):
   infirmary        60    25   x2.4
   winter_stores    55    24   x2.3
   school           45    16   x2.8
   deck_repairs     65    22   x3.0
   carpenter        45    16   x2.8
   lamps            80    21   x3.8
   pumps            75    24   x3.1
   ward_power      120    37   x3.2
   level_lamp       70    17   x4.1
   stern_ramp      100    28   x3.6
   library         120    48   x2.5
   feast            60    55   x1.1
4. Found things that are worth more built into something (sale of the parts and the money it takes, sale of the product):
   bodkin                         28 ->   30  (+2)
   scupper                        76 ->   90  (+14)
   gaff                           83 ->   90  (+7)
   bandage                         5 ->   12  (+7)
   pack                           32 ->   35  (+3)
   line_gun                      122 ->  130  (+8)
   fog_pot                        13 ->   15  (+2)
   decoy_bell                     12 ->   15  (+3)
   halyard_barrel_long_1          18 ->   22  (+4)
   halyard_barrel_muffled_1       18 ->   22  (+4)
   halyard_barrel_brake_1         18 ->   20  (+2)
   halyard_magazine_long_1        16 ->   17  (+1)
   halyard_sight_magnified_1      16 ->   17  (+1)
   halyard_barrel_brake           39 ->   50  (+11)  needs a drawing
   halyard_sight_magnified        43 ->   45  (+2)  needs a drawing
   halyard_sight_open             26 ->   35  (+9)  needs a drawing
   scupper_magazine_large         36 ->   40  (+4)  needs a drawing
   scupper_stock_heavy            39 ->   40  (+1)  needs a drawing
   bodkin_magazine_breaker       118 ->  120  (+2)  needs a drawing
5. Dearer to build than to buy, both at what traders ask (parts and money, price):
   none
6. What a gun or gear costs to build against its worth in market.json:
   scupper          112 of  180  (62%), sells for 90
   halyard          287 of  300  (96%), sells for 150
   sprat            308 of  340  (91%), sells for 170
   longshore        535 of  480  (111%), sells for 240
   donkey           738 of  700  (105%), sells for 350
   gaff             116 of  180  (64%), sells for 90
   fid              184 of  280  (66%), sells for 140
   windlass         444 of  460  (97%), sells for 230
   keelson         1130 of  760  (149%), sells for 380
   bollard          860 of  740  (116%), sells for 370
   kedge            740 of  660  (112%), sells for 330
   pack              46 of   70  (66%), sells for 35
   vest_50          204 of  160  (128%), sells for 80
   vest_75          504 of  320  (158%), sells for 160
   quiet_boots      268 of  180  (149%), sells for 90
   big_pack         332 of  200  (166%), sells for 100
   line_gun         159 of  260  (61%), sells for 130
```

## The map

```
THE MAP: chits at what traders pay, on average over 2000 raids. A place is counted by how often something stands there

                     from   dryfloodssealed cases by tier              furn   a case is worth              furn lying   THE SITE
                    start  from    at     1     2     3              1     2     3                      
Causeway              14m  0:00 22:20   1.6   1.8   0.6   4.0     30.0  41.4  72.7  13.7  66.0       285
Marigold lightship   283m  0:00 21:05   2.3   1.1   0.7   5.0     31.4  36.3  78.6  12.3  92.0       316
Pumphouse Nine       330m  1:06 19:30   1.1   1.2   1.7   6.0     35.1  49.7  76.0  18.8  82.5       423
Settling Ponds       331m  1:38 18:29   1.3   1.3   1.4   6.0     32.6  41.5  64.6  18.4 170.5       467
Cable Halls          490m  2:08 17:27   1.7   1.0   1.3   5.0     44.8  64.1  81.2  16.4 185.0       514
Keelyard             568m  2:38 16:19   0.8   1.9   1.3   7.0     57.3  66.7 127.7  38.7 193.0       800
Outfall              715m  3:16 14:49   0.4   1.7   1.9   5.0     62.5  60.9  94.5  28.7 195.0       646
between the sites      0m     -     -   2.1   1.9   0.0   3.0     30.7  60.1   0.0  10.7  87.0       299
everything                                                                                                                3750

MACHINES: how many, and what their wrecks hold together
  Causeway               57  1 lark, 2 picker
  Marigold lightship    106  1 drover, 1 lark, 3 picker
  Pumphouse Nine        106  1 drover, 1 lark, 3 picker
  Settling Ponds        164  1 drover, 2 lark, 1 locker, 3 picker
  Cable Halls           193  2 drover, 2 lark, 1 locker, 3 picker
  Keelyard              585  1 bulwark, 3 drover, 1 gantry, 2 lark, 2 locker, 3 picker
  Outfall               454  2 bulwark, 3 drover, 3 lark, 2 locker, 2 picker
  between the sites     168  4 lark, 5 picker
  a wreck, on average:  bulwark 97  drover 29  gantry 225  lark 17  locker 41  picker 20

WAYS OUT: when they open and close, and how far each site is from them in a straight line, m
                                    Causeway Marigold  Pumphouse Settling  Cable Hal  Keelyard   Outfall     start
  Causeway gate     0:00 - 22:20            21       289       333       338       496       576       721         7
  Ponds hatch       0:00 - 25:00           344       218       371        51       315       213       403       356
  Service hatch     0:00 - 25:00           466       529       201       301        52       434       344       480
  Skip A            4:00 - 20:00           160       343       161       254       329       501       583       173
  Skip B            4:00 - 20:00           276       131       383       109       382       289       496       287
  Skip C            4:00 - 20:00           534       478       377       245       163       243       167       548
  Bell buoy A      17:24 - 23:45           592       446       520       274       336        92       203       605
  Bell buoy B      18:05 - 23:45           546       599       270       365        89       461       315       559
  Bell buoy C      20:08 - 23:45           401       562        85       384       236       581       531       412
  a pack lost there, to the start         34       239       239        77       176       208        41

NEAREST TO THE START: what somebody finds who opens the first they come to
     6 m  lying about   tier 0  halyard_round            in 100% of raids, worth  30.0
     7 m  case          tier 1  tools                    in  27% of raids, worth  27.8
    21 m  case          tier 2  ledger, tools            in  44% of raids, worth  34.0
    22 m  cabinet       tier 1  ammunition               in 100% of raids, worth  19.4
    23 m  lying about   tier 0  bodkin_round             in 100% of raids, worth  12.0
    24 m  case          tier 1  any                      in  25% of raids, worth  28.6
    24 m  lying about   tier 0  stim                     in 100% of raids, worth   9.0
    25 m  case          tier 2  sump                     in  45% of raids, worth  50.9
    25 m  cabinet       tier 2  tools                    in 100% of raids, worth   9.3
    27 m  case          tier 3  sump                     in  58% of raids, worth  72.7
    30 m  case          tier 1  any                      in  28% of raids, worth  30.8
    34 m  crate         tier 1  copper cable             in 100% of raids, worth  14.2
    37 m  case          tier 1  cargo                    in  25% of raids, worth  30.4
    39 m  case          tier 1  cargo                    in  26% of raids, worth  31.7
    39 m  lying about   tier 0  bandage                  in 100% of raids, worth  12.0
    40 m  cabinet       tier 1  medicine                 in 100% of raids, worth  11.8
    41 m  case          tier 2  medicine                 in  45% of raids, worth  41.3
    42 m  case          tier 2  washed in                in  46% of raids, worth  39.5
    45 m  case          tier 1  any                      in  27% of raids, worth  30.5
    54 m  lying about   tier 0  tinned_food              in 100% of raids, worth   3.0
   131 m  case          tier 1  tools                    in  22% of raids, worth  26.8
   133 m  lying about   tier 0  bandage                  in 100% of raids, worth  12.0
   149 m  lying about   tier 0  bodkin_round             in 100% of raids, worth  12.0
   150 m  case          tier 1  ammunition               in  19% of raids, worth  48.7
```

## The whole report

What each line of the shopping does now is in the commit; the old way of playing raids is `--raids-by pretend`.

```
MARKET SIMULATION: 200 raiders of each kind, 80 raids each
There are 47 new things: 13 workshop levels, 17 drawings to learn, 17 first builds. Over the story's 65 raids that is 1.45
for every two raids; the design asks for 1. Ledger pages are something new as well, but they are not counted.
Raids are walked on the real map: what is found, where, the tide and the ways out are the game's, how well somebody walks
and fights is a guess (WalkedRaid.h). Fights: by the table in it.
The raider goes for the nearest new thing first, replaces a lost pack and gun unless they lie there to be fetched, takes the
best gun it can stand to lose, fits the gun parts that suit it and sells the others, and does the contracts that pay more
than the traders. With what is left it buys the upgrade table and raises its best gun.

slow RAIDER
  new things per two raids        1-10: 1.01  11-20: 0.89  21-40: 0.36  41-65: 0.09  1-65: 0.44
  two raids with something new    1-10: 63%  11-20: 62%  21-40: 30%  41-65: 8%  1-65: 31%
  longest run without (median)    1-50: 14 (average 15.5, worst tenth 23)  1-65: 23 (average 24.3, worst tenth 36)
  money (median)                  raid 5: 30  raid 10: 59  raid 20: 147  raid 40: 941  raid 65: 2909
  raid of each level (median)     gun_bench: 16 / >80 (from level 2)  net_loft: 3 / >80 / >80
        winch_room: 12 / 26 / >80  radio_room: 8 / 18 / >80  boathouse: 18 / >80 (from level 2)
  raid of each first (median)     scupper: 7  halyard: 33  sprat: 38  longshore: >80  donkey: >80  gaff: 7  fid: 42
        windlass: >80  keelson: >80  bollard: >80  kedge: >80  pack: 5  vest_50: >80  vest_75: >80  quiet_boots: >80
        big_pack: >80  line_gun: 16
  all levels and builds done    median raid >80, first tenth >80   with all drawings too: median raid >80, first tenth >80
  the nearest goal lacked         ceramic_plate 41%  gun_barrels 37%  money 16%  gun_coil 7%  wheel_motor 6%  tools 5%
        copper_cable 4%  bolts 3%  wiring 3%  power_cell 2%
  contracts done, each raider     infirmary 3.5  winter_stores 3.4  school 3.1  deck_repairs 3.7  carpenter 4.7
        lamps 4.4  pumps 3.3  ward_power 3.6  level_lamp 4.1  stern_ramp 2.7  library 0.6  feast 0.8
  income per raid               134: 75% from selling, 25% from contracts
    of it from                    part 27%  mod 26%  core 9%  aid 4%  gadget 3%  power 2%  goods 2%  key 2%  scrap 0%
        plan 0%
  spent per raid                23 on levels and firsts, 7 on parts for them and for contracts, 48 on rounds, bandages and replacements, 0 on gun parts
  came home 52%, took an own gun 76%, drawings learned 0.6
  upgrade table (median)        raid 22; 9.1 levels paid for, 4 money per raid; highest of a gun (median) IV
  raid of a gun's first level     II: 23  III: 29  IV: 67  gun parts fitted: 10.0

  A RAID, ON AVERAGE (chits)               1-5      6-15     16-35     36-65      1-65
  came home, %                              52        53        51        52        52
  went down, %                              48        47        48        47        48
  taken by the sea, %                      0.1       0.0       0.1       0.0       0.0
  took a gun of their own, %                 2        34        73        93        71
  minutes                                  8.1       7.8       8.0       7.9       7.9
  sites                                    1.4       1.4       1.4       1.4       1.4
  supply cases                             1.7       1.7       1.9       1.9       1.9
  cabinets, crates, drawers                1.3       1.4       1.6       1.7       1.6
  machines broken                          3.1       3.3       3.8       4.2       3.9
  damage taken                             152       155       166       168       164
  turned up, at what traders pay           177       193       222       235       220
  BROUGHT HOME, at what they pay            81       138       168       176       160
    the same at what they ask              161       276       335       352       321
    left lying of what turned up, %         40        21        16        17        19
  KIT taken out, asking price               38       183       476       839       565
    used up of it                           18        41        82       123        90
    lost of it by going down                20       119       326       560       379
    lost before and fetched back            12       105       311       557       370
    packs fetched, % of the lost            80       101        99       101        99
  finds lost by going down, pay             52        72        85        81        78
  NET GAIN: home - used - lost + back        55        83        71        50        62
  brought home / kit                      2.11      0.75      0.35      0.21      0.28
  pack when home: slots in use, %           68        78        89        94        88
  pack when home: of its kg, %              81        75        78        78        78
  packs over 90% by one of them, %          78        74        88        94        88
  why they turned back, % of raids
    went down before                        41        41        44        44        43
    the pack is full                        29        32        41        47        42
    hurt, and no bandage left               14         9         7         7         8
    out of rounds                           14        15         7         2         6
    late enough                              1         1         1         1         1
    nothing more in time                     1         1         1         0         1
  by where it was, % of what came home
    wrecks                                  31        26        26        28        27
    found before, fetched                   18        24        24        22        23
    cases tier 3                            15        15        16        16        16
    cases tier 2                            11        11        11        10        10
    cabinets, crates, drawers               10         9         8         9         9
    lying about                              7         8         8         8         8
    cases tier 1                             8         7         7         6         7
  by kind, % of what came home
    part                                    34        34        34        35        35
    mod                                     22        25        27        26        26
    core                                    11        10        10        11        11
    goods                                    9         8         8         7         7
    ammo                                     7         7         6         5         6
    scrap                                   10         5         4         4         4
    aid                                      4         4         4         4         4
    power                                    2         4         4         3         3
    gadget                                   1         2         3         3         3
    key                                      1         1         1         1         1
    plan                                     1         0         0         0         0
  SITES, whole story: % of raids there, minutes there, chits carried off (pay) in a visit and in a minute
    cable_halls       23%     3.7 min      91    24.4
    causeway          98%     1.9 min      61    31.7
    between them      98%     1.9 min       5     2.7
    keelyard           2%     3.4 min      76    22.5
    lightship         16%     3.4 min     100    29.2
    outfall            1%     3.1 min      67    21.7
    ponds             27%     4.6 min     112    24.5
    pumphouse         37%     3.9 min     119    30.6
  MACHINES, whole story: a raid's fights, broken, ran from; went down to one in 100 raids; damage in a fight; chits (pay) of a
  wreck, in a minute of fight, and chits for each percent of going down
    bulwark     0.01  0.00  0.01    0.7     125      40       2     0.0
    drover      1.24  0.17  1.20   40.4      73      20      11     0.1
    gantry      0.00  0.00  0.00    0.0      74       0       0     0.0
    lark        1.35  1.14  0.21    1.8      17      14     120     8.7
    locker      0.24  0.12  0.12    2.0      37      30      82     1.8
    picker      2.74  2.44  0.30    2.7      15      17     189    15.5
  CAUTIOUS TO GREEDY, whole story:
    greed 0.20: home 61%, 7.8 min, 4.2 machines, brought home 181, net 74
    greed 0.50: home 54%, 7.6 min, 4.0 machines, brought home 159, net 56
    greed 0.80: home 42%, 8.3 min, 3.3 machines, brought home 140, net 55

usual RAIDER
  new things per two raids        1-10: 1.44  11-20: 1.29  21-40: 0.68  41-65: 0.62  1-65: 0.87
  two raids with something new    1-10: 78%  11-20: 73%  21-40: 39%  41-65: 34%  1-65: 48%
  longest run without (median)    1-50: 10 (average 13.3, worst tenth 29)  1-65: 11 (average 17.5, worst tenth 42)
  money (median)                  raid 5: 40  raid 10: 70  raid 20: 155  raid 40: 269  raid 65: 866
  raid of each level (median)     gun_bench: 10 / 41 (from level 2)  net_loft: 3 / 42 / >80  winch_room: 10 / 20 / 56
        radio_room: 6 / 14 / 46  boathouse: 17 / 77 (from level 2)
  raid of each first (median)     scupper: 5  halyard: 18  sprat: 17  longshore: 49  donkey: 67  gaff: 5  fid: 14
        windlass: 47  keelson: >80  bollard: 75  kedge: 63  pack: 4  vest_50: 66  vest_75: >80  quiet_boots: >80
        big_pack: >80  line_gun: 12
  all levels and builds done    median raid >80, first tenth >80   with all drawings too: median raid >80, first tenth >80
  the nearest goal lacked         ceramic_plate 58%  money 33%  gun_coil 10%  gun_barrels 5%  tools 5%
        copper_cable 4%  wiring 4%  workshop_drawing 4%  power_cell 3%  master_cell 3%
  contracts done, each raider     infirmary 3.6  winter_stores 3.7  school 3.6  deck_repairs 4.2  carpenter 4.9
        lamps 5.2  pumps 4.0  ward_power 3.6  level_lamp 4.2  stern_ramp 4.1  library 0.7  feast 0.7
  income per raid               179: 79% from selling, 21% from contracts
    of it from                    part 27%  mod 24%  core 12%  gadget 5%  power 3%  aid 2%  plan 2%  goods 1%  key 1%
        scrap 1%
  spent per raid                65 on levels and firsts, 6 on parts for them and for contracts, 44 on rounds, bandages and replacements, 0 on gun parts
  came home 70%, took an own gun 79%, drawings learned 8.1
  upgrade table (median)        raid 20; 7.6 levels paid for, 5 money per raid; highest of a gun (median) IV
  raid of a gun's first level     II: 23  III: 26  IV: 32  gun parts fitted: 7.8

  A RAID, ON AVERAGE (chits)               1-5      6-15     16-35     36-65      1-65
  came home, %                              74        73        70        68        70
  went down, %                              26        27        30        32        30
  taken by the sea, %                      0.0       0.0       0.0       0.0       0.0
  took a gun of their own, %                 7        51        83        89        75
  minutes                                  7.7       7.6       7.6       7.6       7.6
  sites                                    1.3       1.3       1.2       1.2       1.2
  supply cases                             2.2       2.1       2.0       1.9       2.0
  cabinets, crates, drawers                2.0       2.0       2.0       1.9       2.0
  machines broken                          4.1       4.3       4.8       4.9       4.7
  damage taken                             132       139       148       159       150
  turned up, at what traders pay           250       272       297       294       288
  BROUGHT HOME, at what they pay           119       200       230       230       217
    the same at what they ask              239       399       460       459       433
    left lying of what turned up, %         45        23        19        18        21
  KIT taken out, asking price               61       275       603       853       626
    used up of it                           24        55        98       104        88
    lost of it by going down                16        88       201       342       234
    lost before and fetched back             8        77       192       338       228
    packs fetched, % of the lost            77        99        99       101        98
  finds lost by going down, pay             31        42        49        56        50
  NET GAIN: home - used - lost + back        88       133       124       122       122
  brought home / kit                      1.95      0.73      0.38      0.27      0.35
  pack when home: slots in use, %           71        80        89        89        86
  pack when home: of its kg, %              85        76        80        79        79
  packs over 90% by one of them, %          83        77        86        86        84
  why they turned back, % of raids
    the pack is full                        48        50        53        52        52
    went down before                        22        22        25        27        26
    hurt, and no bandage left               15        12        16        14        14
    out of rounds                           15        15         5         7         8
    late enough                              1         0         0         0         0
    nothing more in time                     0         0         0         0         0
  by where it was, % of what came home
    wrecks                                  33        31        32        33        32
    cases tier 3                            17        17        18        18        18
    found before, fetched                    8        12        12        13        13
    cabinets, crates, drawers               12        11        11        11        11
    cases tier 2                            13        12        10        10        11
    lying about                              8        10         9         9         9
    cases tier 1                             8         7         6         6         6
  by kind, % of what came home
    part                                    35        35        35        34        35
    mod                                     23        25        24        23        23
    core                                    11        11        13        14        13
    goods                                    8         6         5         5         5
    power                                    2         4         5         5         4
    plan                                     1         2         4         5         4
    ammo                                     6         5         4         4         4
    scrap                                    9         4         4         4         4
    gadget                                   2         4         4         4         4
    aid                                      4         3         3         3         3
    key                                      0         1         0         0         0
  SITES, whole story: % of raids there, minutes there, chits carried off (pay) in a visit and in a minute
    cable_halls       25%     4.1 min     166    40.9
    causeway          97%     0.9 min      34    36.6
    between them      98%     2.2 min       6     2.9
    keelyard          17%     3.7 min     179    48.1
    lightship         12%     3.3 min     150    45.1
    outfall           11%     3.8 min     161    42.7
    ponds             37%     3.0 min      95    31.9
    pumphouse         24%     4.2 min     195    45.9
  MACHINES, whole story: a raid's fights, broken, ran from; went down to one in 100 raids; damage in a fight; chits (pay) of a
  wreck, in a minute of fight, and chits for each percent of going down
    bulwark     0.25  0.06  0.20    6.2      56      73      63     0.7
    drover      1.47  0.84  0.59   14.2      40      20      50     1.2
    gantry      0.00  0.00  0.00    0.1      60      90      32     0.2
    lark        1.46  1.23  0.22    2.2      15      15     155     8.2
    locker      0.54  0.32  0.21    3.9      32      32     102     2.7
    picker      2.46  2.27  0.18    3.4      15      17     338    11.6
  CAUTIOUS TO GREEDY, whole story:
    greed 0.20: home 81%, 7.4 min, 5.2 machines, brought home 248, net 151
    greed 0.50: home 70%, 7.3 min, 4.6 machines, brought home 201, net 105
    greed 0.80: home 59%, 8.1 min, 4.4 machines, brought home 201, net 109

good RAIDER
  new things per two raids        1-10: 1.87  11-20: 1.68  21-40: 1.37  41-65: 0.76  1-65: 1.26
  two raids with something new    1-10: 85%  11-20: 78%  21-40: 67%  41-65: 42%  1-65: 61%
  longest run without (median)    1-50: 5 (average 6.0, worst tenth 10)  1-65: 10 (average 11.4, worst tenth 18)
  money (median)                  raid 5: 43  raid 10: 74  raid 20: 140  raid 40: 220  raid 65: 4194
  raid of each level (median)     gun_bench: 9 / 26 (from level 2)  net_loft: 3 / 21 / 40  winch_room: 8 / 18 / 37
        radio_room: 5 / 14 / 29  boathouse: 14 / 41 (from level 2)
  raid of each first (median)     scupper: 4  halyard: 13  sprat: 14  longshore: 31  donkey: 44  gaff: 5  fid: 12
        windlass: 31  keelson: >80  bollard: 50  kedge: 42  pack: 4  vest_50: 27  vest_75: 50  quiet_boots: 42
        big_pack: 44  line_gun: 10
  all levels and builds done    median raid >80, first tenth >80   with all drawings too: median raid >80, first tenth >80
  the nearest goal lacked         master_cell 40%  money 30%  ceramic_plate 15%  gun_barrels 10%  workshop_drawing 8%
        gun_coil 8%  tools 6%  wiring 4%  copper_cable 4%  capacitor_bank 2%
  contracts done, each raider     infirmary 3.8  winter_stores 3.8  school 3.8  deck_repairs 4.7  carpenter 5.1
        lamps 5.2  pumps 4.4  ward_power 3.9  level_lamp 4.2  stern_ramp 4.2  library 0.8  feast 0.9
  income per raid               254: 84% from selling, 16% from contracts
    of it from                    part 27%  mod 22%  core 13%  power 7%  plan 5%  gadget 5%  aid 2%  scrap 1%
        goods 1%  key 1%
  spent per raid                89 on levels and firsts, 5 on parts for them and for contracts, 40 on rounds, bandages and replacements, 0 on gun parts
  came home 86%, took an own gun 80%, drawings learned 13.2
  upgrade table (median)        raid 24; 4.3 levels paid for, 4 money per raid; highest of a gun (median) III
  raid of a gun's first level     II: 27  III: 32  IV: >80  gun parts fitted: 6.0

  A RAID, ON AVERAGE (chits)               1-5      6-15     16-35     36-65      1-65
  came home, %                              87        81        82        88        85
  went down, %                              13        19        18        12        15
  taken by the sea, %                      0.0       0.0       0.0       0.0       0.0
  took a gun of their own, %                10        53        76        93        75
  minutes                                  6.7       7.0       7.4       8.2       7.6
  sites                                    1.3       1.2       1.1       1.2       1.2
  supply cases                             2.6       2.2       2.1       2.4       2.3
  cabinets, crates, drawers                2.3       2.3       2.2       2.6       2.4
  machines broken                          4.4       4.7       5.1       5.7       5.3
  damage taken                             111       125       138       147       138
  turned up, at what traders pay           300       327       358       422       378
  BROUGHT HOME, at what they pay           154       238       278       356       298
    the same at what they ask              308       476       556       712       597
    left lying of what turned up, %         46        25        20        14        19
  KIT taken out, asking price               81       301       573      1232       798
    used up of it                           25        61        93        95        83
    lost of it by going down                 9        66       109       139       109
    lost before and fetched back             5        58       107       139       106
    packs fetched, % of the lost            83        94       101       103        99
  finds lost by going down, pay             14        30        31        23        26
  NET GAIN: home - used - lost + back       126       169       183       261       212
  brought home / kit                      1.90      0.79      0.48      0.29      0.37
  pack when home: slots in use, %           75        82        84        84        83
  pack when home: of its kg, %              87        80        81        82        82
  packs over 90% by one of them, %          86        81        83        84        83
  why they turned back, % of raids
    the pack is full                        66        57        57        66        62
    out of rounds                           13        14        12        16        14
    went down before                        12        16        16        10        13
    hurt, and no bandage left                9        13        14         8        11
    late enough                              0         0         0         0         0
    nothing more in time                     0         0         0         0         0
  by where it was, % of what came home
    wrecks                                  32        32        34        34        34
    cases tier 3                            17        19        19        19        19
    cabinets, crates, drawers               13        13        14        15        14
    cases tier 2                            14        12        10        11        11
    lying about                             10        10        10        11        11
    found before, fetched                    4         8         7         5         6
    cases tier 1                             9         6         5         5         6
  by kind, % of what came home
    part                                    32        32        32        32        32
    mod                                     23        23        20        20        20
    core                                    11        13        14        14        14
    plan                                     3         6         9         9         9
    power                                    2         6         7         8         7
    gadget                                   2         4         4         4         4
    ammo                                     7         5         4         4         4
    scrap                                    8         4         4         4         4
    goods                                    7         5         3         3         4
    aid                                      4         3         2         2         2
    key                                      0         0         0         0         0
  SITES, whole story: % of raids there, minutes there, chits carried off (pay) in a visit and in a minute
    cable_halls       21%     3.9 min     232    59.1
    causeway          95%     0.6 min      25    41.6
    between them      98%     2.4 min       6     2.6
    keelyard          28%     4.0 min     287    72.5
    lightship          9%     2.8 min     180    63.5
    outfall           19%     4.2 min     275    64.9
    ponds             44%     2.3 min      78    34.4
    pumphouse         17%     3.9 min     240    62.2
  MACHINES, whole story: a raid's fights, broken, ran from; went down to one in 100 raids; damage in a fight; chits (pay) of a
  wreck, in a minute of fight, and chits for each percent of going down
    bulwark     0.47  0.17  0.29    3.6      37      83     115     4.0
    drover      1.66  1.14  0.48    6.1      27      20      74     3.7
    gantry      0.01  0.00  0.01    0.1      46     210     128     2.3
    lark        1.47  1.29  0.18    1.0      14      15     255    19.2
    locker      0.72  0.51  0.20    2.2      25      33     147     7.5
    picker      2.33  2.19  0.14    1.8      15      18     566    21.6
  CAUTIOUS TO GREEDY, whole story:
    greed 0.20: home 89%, 7.1 min, 5.4 machines, brought home 280, net 194
    greed 0.50: home 86%, 7.2 min, 5.4 machines, brought home 274, net 184
    greed 0.80: home 81%, 8.6 min, 5.1 machines, brought home 341, net 260
```
