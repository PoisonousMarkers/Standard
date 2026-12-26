#pragma once
// The same family in every scene, including one opened after the change.
#include <iterator>
#include <string>
#include <string_view>

namespace sd { class UiContext; }

namespace wl {

struct UiFamily {
    const char* name;
    const char* plain;
    const char* bold;
};

inline constexpr UiFamily kUiFamilies[] = {
    {"Barlow", "Barlow-Medium.ttf", "Barlow-SemiBold.ttf"},
    {"Inter", "Inter-Regular.ttf", "Inter-SemiBold.ttf"},
    {"Jost", "Jost-SemiBold.ttf", "Jost-SemiBold.ttf"},
    {"Routed Gothic", "RoutedGothic.ttf", "RoutedGothic.ttf"},
};
inline constexpr int kUiFamilyCount = static_cast<int>(std::size(kUiFamilies));

inline int wrapUiFont(int n) { return (n % kUiFamilyCount + kUiFamilyCount) % kUiFamilyCount; }

// The command line takes numbers starting at one. The preference keeps the name.
inline int uiFontOf(std::string_view text) {
    for (int i = 0; i < kUiFamilyCount; ++i)
        if (text == kUiFamilies[i].name || text == std::to_string(i + 1)) return i;
    return -1;
}

int uiFont();
void selectUiFont(int index, sd::UiContext* ui = nullptr);

} // namespace wl
