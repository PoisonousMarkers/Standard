#pragma once
// Which machines stand on the posts of a raid. The files of a ground only know the first set (SiteFile.h). To try
// the second set there, a few of them take over the posts that suit them: "--robots skua,rookery,lurcher,mantlet".
// Each kind has a model of its own to hold in graphics memory, so three or four at a time are plenty.
#include "RaidLand.h"
#include "Robots.h"
#include <string>
#include <vector>

namespace wl {

inline constexpr size_t kMostGuests = 4;

std::vector<RobotKind> guestsIn(const std::string& names); // "skua,mantlet": at most kMostGuests; what it does not know it says in the log
// The heavy ones go where a Bulwark was, those that walk or roll for a Drover or a Locker, and those that fly
// for a Lark. A Picker stays: many of its posts are in rooms and pipes that nothing else gets into. A post keeps its name, its home and its round. What no guest suits stays who it was.
bool suits(RobotKind guest, RobotKind post);
void enlist(std::vector<Post>& posts, const std::vector<RobotKind>& guests);
LandRef withGuests(LandRef land, std::vector<RobotKind> guests); // the same ground, with them on its posts

} // namespace wl
