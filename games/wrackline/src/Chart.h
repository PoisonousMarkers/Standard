#pragma once
// The map of a raid's ground, without a screen: the printed sheet and what lies where on it, the marks you made on
// it, and the way you hold it. ChartPage.h draws it. The sheets are in assets/ui/map, printed by tools/map/chart.py.
#include "Raid.h"
#include <array>

namespace wl {

// A printed sheet: flats.jpg is the picture, flats.levels.png how high each point of it lies and flats.json where on
// it the ground is. A sheet's own places are dots of the picture, from its upper left corner; north is up.
struct ChartSheet {
    std::string key;                       // "flats"; the files begin with it
    vec2 size{0.0f};                       // dots
    UiRect ground, world;                  // the same square in dots, and in metres of the world (x, z)
    float low = 0.0f, high = 1.0f;         // metres of the levels' 0 and 1
    float square = 100.0f;                 // metres, of the grid
    std::vector<UiRect> names;             // where the sites' names are printed, in dots

    static std::shared_ptr<const ChartSheet> load(const std::string& key, std::string* error = nullptr); // null: there is none

    vec2 toSheet(const vec3& at) const { return ground.pos + (vec2(at.x, at.z) - world.pos) / world.size * ground.size; }
    vec2 toWorld(vec2 dot) const { return world.pos + (dot - ground.pos) / ground.size * world.size; }
    bool onGround(vec2 dot) const { return ground.contains(dot); }
    float dots(float metres) const { return metres / world.size.x * ground.size.x; }
    float height(vec2 at) const;           // metres; `at`: x and z of the world
    float level(float metres) const { return math::saturate((metres - low) / (high - low)); }
    std::string squareOf(vec2 at) const;   // "D5": letters from the west, figures from the north. "" beside the ground
    std::string picture() const { return "map/" + key + ".jpg"; }
    std::string levels() const { return "map/" + key + ".levels.png"; }

private:
    u32 m_width = 0, m_height = 0;
    std::vector<u16> m_heights; // 0 to 65535
};

// --- Your own marks ---------------------------------------------------------------------------

enum class Sign { Ring, Cross, Danger, Case, Ask, Arrow, Course, Count };
inline constexpr size_t kSigns = static_cast<size_t>(Sign::Count);
const char* signFile(Sign s); // "ring": of map/mark_ring.png
const char* signText(Sign s); // "Been here"

// What you have drawn on the sheet of one ground, and where you walked in the raid you are in. It goes with you from
// raid to raid.
class ChartNotes {
public:
    struct Mark {
        Sign sign = Sign::Ring;
        vec2 at{0.0f}; // x, z of the world
        friend bool operator==(const Mark&, const Mark&) = default;
    };
    static constexpr size_t kMost = 40, kTrail = 900;
    static constexpr float kStep = 6.0f; // m between two points of the trail

    const std::vector<Mark>& marks() const { return m_marks; }
    bool add(Sign s, vec2 at);           // false: there are kMost already. A new course takes the place of the old one
    void remove(size_t i);
    int nearest(vec2 at, float within) const; // index, or -1
    std::optional<vec2> course() const;  // where you mean to go

    const std::vector<vec2>& trail() const { return m_trail; }
    bool walk(int raid, vec2 at);        // true: a point was added. Another raid begins a new trail

    Json save() const;                   // null when there is nothing
    void load(const Json& j);            // what can't be read is left out: it is never worth a lost save

private:
    std::vector<Mark> m_marks;
    std::vector<vec2> m_trail;
    int m_raid = 0;
};

// --- How you hold it --------------------------------------------------------------------------

// The part of the sheet that is seen through a window on the screen. All in pixels but `middle`, in dots.
class ChartView {
public:
    static constexpr float kClosest = 4.0f; // times the whole sheet
    void fit(vec2 sheet, UiRect window);    // every frame; keeps what is in the middle
    void whole();
    void zoomAt(vec2 pixel, float times);   // what is under the pixel stays there
    void pan(vec2 pixels);                  // the sheet follows the hand
    void centre(vec2 dot);
    void look(vec2 dot, float zoom);        // at once
    float zoom() const { return m_zoom; }
    float scale() const;                    // pixels for a dot
    vec2 toScreen(vec2 dot) const { return m_window.center() + (dot - m_middle) * scale(); }
    vec2 toSheet(vec2 pixel) const { return m_middle + (pixel - m_window.center()) / scale(); }
    UiRect sheet() const { return {toScreen(vec2(0.0f)), m_sheet * scale()}; }
    const UiRect& window() const { return m_window; }

private:
    void clamp();
    vec2 m_sheet{1.0f}, m_middle{0.0f};
    UiRect m_window{vec2(0.0f), vec2(1.0f)};
    float m_zoom = 1.0f;
    bool m_set = false;
};

// "NW", of a way on the ground; and "240 m NW".
const char* bearingText(vec2 way);
std::string wayText(vec2 from, vec2 to);

} // namespace wl
