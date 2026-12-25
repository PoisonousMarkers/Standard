#pragma once
// What something costs, in things.
#include <string>
#include <vector>

namespace wl {

struct Amount {
    std::string item;
    int count = 1;
    friend bool operator==(const Amount&, const Amount&) = default;
};
using Bill = std::vector<Amount>; // no item twice

} // namespace wl
