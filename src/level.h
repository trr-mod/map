// The level as the map knows it: read from the game, filled in as she walks, kept in a file per level.
#pragma once
#include <memory>
#include <string>

#include "map_core.h"

namespace level {

struct Pose {
    int x = 0, y = 0, z = 0;
    int yaw = 0;               // 65536 = 360 degrees, 0 = north (+z), clockwise
    double camera = 0;         // where the camera looks: radians, 0 = north, clockwise
};
struct Now {
    std::shared_ptr<const trmap::Level> level;   // null: nothing to show
    Pose pose;
    unsigned version = 0;      // another one whenever the level has changed
};

void init(const std::wstring& folder);   // where the files go
void tick(int radius);                   // the game's thread, every tick; radius: how far she sees, in world units
void save_soon();                        // at the next tick, if there is anything new. Any thread.
Now now();                               // any thread

extern int (*carried)(int object);       // how many of it she has; the tests put their own

}  // namespace level
