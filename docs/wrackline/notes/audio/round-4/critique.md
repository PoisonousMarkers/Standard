# Round 4 critique (24 December)

Measured, not heard. Method: every file at HEAD of `wrackline-sound-3` decoded to mono 48 kHz; band energy, envelope bumps, tonal peak over local median, waveform cross-correlation between takes, loop seam and envelope spread; old files from `15ac705b`; one spectrogram sheet looked at (step_silt 1-8, mud_pull 1-3, heron_notice, skua_notice). The rendered mp3 comparisons were not analysed. About 12 minutes of work, so this is a first pass, not a full audit.

Band columns below are share of energy or dB in the band, as stated.

## Ranked problems

### 1. Mud walk set is not one surface: `step_silt_1..8`
- Share of energy under 120 Hz runs 1 % (take 8), 3 % (takes 2 and 4) to 40 % (take 5); centroid 207 Hz (take 7) to 900 Hz (take 8). RMS is levelled (-22.7 to -23.6 dB) but peak is not: -5.0 dB (take 6) to -9.3 dB (take 1), a 4.3 dB spread in attack.
- Takes 1, 3 and 8 carry four separate bumps inside 190 to 270 ms (1: 20/75/150/185 ms; 8: 40/75/150/185 ms; 3: 25/95/155/270 ms). That reads as a double or triple hit per foot. Take 4 peaks late, at 85 ms, after a first bump at 25 ms.
- The spectrogram shows the same narrow horizontal line near 570 Hz in every walk take and in the mud_pull takes (tonal peak 574 Hz in takes 1, 2, 8). A fixed resonance on every step is exactly what tires over thousands of steps.
- Fix: drop takes 1, 3, 8 (multi-hit) and 4 (late peak); regenerate four with one plant. Hold the under-120 Hz share to 15-35 % and centroid to 300-600 Hz across the set. Find the shared layer or filter that makes the 570 Hz line (likely `mud_press` or a tone filter) and remove it or vary it per take. Level by peak as well as RMS (target peak spread under 2 dB).

### 2. Mud pull-out is thin, clicky in two takes and uneven: `mud_pull_1..6`
- Takes 3, 5, 6 have 60-72 % of energy in 800-2500 Hz and 2-8 % under 300 Hz (centroid 1067-1414 Hz); takes 1 and 2 sit at 632-709 Hz. Two different sounds in one set.
- Take 5 has four bumps (75/120/250/345 ms), take 1 four (150-300 ms). Take 6 only starts at 155 ms, so its timing against the lift differs by 100+ ms from the others (onsets 10-55 ms).
- Fix: drop 3 and 5; low-pass the rest near 2 kHz and add body at 200-500 Hz; trim take 6 so the onset is inside 30 ms like the others; regenerate to get back to six.

### 3. Gait level steps: `step_silt_run_*`, `land_silt_*`
- Run is 1.5 dB hotter in the list (-15.5 vs -17) and files are 2 dB hotter RMS and 2-4 dB hotter in peak (-4.7 to -7.6 vs -5.0 to -9.3). `land_silt` is -13 in the list, peak -3.1 to -3.7, 23-58 % under 120 Hz. Walk to run to land is a step of roughly 3.5 and then 6 dB, on top of the code's gait gain.
- `step_silt_run_5` and `_6` have a single bump or a late one (6: 120 ms) while the rest are two bumps at 10-30 and 60-100 ms; `step_silt_run_3` and `_7` are bright (centroid 853, 883 Hz; 3-9 % under 120 Hz) against 280-430 Hz for 1, 2, 8.
- Fix: drop run 3 and 7 or EQ them down 4 dB above 800 Hz; bring `step_silt_run` to -16.5 and `land_silt` to -15; check the sum with the code gain.

### 4. Heron calls are bare sine tones: `heron_notice_1..3`, `heron_lock_1..2`, `heron_hostile_1..3`
- `heron_notice`: tonal peak 39.5-40.4 dB over the local floor at 2472/2519/2531 Hz, a flat horizontal line in the spectrogram for the whole 0.7 s, 94-98 % of energy in one band. It is a test tone or a microwave beep, and the three takes are the same pitch within 2.4 %. RMS -20.1 dB, 4 to 7 dB under the other robots' notices.
- `heron_lock`: 100 % of energy in 800-2500 Hz, tonal 25 dB at 2906/2953 Hz. `heron_hostile_2/3` 28 dB tonal at 1078 Hz, takes near identical.
- Fix: regenerate with movement (pitch glide, FM or a two-part chirp) and some body at 400-900 Hz; raise notice 4 dB; give takes different pitches or contours.

### 5. Variant sets that are one take: several robots
- `bailiff_notice_1` and `_3` correlate 1.00: the same file. `lurcher_step` 1/4, 2/5, 3/6 correlate 0.91-0.97: three takes, not six. `heron_charge_1/2` 0.91, `mantlet_spin_1/2` 0.88. `skua_notice_1..3` and `urchin_notice_1..3` have identical band shares, identical tonal peak (269 Hz at 29-30 dB; 503-515 Hz at 27-30 dB) and the same harmonic picture in the spectrogram. `gannet_notice_1..3` identical bands (45/53/3).
- Fix: replace `bailiff_notice_3`; cut `lurcher_step` to three real takes or generate three more; for skua, urchin and gannet notices generate takes that differ in pitch and contour, not in pitch shift of one source.

### 6. Robot calls too low for small speakers
- Share of energy under 300 Hz: `bailiff_notice` 91 %, `conger_notice_2/3` 96-97 % (nothing above 800 Hz), `mantlet_notice_2/3` 86-98 %, `mantlet_spin` 91-92 %, `gantry_notice` 90-91 %, `bailiff_hostile` 75-85 %, `mantlet_hostile_1/3` 76-79 %. On a laptop or phone speaker these vanish, and they sit in the same band as wind (`amb_wind_light` and `amb_wind_inside` 75-81 % under 300 Hz).
- `conger_notice_1` is 71 % under 300 Hz against 96-97 % for 2 and 3 and has a tone at 2308 Hz the others lack: one odd take in three.
- Fix: add a harmonic or exciter layer at 800-3000 Hz to every notice so that at least 15-20 % of the energy is above 800 Hz; regenerate `conger_notice_2/3` and `mantlet_notice_3` with an upper partial; drop or match `conger_notice_1`.

### 7. Guns that lost low body: Bodkin, Keelson (and Sprat changed character)
- `bodkin_shot`: 20-80 Hz 18.8 -> 14.2 dB (-4.6), tail to -20 dB 86 -> 62 ms. It is now the thinnest gun with a tail.
- `keelson_shot`: 20-80 Hz 23.4 -> 18.2 dB (-5.2), 80-200 Hz 20.3 -> 18.1 (-2.2), 200-800 Hz +3.7; RMS down 1.3 dB. It moved from heavy to middly.
- `kedge_shot`: low body is not lost (20-80 Hz +1.7, 200-800 Hz +4.3) but the top is gone: 3-8 kHz 6.5 -> 2.7 dB, above 8 kHz 8.1 -> -5.9 dB (-14), tail 78 -> 50 ms. The old Kedge was the one bright gun; that identity went.
- `sprat_shot`: 20-80 Hz -4.7 dB, 3-8 kHz -6 dB, 80-800 Hz +5 to +7 dB: a different gun, now boxy.
- Fix: Bodkin sub layer +4 dB and length to 0.12 s; Keelson sub +5 dB and body layer low-shelf +2 dB at 150 Hz; Kedge restore its own crack layer or lift 6 dB above 5 kHz; Sprat bring 3-8 kHz back +4 dB and cut 300-600 Hz 3 dB.

### 8. Guns too alike: Halyard/Scupper, Scupper/Donkey, also Halyard/Kedge and Bollard/Kedge
- Spectral shape distance (26 log bands, level removed): Halyard/Scupper 2.5 dB, Scupper/Donkey 2.6 dB, Halyard/Kedge 2.5, Bollard/Kedge 2.6, Halyard/Windlass 2.8, Longshore/Windlass 2.8. The other pairs are mostly 3.5-4.5+. Envelope correlation over the first 200 ms: Halyard/Scupper 0.90, Halyard/Donkey 0.97, Halyard/Kedge 0.98.
- 800-3000 Hz level differs by only 0.5 dB between Halyard old and Donkey new, and every gun's 20-80 Hz sits inside 12-25 dB from the same sub source.
- Variation inside a set went from 0.3-0.5 dB to 1.5-2.6 dB spectral spread, which is good; variation between guns did not grow with it.
- Fix: give each of the three a different centre for the body: Halyard 180-250 Hz with a short tail (keep 108 ms), Scupper pull 800-3000 Hz down 3 dB and keep its 172 ms tail, Donkey a sharper 3-5 kHz crack and no sub under 60 Hz. Use different sub takes or pitches per gun (glide start 1.35 for all is one cause).

### 9. Beds: uneven level, loud swells, footstep masking
- All beds are -27 in the list but file RMS runs -25.5 (`amb_flats_slack_1`) to -35.3 dB (`amb_wind_strong_1`): the strong wind plays 7.7 dB quieter than the light wind (-27.6) and 9.8 dB quieter than slack flats.
- Envelope spread p5-p95: `amb_wind_inside_1` 12.4 dB, `amb_wind_strong_1` 10.5, `amb_surf_far_1` 9.3, `amb_flats_slack_1` 9.2 (rain beds 3.4-4.8, fine). `amb_flats_slack_1` has distinct events more than 5 dB over the local level at 10.5, 10.9, 11.3, 15.1, 18.5-18.9 and 19.6 s of a 28 s loop: these will be recognised on the second or third pass.
- `amb_wind_strong_1` is 21.7 s where the others are whole seconds, first vs last half second differ by 2.0 dB and 3.0 dB in spectrum: probable audible seam. `amb_underwater_1` (old) is worse: 2.9 dB and a 13.6 dB event.
- Masking: `amb_rain_roof_1` has 62 % of its energy in 120-800 Hz, `amb_surf_far_1` 75 %, `amb_town_1` 81 %, the band where the mud step lives (50-80 % of step energy). At -27 against steps at -17 with walk gain down to x0.35 (-9 dB), a walking step is about 1 dB over the bed in RMS terms.
- Fix: level beds to one RMS (about -30 dB file level) and set loudness in the list; raise `amb_wind_strong` 6 dB; cut the six events out of `amb_flats_slack_1` or regenerate; re-cut `amb_wind_strong_1` at a matched point with a 1 s crossfade; dip beds 3 dB at 200-600 Hz, or duck 2 dB on steps.

### 10. Rhythmic or speech-like risk in robot calls
- Bumps at even spacing: `gantry_notice_1/2` 23-26 bumps in 2 s; `gannet_hostile_1` 17 bumps in 1.08 s; `bailiff_hostile_1` 16 in 1.35 s; `conger_hostile_1/2` 13-14 at 50-70 ms spacing with 45-53 % of energy in 800-2500 Hz. A syllable rate of 12-16 per second with energy in the formant band can read as babble or a stutter. `lurcher_hostile_2` is 81 % in 800-2500 Hz against 27-40 % for takes 1 and 3: one take from another family.
- `skua_pods_1` 29 dB tonal at 597 Hz, `skua_spin` 24.5 dB at 222-234 Hz, `urchin_notice` 27-30 dB at 503-515 Hz: steady pitched notes that may read as musical beeps.
- Fix: listen first. If they read as speech or a tune, regenerate with noise or FM content and pitch movement; drop `lurcher_hostile_2`.

## Lesser points
- `bollard_shot` tail to -20 dB fell from 392 to 254 ms and above 8 kHz by 3.5 dB; `windlass_shot` lost 3.6 dB above 8 kHz and gained 7.4 dB at 80-200 Hz. Both now closer to the middle of the family.
- Reload peaks vary widely inside a set: `kedge_mag_out` -6.3/-8.8/-12.8 dB, `donkey_bolt_home` -3.9/-6.4/-6.9, `gaff_mag_in` -3.5/-5.0/-8.3, `bollard_bolt_home` -4.7/-5.2/-8.0, `halyard_bolt_back` -4.0 to -8.9. Level to within 2 dB.
- `bailiff_cannon` 1/3 and 2/4 correlate 0.65 (near 0.79, mid 0.72): two takes, not four. `gannet_drop` far and mid 0.63-0.80.
- `flats_mud_pop_1` is 56 % in 300-800 Hz while 2-4 are 80-92 % in 800-2500 Hz (1004-1325 Hz centroid): pops read as clicks, not mud. Lower them an octave.
- `mud_pull` plays at -25 against the step at -17, 8 dB under. Research suggested 4 dB under; with the tops removed (item 2) raise to -23.
- No breathing file was found in the changed list; nothing here re-adds it.

## Not judged
- Anything that needs ears: whether the mud now sounds like mud, whether the robot tones read as futuristic or as beeps, speech-likeness, realism of reloads, whether the seam in `amb_wind_strong_1` is audible.
- The six rendered mp3 files were not measured. In-game mix (code gains, distance, the worn-down factor, random pull chance) was read only in part (`Steps.cpp` lift and pull functions).
- Clicks at file starts: many one-shots start at 0.5-0.75 of full scale in the first millisecond. That is normal for a trimmed transient and I could not separate true clicks from attacks in the time available. No file ends above 0.006 except loops, whose end and start samples match (jump at most 1.0 x a normal sample step).
- Loop repetition was tested only by envelope; a repeating timbre without a level change would not show.
- `_far` and `_mid` robot shot sets, hits, tails and room one-shots were not examined beyond take correlation.
