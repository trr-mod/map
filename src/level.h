// The level as the map knows it: read from the game, filled in as she walks, kept with every saved game.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "../sdk/trml.hpp"
#include "map_core.h"

namespace level {

struct Pose {
    int x = 0, y = 0, z = 0;
    int yaw = 0;               // 65536 = 360 degrees, 0 = north (+z), clockwise
    double camera = 0;         // where the camera looks: radians, 0 = north, clockwise
};
struct Now {
    std::shared_ptr<const trmap::Level> level;   // null: nothing to show
    std::shared_ptr<const std::vector<trmap::Pin>> pins = std::make_shared<const std::vector<trmap::Pin>>();   // the player's own
    std::shared_ptr<const std::vector<trmap::Being>> beings = std::make_shared<const std::vector<trmap::Being>>();   // whom she has in sight
    Pose pose;
    unsigned version = 0;      // another one whenever the level or the pins have changed
};

void init(const std::wstring& folder);   // where the files go
// From now on the map is saved when the game is, and loading a save brings back the map as it was then. If that cannot be (another
// mod was at the game's function first), there is one file a level, whatever is loaded.
void follow_saves(trml::Mod& mod);
void tick(int radius);                   // the game's thread, every tick; radius: how far she sees, in world units
void save_soon();                        // at the next tick, if there is anything new. Any thread.
void set_pins(std::vector<trmap::Pin> pins);   // the player has changed them: there at once, and kept with the map. Any thread.
Now now();                               // any thread

extern int (*carried)(int object);       // how many of it she has; the tests put their own
struct Point {                           // as the game's functions take it
    int32_t x = 0, y = 0, z = 0;
    int16_t room = 0;
};
extern bool (*in_sight)(Point from, Point to);   // is nothing of the level between them; the same
void set_beings(std::vector<trmap::Being> beings);   // (for the tests)

}  // namespace level
