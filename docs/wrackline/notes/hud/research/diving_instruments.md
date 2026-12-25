# The visual language of diving, salvage, tide and ship instruments, and of games that turned it into an interface

## What do real diving, tide and ship instruments look like in detail, and what makes them readable at a glance?

### Takeaway
Real instruments are plain. They have a dark or pale matt face, two tick levels separated mainly by *width*, upright numerals, one pale pointer, one unit, a named limit, and small print only where the pointer never goes. They read at a glance because every mark has a value and the few critical states also change *form* (inversion, flashing, a crossed line), not just colour.

### Cited Findings

"Read from picture" marks proportions I measured by eye on the saved reference images. Treat them as ±10 % (angles ±3°). They are not published figures.

**A. Submersible pressure gauge (SPG) and pressure gauges in general**
- Reference dial: 52 mm, 0–360 bar, for cylinders up to 300 bar, luminescent numbers and hand. [DirZone SPG](https://www.dirdirect.com/products/dirzone-52mm-spg-black)
- Read from picture (`01_spg_dial_0-360bar_black.png`, [same source](https://www.dirdirect.com/products/dirzone-52mm-spg-black)); R = radius of the dial opening:

| Part | Value |
|---|---|
| Bezel ring | about 9–10 % of the outer diameter per side, dark polished metal, no text |
| Sweep | about 270°, clockwise; 0 at 9 o'clock, 360 at 6 o'clock |
| Angles clockwise from 12 | 0→270°, 50→301°, 100→340°, 150→17°, 200→55°, 250→94°, 300→133°, 360→179° |
| Scale near zero | 0–50 takes about 31°, every later 50 bar about 38°; only 3 minor ticks in 0–50, 4 in each later interval |
| Major tick (every 50) | length 0.14 R, width 0.055 R: a fat block |
| Minor tick (every 10) | length 0.11 R, width 0.016 R: a hairline |
| Hierarchy | width 3.5 : 1, length only 1.3 : 1; no intermediate tick |
| Numerals | every 50, bold grotesque, cap height 0.12 R, centred at 0.63–0.67 R, **all upright, never rotated** |
| Unit | lowercase "bar", at 12 o'clock, about 0.38 R from centre, same weight as numerals |
| Pointer | plain cream wedge, 0.79 R long, 0.09 R at the base, tip almost touching the tick ends |
| Hub | matt black disc, 0.11 R; the arm between hub and wedge is black, so the wedge seems to float |
| Reserve zone | ticks and numerals from 0 to 50 are dull red; there is **no** filled red arc |
| Free quadrant (6 to 9 o'clock) | maker's name in thin caps, "TEMPERED GLASS" set along the rim |
| Fixings | two small slotted screws, one near 0, one hiding a tick near 330 |

- Indian Standard 3624:1987 on Bourdon gauges ([IS 3624](https://law.resource.org/pub/in/bis/S05/is.3624.1987.pdf)):
  - Scale about 270°; dial sizes 50, 63, 100, 150, 200 and 250 mm; non-reflecting dial and pointer; black marks on white.
  - Maximum working pressure is "a bold and long red line".
  - The pointer turns clockwise. Its tip overlaps 1/10 to 9/10 of the *shortest* graduation. The tip is a triangle of at most 60°, or a knife edge on finer gauges, and no thicker than the thickest graduation.
  - The dial must carry maker's name or trademark, unit and element material. Other markings are kept to a minimum, preferably outside the pointer sweep. Oxygen gauges carry "Oxygen" in black and "Use no oil" in red.
- Usual small print: a circled S (safety design), "EN 837-1", symbol of the sensing element, wetted material such as "SS 316L", unit, maker, serial number, accuracy class such as "0.6". [Instrumentation Tools](https://instrumentationtools.com/pressure-gauge-dial/)

**B. Depth gauge**
- Suunto SM-16: Bourdon tube with a **maximum-depth indicator**, a second hand that stays at the deepest point reached; offered as a 70 m version. [Suunto SM-16](https://us.suunto.com/products/suunto-sm-16-depth-gauge-70-for-combos)

**C. Dive computers: Shearwater**
- NERD 2 (head-up unit) layout: top row depth, time, stop; centre row PPO2; bottom row mode, gas, deco information. The image appears about 4 m (12 ft) away. [NERD 2 manual](https://www.divegearexpress.com/amfile/file/download/file/35/product/7454/)
- Colour and form rules from [the same manual](https://www.divegearexpress.com/amfile/file/download/file/35/product/7454/):
  - White is normal. Yellow is a warning, "not immediately dangerous but should be addressed". Flashing red is critical.
  - Each state is also readable **without colour**: a warning is a solid inverted block that does not flash; a critical alert flashes between inverted and normal.
  - Ascent rate is a column of arrows, one per 3 m/min: 1–3 white, 4–5 yellow, 6 and more flashing red.
  - Seconds are not a number: a line grows under the word TIME, 15 s per letter.
  - Depth in metres has one decimal; depth in feet has none.
  - A stop shows as depth plus minutes and flashes red if the diver goes above it. NDL turns yellow below 5 min.
  - The battery icon is hidden during the dive unless low. Button hints show only in menus.
- NDL is the no-decompression limit (time left at this depth). TTS is time to surface, computed at a 10 m/min ascent. [NERD 2 manual](https://www.divegearexpress.com/amfile/file/download/file/35/product/7454/)
- Perdix 3 (June 2026) has Standard, Big and Tec layouts; "Big" is the recreational default. The deco box is fixed at top right and swaps by itself between NDL, deco stop and safety stop. One box is "never covered". [Shearwater](https://shearwater.com/blogs/community/perdix-3-layouts-and-sets)
- Read from picture, "Big" layout (`04_dive_computer_big_layout.png`, [source](https://shearwater.com/blogs/community/perdix-3-layouts-and-sets)), as share of screen height:
  - Depth and NDL digits about 32 %; dive time about 22 %; secondary values and labels about 9–10 %.
  - Decimal digit and seconds are raised, about 0.5× size. Unit "m" about 0.23×.
  - "NDL" and "BAR" are stacked vertically beside the number to save width.
  - Thin dark-grey rules make four zones; left 44 %, right 56 %. No boxes, no rounded cards.
  - Unlit ascent chevrons stay visible in dark grey. The gas is a small filled tag ("AIR").
- Read from picture, "Tec" layout (`05_dive_computer_tec_layout.png`): 3 rows × 3 columns, label above number; digits about 16 % of screen height, labels about 7.5 %.

**D. Dive computers: Suunto D5** ([user guide](https://ns.suunto.com/Manuals/D5/Userguides/Suunto_D5_UserGuide_EN.pdf))
- An arc round the edge shows the no-decompression time; dive time is in the centre; a window at the bottom can be switched.
- Ceiling: normal, then a yellow down arrow within 0.6 m, then a red arrow and an audible alarm.
- Ascent bar on the left, one step per 2 m/min: green below 8, yellow 8–10, red above 10 m/min.
- Tank pressure turns red below 50 bar.
- Missing data has two spellings: "N/A" (no sensor paired) and "- -" (paired, no signal).

**E. Dive watches**
- ISO 6425 (1984 text): the time-preselecting device must be protected against accidental turning, with 5-minute marks clearly shown; time, set time and a "running" sign must be readable at 25 cm in the dark; marking "Diver's watch L m". [ISO 6425 sample](https://cdn.standards.iteh.ai/samples/12773/1dbf695c47b04da78257a5261905543b/ISO-6425-1984.pdf)
- The bezel only turns one way, so a knock can only show *more* elapsed time, never less. Many bezels mark each minute for the first 15 or 20 and only every 5 after that. Materials include ceramic and 316L steel. [Wikipedia, Diving watch](https://en.wikipedia.org/wiki/Diving_watch)

**F. Tide clock**
- One hand; high tide at 12, low tide at 6; the lunar day is about 24 h 50.5 min, so with two tides a day one turn takes about 12 h 25 min (halved by me). On the common dial the left half counts "hours until high tide" and the right half "hours until low tide", each 5 to 1. [Wikipedia, Tide clock](https://en.wikipedia.org/wiki/Tide_clock)
- Hand on the left means rising, on the right falling. [Oceanclock](https://www.oceanclock.com/en/pages/how-to-read-a-tide-clock)
- Read from picture, English dial (`02_tide_clock_dial_english.png`, [Ronell](https://ronellclock.com/product/english-tide-dial-6-5-8-white-metal-dial-for-tide-movement-tidal-clock/)):
  - Words at the quarters: HIGH TIDE, FALLING HALF TIDE, LOW TIDE, RISING HALF TIDE, with small arrows showing direction.
  - Numerals per quadrant with micro labels: 1, 2 HOURS PAST HIGH; 2, 1 HOURS TO LOW; 1, 2 HOURS PAST LOW; 2, 1 HOURS TO HIGH.
  - Chapter ring at 0.60 R: a double line 0.04 R wide with quarter-hour cells. Large triangles outside at quarters, small triangles inside at hours.
  - Numerals 0.14 R high at 0.7 R, turned radially; micro labels 0.04 R.

**G. Draught marks and load line on hulls**
- "The bottom of each mark must indicate the draft"; colour must contrast with the hull. [46 CFR 97.40-10](https://www.law.cornell.edu/cfr/text/46/97.40-10)
- Metric practice: numerals 10 cm high with 10 cm gaps, full metres written "8M", "9M", then 2, 4, 6, 8. White or yellow on dark, black on light. The marks are permanent (raised or welded), then painted. [Captain Damley](https://captaindamley.net/e-modules/general-ship-knowledge/load-line-and-draught-markings/)
- Load line: ring 300 mm outer diameter, line 25 mm wide, bar 450 × 25 mm, upper edge through the ring's centre. [UK Load Line Regulations, reg. 17](https://legislation.gov.uk/uksi/1998/2241/regulation/17/made)
- Ladder letters: TF tropical fresh, F fresh, T tropical, S summer, W winter, WNA winter North Atlantic. T and W sit 1/48 of the summer draught above and below S; WNA is 50 mm below W. Read at the **upper** edge. [Captain Damley](https://captaindamley.net/e-modules/general-ship-knowledge/load-line-and-draught-markings/)
- Read from the drawing `06_load_line_dimension_drawing.png` ([same source](https://captaindamley.net/e-modules/general-ship-knowledge/load-line-and-draught-markings/)): ladder 540 mm from the ring's centre, rungs 230 mm; fresh-water rungs point one way, salt-water rungs the other; letters of the class society on both sides of the ring.
- Read from hull photos (`07_…`, `08_…`): raised outlines of the figures stay visible where paint has gone; rust and growth start on the lower figures; hull paint changes colour at the summer line; the waterline cuts straight through a numeral, and that is the reading.

**H. Tide staffs and gauge boards**
- UK boards follow BS EN ISO 4373:2008: 1 m sections butted together; the tidal type is 300 mm wide; "the bottom of each graduation gives the depth"; the metre numeral is red; GRP; retroreflective or photoluminescent versions; white on black exists. [Gauge board leaflet](https://www.externalworksindex.co.uk/Docs/52665_1619603903868/preview/Depth-Gauge-Boards-for-inland-and-tidal-waters.pdf)
- Read from picture (`09_depth_and_tide_boards.png`, [ASPLI](https://www.aspli.com/marine-safety-equipment/water-level-depth-gauge-boards/)):
  - Fine board: a full-width line at each decimetre with a bold numeral *standing on it*, right-aligned, 0.6 of the cell high; 1 cm bars at the left edge whose lengths make a staircase.
  - Long-range tidal board: only a line every 0.2 m with 0 2 4 6 8 on it, and a large red metre figure with a red line.

**I. Marine charts** ([U.S. Chart No. 1](https://www.boatus.org/navigation/resources/chartno1.pdf))
- Metre soundings are sloping numerals; the decimal is a lowered digit without a point. Soundings in fathoms and feet are upright.
- Heights that dry out at low water ("drying heights") are **underlined**.
- The safety contour is extra thick; other contours are thin grey with upright labels in a halo. On electronic charts soundings at or below the safety depth are black, deeper ones grey.
- Wrecks are "Wk", hulks "Hk". Compass roses are magenta and carry a line such as "VAR 4°15'W (2011) ANNUAL DECREASE 8'". Tidal streams are arrows with a rate such as "3.0 kn".

**J. Compass card**
- The rim is graduated 0–360. [USF ClipArt](https://etc.usf.edu/clipart/87700/87731/87731_compass-card.htm)
- The lubber line is a fixed mark on the bowl for the ship's head; the card turns behind it. [Navy training text](https://navyadministration.tpub.com/14067/css/Magnetic-Compass-26.htm)

**K. Engine-order telegraph** ([Ingenium 1971.0688.001](https://collection.ingenium.ca/en/id/1971.0688.001), `10_engine_order_telegraph.png`)
- Black face, white incised words: Ahead, Astern, Full, Half, Slow, Standby, Stop, "Finished with engines". Maker's text "CHADBURNS/(SHIP)/TELEGRAPH/COY/LTD/LIVERPOOL"; stock numbers "31" and "96440" on the stand. Height 124 cm.
- An order rings a bell until the engine room answers by setting the same position: order, then acknowledgement.
- Read from picture: equal ring sectors parted by thin white radial lines; the pointer is an open fork that **frames** the chosen word instead of covering it; the unused lower sector (about 100°) carries the maker's oval.

**L. Clinometer**
- Royal Museums Greenwich NAV0863: engraved line every 5° over an 80° arc, trident pointer, 240 × 230 mm. [RMG](https://www.rmg.co.uk/collections/objects/rmgc-object-43075)
- A 56 cm version is a pendulum in a glazed fan-shaped case. [Science Museum](https://collection.sciencemuseumgroup.org.uk/objects/co8837144/ships-clinometer)

**M. Helmet displays for divers (DAVD, US Navy)**
- A see-through display inside the helmet shows text messages, diagrams, photos, video and a sonar top view, and can be switched off. [New Atlas](https://newatlas.com/davd-diving-hud/43658)
- Content can be placed anywhere in view; one diver's reason for wanting it: "Your gauges are almost useless down there". [DVIDS](https://www.dvidshub.net/news/printable/210622)

**N. Scale rules from human factors** ([slides after Sanders & McCormick](https://faculty.ksu.edu.sa/sites/default/files/5%20-%20Chapter%205%20-%20Dynamic%20Visual%20Displays%20-%20Part%201%20-%20Quantitative%20Displays%20%28AMS%20May29_24%29.pdf))
- Pointer and scale for changing values, direction and rate; digits for exact, steady values.
- Fixed scale with moving pointer is preferred. A moving scale in a window is for ranges too long to show.
- Steps of 1 (0, 10, 20) are easiest, steps of 5 fine, 25 acceptable; avoid 3s, 8s and decimals.
- At 71 cm: major mark 5.6 mm, intermediate 4.1 mm, minor 2.3 mm (0.22, 0.16, 0.09 in), about 1 : 0.73 : 0.41.
- Pointer tip about 20°; it meets the smallest marks without covering them.

### Inferences
**Rules to build from**
1. At HUD size use two tick levels only. Major to minor 3–3.5 : 1 in width, 1.3 : 1 in length. Equal-width ticks of differing length are the usual fake look.
2. Numerals upright on gauges. Turned numerals only on dials that are themselves cards (tide clock, compass).
3. Pointer: pale wedge, dark hub, no glow, tip at the inner end of the ticks.
4. Leave one dead sector and put maker, type and serial there. Never spread small print evenly around the ring.
5. Numerals stand *on* the line they name. On a staff the water edge cuts through a figure.
6. Decimals and seconds at 0.5× and raised; units at 0.25–0.45×. Labels at about half of the digit height in grid layouts.
7. Keep unlit segments visible in dark grey so the total is always known.
8. A pre-set marker, as on a dive bezel, turns a gauge into a decision: "turn back when the hand reaches this".
9. A max-hand (deepest point, highest load) is cheap, real and gives memory to a dial.

**Fit with the fixed colour rules**
- Real instruments collide with them: yellow or amber means "warning", and Shearwater labels and Suunto tank fields are blue. So labels must be white or grey, and warnings must use Shearwater's colour-free system: solid inversion for a warning, flashing inversion for critical, plus size. Red stays reserved for hostile things, so low air should not simply turn red.
- Contrast ratios I calculated (WCAG formula; graphite #1B1E22, ceramic #E9E7E1 and sky #D5DADD are my stand-in values):

| Ink | on graphite | on ceramic | on pale sky |
|---|---|---|---|
| Blue #4DA3FF | 6.4 | **2.1** | **1.9** |
| Off-white #F2F2EE | 14.9 | 1.1 | 1.3 |
| Graphite | – | 13.5 | 11.9 |
| Example amber #FFB020 | 9.2 | 1.5 | 1.3 |
| Example red #E5484D | 4.3 | 3.2 | 2.8 |

- Consequence: every blue, amber or red mark needs a graphite bed or graphite outline. Ceramic plates carry only graphite print. World markers against the sky need a dark edge.

**Instrument-to-HUD map (suggestions)**

| Game value | Real model | How to draw it |
|---|---|---|
| Health or suit integrity | SPG, or SPG numbers plus stacked label | 270° dial or a straight 0–100 scale with block ticks at 25 or 20, hairlines at 5; pale wedge |
| Ammunition | Dive-computer number | Large digits, reserve at 0.5×, stacked label |
| Cargo weight | Load-line ladder | Ring and bar as "allowed" line, rungs for thresholds, rising edge cuts the ladder |
| Heading | Compass card in a window | Moving scale, fixed lubber line, major block each 30°, hairline each 10°, digits without the last zero or as three figures |
| Tilt or sway under load | Clinometer | 80° arc, line every 5°, no numbers |
| Pings and orders | Telegraph | A fork frames the word; the mark stays hollow until a teammate acknowledges, then fills |
| Depth or height above the seabed | Chart figures | Sloping numerals, lowered decimal, underlined because the ground dries |

**Believable small print** (invented names, real grammar): maker and town; type designation; "No." plus five or six digits; range with unit ("0–360 bar"); class ("Cl. 1.6"); wetted material ("316L"); month and year of inspection; "USE NO OIL" on an oxygen part. Keep the same serial on every plate of one player's kit.

### Gaps
- No dial picture of a Suunto depth gauge was obtained. A red drag hand for maximum depth is from memory.
- Compass-card division (quarter points, tick lengths) was seen only in search snippets.
- "Lowered decimal" digit size on charts: the source text was unclear on size. The dotted danger line round wrecks is from memory.
- EN 837 itself was not read; IS 3624 and a tutorial page stand in for it. ISO 6425 was read only as a sample of the 1984 edition; the current edition was not checked.
- Damley gives the deck line as 300 × 25 mm; not cross-checked.
- No detailed photograph of the DAVD display was read, only descriptions.

## Which typefaces do such instruments, hull marks and engraved plates use, and what are openly licensed equivalents?

### Takeaway
There are three voices: DIN for scales and numerals, Gorton for engraved plates, and stencil-like or blocky hand-cut figures on hulls. DINish and Routed Gothic, both SIL OFL 1.1, cover the first two; Eurostile-like type says "1970s science fiction" and should be avoided or used once.

### Cited Findings
- **DIN 1451**: began as Prussian railway lettering in 1905, standardised 1931/1936; built on a coarse grid with compass and ruler; widths Mittelschrift, Engschrift, Breitschrift; used with stencils on machinery and vehicles. [Wikipedia, DIN 1451](https://en.wikipedia.org/wiki/DIN_1451)
- **Gorton**: a pantograph-engraving alphabet from Taylor, Taylor & Hobson, 1894. Monoline with round ends because a router bit cuts it; the groove is filled with paint or wax, or cut through a two-layer sheet. Seen on submarines, cockpits, control panels, lenses and keycaps. Quirks: flat-topped 3, sloping 7, geometric 4, O and 0 nearly alike. [Marcin Wichary](https://aresluna.org/the-hardest-working-font-in-manhattan)
- **ISO 3098**: height of capitals *h* is the nominal size; stroke is 1/14 *h* (type A) or 1/10 *h* (type B); sizes 2.5, 3.5, 5, 7, 10, 14, 20 mm in steps of √2; upright or sloped at 75°. Lowercase is 10/14 *h* or 7/10 *h*. [Wikipedia, Technical lettering](https://en.wikipedia.org/wiki/Technical_lettering)
- **Eurostile and Microgramma**: in a survey of film and TV interfaces, most identifiable typefaces were Helvetica-like or modular faces such as Eurostile or Microgramma. [*Make It So* excerpt, Creative Bloq](https://www.creativebloq.com/design/interaction-design-lessons-sci-fi-visual-interfaces-1135834)
- **All capitals and fixed width** date an interface and read more slowly. A good film example ranks text in four steps: first-read large in mixed case; second-read small capitals; third-read lower contrast; fourth-read very small. [same excerpt](https://www.creativebloq.com/design/interaction-design-lessons-sci-fi-visual-interfaces-1135834)

| Font | Stands in for | Licence | Notes |
|---|---|---|---|
| **DINish** | DIN 1451 | SIL OFL 1.1 | Normal, Condensed, Expanded; variable; tabular figures (`tnum`); TTF, OTF, WOFF2. [GitHub](https://github.com/playbeing/dinish) |
| D-DIN | DIN 1451 | OFL | Three widths, 2017. [Wikipedia](https://en.wikipedia.org/wiki/DIN_1451) |
| Alte DIN 1451 | older, worn DIN | OFL | Two grades by Peter Wiegel. [Wikipedia](https://en.wikipedia.org/wiki/DIN_1451) |
| Gidole | DIN | OFL | 2015, Google Fonts fork 2025. [Wikipedia](https://en.wikipedia.org/wiki/DIN_1451) |
| Bahnschrift | DIN | **Proprietary (Windows)** | Do not ship. [Wikipedia](https://en.wikipedia.org/wiki/DIN_1451) |
| **Routed Gothic** | Gorton, Leroy | SIL OFL 1.1 | Regular, Narrow, Wide; slopes 11.25° and 22.5°; not hinted. [webonastick](https://webonastick.com/routed-gothic/) |
| Barlow Condensed | road and rail signs | OFL | 9 weights. [Google Fonts metadata](https://github.com/google/fonts/blob/main/ofl/barlowcondensed/METADATA.pb) |
| B612 | cockpit screens | OFL | Regular and Bold with italics. [Google Fonts metadata](https://github.com/google/fonts/blob/main/ofl/b612/METADATA.pb) |
| Michroma | Microgramma, Eurostile | OFL | One weight only. [Google Fonts metadata](https://github.com/google/fonts/blob/main/ofl/michroma/METADATA.pb) |

### Inferences
- **Suggested pair:** DINish (Condensed for tight rows, tabular figures on) for everything that changes; Routed Gothic for everything "engraved", which never changes. A player then learns: DIN is a reading, Gorton is the object.
- Routed Gothic has no hinting, so use it as vector or SDF, at cap heights of at least 10–11 px, slightly open spacing, one stroke weight.
- Engraved look on ceramic: graphite-filled groove, no drop shadow, tiny loss of filling at corners. On graphite plates the letter shows the pale under-layer.
- Use ISO 3098's √2 size ladder as the type scale: for example 10, 14, 20, 28, 40, 56 px. It gives real drawing-office rhythm and few sizes.
- Mixed case for words that must be read quickly (objectives, item names); capitals only for short labels and plates.
- Slashed or dotted zero only on serial numbers, not on readings.

### Gaps
- No source confirms one standard typeface for hull draught figures. "Blocky, hand-cut, welded outline" comes from photographs.
- Oxanium, Saira and osifont were not checked. osifont (ISO 3098 style) is GPL with a font exception *from memory*; verify before use.
- Exact Shearwater and Suunto screen fonts are not documented in what I read.
- ISO 3098 figures come from Wikipedia, not from the standard.

## How are tide and time drawn, and how could "time until the water is back" be read at one look?

### Takeaway
Real tide tools show *where in the cycle* you are (tide-clock hand), *how high* the water is (staff) and *how fast* it changes (curve). One look needs a single gap: the hand of now against a fixed mark of "water back", with a second mark for "leave by now".

### Cited Findings
- **Rule of twelfths**: over six roughly equal hours the water moves 1, 2, 3, 3, 2, 1 twelfths of the range; it approximates a sine curve and fails where tides are irregular. [Wikipedia, Rule of twelfths](https://en.wikipedia.org/wiki/Rule_of_twelfths)
- **Tidal curve diagram**: hours before and after high water on the x axis with high water in the middle, factor on the y axis, and a slanted line from low-water height to high-water height beside it. [Sailing Issues](https://sailingissues.com/navcourse7.html)
- Springs are drawn solid, neaps dashed. [Navathome](https://www.navathome.com/free-course/Tides/tidal_curve/tidal_curve.aspx)
- **Tide clock**: position gives the phase, side gives the direction (left rising, right falling). [Oceanclock](https://www.oceanclock.com/en/pages/how-to-read-a-tide-clock)
- **Dive computers** separate two times: how long you may stay (NDL) and how long you need to get out (TTS). [NERD 2 manual](https://www.divegearexpress.com/amfile/file/download/file/35/product/7454/)
- Suunto draws the remaining no-decompression time as an arc and puts the elapsed time as digits inside. [D5 guide](https://ns.suunto.com/Manuals/D5/Userguides/Suunto_D5_UserGuide_EN.pdf)
- **Dredge** shows the time of day at the top centre; time passes only while moving or working. [Gamepressure](https://www.gamepressure.com/dredge-pc/time-in-the-game/ze10a57) Read from picture (`11_dredge_time_arc_hud.png`): a half ring hangs from the screen edge, coloured by part of day, marker at the bottom, digital time in a small black bar.

### Inferences
**Recommended: the "tide dial", a cropped tide clock at the top centre**
- Show only the lower half of a tide-clock dial, as an arc. Falling half tide at the right, LOW WATER at the bottom, rising half tide at the left. The hand moves clockwise through the bottom. This is the true motion of a tide clock, so sailors will recognise it.
- The dry window is the engraved part of the arc. At its end stands one full-width block tick with the word WATER BACK. Hourly marks become minute marks: block tick every 5 min, hairline every 1 min; in the last 5 min hairlines every 30 s.
- A second, movable mark in **blue** is "time needed to the way out" (the TTS idea), at the end mark minus travel time. Blue is allowed because it concerns the exit. When the hand reaches the blue mark, leave.
- Digits inside: minutes large, seconds raised at 0.5×.
- Urgency without amber or red, after Shearwater:
  1. Plenty of time: thin arc, digits normal.
  2. Hand passes the blue mark: digits sit on a solid inverted plate (graphite on off-white).
  3. Last minute: the plate flashes between inverted and normal at about 1 Hz, digits grow one step on the √2 scale.

**Second reading: the tide staff**
- A slim vertical staff at a screen edge or on the wrist or a post in the world: decimetre lines, numerals standing on them, full metres larger. The water edge cuts the figures. Add a mark for the diver's own height above datum.
- Let it rise by the cosine curve, not linearly. This gives the honest feel of slow, fast, slow:

| Share of the rise time | Height, cosine | Height, twelfths |
|---|---|---|
| 1/6 | 0.07 | 0.08 |
| 2/6 | 0.25 | 0.25 |
| 3/6 | 0.50 | 0.50 |
| 4/6 | 0.75 | 0.75 |
| 5/6 | 0.93 | 0.92 |
| 6/6 | 1.00 | 1.00 |

  (Cosine values calculated: h = (1 − cos πt/T) / 2.)
- The dial must stay linear in *time*; only the staff follows the curve. Mixing the two makes a countdown that lies.

**Third reading: map and result screens**
- A small tidal curve with a dot for now, low-water part shaded as the working window, and a tide-table line in tabular figures: "LW 14:32 0.4 m · HW 20:51 5.3 m".
- "Slack water" is a good name for the calm minutes around low water.

### Gaps
- No study was found that compares arc, staff and number for reading a deadline. The recommendation is reasoning from the instruments; test it with players.
- No official printed tide table was read; the table line above is my format.
- Slack water was not separately sourced. High or low water and slack stream do not always coincide (memory).
- Flash rate and size steps are my suggestions; check them against photosensitivity guidance.

## What do games with sea, diving or cargo interfaces do well, and what looks clichéd?

### Takeaway
The strong ones turn one instrument or object into a rule of play (Dredge's hold, Iron Lung's bearing and map, Sea of Thieves' map table). The weak spots are pretty rings without numbers, thin white type on bright water, and single-colour cockpit themes.

### Cited Findings
| Game | What it does | Works or fails |
|---|---|---|
| **Dredge** | Hull-shaped 7 × 9 hold; damage takes up cells: "your inventory is also your health bar" | Works: one picture for cargo, value and danger. The designer reports that tooltips covered the grid. [Game Developer](https://www.gamedeveloper.com/design/deep-dive-the-surprising-depth-of-spatial-inventories-in-dredge) |
| **Subnautica** | Radial gauges for vital values | Players liked the look but missed numbers ("too much guessing"), and called the compass marks "too tiny". [Unknown Worlds forum](https://forums.unknownworlds.com/discussion/comment/2349661) |
| **Subnautica 2** (early access) | Large O₂ ring with number, three small rings, compass tape with depth, five slots, dark mask-shaped corners | Read from picture (`12_subnautica2_hud.png`, [TechRadar](https://www.techradar.com/gaming/i-plunged-into-subnautica-2-early-access-and-cant-wait-to-go-deeper)): size order is excellent; thin white compass figures nearly vanish on bright water |
| **Pacific Drive** | Information placed physically in the car: "We tried to place as much as we could physically into the world" | Works for attachment to the object; costs much development effort. [Game Developer](https://gamedeveloper.com/business/how-pacific-drive-uses-a-diegetic-ui-to-help-players-fall-in-love-with-a-car-) |
| **Iron Lung** | Steering by bearing, coordinates, a paper map and proximity pings | Works: very few instruments, each one matters. [Vice](https://www.vice.com/en/article/iron-lung-is-a-terrifying-horror-game-about-your-inevitable-demise) |
| **Still Wakes the Deep** | Yellow paint as guidance, justified by photographs of real rigs: "hide it in genuineness" | Works as an argument: a guide mark is accepted when the real place has it. [PC Gamer article, Yahoo copy](https://www.yahoo.com/tech/were-solid-moral-ground-dont-131007129.html) |
| **Under The Waves** | Oxygen refilled with sticks | The reviewer calls the tank "hideously tiny" yet ended with 22 sticks left: a gauge without tension. [TheSixthAxis](https://www.thesixthaxis.com/2023/09/19/under-the-waves-review/) |
| **Sea of Thieves** | One map on a table below deck; compass and spyglass are held items; the game goes on meanwhile | Works for presence. [Galaxus](https://www.galaxus.ch/en/page/the-minimap-has-got-to-go-30543) |
| **Death Stranding** | Over 60 kg the body tilts; the player corrects with left or right | Works: the body is the gauge. [PowerPyx](https://www.powerpyx.com/death-stranding-how-to-balance-cargo/) Type: SST for the interface, BO CD Mono for short text and numbers, little animation, soft blue. [Fonts In Use](https://www.fontsinuse.com/uses/67648/death-stranding-video-game) |
| **Death Stranding 2** | The closer to the carrying limit, the slower the walk; over the limit movement can stop | Works as a clear threshold. [GameSpot](https://www.gamespot.com/gallery/death-stranding-2-cargo-inventory-items/2900-6686/) |

- Compass strips have their own fault: near the target players follow the icon and stop looking at the world. [Galaxus](https://www.galaxus.ch/en/page/the-minimap-has-got-to-go-30543)
- Developers of an underwater metroidvania dropped a one-colour green cockpit HUD because it was "visually dull" and hard to read; they show empty slots to build anticipation and cut repeated information. [ModDB](https://www.moddb.com/tutorials/making-the-unsexy-stuff-how-we-crafted-the-hud-for-our-underwater-metroidvania)
- A Barotrauma workshop mod rebuilds the health window to be "clearer at a glance … less clutter", a sign of the complaint, not proof. [Steam Workshop](https://steamcommunity.com/sharedfiles/filedetails/?id=3542096727)

### Inferences
- Take from Dredge: the hold in the shape of the real container, damage as lost space, tooltip *beside* the grid, never on it.
- Take from Subnautica 2: one dominant ring with a number and much smaller satellites. Fix its flaw with a graphite bed.
- Take from Death Stranding: weight shows first in the body and camera; the ladder on the HUD only confirms it.
- Take from Sea of Thieves and Pacific Drive: map, tide table and manifest belong on objects. Health, ammunition and the tide dial must stay on screen, because a fight allows no search.
- Take from the telegraph and Still Wakes the Deep: exit marks may be loud if they look like something a harbour would really paint.
- Fade the compass target mark within the last 15–20 m so players look at the world (my number).

### Gaps
- No solid source read for **SOMA** or **Voidtrain**, and nothing useful on **Barotrauma's** terminals. From memory, unverified: Barotrauma's round sonar and terminal windows, SOMA's near absence of a HUD.
- Reddit threads about the Subnautica 2 HUD could not be opened; opinions there are missing.
- The look of the Under The Waves HUD is not described in the review.
- The Death Stranding load gauge itself was not described in what I read.
- Most game evidence is one source per game.

## Which clichés should be avoided, and what separates a believable instrument from a fake one?

### Takeaway
Fakes add things that carry no value: sweeps, random numbers, glow, rivets. Believable instruments are quiet, consistent and slightly inconvenient, and they show their limits, their maker and their missing data.

### Cited Findings
- Film interfaces exaggerate visual hierarchy because the audience has seconds; tools for expert users would not have such oversized labels. [*Make It So* excerpt](https://www.creativebloq.com/design/interaction-design-lessons-sci-fi-visual-interfaces-1135834)
- Screen graphics in film exist to support the story first. A viewer believes them as long as the world keeps its own rules. [Grouchnikov in conversation with Khoi Vinh](https://www.pushing-pixels.org/2016/06/03/conversation-with-khoi-vinh.html)
- Khoi Vinh argues that many film-makers learned the wrong lesson from *Minority Report* and made over-the-top interfaces "with no basis in research or theory". [same conversation](https://www.pushing-pixels.org/2016/06/03/conversation-with-khoi-vinh.html)
- Real standards ask for *less*: additional markings to a minimum, outside the pointer's sweep, non-reflecting dial and pointer. [IS 3624](https://law.resource.org/pub/in/bis/S05/is.3624.1987.pdf)
- Real diving displays hide what is not needed now: battery and button hints are absent in the dive. [NERD 2 manual](https://www.divegearexpress.com/amfile/file/download/file/35/product/7454/)
- Real devices show failure honestly: "N/A" and "- -". [Suunto D5](https://ns.suunto.com/Manuals/D5/Userguides/Suunto_D5_UserGuide_EN.pdf)

### Inferences
**Avoid**
- Brass, rivets, wood, rope, parchment, anchors, portholes as frames.
- A rotating sonar sweep as decoration. If there is sonar, it must answer a player's action and then stop.
- Random hex codes, scrolling numbers, coordinates that do not change with position.
- Scan lines, chromatic aberration, permanent flicker, glowing cyan, hexagon grids, corner brackets round everything.
- Ticks that match no value; needles that tremble without a cause; two scales with different zero points side by side.
- Water drops and cracks on the "glass" over readings.
- Hazard stripes and warning triangles as texture (also forbidden by the brief).

**Test for each element** (all should be "yes")
1. Does every tick have a value, and do the ticks add up to the range printed on the plate?
2. Is there a unit, once, and small?
3. Is the limit marked by form, not only by colour?
4. What does it show with no data? ("- -", not 0.)
5. Is small print outside the sweep and the same wherever this maker's part appears?
6. Would it still read in greyscale and against the bright sky?
7. Is it silent when nothing changes?
8. Is wear where hands, straps, water and salt would touch it (lower edge, screw heads, corners), and never on the reading?

**Slightly in the future, still sober**
- Move one step from today: ceramic instead of steel, printed graphite instead of paint, segments instead of a mechanical hand on some parts. Keep today's grammar: units, class, serial, inspection date.
- Motion: pointers settle with a small damped overshoot (about 150–250 ms), digits change without rolling, plates never slide for show. Timing values are my suggestions.

**Saved reference pictures** (`/home/user/hud-research/pictures/instruments/`; third-party copyright, for reference only, do not ship)

| File | Use it for | Source |
|---|---|---|
| `01_spg_dial_0-360bar_black.png` | tick widths, wedge pointer, small print | [DirZone](https://www.dirdirect.com/products/dirzone-52mm-spg-black) |
| `02_tide_clock_dial_english.png` | tide dial words and ring | [Ronell](https://ronellclock.com/product/english-tide-dial-6-5-8-white-metal-dial-for-tide-movement-tidal-clock/) |
| `03_dive_computer_three_layouts.png` | density levels compared | [Shearwater](https://shearwater.com/blogs/community/perdix-3-layouts-and-sets) |
| `04_dive_computer_big_layout.png` | digit sizes, stacked labels, rules | [Shearwater](https://shearwater.com/blogs/community/perdix-3-layouts-and-sets) |
| `05_dive_computer_tec_layout.png` | 3 × 3 grid, seconds underline | [Shearwater](https://shearwater.com/blogs/community/perdix-3-layouts-and-sets) |
| `06_load_line_dimension_drawing.png` | exact load-line proportions | [Captain Damley](https://captaindamley.net/e-modules/general-ship-knowledge/load-line-and-draught-markings/) |
| `07_load_line_and_draught_marks_hull.png` | wear, paint, welded figures | [Captain Damley](https://captaindamley.net/e-modules/general-ship-knowledge/load-line-and-draught-markings/) |
| `08_draught_marks_waterline.png` | water cutting the figures | [Captain Damley](https://captaindamley.net/e-modules/general-ship-knowledge/load-line-and-draught-markings/) |
| `09_depth_and_tide_boards.png` | tide staff | [ASPLI](https://www.aspli.com/marine-safety-equipment/water-level-depth-gauge-boards/) |
| `10_engine_order_telegraph.png` | sectors, fork pointer, maker's oval | [Ingenium](https://collection.ingenium.ca/en/id/1971.0688.001) |
| `11_dredge_time_arc_hud.png` | time arc at the screen edge | [Gamepressure](https://www.gamepressure.com/dredge-pc/time-in-the-game/ze10a57) |
| `12_subnautica2_hud.png` | ring hierarchy, contrast failure | [TechRadar](https://www.techradar.com/gaming/i-plunged-into-subnautica-2-early-access-and-cant-wait-to-go-deeper) |

### Gaps
- The cliché list is professional judgement, supported only in part by the film-interface sources; no survey of sea-game clichés was found.
- No source was found on wear patterns of dive gear; the wear notes come from the hull photographs and reasoning.
- Motion timings are not sourced.
