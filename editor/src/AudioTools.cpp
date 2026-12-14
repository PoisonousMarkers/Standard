// Audio tooling: the Audio Mixer panel, sound previews, waveforms and the viewport's audio
// gizmos (see AudioTools.h).
#include "AudioTools.h"
#include "Theme.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <unordered_map>

namespace fs = std::filesystem;

namespace sd::editor {

namespace {

constexpr float kMinDb = -60.0f, kMaxDb = 6.0f;

struct Waveform {
    std::vector<float> lo, hi; // per column, -1..1 (normalised to the sound's peak)
};

struct AudioToolsState {
    std::unordered_map<std::string, SoundRef> sounds;     // absolute path -> sound (failures too)
    std::unordered_map<const Sound*, Waveform> waveforms; // inspector strips
    VoiceId preview = kNoVoice;
    std::string previewPath; // absolute
    bool mute[kBusCount] = {};
    bool solo[kBusCount] = {};
    bool mutesRead = false;
};

AudioToolsState& state() {
    static AudioToolsState s;
    return s;
}

float uiScale() { return ImGui::GetStyle().FontScaleDpi * ImGui::GetStyle().FontScaleMain; }

ImU32 rgba(float r, float g, float b, float a) { return ImGui::ColorConvertFloat4ToU32(ImVec4(r, g, b, a)); }

const char* busLabel(Bus b) {
    switch (b) {
    case Bus::Master: return "Master";
    case Bus::Music: return "Music";
    case Bus::Ambience: return "Ambience";
    case Bus::Sfx: return "SFX";
    case Bus::Voice: return "Voice";
    default: return "?";
    }
}

const char* busIcon(Bus b) {
    switch (b) {
    case Bus::Master: return ICON_FA_SLIDERS;
    case Bus::Music: return ICON_FA_MUSIC;
    case Bus::Ambience: return ICON_FA_WIND;
    case Bus::Sfx: return ICON_FA_BOLT;
    case Bus::Voice: return ICON_FA_MICROPHONE;
    default: return "";
    }
}

ImVec4 busColor(Bus b) {
    switch (b) {
    case Bus::Master: return ImVec4(0.92f, 0.92f, 0.95f, 1.0f);
    case Bus::Music: return ImVec4(0.62f, 0.52f, 0.98f, 1.0f);
    case Bus::Ambience: return ImVec4(0.38f, 0.80f, 0.72f, 1.0f);
    case Bus::Sfx: return ImVec4(0.98f, 0.66f, 0.32f, 1.0f);
    case Bus::Voice: return ImVec4(0.45f, 0.70f, 0.98f, 1.0f);
    default: return ImVec4(1, 1, 1, 1);
    }
}

void readMutes(Editor& ed) {
    AudioToolsState& st = state();
    if (st.mutesRead) return;
    st.mutesRead = true;
    for (int b = 0; b < kBusCount; ++b) st.mute[b] = ed.app().audio().busMuted(static_cast<Bus>(b));
}

void applyMutes(Editor& ed) {
    AudioToolsState& st = state();
    bool anySolo = false;
    for (int b = 1; b < kBusCount; ++b) anySolo = anySolo || st.solo[b];
    Audio& audio = ed.app().audio();
    for (int b = 0; b < kBusCount; ++b) {
        const bool silenced = st.mute[b] || (anySolo && b != 0 && !st.solo[b]);
        audio.setBusMuted(static_cast<Bus>(b), silenced);
    }
}

float meterFraction(float db) { return std::clamp((db - kMinDb) / (kMaxDb - kMinDb), 0.0f, 1.0f); }

// Colour of a meter segment at `db`: green, yellow toward 0 dB, red above.
ImU32 meterColor(float db, float alpha) {
    if (db >= -0.1f) return rgba(0.95f, 0.30f, 0.26f, alpha);
    if (db >= -6.0f) return rgba(0.96f, 0.78f, 0.25f, alpha);
    return rgba(0.32f, 0.84f, 0.45f, alpha);
}

// A vertical level meter: RMS bar, peak line, clip light on top.
void drawMeter(ImDrawList* dl, ImVec2 a, ImVec2 b, const BusMeter& m, float s) {
    dl->AddRectFilled(a, b, rgba(0.05f, 0.055f, 0.065f, 1.0f), 2.0f * s);
    const float h = b.y - a.y;
    const float rmsDb = volumeToDb(m.rms), peakDb = volumeToDb(m.peak);
    // The RMS bar in three colour zones.
    const float top = b.y - h * meterFraction(rmsDb);
    const float zones[][2] = {{kMinDb, -6.0f}, {-6.0f, -0.1f}, {-0.1f, kMaxDb}};
    for (const auto& z : zones) {
        const float y0 = b.y - h * meterFraction(z[0]), y1 = b.y - h * meterFraction(z[1]);
        const float yTop = std::max(y1, top);
        if (yTop < y0) dl->AddRectFilled(ImVec2(a.x + 1.0f, yTop), ImVec2(b.x - 1.0f, y0), meterColor(z[0] + 0.01f, 0.9f));
    }
    // Peak hold.
    if (m.peak > 0.0f && peakDb > kMinDb) {
        const float y = b.y - h * meterFraction(peakDb);
        dl->AddLine(ImVec2(a.x + 1.0f, y), ImVec2(b.x - 1.0f, y), meterColor(peakDb, 1.0f), 2.0f * s);
    }
    // 0 dB line.
    const float zero = b.y - h * meterFraction(0.0f);
    dl->AddLine(ImVec2(a.x, zero), ImVec2(b.x, zero), rgba(1.0f, 1.0f, 1.0f, 0.25f), 1.0f);
    if (m.peak >= 1.0f) dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(b.x, a.y + 3.0f * s), rgba(0.95f, 0.25f, 0.22f, 1.0f));
}

const Waveform& waveformOf(const Sound& sound) {
    AudioToolsState& st = state();
    auto it = st.waveforms.find(&sound);
    if (it != st.waveforms.end()) return it->second;
    Waveform w;
    constexpr int kColumns = 256;
    const i64 frames = sound.frames();
    const int ch = std::max(sound.channels(), 1);
    const std::vector<float>& data = sound.samples();
    float peak = 1e-4f;
    for (float v : data) peak = std::max(peak, std::abs(v));
    w.lo.assign(kColumns, 0.0f);
    w.hi.assign(kColumns, 0.0f);
    for (int c = 0; c < kColumns && frames > 0; ++c) {
        const i64 f0 = frames * c / kColumns, f1 = std::max(f0 + 1, frames * (c + 1) / kColumns);
        float lo = 0.0f, hi = 0.0f;
        for (i64 f = f0; f < f1 && f < frames; ++f) {
            float v = 0.0f;
            for (int k = 0; k < ch; ++k) v += data[static_cast<size_t>(f * ch + k)];
            v /= static_cast<float>(ch);
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
        w.lo[static_cast<size_t>(c)] = lo / peak;
        w.hi[static_cast<size_t>(c)] = hi / peak;
    }
    return st.waveforms.emplace(&sound, std::move(w)).first->second;
}

} // namespace

// --- dB --------------------------------------------------------------------------------------

float volumeToDb(float volume) { return volume <= 0.001f ? kMinDb - 1.0f : 20.0f * std::log10(volume); }
float dbToVolume(float db) { return db <= kMinDb ? 0.0f : std::pow(10.0f, db / 20.0f); }

// --- Mixer state ---------------------------------------------------------------------------------

void setMixerVolume(Editor& ed, Bus bus, float volume) {
    if (bus == Bus::Count) return;
    volume = std::max(volume, 0.0f);
    ed.app().audio().setBusVolume(bus, volume);
    if (ed.prefs().mixerSaveToProject) {
        ed.project().busVolumes[static_cast<size_t>(bus)] = volume;
        ed.projectChanged();
    }
}

void setMixerMute(Editor& ed, Bus bus, bool mute) {
    if (bus == Bus::Count) return;
    readMutes(ed);
    state().mute[static_cast<int>(bus)] = mute;
    applyMutes(ed);
}

void setMixerSolo(Editor& ed, Bus bus, bool solo) {
    if (bus == Bus::Count || bus == Bus::Master) return;
    readMutes(ed);
    state().solo[static_cast<int>(bus)] = solo;
    applyMutes(ed);
}

bool mixerMute(Bus bus) { return bus != Bus::Count && state().mute[static_cast<int>(bus)]; }
bool mixerSolo(Bus bus) { return bus != Bus::Count && state().solo[static_cast<int>(bus)]; }

void saveMixerToProject(Editor& ed) {
    for (int b = 0; b < kBusCount; ++b) ed.project().busVolumes[static_cast<size_t>(b)] = ed.app().audio().busVolume(static_cast<Bus>(b));
    ed.projectChanged();
}

// --- Mixer panel ---------------------------------------------------------------------------------

void drawAudioMixer(Editor& ed) {
    bool& open = panels().audioMixer;
    if (!open) return;
    const float s = uiScale();
    // First time: dock it with the Console at the bottom.
    if (ImGuiWindow* console = ImGui::FindWindowByName(kConsoleWindow);
        console && console->DockId && !ImGui::FindWindowSettingsByID(ImHashStr(kAudioMixerWindow)))
        ImGui::SetNextWindowDockID(console->DockId, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(520.0f * s, 300.0f * s), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(kAudioMixerWindow, &open)) {
        ImGui::End();
        return;
    }
    readMutes(ed);
    Audio& audio = ed.app().audio();
    const theme::Palette& p = theme::palette();
    const bool icons = theme::fonts().icons;
    AudioToolsState& st = state();

    // Header: device, voices, limiter, project link.
    const AudioStats stats = audio.stats();
    if (!audio.available()) {
        ImGui::TextColored(p.warn, "%s", icons ? ICON_FA_VOLUME_XMARK "  No audio device: faders still apply when one is there" : "No audio device");
    } else {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", icons ? ICON_FA_WAVE_SQUARE : "");
        ImGui::SameLine(0, 4.0f * s);
        ImGui::Text("%d voice%s", stats.voices, stats.voices == 1 ? "" : "s");
        ImGui::SameLine(0, 6.0f * s);
        ImGui::TextDisabled("(%d real, %d virtual)", stats.realVoices, stats.virtualVoices);
        ImGui::SetItemTooltip("Real voices are mixed; virtual ones (out of range, silent or over the limit) keep their time but cost nothing");
        ImGui::SameLine(0, 14.0f * s);
        const float limDb = 20.0f * std::log10(std::max(stats.limiterGain, 1e-4f));
        if (limDb < -0.05f) ImGui::TextColored(p.warn, "Limiter %.1f dB", limDb);
        else ImGui::TextDisabled("Limiter idle");
        ImGui::SetItemTooltip("Gain reduction of the master limiter (it keeps the output from clipping)");
    }
    ImGui::SameLine();
    const float right = ImGui::GetContentRegionMax().x;
    const char* saveLabel = "Save to project";
    const float boxW = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(saveLabel).x;
    const float revertW = ImGui::CalcTextSize(icons ? ICON_FA_ROTATE_LEFT : "Revert").x + ImGui::GetStyle().FramePadding.x * 2.0f;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right - boxW - revertW - 8.0f * s));
    if (ImGui::Checkbox(saveLabel, &ed.prefs().mixerSaveToProject)) {
        if (ed.prefs().mixerSaveToProject) saveMixerToProject(ed);
        ed.savePrefs();
    }
    ImGui::SetItemTooltip("Write fader moves to the project's bus volumes (project.json), which the game starts with.\n"
                          "Off: the faders only change what you hear in the editor.");
    ImGui::SameLine(0, 4.0f * s);
    if (ImGui::SmallButton(icons ? ICON_FA_ROTATE_LEFT : "Revert"))
        for (int b = 0; b < kBusCount; ++b) audio.setBusVolume(static_cast<Bus>(b), ed.project().busVolumes[static_cast<size_t>(b)]);
    ImGui::SetItemTooltip("Back to the project's bus volumes");
    ImGui::Separator();

    // Strips.
    const float gap = std::round(8.0f * s);
    const float stripW = std::round(std::clamp((ImGui::GetContentRegionAvail().x - gap * 5.0f) / 5.0f, 86.0f * s, 128.0f * s));
    const float availH = ImGui::GetContentRegionAvail().y;
    const float headerH = ImGui::GetFrameHeight() * 2.0f + ImGui::GetStyle().ItemSpacing.y * 2.0f;
    const float footH = ImGui::GetTextLineHeightWithSpacing() * 2.0f;
    const float faderH = std::max(availH - headerH - footH - 8.0f * s, 60.0f * s);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int b = 0; b < kBusCount; ++b) {
        const Bus bus = static_cast<Bus>(b);
        ImGui::PushID(b);
        if (b > 0) ImGui::SameLine(0, b == 1 ? gap * 2.0f : gap); // the master a little apart
        ImGui::BeginGroup();
        const ImVec2 top = ImGui::GetCursorScreenPos();
        // Strip background, the master a little apart.
        dl->AddRectFilled(ImVec2(top.x - 3.0f * s, top.y - 2.0f * s), ImVec2(top.x + stripW + 3.0f * s, top.y + headerH + faderH + footH + 2.0f * s),
                          ImGui::GetColorU32(ImGuiCol_FrameBg, b == 0 ? 0.75f : 0.45f), 5.0f * s);
        const ImVec4 color = busColor(bus);
        // Name with its icon, centred.
        {
            const std::string name = icons ? std::string(busIcon(bus)) + "  " + busLabel(bus) : std::string(busLabel(bus));
            ImGui::PushFont(theme::fonts().bold, 0.0f);
            const float tw = ImGui::CalcTextSize(name.c_str()).x;
            ImGui::SetCursorScreenPos(ImVec2(top.x + std::round((stripW - tw) * 0.5f), top.y + 3.0f * s));
            ImGui::TextColored(color, "%s", name.c_str());
            ImGui::PopFont();
        }
        // Mute / solo.
        {
            const float bw = std::round((stripW - 4.0f * s) * 0.5f);
            ImGui::SetCursorScreenPos(ImVec2(top.x, ImGui::GetCursorScreenPos().y));
            auto toggle = [&](const char* label, bool on, const ImVec4& onColor, const char* tip) {
                ImGui::PushStyleColor(ImGuiCol_Button, on ? onColor : ImGui::GetStyleColorVec4(ImGuiCol_Button));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? theme::mix(onColor, ImVec4(1, 1, 1, 1), 0.15f) : ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
                ImGui::PushStyleColor(ImGuiCol_Text, on ? ImVec4(0.06f, 0.06f, 0.07f, 1.0f) : ImGui::GetStyleColorVec4(ImGuiCol_Text));
                const bool clicked = ImGui::Button(label, ImVec2(bw, 0));
                ImGui::PopStyleColor(3);
                ImGui::SetItemTooltip("%s", tip);
                return clicked;
            };
            if (toggle("M", st.mute[b], ImVec4(0.93f, 0.36f, 0.32f, 1.0f), "Mute")) setMixerMute(ed, bus, !st.mute[b]);
            ImGui::SameLine(0, 4.0f * s);
            if (bus == Bus::Master) {
                ImGui::BeginDisabled();
                toggle("S", false, ImVec4(0.96f, 0.80f, 0.28f, 1.0f), "Solo (not for the master)");
                ImGui::EndDisabled();
            } else if (toggle("S", st.solo[b], ImVec4(0.96f, 0.80f, 0.28f, 1.0f), "Solo: mute the other buses")) {
                setMixerSolo(ed, bus, !st.solo[b]);
            }
        }
        // Fader and meter side by side.
        const float y0 = ImGui::GetCursorScreenPos().y + 2.0f * s;
        const float faderW = std::round(22.0f * s), meterW = std::round(std::clamp(stripW * 0.16f, 12.0f * s, 18.0f * s)), scaleW = std::round(26.0f * s);
        const float x0 = top.x + std::round((stripW - faderW - meterW - scaleW - 6.0f * s) * 0.5f);
        ImGui::SetCursorScreenPos(ImVec2(x0, y0));
        float db = std::clamp(volumeToDb(audio.busVolume(bus)), kMinDb, kMaxDb);
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, theme::mix(color, ImVec4(1, 1, 1, 1), 0.2f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, color);
        ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 14.0f * s);
        if (ImGui::VSliderFloat("##fader", ImVec2(faderW, faderH), &db, kMinDb, kMaxDb, "", ImGuiSliderFlags_AlwaysClamp))
            setMixerVolume(ed, bus, dbToVolume(db));
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) setMixerVolume(ed, bus, 1.0f);
        ImGui::SetItemTooltip("%s volume: drag, double-click for 0 dB", busLabel(bus));
        // dB scale between the fader and the meter.
        const ImVec2 scaleA(x0 + faderW + 3.0f * s, y0);
        const bool roomy = faderH > 110.0f * s; // fewer marks on a short meter
        for (float mark : {6.0f, 0.0f, -6.0f, -12.0f, -24.0f, -48.0f}) {
            if (!roomy && (mark == -6.0f || mark == 6.0f || mark == -48.0f)) continue;
            const float y = y0 + faderH - faderH * meterFraction(mark);
            char txt[16];
            std::snprintf(txt, sizeof(txt), "%g", mark);
            const float fs = ImGui::GetFontSize() * 0.68f;
            const ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, txt);
            dl->AddText(ImGui::GetFont(), fs, ImVec2(scaleA.x + scaleW - ts.x - 2.0f * s, y - ts.y * 0.5f), theme::u32(p.textFaint), txt);
        }
        const ImVec2 ma(scaleA.x + scaleW, y0), mb(ma.x + meterW, y0 + faderH);
        drawMeter(dl, ma, mb, audio.busMeter(bus), s);
        // Footer: the fader's value and the peak.
        ImGui::SetCursorScreenPos(ImVec2(top.x, y0 + faderH + 4.0f * s));
        char value[24];
        if (db <= kMinDb) std::snprintf(value, sizeof(value), "-inf dB");
        else std::snprintf(value, sizeof(value), "%+.1f dB", db);
        const float vw = ImGui::CalcTextSize(value).x;
        ImGui::SetCursorScreenPos(ImVec2(top.x + std::round((stripW - vw) * 0.5f), ImGui::GetCursorScreenPos().y));
        const bool silenced = audio.busMuted(bus);
        if (silenced) ImGui::TextColored(p.error, "%s", value);
        else ImGui::TextUnformatted(value);
        const float peakDb = volumeToDb(audio.busMeter(bus).peak);
        char peak[24];
        if (peakDb <= kMinDb) std::snprintf(peak, sizeof(peak), "peak -inf");
        else std::snprintf(peak, sizeof(peak), "peak %+.1f", peakDb);
        const float pw = ImGui::CalcTextSize(peak).x;
        ImGui::SetCursorScreenPos(ImVec2(top.x + std::round((stripW - pw) * 0.5f), ImGui::GetCursorScreenPos().y));
        ImGui::TextDisabled("%s", peak);
        ImGui::Dummy(ImVec2(stripW, 0.0f));
        ImGui::EndGroup();
        ImGui::PopID();
    }
    ImGui::End();
}

// --- Sound preview -------------------------------------------------------------------------------

SoundRef editorSound(Editor& ed, const std::string& path) {
    if (path.empty()) return nullptr;
    const std::string full = ed.assetAbsolute(path);
    AudioToolsState& st = state();
    auto it = st.sounds.find(full);
    if (it != st.sounds.end()) return it->second;
    SoundRef sound;
    std::error_code ec;
    if (fs::is_regular_file(full, ec)) sound = ed.app().audio().loadFile(full);
    return st.sounds.emplace(full, sound).first->second;
}

bool startSoundPreview(Editor& ed, const std::string& path, float volume, float pitch, Bus bus, bool loop) {
    stopSoundPreview(ed);
    Audio& audio = ed.app().audio();
    if (!audio.available()) {
        ed.notify("No audio device: sounds can't be previewed", NotifyKind::Warning);
        return false;
    }
    SoundRef sound = editorSound(ed, path);
    if (!sound) {
        ed.notify("Can't read the sound " + fs::path(path).filename().string(), NotifyKind::Error);
        return false;
    }
    PlayParams p;
    p.volume = volume;
    p.pitch = pitch;
    p.bus = bus == Bus::Master || bus == Bus::Count ? Bus::Sfx : bus;
    p.loop = loop;
    p.priority = 255;
    p.spatial = false;
    AudioToolsState& st = state();
    st.preview = audio.play(sound, p);
    st.previewPath = ed.assetAbsolute(path);
    return st.preview != kNoVoice;
}

void stopSoundPreview(Editor& ed) {
    AudioToolsState& st = state();
    if (st.preview != kNoVoice) ed.app().audio().stop(st.preview, 0.03f);
    st.preview = kNoVoice;
    st.previewPath.clear();
}

bool soundPreviewPlaying(Editor& ed, const std::string& path) {
    AudioToolsState& st = state();
    if (st.preview == kNoVoice || !ed.app().audio().playing(st.preview)) return false;
    return path.empty() || st.previewPath == ed.assetAbsolute(path);
}

float soundPreviewTime(Editor& ed) {
    AudioToolsState& st = state();
    if (st.preview == kNoVoice) return 0.0f;
    return ed.app().audio().voiceInfo(st.preview).time;
}

Image soundWaveformImage(const Sound& sound, u32 width, u32 height, const vec4& color) {
    Image img;
    img.width = width;
    img.height = height;
    img.pixels.assign(static_cast<size_t>(width) * height * 4, 0);
    const i64 frames = sound.frames();
    if (frames <= 0 || width == 0 || height == 0) return img;
    const int ch = std::max(sound.channels(), 1);
    const std::vector<float>& data = sound.samples();
    float peak = 1e-4f;
    for (float v : data) peak = std::max(peak, std::abs(v));
    const float mid = static_cast<float>(height) * 0.5f, amp = static_cast<float>(height) * 0.36f / peak;
    auto put = [&](u32 x, u32 y, float a) {
        u8* px = &img.pixels[(static_cast<size_t>(y) * width + x) * 4];
        const u8 alpha = static_cast<u8>(std::clamp(a, 0.0f, 1.0f) * 255.0f);
        if (alpha <= px[3]) return;
        px[0] = static_cast<u8>(std::clamp(color.r, 0.0f, 1.0f) * 255.0f);
        px[1] = static_cast<u8>(std::clamp(color.g, 0.0f, 1.0f) * 255.0f);
        px[2] = static_cast<u8>(std::clamp(color.b, 0.0f, 1.0f) * 255.0f);
        px[3] = alpha;
    };
    // A faint centre line, then per column the min..max range and, brighter, the RMS.
    for (u32 x = 0; x < width; ++x) put(x, static_cast<u32>(mid), 0.35f * color.a);
    for (u32 x = 0; x < width; ++x) {
        const i64 f0 = frames * x / width, f1 = std::max(f0 + 1, frames * (x + 1) / width);
        float lo = 0.0f, hi = 0.0f;
        double sq = 0.0;
        i64 n = 0;
        for (i64 f = f0; f < f1 && f < frames; ++f, ++n) {
            float v = 0.0f;
            for (int k = 0; k < ch; ++k) v += data[static_cast<size_t>(f * ch + k)];
            v /= static_cast<float>(ch);
            lo = std::min(lo, v);
            hi = std::max(hi, v);
            sq += static_cast<double>(v) * v;
        }
        const float rms = n > 0 ? static_cast<float>(std::sqrt(sq / static_cast<double>(n))) : 0.0f;
        const float yTop = mid - hi * amp, yBottom = mid - lo * amp;
        const float rTop = mid - rms * amp, rBottom = mid + rms * amp;
        const u32 ya = static_cast<u32>(std::clamp(std::floor(yTop), 0.0f, static_cast<float>(height - 1)));
        const u32 yb = static_cast<u32>(std::clamp(std::ceil(yBottom), 0.0f, static_cast<float>(height - 1)));
        for (u32 y = ya; y <= yb; ++y) {
            const float fy = static_cast<float>(y) + 0.5f;
            const bool core = fy >= rTop && fy <= rBottom;
            put(x, y, (core ? 1.0f : 0.6f) * color.a);
        }
    }
    return img;
}

// --- Inspector ---------------------------------------------------------------------------------

namespace {

void drawAudioSourceInspector(Editor& ed, Entity e, void* component) {
    (void)e;
    const AudioSource& src = *static_cast<const AudioSource*>(component);
    const float s = uiScale();
    const theme::Palette& p = theme::palette();
    const bool icons = theme::fonts().icons;
    SoundRef sound = editorSound(ed, src.sound);
    const bool playing = !src.sound.empty() && soundPreviewPlaying(ed, src.sound);
    ImGui::Spacing();
    ImGui::BeginDisabled(!sound || ed.playing());
    const char* label = playing ? (icons ? ICON_FA_STOP "  Stop" : "Stop") : (icons ? ICON_FA_PLAY "  Preview" : "Preview");
    if (ImGui::Button(label, ImVec2(std::round(92.0f * s), 0))) {
        if (playing) stopSoundPreview(ed);
        else startSoundPreview(ed, src.sound, src.volume, src.pitch, src.bus, src.loop);
    }
    ImGui::EndDisabled();
    if (ed.playing()) ImGui::SetItemTooltip("The game is playing: it plays its own sounds");
    else ImGui::SetItemTooltip("Play the sound in 2D on its bus, with its volume, pitch and loop (Edit mode stays silent otherwise)");
    ImGui::SameLine(0, 8.0f * s);
    if (src.sound.empty()) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("No sound set");
        return;
    }
    if (!sound) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(p.error, "Can't read %s", src.sound.c_str());
        return;
    }
    ImGui::AlignTextToFramePadding();
    const float dur = sound->durationSeconds();
    ImGui::TextDisabled("%.2f s  |  %s  |  %d Hz", dur, sound->spec().channels >= 2 ? "Stereo" : "Mono", sound->sampleRate());
    if (src.variants.size() > 0) {
        ImGui::SameLine(0, 6.0f * s);
        ImGui::TextDisabled("(+%zu variant%s)", src.variants.size(), src.variants.size() == 1 ? "" : "s");
    }
    // Waveform strip with the playhead.
    const Waveform& w = waveformOf(*sound);
    const float width = ImGui::GetContentRegionAvail().x, height = std::round(34.0f * s);
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + width, a.y + height);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, ImGui::GetColorU32(ImGuiCol_FrameBg), 4.0f * s);
    const ImVec4 c = busColor(src.bus);
    const float mid = (a.y + b.y) * 0.5f, amp = height * 0.42f;
    const int cols = std::max(1, static_cast<int>(width));
    for (int x = 0; x < cols; ++x) {
        const size_t i = std::min(w.lo.size() - 1, static_cast<size_t>(x) * w.lo.size() / static_cast<size_t>(cols));
        const float lo = w.lo[i], hi = w.hi[i];
        dl->AddLine(ImVec2(a.x + static_cast<float>(x) + 0.5f, mid - hi * amp), ImVec2(a.x + static_cast<float>(x) + 0.5f, mid - lo * amp + 1.0f),
                    theme::u32(c, 0.75f));
    }
    if (playing && dur > 0.0f) {
        const float t = std::fmod(soundPreviewTime(ed), dur) / dur;
        const float x = a.x + width * t;
        dl->AddLine(ImVec2(x, a.y), ImVec2(x, b.y), theme::u32(p.text), 1.5f * s);
    }
    ImGui::Dummy(ImVec2(width, height));
}

} // namespace

void registerAudioInspectors() { registerComponentInspector("AudioSource", drawAudioSourceInspector); }

// --- Gizmos ----------------------------------------------------------------------------------------

namespace {

void circle(const GizmoProjector& pj, const vec3& c, float r, const vec3& u, const vec3& v, ImU32 color, float th) {
    const int n = 48;
    vec3 prev = c + u * r;
    for (int i = 1; i <= n; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(n) * math::kTau;
        const vec3 q = c + (u * std::cos(a) + v * std::sin(a)) * r;
        pj.line(prev, q, color, th);
        prev = q;
    }
}

void sphere(const GizmoProjector& pj, const vec3& c, float r, ImU32 color, float th) {
    circle(pj, c, r, math::kRight, vec3(0, 0, 1), color, th);
    circle(pj, c, r, math::kRight, math::kUp, color, th);
    circle(pj, c, r, vec3(0, 0, 1), math::kUp, color, th);
}

void box(const GizmoProjector& pj, const mat4& m, const vec3& half, ImU32 color, float th) {
    vec3 corners[8];
    for (int i = 0; i < 8; ++i) {
        const vec3 q{(i & 1) ? half.x : -half.x, (i & 2) ? half.y : -half.y, (i & 4) ? half.z : -half.z};
        corners[i] = vec3(m * vec4(q, 1.0f));
    }
    const int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (auto& e : edges) pj.line(corners[e[0]], corners[e[1]], color, th);
}

void icon(ImDrawList* dl, ImVec2 at, float r, const char* glyph, const ImVec4& c, float alpha, bool selected) {
    dl->AddCircleFilled(at, r, rgba(0.07f, 0.08f, 0.10f, 0.8f * alpha), 20);
    dl->AddCircle(at, r, theme::u32(c, 0.9f * alpha), 20, selected ? 2.0f : 1.5f);
    ImFont* font = ImGui::GetFont();
    const float fs = r * 1.1f;
    const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, glyph);
    dl->AddText(font, fs, ImVec2(at.x - ts.x * 0.5f, at.y - ts.y * 0.5f), theme::u32(c, alpha), glyph);
}

} // namespace

void drawAudioGizmos(Editor& ed, ImDrawList* dl, const GizmoProjector& pj, float r) {
    World& w = ed.world();
    const ImVec4 sourceColor(0.40f, 0.86f, 0.80f, 1.0f), zoneColor(0.72f, 0.55f, 1.0f, 1.0f), earColor(0.95f, 0.85f, 0.45f, 1.0f);
    // Reverb zones: the shape, and the blend distance around it (fainter).
    for (auto [e, zone] : w.view<ReverbZone>().each()) {
        if (w.pendingDestroy(e) || ed.isHidden(e) || !w.has<Transform>(e)) continue;
        const bool sel = ed.isSelected(e);
        const float a = (zone.enabled ? 1.0f : 0.45f) * (sel ? 1.0f : 0.5f);
        const mat4 m = w.worldMatrix(e);
        const ImU32 solid = theme::u32(zoneColor, 0.9f * a), faint = theme::u32(zoneColor, 0.35f * a);
        const float th = sel ? 1.75f : 1.25f;
        if (zone.shape == ReverbZone::Shape::Box) {
            const vec3 half = zone.size * 0.5f;
            box(pj, m, half, solid, th);
            if (zone.blendDistance > 0.0f && sel) {
                // The blend region in world metres: grow the scaled box.
                const Transform wt = Transform::fromMatrix(m);
                const mat4 unscaled = glm::translate(mat4(1.0f), wt.position) * glm::mat4_cast(wt.rotation);
                box(pj, unscaled, half * glm::abs(wt.scale) + vec3(zone.blendDistance), faint, 1.0f);
            }
        } else {
            const Transform wt = Transform::fromMatrix(m);
            const float scale = std::max({std::abs(wt.scale.x), std::abs(wt.scale.y), std::abs(wt.scale.z)});
            sphere(pj, wt.position, zone.radius * scale, solid, th);
            if (zone.blendDistance > 0.0f && sel) sphere(pj, wt.position, zone.radius * scale + zone.blendDistance, faint, 1.0f);
        }
        ImVec2 at;
        if (!w.has<AudioSource>(e) && pj.project(vec3(m[3]), at)) icon(dl, at, r, ICON_FA_CIRCLE_NODES, zoneColor, zone.enabled ? 1.0f : 0.5f, sel);
    }
    // Selected sources: min (solid) and max (faint) distance.
    for (Entity e : ed.selection()) {
        if (!w.valid(e) || w.pendingDestroy(e) || ed.isHidden(e)) continue;
        const AudioSource* src = w.tryGet<AudioSource>(e);
        if (!src || !src->spatial) continue;
        const vec3 at = vec3(w.worldMatrix(e)[3]);
        sphere(pj, at, src->minDistance, theme::u32(sourceColor, 0.85f), 1.5f);
        sphere(pj, at, src->maxDistance, theme::u32(sourceColor, 0.3f), 1.0f);
    }
    // Icons (clickable: the viewport picks entities by their icon).
    for (auto [e, src] : w.view<AudioSource>().each()) {
        if (w.pendingDestroy(e) || ed.isHidden(e) || !w.has<Transform>(e)) continue;
        ImVec2 at;
        if (!pj.project(vec3(w.worldMatrix(e)[3]), at)) continue;
        const bool sel = ed.isSelected(e);
        const bool previewing = !src.sound.empty() && soundPreviewPlaying(ed, src.sound);
        icon(dl, at, r, src.loop ? ICON_FA_VOLUME_LOW : ICON_FA_VOLUME_HIGH, src.bus == Bus::Sfx ? sourceColor : busColor(src.bus),
             src.autoPlay || sel ? 1.0f : 0.55f, sel);
        if (previewing) dl->AddCircle(at, r + 3.0f, theme::u32(sourceColor, 0.6f), 20, 1.5f);
    }
    for (auto [e, ears] : w.view<AudioListener>().each()) {
        if (w.pendingDestroy(e) || ed.isHidden(e) || !w.has<Transform>(e) || w.has<AudioSource>(e)) continue;
        ImVec2 at;
        if (pj.project(vec3(w.worldMatrix(e)[3]), at)) icon(dl, at, r, ICON_FA_EAR_LISTEN, earColor, ears.enabled ? 1.0f : 0.5f, ed.isSelected(e));
    }
}

// --- Per frame ---------------------------------------------------------------------------------

void updateAudioTools(Editor& ed) {
    Audio& audio = ed.app().audio();
    AudioToolsState& st = state();
    if (st.preview != kNoVoice && !audio.playing(st.preview)) {
        st.preview = kNoVoice;
        st.previewPath.clear();
    }
    if (ed.playing()) return;
    // Edit mode is silent: AudioSources wait for Play (the Preview button plays one).
    for (auto [e, src] : ed.world().view<AudioSource>().each()) {
        (void)e;
        src.m_started = true;
        src.m_playRequested = false;
        if (src.m_voice != kNoVoice) {
            audio.stop(src.m_voice);
            src.m_voice = kNoVoice;
        }
    }
}

void shutdownAudioTools(Editor& ed) {
    stopSoundPreview(ed);
    state().sounds.clear();
    state().waveforms.clear();
}

} // namespace sd::editor
