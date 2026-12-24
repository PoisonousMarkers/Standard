#include "Chart.h"
#include <Standard.h>
#include <algorithm>
#include <cmath>

namespace wl {

// --- The sheet --------------------------------------------------------------------------------

std::shared_ptr<const ChartSheet> ChartSheet::load(const std::string& key, std::string* error) {
    const auto refuse = [&](const std::string& what) {
        if (error) *error = "ui/map/" + key + what;
        return nullptr;
    };
    if (key.empty()) return refuse(": this ground has no map");
    const auto text = assets::readText("ui/map/" + key + ".json");
    if (!text) return refuse(".json is missing");
    const Json j = Json::parse(*text, nullptr, false);
    const auto numbers = [&](const char* name, size_t n) {
        std::vector<float> v;
        if (j.is_object() && j.contains(name) && j[name].is_array() && j[name].size() == n)
            for (const Json& x : j[name])
                if (x.is_number()) v.push_back(x.get<float>());
        return v.size() == n ? v : std::vector<float>{};
    };
    const auto size = numbers("size", 2), ground = numbers("ground", 4), world = numbers("world", 4), levels = numbers("levels", 2);
    if (size.empty() || ground.empty() || world.empty() || levels.empty() || ground[2] <= 0.0f || ground[3] <= 0.0f || world[2] <= 0.0f || world[3] <= 0.0f || levels[1] <= levels[0]) return refuse(".json can't be read");
    auto s = std::make_shared<ChartSheet>();
    s->key = key;
    s->size = {size[0], size[1]};
    s->ground = {{ground[0], ground[1]}, {ground[2], ground[3]}};
    s->world = {{world[0], world[1]}, {world[2], world[3]}};
    s->low = levels[0];
    s->high = levels[1];
    s->square = std::max(j.value("squares", 100.0f), 1.0f);
    if (j.contains("names") && j["names"].is_array())
        for (const Json& r : j["names"])
            if (r.is_array() && r.size() == 4 && std::all_of(r.begin(), r.end(), [](const Json& x) { return x.is_number(); })) s->names.push_back({{r[0].get<float>(), r[1].get<float>()}, {r[2].get<float>(), r[3].get<float>()}});
    const auto bytes = assets::readBytes("ui/map/" + key + ".levels.png");
    const auto image = bytes ? Image::decode(bytes->data(), bytes->size()) : std::nullopt;
    if (!image || image->width == 0 || image->height == 0) return refuse(".levels.png can't be read");
    s->m_width = image->width;
    s->m_height = image->height;
    s->m_heights.resize(static_cast<size_t>(image->width) * image->height);
    for (size_t i = 0; i < s->m_heights.size(); ++i) {
        const u8* p = image->pixels.data() + 4 * i;
        s->m_heights[i] = static_cast<u16>(p[0] << 8 | p[1]);
    }
    return s;
}

float ChartSheet::height(vec2 at) const {
    const vec2 dot = toSheet({at.x, 0.0f, at.y});
    const vec2 p = glm::clamp(dot / size * vec2(m_width, m_height) - 0.5f, vec2(0.0f), vec2(m_width - 1, m_height - 1));
    const u32 x = static_cast<u32>(p.x), y = static_cast<u32>(p.y), x1 = std::min(x + 1, m_width - 1), y1 = std::min(y + 1, m_height - 1);
    const auto v = [&](u32 i, u32 k) { return static_cast<float>(m_heights[static_cast<size_t>(k) * m_width + i]); };
    const vec2 f = p - glm::floor(p);
    const float share = math::lerp(math::lerp(v(x, y), v(x1, y), f.x), math::lerp(v(x, y1), v(x1, y1), f.x), f.y);
    return low + share / 65535.0f * (high - low);
}

std::string ChartSheet::squareOf(vec2 at) const {
    const vec2 p = (at - world.pos) / square;
    if (!world.contains(at) || p.x >= 26.0f) return "";
    return std::string(1, static_cast<char>('A' + static_cast<int>(p.x))) + std::to_string(1 + static_cast<int>(p.y));
}

// --- Your own marks ---------------------------------------------------------------------------

namespace {
constexpr std::array<std::pair<const char*, const char*>, kSigns> kSignNames = {{
    {"ring", "Look here"}, {"cross", "Done"}, {"danger", "Danger"}, {"case", "Things left"}, {"ask", "Not sure"}, {"arrow", "This way"}, {"course", "Course"}}};
constexpr double kTenths = 10.0; // of a metre: what a save keeps
int tenths(float v) { return static_cast<int>(std::lround(static_cast<double>(v) * kTenths)); }
bool readAt(const Json& j, size_t from, vec2& at) {
    if (!j.is_array() || j.size() < from + 2 || !j[from].is_number() || !j[from + 1].is_number()) return false;
    at = {static_cast<float>(j[from].get<double>() / kTenths), static_cast<float>(j[from + 1].get<double>() / kTenths)};
    return std::abs(at.x) < 1.0e5f && std::abs(at.y) < 1.0e5f;
}
} // namespace

const char* signFile(Sign s) { return kSignNames[static_cast<size_t>(s)].first; }
const char* signText(Sign s) { return kSignNames[static_cast<size_t>(s)].second; }

bool ChartNotes::add(Sign s, vec2 at) {
    if (s == Sign::Course) std::erase_if(m_marks, [](const Mark& m) { return m.sign == Sign::Course; });
    else if (m_marks.size() >= kMost) return false;
    m_marks.push_back({s, at});
    return true;
}

void ChartNotes::remove(size_t i) {
    if (i < m_marks.size()) m_marks.erase(m_marks.begin() + static_cast<std::ptrdiff_t>(i));
}

int ChartNotes::nearest(vec2 at, float within) const {
    int best = -1;
    for (size_t i = 0; i < m_marks.size(); ++i)
        if (const float d = glm::length(m_marks[i].at - at); d <= within) within = d, best = static_cast<int>(i);
    return best;
}

std::optional<vec2> ChartNotes::course() const {
    for (const Mark& m : m_marks)
        if (m.sign == Sign::Course) return m.at;
    return {};
}

bool ChartNotes::walk(int raid, vec2 at) {
    if (raid != m_raid) m_trail.clear();
    m_raid = raid;
    if (!m_trail.empty() && glm::length(m_trail.back() - at) < kStep) return false;
    if (m_trail.size() >= kTrail) // a long way: every other point of its first half goes
        for (size_t i = 1; i < m_trail.size() / 2; ++i) m_trail.erase(m_trail.begin() + static_cast<std::ptrdiff_t>(i));
    m_trail.push_back(at);
    return true;
}

Json ChartNotes::save() const {
    if (m_marks.empty() && m_trail.empty()) return {};
    Json marks = Json::array(), trail = Json::array();
    for (const Mark& m : m_marks) marks.push_back(Json::array({signFile(m.sign), tenths(m.at.x), tenths(m.at.y)}));
    for (const vec2& p : m_trail) trail.push_back(tenths(p.x)), trail.push_back(tenths(p.y));
    return {{"marks", marks}, {"trail", trail}, {"raid", m_raid}};
}

void ChartNotes::load(const Json& j) {
    *this = {};
    if (!j.is_object()) return;
    if (j.contains("marks") && j["marks"].is_array())
        for (const Json& m : j["marks"]) {
            vec2 at;
            if (!readAt(m, 1, at) || !m[0].is_string()) continue;
            for (size_t s = 0; s < kSigns; ++s)
                if (m[0].get<std::string>() == kSignNames[s].first) add(static_cast<Sign>(s), at);
        }
    if (j.contains("raid") && j["raid"].is_number_integer()) m_raid = j["raid"].get<int>();
    if (j.contains("trail") && j["trail"].is_array())
        for (size_t i = 0; i + 1 < j["trail"].size() && m_trail.size() < kTrail; i += 2)
            if (vec2 at; readAt(j["trail"], i, at)) m_trail.push_back(at);
}

// --- How you hold it --------------------------------------------------------------------------

float ChartView::scale() const { return std::min(m_window.size.x / m_sheet.x, m_window.size.y / m_sheet.y) * m_zoom; }

void ChartView::fit(vec2 sheet, UiRect window) {
    m_sheet = glm::max(sheet, vec2(1.0f));
    m_window = window;
    if (!std::exchange(m_set, true)) m_middle = m_sheet * 0.5f;
    clamp();
}

void ChartView::whole() {
    m_zoom = 1.0f;
    clamp();
}

void ChartView::zoomAt(vec2 pixel, float times) {
    const vec2 under = toSheet(pixel);
    m_zoom = math::clamp(m_zoom * times, 1.0f, kClosest);
    m_middle = under - (pixel - m_window.center()) / scale();
    clamp();
}

void ChartView::pan(vec2 pixels) {
    m_middle -= pixels / scale();
    clamp();
}

void ChartView::centre(vec2 dot) {
    m_middle = dot;
    clamp();
}

void ChartView::look(vec2 dot, float zoom) {
    m_zoom = math::clamp(zoom, 1.0f, kClosest);
    centre(dot);
}

// No more of the table shows than has to.
void ChartView::clamp() {
    const vec2 half = 0.5f * m_window.size / scale();
    for (int i = 0; i < 2; ++i) m_middle[i] = 2.0f * half[i] >= m_sheet[i] ? 0.5f * m_sheet[i] : math::clamp(m_middle[i], half[i], m_sheet[i] - half[i]);
}

const char* bearingText(vec2 way) {
    static constexpr const char* kNames[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const float turns = std::atan2(way.x, -way.y) / (2.0f * math::kPi); // north is -Z, east +X
    return kNames[static_cast<size_t>(static_cast<int>(std::lround(turns * 8.0f)) + 8) % 8];
}

std::string wayText(vec2 from, vec2 to) {
    const vec2 way = to - from;
    return std::to_string(std::lround(glm::length(way))) + " m " + bearingText(way);
}

} // namespace wl
