#pragma once
// Audio tooling in the editor (AudioTools.cpp):
//   - the Audio Mixer panel: one strip per bus (Master, Music, Ambience, Sfx, Voice) with
//     a fader, mute / solo and a peak + RMS level meter, the voice counts and the limiter;
//     the faders can be saved as the project's bus volumes (ProjectSettings::busVolumes);
//   - sound preview: one 2D voice at a time, for the asset browser (play / stop on a
//     sound's tile) and the AudioSource inspector (Preview, with the sound's duration,
//     channels and sample rate);
//   - waveform pictures for sound thumbnails;
//   - viewport gizmos: AudioSource icons (clickable) and, when selected, their min / max
//     distance spheres; ReverbZone boxes / spheres with their blend distance.
// In Edit mode the scene stays silent: AudioSources don't auto-play until Play (use Preview).
#include "Editor.h"
#include "GameplayWidgets.h" // GizmoProjector
#include <imgui.h>
#include <string>

namespace sd::editor {

// --- Mixer ---------------------------------------------------------------------------------
void drawAudioMixer(Editor& ed);
// Fader of a bus (linear volume). With "Save to project" on, it is written to the project's
// settings too.
void setMixerVolume(Editor& ed, Bus bus, float volume);
// Mute and solo are the editor's: a soloed bus mutes every other (non-Master) bus that isn't
// soloed. Both end up as Audio::setBusMuted.
void setMixerMute(Editor& ed, Bus bus, bool mute);
void setMixerSolo(Editor& ed, Bus bus, bool solo);
bool mixerMute(Bus bus);
bool mixerSolo(Bus bus);
// Copies the live bus volumes into the project settings (saved shortly after).
void saveMixerToProject(Editor& ed);
// Faders in dB: -60 dB and below is silence.
float volumeToDb(float volume);
float dbToVolume(float db);

// --- Sound preview -------------------------------------------------------------------------
// The sound file (absolute or project-relative), loaded once and kept; nullptr if it can't be read.
SoundRef editorSound(Editor& ed, const std::string& path);
// Plays `path` as a 2D preview (stopping the previous one). False if there is no audio
// device or the file can't be read.
bool startSoundPreview(Editor& ed, const std::string& path, float volume = 1.0f, float pitch = 1.0f, Bus bus = Bus::Sfx,
                       bool loop = false);
void stopSoundPreview(Editor& ed);
// Whether the preview is playing (path "" = any; else only that file's).
bool soundPreviewPlaying(Editor& ed, const std::string& path = {});
// Seconds into the playing preview (0 if none).
float soundPreviewTime(Editor& ed);

// A waveform of the sound (min / max per column, both channels folded), `color` on a
// transparent background.
Image soundWaveformImage(const Sound& sound, u32 width, u32 height, const vec4& color);

// --- Viewport and inspector ----------------------------------------------------------------
// Icons of AudioSources (and AudioListeners), the selected sources' min / max distances and
// every ReverbZone's shape (brighter when selected) with its blend distance.
void drawAudioGizmos(Editor& ed, ImDrawList* dl, const GizmoProjector& pj, float iconRadius);
// The AudioSource inspector's Preview row (registered at start).
void registerAudioInspectors();
// Once per frame (and after a scene is opened): keeps Edit mode silent and drops a finished preview.
void updateAudioTools(Editor& ed);
// Before the audio device goes: stops the preview and releases cached sounds.
void shutdownAudioTools(Editor& ed);

} // namespace sd::editor
