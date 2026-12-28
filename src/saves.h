// The maps of the saved games: a file of the mod's own for each, told by the saved game's number and by the level's clock in it.
// The game's saves themselves are never opened here, nor changed.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace saves {

struct Id {
    int number = 0;            // the game counts its saves
    int timer = 0;             // the level's clock in it, in ticks (a number can come back once its save is gone)
};

// How long a map stays once its saved game is gone. (Long: the saves are of one Steam account, the maps of all who play on this PC.)
constexpr int kKeepDays = 90;

std::wstring path(const std::wstring& folder, Id save);
// The map of the save that has just been loaded: now.timer is the clock at the first tick after that. Empty: it has none.
std::wstring find(const std::wstring& folder, Id now);
// `there`: every save the game has. A map whose save is gone is put aside, with the day in its name; after kKeepDays days it is
// deleted, and if the save is back before then, so is the map. With no save at all nothing is touched.
void tidy(const std::wstring& folder, const std::vector<Id>& there, int today);
int today();                   // days, UTC

}  // namespace saves
