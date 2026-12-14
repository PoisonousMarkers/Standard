#pragma once
// Script component: runs a Luau script on an entity (see scripting/ScriptEngine.h).
//
//   Entity door = world.create("Door");
//   world.add<Script>(door, "scripts/door.luau");   // path relative to the assets folder
#include <string>

namespace sd {

struct Script {
    std::string path; // .luau file, relative to the assets folder
};

} // namespace sd
