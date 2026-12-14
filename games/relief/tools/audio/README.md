# RELIEF audio (ElevenLabs)

Sounds in `assets/sounds/` (except the `blip_*` placeholders) and every voice line in
`assets/voice/` were generated with ElevenLabs and post-processed with these scripts.

- `split.py` splits one multi-line TTS take per dialogue node into `<NODE>_<n>.wav`
  at the longest silences, loudness-normalised (I=-18), 24 kHz mono 16-bit.
- `process_sfx.py RAWDIR OUTDIR` trims, fades and peak-normalises one-shots to -3 dBFS
  (matching the old placeholders) and folds music/ambience into seamless loops
  (music: 36 s with a 6 s equal-power crossfade).

Voices: Wick "Alden - Tired Old Man", Tallow "Nan - Warm Vintage Storyteller",
Snuff "SleepStory_Whisper_Gravely", Flint "Owen - Calm, Trustworthy Narrator" (eleven_v4).
SFX: eleven_text_to_sound_v3. Music: eleven_music_v2_5. Raw takes are not kept in the repo.
