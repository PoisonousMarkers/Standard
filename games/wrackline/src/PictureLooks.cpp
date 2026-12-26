#include "PictureLooks.h"
#include "UiFonts.h"
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <core/Log.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <render/Color.h>
#include <render/Renderer.h>
#include <app/Scene.h>
#include <ui/Text.h>
#include <ui/UiContext.h>
#include <ui/UiDraw.h>
#include <ui/UiNode.h>

namespace wl {

namespace {

// What one of the painter's looks starts from; the game's own has none of it.
void painted(PostProcess& p, float brush, float detail) {
    p.painterly = 1.0f;
    p.brushSize = brush;
    p.detail = detail;
    p.sharpen = 0.0f;
    p.lensDirt = 0.0f;
}
void styled(PostProcess& p, PictureStyle s) {
    p.style = s;
    p.styleAmount = 1.0f;
}
void inTwo(PostProcess& p, PictureStyle s, u32 ink, u32 paper) {
    styled(p, s);
    p.styleInk = vec3(color::hex(ink));
    p.stylePaper = vec3(color::hex(paper));
}

// Weather and what happens to you have written their part already, so these multiply and add; they don't replace.
constexpr PictureLook kLooks[] = {
    {"As it is", "The game's own look", nullptr},

    // --- Graded, as films are ---
    {"Warm film", "Late sun, soft shadows", [](PostProcess& p) {
         p.temperature += 0.50f, p.contrast *= 1.10f, p.saturation *= 1.28f;
         p.shadowTint += vec3(0.05f, 0.01f, 0.03f), p.highlightTint += vec3(0.16f, 0.08f, -0.06f);
         p.bloomIntensity += 0.07f, p.vignette += 0.14f, p.exposure += 0.50f;
     }},
    {"Cold steel", "Blue, hard and thin on colour", [](PostProcess& p) {
         p.temperature -= 0.48f, p.contrast *= 1.20f, p.saturation *= 0.62f, p.exposure -= 0.12f;
         p.shadowTint += vec3(-0.02f, 0.03f, 0.11f), p.vignette += 0.30f, p.sharpen *= 1.2f;
     }},
    {"Blockbuster", "Teal shadows, orange light", [](PostProcess& p) {
         p.contrast *= 1.24f, p.saturation *= 1.30f, p.tonemapper = Tonemapper::ACES, p.exposure -= 0.25f;
         p.shadowTint += vec3(-0.13f, 0.05f, 0.13f), p.highlightTint += vec3(0.22f, 0.05f, -0.17f);
         p.lensHalo = std::max(p.lensHalo, 0.9f), p.vignette += 0.25f;
     }},
    {"Bleached", "Silver left in the film: hard and pale", [](PostProcess& p) {
         p.contrast *= 1.65f, p.saturation *= 0.34f, p.temperature += 0.15f, p.exposure += 0.60f, p.sharpen *= 1.25f, p.vignette += 0.20f;
     }},
    {"Scorched", "Dust, rust and heat", [](PostProcess& p) {
         p.temperature += 0.95f, p.tint += 0.12f, p.contrast *= 1.30f, p.saturation *= 1.45f, p.tonemapper = Tonemapper::ACES, p.exposure -= 0.20f;
         p.shadowTint += vec3(0.09f, 0.0f, -0.02f), p.highlightTint += vec3(0.20f, 0.07f, -0.16f), p.vignette += 0.35f;
     }},
    {"Moonlight", "The same hour, at night", [](PostProcess& p) {
         p.exposure -= 1.40f, p.temperature -= 0.95f, p.saturation *= 0.80f, p.contrast *= 1.12f;
         p.shadowTint += vec3(0.0f, 0.06f, 0.20f), p.highlightTint += vec3(-0.06f, 0.04f, 0.20f);
         p.bloomIntensity += 0.10f, p.vignette += 0.45f;
     }},
    {"Dream", "Everything glows", [](PostProcess& p) {
         p.bloomIntensity = 0.30f, p.bloomRadius = 0.75f, p.contrast *= 1.20f, p.saturation *= 1.55f, p.exposure += 0.40f, p.sharpen = 0.0f;
         p.shadowTint += vec3(0.12f, 0.0f, 0.14f), p.highlightTint += vec3(0.16f, 0.04f, 0.06f), p.lensDirt = 0.0f;
     }},
    {"Neon", "Violet shadows, pink and cyan light", [](PostProcess& p) {
         p.exposure -= 0.25f, p.contrast *= 1.42f, p.saturation *= 1.75f, p.tint += 0.40f, p.temperature -= 0.35f;
         p.shadowTint += vec3(0.42f, -0.06f, 0.70f), p.highlightTint += vec3(-0.30f, 0.22f, 0.40f);
         p.bloomIntensity += 0.16f, p.lensHalo = 1.0f, p.chromaticAberration = 0.6f, p.vignette += 0.35f;
     }},
    {"Bright and clean", "Clear colours, no haze on the lens", [](PostProcess& p) {
         p.exposure += 0.50f, p.contrast *= 1.22f, p.saturation *= 2.10f, p.temperature += 0.05f, p.lensDirt = 0.0f, p.lensHalo = 0.0f, p.vignette = 0.0f;
         p.sharpen *= 1.2f;
     }},
    {"Noir", "Black and white, deep shadows", [](PostProcess& p) {
         p.saturation = 0.0f, p.contrast *= 1.72f, p.exposure += 0.15f, p.vignette += 0.75f, p.bloomIntensity += 0.06f;
     }},
    {"Embers", "Grey, but for what is red or amber", [](PostProcess& p) {
         p.contrast *= 1.12f, p.saturation *= 1.40f, p.exposure += 0.20f, p.vignette += 0.30f;
         styled(p, PictureStyle::WarmOnly);
     }},
    {"Two inks", "Printed in red and cream", [](PostProcess& p) { inTwo(p, PictureStyle::TwoTone, 0x1a0b1c, 0xffe3b8), p.contrast *= 1.12f; }},
    {"Old film", "Brown, scratched and dusty", [](PostProcess& p) {
         p.saturation = 0.0f, p.contrast *= 1.20f, p.exposure += 0.60f, p.vignette += 0.55f, p.sharpen = 0.0f, p.bloomIntensity += 0.10f;
         p.shadowTint += vec3(0.13f, 0.06f, 0.0f), p.highlightTint += vec3(0.10f, 0.03f, -0.13f), p.gain *= vec3(1.02f, 0.97f, 0.86f);
         styled(p, PictureStyle::OldFilm);
     }},
    {"Miniature", "A small model of itself", [](PostProcess& p) { styled(p, PictureStyle::Miniature), p.exposure += 0.20f, p.vignette = 0.0f; }},

    // --- Drawn ---
    {"Comic", "Black lines, flat colours, dots", [](PostProcess& p) { styled(p, PictureStyle::Comic), p.vignette = 0.0f, p.exposure += 0.35f; }},
    {"Cartoon", "Flat colours in soft steps", [](PostProcess& p) { styled(p, PictureStyle::Cartoon), p.vignette = 0.0f, p.exposure += 0.30f; }},
    {"Oil painting", "Broad strokes that follow the shapes", [](PostProcess& p) {
         painted(p, 11.0f, 0.65f);
         p.brushTexture = 0.45f, p.inkLines = 0.0f, p.pigmentEdges = 0.25f, p.paperGrain = 0.0f, p.wobble = 1.2f;
         p.saturation *= 1.22f, p.contrast *= 1.15f, p.temperature += 0.10f, p.exposure += 0.30f;
     }},
    {"Storybook", "Watercolour and a fine pen", [](PostProcess& p) {
         painted(p, 8.0f, 0.6f);
         p.brushTexture = 0.4f, p.inkLines = 1.7f, p.inkWidth = 2.0f, p.pigmentEdges = 0.9f, p.paperGrain = 1.0f, p.wobble = 2.4f;
         p.saturation *= 1.55f, p.exposure += 1.05f, p.contrast *= 0.90f, p.lift += vec3(0.10f, 0.09f, 0.06f), p.highlightTint += vec3(0.07f, 0.04f, -0.03f);
         p.vignette = 0.0f;
     }},
    {"Pencil", "Hatching on paper", [](PostProcess& p) { inTwo(p, PictureStyle::Pencil, 0x2b2c33, 0xf1ebdd), p.vignette = 0.0f; }},
    {"Engraving", "Lines that swell, as on a banknote", [](PostProcess& p) { inTwo(p, PictureStyle::Engraving, 0x14322f, 0xe9e4cd), p.vignette = 0.0f; }},

    // --- Seen through a machine ---
    {"Pixels", "Large pixels, 32 colours", [](PostProcess& p) { styled(p, PictureStyle::Pixels), p.vignette = 0.0f, p.exposure += 0.25f; }},
    {"One bit", "Two colours and nothing between", [](PostProcess& p) { inTwo(p, PictureStyle::OneBit, 0x262a33, 0xe6e6d2), p.vignette = 0.0f; }},
    {"Video tape", "Smeared colours and tracking lines", [](PostProcess& p) { styled(p, PictureStyle::Tape), p.sharpen = 0.0f, p.bloomIntensity += 0.06f; }},
    {"Old television", "Lines, dots and glow", [](PostProcess& p) { styled(p, PictureStyle::Tube), p.vignette = 0.0f, p.bloomIntensity += 0.06f; }},
    {"Night vision", "Green, bright and noisy", [](PostProcess& p) { inTwo(p, PictureStyle::NightVision, 0x000000, 0x6cff7a), p.vignette = 0.0f, p.exposure += 0.30f; }},
    {"Heat camera", "Metal and fire glow, the rest is cold", [](PostProcess& p) { styled(p, PictureStyle::Heat), p.vignette = 0.0f; }},
    {"Survey", "Lines of equal height, and a pulse", [](PostProcess& p) { inTwo(p, PictureStyle::Survey, 0x08243d, 0xa9e9ff), p.vignette = 0.0f; }},
    {"Letters", "Written on an old terminal", [](PostProcess& p) { inTwo(p, PictureStyle::Letters, 0x0b0a07, 0xffc46b), p.vignette = 0.0f; }},
};

} // namespace

int pictureLooks() { return static_cast<int>(std::size(kLooks)); }
const PictureLook& pictureLook(int i) { return kLooks[std::clamp(i, 0, pictureLooks() - 1)]; }

int pictureLookOf(const std::string& given) {
    if (!given.empty() && std::all_of(given.begin(), given.end(), [](unsigned char c) { return std::isdigit(c); })) {
        const long n = std::strtol(given.c_str(), nullptr, 10);
        return n >= 1 && n <= pictureLooks() ? static_cast<int>(n) - 1 : -1;
    }
    for (int i = 0; i < pictureLooks(); ++i) {
        const std::string name = kLooks[i].name;
        if (name.size() == given.size() && std::equal(name.begin(), name.end(), given.begin(), [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); })) return i;
    }
    return -1;
}

// --- Its name, for a moment -------------------------------------------------------------------

// Under the aim, over whatever the scene shows. Each scene has its own, made when it is first wanted.
class LookSwitch::Card : public UiNode {
public:
    static constexpr const char* kId = "appearance_card";
    Card() {
        layout.absolute = true;
        setSize(percent(100), percent(100));
        setId(kId);
    }
    const char* typeName() const override { return "appearance_card"; }
    float value() const override { return static_cast<float>(look); }
    int look = 0;
    bool font = false;
    float shown = 0.0f; // 0..1

protected:
    void draw(UiContext& ctx, UiDrawList& list, const UiPaint& paint) override {
        if (shown <= 0.0f) return;
        const float k = std::max(ctx.scale(), 1e-3f), alpha = paint.opacity * shown;
        const vec2 size = paint.rect.size / k;
        const PictureLook& l = pictureLook(look);
        char number[64];
        if (font) std::snprintf(number, sizeof(number), "%s   %d / %d", kUiFamilies[look].name, look + 1, kUiFamilyCount);
        else std::snprintf(number, sizeof(number), "Look %d of %d", look + 1, pictureLooks());
        const auto laid = [&](const std::string& t, float points, bool bold, vec4 colour) {
            TextFormat f;
            f.font = bold ? ctx.boldFont() : ctx.font();
            f.size = points;
            f.color = colour;
            f.rich = false;
            return layoutText(t, f, 0.0f);
        };
        const vec4 cream(0.93f, 0.92f, 0.89f, 1.0f), soft(0.93f, 0.92f, 0.89f, 0.72f);
        const TextLayout lines[] = {laid(number, font ? 22.0f : 17.0f, font, font ? cream : soft),
                                    laid(font ? "L  next     O  back     Hold L  reset" : l.name, font ? 16.0f : 34.0f, !font, font ? soft : cream),
                                    font ? TextLayout{} : laid(l.what, 19.0f, false, cream)};
        const float gaps[] = {0.0f, font ? 3.0f : 0.0f, font ? 0.0f : 3.0f};
        vec2 all(0.0f);
        for (size_t i = 0; i < std::size(lines); ++i) all = {std::max(all.x, lines[i].size.x), all.y + gaps[i] + lines[i].size.y};
        // Nearly solid: it has to be read over every one of them.
        const vec2 edge(20.0f, 10.0f), at((size.x - all.x) * 0.5f, font ? size.y - all.y - 38.0f : size.y * 0.59f); // clear of the clock, the aim and the notices
        list.rect((at - edge) * k, (all + edge * 2.0f) * k, vec4(0.035f, 0.04f, 0.045f, 0.86f * alpha), 5.0f * k);
        float y = at.y;
        for (size_t i = 0; i < std::size(lines); ++i) {
            y += gaps[i];
            list.text(lines[i], glm::round(vec2((size.x - lines[i].size.x) * 0.5f, y) * k), alpha, static_cast<size_t>(-1), k);
            y += lines[i].size.y;
        }
    }
};

void LookSwitch::onAttach(Application& app) {
    m_app = &app;
    app.renderer().setPostFilter([this](PostProcess& p) {
        if (const PictureLook& l = pictureLook(m_at); l.on) l.on(p);
        if (preview) preview(p);
    });
}
void LookSwitch::onDetach() {
    if (m_app) m_app->renderer().setPostFilter(nullptr);
    m_app = nullptr;
}

void LookSwitch::startFonts(int first, bool remember, bool named) {
    if (remember) {
        const auto& cfg = m_app->config();
        if (char* pref = SDL_GetPrefPath(cfg.orgName.c_str(), cfg.appName.c_str())) {
            m_fontFile = std::string(pref) + "ui-font.txt";
            SDL_free(pref);
            size_t size = 0;
            if (char* data = static_cast<char*>(SDL_LoadFile(m_fontFile.c_str(), &size))) {
                first = uiFontOf(std::string_view(data, size));
                SDL_free(data);
            }
        }
    }
    selectUiFont(first < 0 ? uiFontOf("Inter") : first);
    if (named) m_fontCard = true, m_since = 0.0f;
}

void LookSwitch::changeFont(int i) {
    selectUiFont(i, &m_app->scene()->ui());
    m_fontCard = true;
    m_since = 0.0f;
    const std::string_view name = kUiFamilies[uiFont()].name;
    if (!m_fontFile.empty() && !SDL_SaveFile(m_fontFile.c_str(), name.data(), name.size())) SD_WARN("Could not save font: {}", SDL_GetError());
}

void LookSwitch::onFrame(float dt) {
    if (!m_app || !m_app->scene()) return;
    if (!m_folder.empty()) return takeNext();
    const Input& in = m_app->input();
    const bool down = in.held(kNext) && !in.textInputWanted(), back = in.held(kBack) && !in.textInputWanted();
    if (back && !m_backDown) changeFont(uiFont() - 1);
    m_backDown = back;
    if (down && !m_down) {
        changeFont(uiFont() + 1);
        m_held = 0.0f;
    } else if (down && m_held < kHold) {
        m_held += dt;
        if (m_held >= kHold) changeFont(0);
    }
    m_down = down;

    m_since += dt;
    const float shown = m_told ? std::min(math::saturate(m_since / 0.08f), math::saturate((kShown - m_since) / 0.5f)) : 0.0f;
    Scene& scene = *m_app->scene();
    if (shown <= 0.0f && !scene.hasUi()) return;
    Card* card = scene.ui().root().find<Card>(Card::kId);
    if (!card && shown <= 0.0f) return;
    if (!card) card = &scene.ui().root().add<Card>();
    card->font = m_fontCard;
    card->look = m_fontCard ? uiFont() : m_at;
    card->shown = shown;
    if (shown > 0.0f) card->setIndexInParent(static_cast<size_t>(-1)); // over pages that were opened since
}

void LookSwitch::takeNext() {
    constexpr int kEach = 6; // frames that the smoothing over time needs after a change
    if (--m_wait > 0) {
        if (m_wait < kEach) m_app->renderer().requestCapture({}); // drawn, also with a hidden window
        return;
    }
    if (m_wait < 0) { // the last frame was taken
        if (m_at + 1 >= pictureLooks()) return m_app->quit();
        ++m_at;
        m_wait = kEach;
        m_app->renderer().requestCapture({});
        return;
    }
    std::string name = pictureLook(m_at).name;
    std::replace(name.begin(), name.end(), ' ', '-');
    char number[8];
    std::snprintf(number, sizeof(number), "%02d-", m_at + 1);
    std::error_code ec;
    std::filesystem::create_directories(m_folder, ec);
    m_app->renderer().requestCapture((std::filesystem::path(m_folder) / (number + name + ".png")).string());
}

void LookSwitch::show(int i) {
    m_fontCard = false;
    m_at = (i % pictureLooks() + pictureLooks()) % pictureLooks();
    m_since = 0.0f;
}

} // namespace wl
