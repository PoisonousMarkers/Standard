#include "Graphics.h"
#include <algorithm>
#include <cmath>

namespace wl {

namespace {

constexpr const char* kNames[kQualities] = {"Low", "Medium", "High", "Ultra"};
struct With {
    float renderScale, effects;
};
constexpr With kWith[kQualities] = {{0.75f, 0.4f}, {1.0f, 0.7f}, {1.0f, 1.0f}, {1.0f, 1.0f}};
constexpr float kLeastScale = 0.5f, kLeastEffects = 0.25f;

// The switches by the names they have in the file.
template <typename F> void switches(F&& f) {
    f("Fullscreen", &GraphicsSettings::fullscreen);
    f("Bloom", &GraphicsSettings::bloom), f("Motion Blur", &GraphicsSettings::motionBlur);
    f("Film Grain", &GraphicsSettings::grain), f("Light Shafts", &GraphicsSettings::lightShafts), f("Weather", &GraphicsSettings::weather);
    f("Screen Effects", &GraphicsSettings::screenEffects), f("DLSS", &GraphicsSettings::dlss), f("Ray Tracing", &GraphicsSettings::rayTracing);
}

} // namespace

const char* qualityName(Quality q) { return kNames[std::clamp(static_cast<int>(q), 0, kQualities - 1)]; }

std::optional<Quality> qualityOf(const std::string& name) {
    for (int i = 0; i < kQualities; ++i) {
        const std::string is = kNames[i];
        if (name.size() == is.size() && std::equal(is.begin(), is.end(), name.begin(), [](char a, char b) { return (a | 0x20) == (b | 0x20); })) return static_cast<Quality>(i);
    }
    return std::nullopt;
}

GraphicsSettings withQuality(GraphicsSettings with, Quality q) {
    const With& w = kWith[std::clamp(static_cast<int>(q), 0, kQualities - 1)];
    with.quality = q;
    with.renderScale = w.renderScale;
    with.effects = w.effects;
    return with;
}

RenderSettings renderSettings(const GraphicsSettings& g, const GraphicsSupport& there) {
    RenderSettings s = RenderSettings::forQuality(g.quality);
    s.renderScale = math::clamp(g.renderScale, kLeastScale, 1.0f); // not the engine's own for Low: the menu shows what it is
    s.crisp = true;
    s.skyMapSize = g.quality >= Quality::High ? 2048 : 1024; // half the picture is sky, on wide screens too
    s.bloom = g.bloom;
    s.motionBlur = g.motionBlur;
    s.depthOfField = g.focusBlur > 0.0f; // ScreenFx says when there is any
    s.filmGrain = g.grain;
    s.volumetricFog = g.lightShafts;
    if (g.dlss && there.dlss) { // it enlarges by itself, in fixed steps: the one nearest to the chosen size
        s.antiAliasing = AntiAliasing::DLSS;
        s.dlssMode = s.renderScale > 0.9f ? DlssMode::DLAA : s.renderScale > 0.62f ? DlssMode::Quality : s.renderScale > 0.54f ? DlssMode::Balanced : DlssMode::Performance;
    }
    s.rayTracing = g.rayTracing && there.rayTracing;
    return s;
}

void applyGraphics(const GraphicsSettings& g, Renderer& renderer) {
    // Asking sets the thing up, so only for who wants it.
    const GraphicsSupport there{g.dlss && renderer.dlssSupported(), g.rayTracing && renderer.rayTracingSupported()};
    renderer.setSettings(renderSettings(g, there));
}

GraphicsSettings readGraphics(const std::string& text, std::string* problem) {
    GraphicsSettings g;
    if (problem) problem->clear();
    const auto wrong = [&](const std::string& what) {
        if (problem) *problem += (problem->empty() ? "" : "; ") + what;
    };
    if (text.empty()) return g; // the first start
    const Json file = Json::parse(text, nullptr, false, true);
    if (file.is_discarded() || !file.is_object()) {
        wrong("the file is not valid JSON");
        return g;
    }
    const auto part = file.find("Graphics");
    if (part == file.end()) return g; // from before there were any
    if (!part->is_object()) {
        wrong("\"Graphics\" is not a list of settings");
        return g;
    }
    if (const auto q = part->find("Quality"); q != part->end()) {
        const std::optional<Quality> is = q->is_string() ? qualityOf(q->get<std::string>()) : std::nullopt;
        if (is) g.quality = *is;
        else wrong("Quality is not Low, Medium, High or Ultra");
    }
    const auto share = [&](const char* name, float& to, float least) {
        const auto v = part->find(name);
        if (v == part->end()) return;
        const double d = v->is_number() ? v->get<double>() : -1.0;
        if (std::isfinite(d) && d >= static_cast<double>(least) - 1e-4 && d <= 1.0001) to = math::clamp(static_cast<float>(d), least, 1.0f);
        else wrong(std::string(name) + " is out of range");
    };
    share("Picture Size", g.renderScale, kLeastScale);
    share("Effects", g.effects, kLeastEffects);
    // Previous builds stored a switch here.
    if (auto old = part->find("Focus Blur"); old != part->end() && old->is_boolean())
        g.focusBlur = old->get<bool>() ? 1.0f : 0.0f;
    else share("Focus Blur", g.focusBlur, 0.0f);
    switches([&](const char* name, bool GraphicsSettings::*field) {
        const auto v = part->find(name);
        if (v == part->end()) return;
        if (v->is_boolean()) g.*field = v->get<bool>();
        else wrong(std::string(name) + " is neither true nor false");
    });
    return g;
}

Json writeGraphics(const GraphicsSettings& g) {
    Json j = Json::object();
    j["Quality"] = qualityName(g.quality);
    const auto hundredths = [](float v) { return std::round(static_cast<double>(v) * 100.0) / 100.0; }; // 0.85, not 0.850000023
    j["Picture Size"] = hundredths(g.renderScale);
    j["Effects"] = hundredths(g.effects);
    j["Focus Blur"] = hundredths(g.focusBlur);
    switches([&](const char* name, bool GraphicsSettings::*field) { j[name] = g.*field; });
    return j;
}

} // namespace wl
