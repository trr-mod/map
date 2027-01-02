// What the mod knows of each game: addresses in its DLL (offsets from where it is loaded), object numbers, level names. The
// structures behind them are the same in the three games. For Steam build 25209630: tomb1.dll with SHA-256 979990f9...1687,
// tomb2.dll with c91e8fe7...3d1a, tomb3.dll with 067a1861...2e30; and for GOG build 60089001912254513: 5bb06d27...2d3b,
// 961b9e39...ee46, 76f41250...b964; and for the Gold Edition 1.5.3: 409a9010...a4cf, 81257977...914c, 26590be8...6d6b. The loader
// starts no mod with any other build.
// TR1's come from Tomb Raider Remastered Remastered (src/game_tr1.h; linerec, MIT), found there by reverse engineering; those
// of TR2 and TR3 were found by comparing the three DLLs, which are built from much the same code.
// GOG's game is the same code built into other files: the structures are the same, the addresses are not. Its own were found by
// comparing its DLLs with Steam's, function by function, and checked against the names in the PDB files it comes with.
// The Gold Edition is a mod that brings DLLs of its own: Steam's, with its code added behind the game's and jumps to it written
// over some instructions. Its tomb1.dll is the one of Steam's build above, so every address of TR1 holds as it is; its tomb2.dll
// and tomb3.dll are of an older build, and their addresses were found by comparing them with Steam's and with GOG's, which had to
// agree. None of the functions that the map calls or hooks is among those it changed. Its levels of Tomb Raider I are not the
// game's own either: some walls, floors and items are elsewhere, and a sector can name its ceiling before its floor (read_rooms).
#pragma once
#include <cstdint>

#include "../sdk/trml.h"

namespace tomb {

// ROOM. Its sectors: (xi, zi) is number zi + xi * ROOM_NZ, 1024 units each.
constexpr uint32_t ROOM_SIZE      = 0xA8;
constexpr int      MAX_ROOMS_SANITY = 4096;
constexpr uint32_t ROOM_SECTORS   = 0x10;         // SECTOR*
constexpr uint32_t ROOM_X         = 0x28;         // int32: the world position of the grid's corner
constexpr uint32_t ROOM_Z         = 0x30;         // int32
constexpr uint32_t ROOM_NZ        = 0x3C;         // int16
constexpr uint32_t ROOM_NX        = 0x3E;         // int16
constexpr uint32_t ROOM_ITEM_LIST = 0x60;         // int16: the first item in the room, -1 none
constexpr uint32_t ROOM_FLIPPED   = 0x64;         // int16: its flip-map twin (the unused half), -1 none
constexpr uint32_t ROOM_FLAGS     = 0x66;         // uint16, bit 0 = water; III: bit 7 = a swamp, where she wades however deep it is
// SECTOR. Heights in clicks of 256 units; floor -127 = a wall. A shut door makes its sectors walls until it opens.
constexpr uint32_t SECTOR_STRIDE   = 0x0C;
constexpr uint32_t SECTOR_FD_INDEX = 0x00;        // uint16 into the floor data, 0 = none
constexpr uint32_t SECTOR_BOX      = 0x04;        // uint16: its box (BOX), NO_BOX none
constexpr uint32_t SECTOR_PIT      = 0x08;        // uint8: the room below, 255 none
constexpr uint32_t SECTOR_FLOOR    = 0x09;        // int8
constexpr uint32_t SECTOR_SKY      = 0x0A;        // uint8: the room above
constexpr uint32_t SECTOR_CEILING  = 0x0B;        // int8
// BOX: the floor in rectangles, with those next to each: how the game finds the way for whoever moves, and for its currents.
constexpr uint32_t BOX_STRIDE      = 0x14;        // int32 z0, z1, x0, x1 (I: world units; II: blocks, z1 and x1 being the first past it)
constexpr uint32_t BOX_OVERLAP     = 0x12;        // int16, its low 14 bits: where in the overlaps the boxes next to it begin
constexpr int      NO_BOX          = 0x7FF;
// FIXED_CAMERA. A current pushes her to one of these.
constexpr uint32_t CAMERA_STRIDE   = 0x10;        // int32 x, y, z
constexpr uint32_t CAMERA_BOX      = 0x0E;        // int16: the box it is in
// ITEM
constexpr uint32_t ITEM_STRIDE    = 0xE50;
constexpr uint32_t ITEM_OBJECT    = 0x10;         // int16
constexpr uint32_t ITEM_STATE     = 0x12;         // int16: its animation state
constexpr uint32_t ITEM_ROOM      = 0x1C;         // int16
constexpr uint32_t ITEM_NEXT_ITEM = 0x1E;         // int16: the next one in the room
constexpr uint32_t ITEM_HITPOINTS = 0x26;         // int16: under 1 = dead
constexpr uint32_t ITEM_CREATURE  = 0x50;         // CREATURE* of one that has been set off
constexpr uint32_t ITEM_TIMER     = 0x2A;         // int16: ticks left of what a trigger has switched on for a while; 0 = for good, -1 = over
constexpr uint32_t ITEM_BITS      = 0x2C;         // uint16: what its triggers have done
constexpr uint16_t ITEM_BITS_ALL  = 0x3E00;       // all five of these: switched on (some traps need more than one trigger)...
constexpr uint16_t ITEM_BITS_REVERSED = 0x4000;   // ...or, with this one, off: it was on as the level began
constexpr uint16_t ITEM_BITS_ONCE = 0x0100;       // no trigger can change it any more
constexpr uint32_t ITEM_POS_X     = 0x58;         // int32; y grows downward
constexpr uint32_t ITEM_POS_Y     = 0x5C;
constexpr uint32_t ITEM_POS_Z     = 0x60;
constexpr uint32_t ITEM_ROT_Y     = 0x66;         // int16: 65536 = 360 degrees, 0 = +z, 0x4000 = +x
constexpr uint32_t ITEM_FLAGS     = 0x1E4;        // uint16
constexpr uint16_t ITEM_STATUS_MASK = 0x06;       // 0 not active yet, 2 active, 4 done, 6 invisible
constexpr uint16_t ITEM_STATUS_ACTIVE = 0x02;
constexpr uint16_t ITEM_STATUS_DONE = 0x04;
constexpr uint32_t CREATURE_FLAGS = 0x10;         // uint8, III
constexpr uint8_t  CREATURE_HURT  = 0x10;         // Lara has hurt it
// OBJECT_INFO, ANIM: an item starts in the state of its object's first animation.
constexpr uint32_t OBJECT_STRIDE     = 0x900;
constexpr uint32_t OBJECT_FLAGS      = 0x56;      // uint16, bit 1: it is alive
constexpr uint32_t OBJECT_ANIM_INDEX = 0x48;      // int16
constexpr uint32_t ANIM_STRIDE       = 0x28;
constexpr uint32_t ANIM_STATE        = 0x0A;      // int16
constexpr int16_t  DOOR_STATE_OPEN   = 1;
// The saved games. They are only ever read.
constexpr uint8_t  SAVE_GAME_BYTES[5] = {0x48, 0x89, 0x5C, 0x24, 0x10};   // how save_game begins, in each
constexpr uint32_t SAVE_USED      = 0x00;         // int32: 0 = an empty slot
constexpr uint32_t SAVE_NUMBER    = 0x08;         // int32: the game counts its saves
constexpr int      SAVE_SLOTS     = 32;
constexpr uint32_t HOST_READ_SLOT = 0xE0;         // const uint8_t* (int slot): one of this game's, laid out like save_data

// What the map marks.
enum MarkKind : uint8_t { kMarkKeyhole = 1, kMarkPuzzle = 2, kMarkLever = 3, kMarkDoor = 4, kMarkHatch = 5, kMarkItem = 6, kMarkVehicle = 7,
                          kMarkFloor = 8,         // a floor of another colour (Room::secret, danger): no marker on the map, only a line of its key
                          kMarkBlock = 9,         // she pushes and pulls it. The floor it stands on is a block higher, a wall if that is the ceiling
                          kMarkEnemy = 10, kMarkAlly = 11 };   // lines of the key too: on the map they are no markers, as they move (trmap::Being)
// What lies about to be picked up (kMarkItem), by what it is for. Not the crystals that save the game.
enum ItemSort : uint8_t { kItemKey = 0, kItemPiece = 1, kItemMedipack = 2, kItemWeapon = 3, kItemAmmo = 4, kItemFlares = 5, kItemSecret = 6 };
struct Marked {
    int16_t first, count;          // the objects first, first + 1...
    uint8_t kind;
    uint8_t sub;                   // keyholes, puzzle slots: which key or piece fits the first (0..3), the next one the
};                                 // next; levers: 1 = under water; items: an ItemSort

// Traps that stay where they are: not what rolls or comes after her, nor the spikes, which Game::spikes says.
enum TrapSort : uint8_t { kTrapFixed = 0, kTrapOnce = 1,      // (this one is spent when it is done: what falls on her)
                          kTrapLane = 2,                      // back and forth, from wall to wall, the way it faces
                          kTrapFan = 3,                       // a trigger that works only once switches it off for good
                          kTrapAlways = 4 };                  // (no trigger switches it off)
struct Trap {
    int16_t first, count;
    uint8_t sort;
    int8_t not_in = 0;             // a level where the object is something else, 0 = none
};

// Of those that are alive, the ones that are not after her.
enum FriendSort : uint8_t { kFriend = 0,                      // whatever she does
                            kFriendOfAll = 1,                 // until she hurts one of them: Game::angry
                            kFriendUntilHurt = 2,             // each for itself
                            kFriendGuard = 3,                 // the same, but in one level and in New Game+ an enemy like the others
                            kNobody = 4 };                    // it is alive for the game only: a target to shoot at
struct Friend {
    int16_t first, count;
    uint8_t sort;
};
constexpr int GUARDS_FIGHT_IN = 19, NO_PLUS_FROM = 20;        // III: that level; those from which on New Game+ does not count

struct Game {
    uint32_t bit;                  // TRML_GAME_TR1...
    uint32_t lara_item;            // ITEM*, null between levels
    uint32_t level_number;         // int32: 0 = Lara's Home
    uint32_t level_timer;          // int32: ticks played in it; 0 in the first one, a save brings its own
    uint32_t room_count;           // int16
    uint32_t rooms;                // ROOM*
    uint32_t floor_data;           // uint16*
    uint32_t flip_status;          // int32
    uint32_t items;                // ITEM*
    uint32_t anims;                // ANIM*
    uint32_t objects;              // OBJECT_INFO[object_count]
    uint32_t camera_pos;           // int32 x, y, z
    uint32_t camera_target;        // int32 x, y, z: what it looks at
    uint32_t inv_request;          // int (int object): how many of it she carries
    uint32_t get_floor;            // SECTOR* (int x, int y, int z, int16* room): only the tests compare themselves with
    uint32_t get_height;           // int (SECTOR*, int x, int y, int z): these two
    uint32_t save_game;            // int (int slot): 1 = saved. Every save goes through it
    uint32_t save_data;            // what it saves, SAVE_...; loading a save puts it all back here, level_timer too
    uint32_t host;                 // the exe's table of functions, HOST_...
    uint32_t vehicle;              // int16: the item she rides, -1 none; 0 = the game has no vehicles
    uint32_t secrets;              // uint16: a bit for each secret she has found, set by the floor she steps on (a trigger with
                                   // action 10); 0 = the game's secrets are things to pick up (its files have such floors, that do nothing)
    uint32_t cameras;              // FIXED_CAMERA*
    uint32_t boxes;                // BOX*; 0 = its currents push her straight to their camera. In the others she goes by the boxes,
    uint32_t overlaps;             // uint16*: box numbers, the last one of a box with bit 15
    uint32_t fly_zones;            // int16*[2], by the flip map: a number for each box, the same for those a swimmer can go between
    uint32_t box_count;            // int32
    uint32_t sight;                // int (Point* from, Point* to; int32 x, y, z, int16 room): 1 = nothing of the level is between; `to` is changed
    uint32_t angry;                // int32, II: 1 = the monks are after her; 0 = the game has none
    uint32_t plus;                 // uint8, III: New Game+
    uint32_t calculate_target;     // int (int32 to[3], ITEM*, LOT*): where the game works out her way; only for the tests as well
    int swim_depth;                // water up to here she wades through, deeper she swims; 0 = in any water
    bool triangles;                // a floor or ceiling can be two triangles, and GetFloor goes by its lowest or highest corner
    int object_count;
    int16_t key1, puzzle1;         // what she carries: four of each
    int16_t puzzle_hole1, puzzle_done1;   // the four slots, and what they become once filled
    int16_t spikes;                // they kill her if she falls on them, or runs into them
    int16_t slab, slabs;           // floors that fall when she steps on them, until then she cannot look through them: the first, how many
    int16_t bridge;                // floors that hang over another or over a hole: a flat one, then one that falls by a click, by two
    int16_t drawbridge;            // open it is a flat one, over the two blocks behind it; 0 = the game has none
    int16_t gong;                  // a keyhole of sorts: nothing in it says that it has been struck; 0 = the game has none
    Marked marked[24];
    Trap traps[24];
    Friend friends[6];
    const char* level_names[28];   // in the game's TEXT\<language>\STRINGS.TXT, by level number
};

inline constexpr Game TR1 = {
    TRML_GAME_TR1, 0x33EA90, 0x105AB8, 0x4F4BD0, 0x420C30, 0x420D68, 0x420A60, 0x420D64, 0x420D78, 0x420D80, 0x420DA0,
    0x420C40, 0x420C50, 0x1FED0, 0x9A20, 0x9E30, 0x1AAC0, 0x4F45C0, 0x420D70, 0, 0x4F4BE4, 0x420CA8, 0x420D40, 0x420D48, 0x420D50, 0x420D60, 0x59760, 0, 0, 0x2D50, 0, false, 191, 129, 110, 118, 122, 37, 35, 1, 68, 0, 0,
    {{137, 4, kMarkKeyhole, 0}, {118, 4, kMarkPuzzle, 0}, {122, 4, kMarkPuzzle, 0},
     {55, 1, kMarkLever, 0}, {56, 1, kMarkLever, 1}, {57, 8, kMarkDoor, 0}, {65, 2, kMarkHatch, 0},
     {129, 4, kMarkItem, kItemKey}, {110, 4, kMarkItem, kItemPiece}, {126, 1, kMarkItem, kItemPiece}, {141, 3, kMarkItem, kItemPiece},   // (126 the lead bar, 143 the Scion)
     {93, 2, kMarkItem, kItemMedipack}, {84, 4, kMarkItem, kItemWeapon}, {89, 3, kMarkItem, kItemAmmo}, {48, 4, kMarkBlock, 0}},
    // swinging blade; darts; slamming doors; sword of Damocles; hammer of Thor; lightning; falling ceiling; lava; flames
    {{36, 1, kTrapFixed}, {40, 1, kTrapFixed}, {42, 1, kTrapFixed}, {43, 1, kTrapOnce}, {44, 1, kTrapFixed}, {46, 1, kTrapFixed}, {53, 1, kTrapOnce},
     {177, 1, kTrapFixed}, {179, 1, kTrapFixed}},
    {},
    {"LVL_GYM", "LVL_LEVEL1", "LVL_LEVEL2", "LVL_LEVEL3A", "LVL_LEVEL3B", "LVL_LEVEL4", "LVL_LEVEL5", "LVL_LEVEL6",
     "LVL_LEVEL7A", "LVL_LEVEL7B", "LVL_LEVEL8A", "LVL_LEVEL8B", "LVL_LEVEL8C", "LVL_LEVEL10A", "LVL_LEVEL10B",
     "LVL_LEVEL10C", "LVL_EGYPT", "LVL_CAT", "LVL_END", "LVL_END2"}};

inline constexpr Game TR2 = {
    TRML_GAME_TR2, 0x37CBB0, 0x15F208, 0x532D2C, 0x434D30, 0x45EEE0, 0x434B58, 0x434E1C, 0x532700, 0x45EEE8, 0x45EF00,
    0x434E20, 0x434E30, 0x3AF80, 0xD920, 0xDD30, 0x26720, 0x532720, 0x434EB0, 0x37CA28, 0, 0x434E88, 0x434DE0, 0x434DF0, 0x434E00, 0x434E18, 0x8ABB0, 0x15F204, 0, 0x47E0, 730, false, 265, 193, 174, 182, 186, 59, 55, 3, 117, 63, 226,
    {{201, 4, kMarkKeyhole, 0}, {226, 1, kMarkKeyhole, 1}, {227, 1, kMarkKeyhole, 1},   // (the gong and the detonator: the second key)
     {182, 4, kMarkPuzzle, 0}, {186, 4, kMarkPuzzle, 0},
     {92, 2, kMarkLever, 0}, {103, 2, kMarkLever, 0}, {105, 1, kMarkLever, 1}, {106, 8, kMarkDoor, 0}, {114, 2, kMarkHatch, 0},
     {193, 4, kMarkItem, kItemKey}, {174, 4, kMarkItem, kItemPiece}, {205, 2, kMarkItem, kItemPiece}, {149, 2, kMarkItem, kItemMedipack},
     {135, 7, kMarkItem, kItemWeapon}, {143, 6, kMarkItem, kItemAmmo}, {151, 1, kMarkItem, kItemFlares}, {190, 3, kMarkItem, kItemSecret},   // (190: the dragons)
     {67, 4, kMarkBlock, 0}, {13, 2, kMarkVehicle, 0}},   // snowmobile, motorboat. (An enemy's snowmobile is a 51, and a 13 once he is dead.)
    // sandbag; darts; slamming doors; propeller, saw, hook; falling ceiling; rolling spindle; blades in a wall, in a statue; icicles;
    // springboard; spikes that come down; fans; swinging box; mine
    {{58, 1, kTrapAlways}, {62, 1, kTrapFixed}, {64, 1, kTrapFixed}, {76, 3, kTrapFan}, {79, 1, kTrapOnce}, {80, 1, kTrapLane}, {81, 2, kTrapFixed},
     {84, 1, kTrapOnce}, {86, 1, kTrapAlways}, {87, 1, kTrapFixed}, {94, 2, kTrapFan}, {96, 1, kTrapAlways}, {222, 1, kTrapOnce}},
    {{53, 2, kFriendOfAll}, {260, 1, kFriend}},   // the monks; Winston
    {"LVL_ASSAULT", "LVL_WALL", "LVL_BOAT", "LVL_VENICE", "LVL_OPERA", "LVL_RIG", "LVL_PLATFORM", "LVL_UNWATER", "LVL_KEEL",
     "LVL_LIVING", "LVL_DECK", "LVL_SKIDOO", "LVL_MONASTRY", "LVL_CATACOMB", "LVL_ICECAVE", "LVL_EMPRTOMB", "LVL_FLOATING",
     "LVL_XIAN", "LVL_HOUSE", "LVL_LEVEL1", "LVL_LEVEL2", "LVL_LEVEL3", "LVL_LEVEL4", "LVL_LEVEL5"}};

inline constexpr Game TR3 = {
    TRML_GAME_TR3, 0x3D6AD0, 0x1B882C, 0x594E28, 0x495E30, 0x496D00, 0x495C58, 0x495EB8, 0x4C0D28, 0x4C0D30, 0x4C0D40,
    0x496C80, 0x496C90, 0x4FD40, 0x229D0, 0x22EB0, 0x3E540, 0x594580, 0x496C58, 0x3D6948, 0x594E3C, 0x496CE8, 0, 0, 0, 0, 0xD4BE0, 0, 0x594E54, 0, 730, true, 376, 224, 205, 213, 217, 87, 83, 3, 142, 0, 0,
    {{232, 4, kMarkKeyhole, 0}, {295, 1, kMarkKeyhole, 1},    // (the detonator in Nevada: the second key)
     {213, 4, kMarkPuzzle, 0}, {217, 4, kMarkPuzzle, 0},
     {117, 2, kMarkLever, 0}, {128, 2, kMarkLever, 0}, {130, 1, kMarkLever, 1}, {131, 8, kMarkDoor, 0}, {139, 2, kMarkHatch, 0},
     {224, 4, kMarkItem, kItemKey}, {205, 4, kMarkItem, kItemPiece}, {236, 2, kMarkItem, kItemPiece}, {240, 4, kMarkItem, kItemPiece},   // (240: the artefacts)
     {176, 2, kMarkItem, kItemMedipack}, {160, 8, kMarkItem, kItemWeapon}, {169, 7, kMarkItem, kItemAmmo}, {178, 1, kMarkItem, kItemFlares},
     {97, 4, kMarkBlock, 0}, {14, 4, kMarkVehicle, 0}, {19, 1, kMarkVehicle, 0}},   // kayak, boat, quad bike, mine cart; the UPV. (18 is a gun that stays where it is.)
    // lasers; swinging blade; darts; slamming doors; hook; falling ceiling; rolling spindle; blades in a wall; icicles;
    // spikes that come down; propeller (in the meteorite's cavern it is the meteorite), fan, stamper; electric field
    {{67, 2, kTrapFixed}, {86, 1, kTrapFixed}, {91, 1, kTrapAlways}, {94, 1, kTrapFixed}, {106, 1, kTrapAlways}, {107, 1, kTrapOnce}, {108, 1, kTrapLane},
     {111, 1, kTrapFixed}, {113, 1, kTrapOnce}, {116, 1, kTrapFixed}, {119, 1, kTrapFan, 19}, {120, 1, kTrapFan}, {121, 1, kTrapFixed}, {292, 1, kTrapFixed}},
    // the soldiers of the crash site, the prisoners; the guards with a flamethrower; Winston, also in his uniform; the targets in the garden
    {{37, 1, kFriendUntilHurt}, {62, 1, kFriendUntilHurt}, {50, 1, kFriendGuard}, {360, 2, kFriend}, {30, 1, kNobody}},
    {"LVL_HOUSE", "LVL_JUNGLE", "LVL_TEMPLE", "LVL_QUADCHAS", "LVL_TONYBOSS", "LVL_SHORE", "LVL_CRASH", "LVL_RAPIDS",
     "LVL_TRIBOSS", "LVL_ROOFS", "LVL_SEWER", "LVL_TOWER", "LVL_OFFICE", "LVL_NEVADA", "LVL_COMPOUND", "LVL_AREA51",
     "LVL_ANTARC", "LVL_MINES", "LVL_CITY", "LVL_CHAMBER", "LVL_STPAUL", "LVL_SCOTLAND", "LVL_WILLSDEN", "LVL_CHUNNEL",
     "LVL_UNDERSEA", "LVL_ZOO", "LVL_SLINC"}};

// GOG's: all but the addresses is as in Steam's.
inline constexpr Game TR1_GOG = [] {
    Game g = TR1;
    g.lara_item = 0x33DB50; g.level_number = 0x104AB8; g.level_timer = 0x4F3C90; g.room_count = 0x41FCF0; g.rooms = 0x41FE28; g.floor_data = 0x41FB20;
    g.flip_status = 0x41FE24; g.items = 0x41FE38; g.anims = 0x41FE40; g.objects = 0x41FE60; g.camera_pos = 0x41FD00; g.camera_target = 0x41FD10;
    g.inv_request = 0x1FD90; g.get_floor = 0x99F0; g.get_height = 0x9E00; g.save_game = 0x1AA60; g.save_data = 0x4F3680; g.host = 0x41FE30;
    g.secrets = 0x4F3CA4; g.cameras = 0x41FD68; g.boxes = 0x41FE00; g.overlaps = 0x41FE08; g.fly_zones = 0x41FE10; g.box_count = 0x41FE20;
    g.sight = 0x597F0; g.calculate_target = 0x2D60;
    return g;
}();
inline constexpr Game TR2_GOG = [] {
    Game g = TR2;
    g.lara_item = 0x37BC70; g.level_number = 0x15E2C8; g.level_timer = 0x531DEC; g.room_count = 0x433DF0; g.rooms = 0x45DFA0; g.floor_data = 0x433C18;
    g.flip_status = 0x433EDC; g.items = 0x5317C0; g.anims = 0x45DFA8; g.objects = 0x45DFC0; g.camera_pos = 0x433EE0; g.camera_target = 0x433EF0;
    g.inv_request = 0x3AFA0; g.get_floor = 0xD8F0; g.get_height = 0xDD00; g.save_game = 0x26650; g.save_data = 0x5317E0; g.host = 0x433F70;
    g.vehicle = 0x37BAE8; g.cameras = 0x433F48; g.boxes = 0x433EA0; g.overlaps = 0x433EB0; g.fly_zones = 0x433EC0; g.box_count = 0x433ED8;
    g.sight = 0x8B0F0; g.angry = 0x15E2C4; g.calculate_target = 0x47E0;
    return g;
}();
inline constexpr Game TR3_GOG = [] {
    Game g = TR3;
    g.lara_item = 0x3D3B90; g.level_number = 0x1B58EC; g.level_timer = 0x591EE8; g.room_count = 0x492EF0; g.rooms = 0x493DC0; g.floor_data = 0x492D18;
    g.flip_status = 0x492F78; g.items = 0x4BDDE8; g.anims = 0x4BDDF0; g.objects = 0x4BDE00; g.camera_pos = 0x493D40; g.camera_target = 0x493D50;
    g.inv_request = 0x4FA60; g.get_floor = 0x228A0; g.get_height = 0x22D80; g.save_game = 0x3E3B0; g.save_data = 0x591640; g.host = 0x493D18;
    g.vehicle = 0x3D3A08; g.secrets = 0x591EFC; g.cameras = 0x493DA8; g.sight = 0xD3070; g.plus = 0x591F14;
    return g;
}();

// The Gold Edition's: its Tomb Raider I is at Steam's addresses (TR1), the other two at their own.
inline constexpr Game TR2_GOLD = [] {
    Game g = TR2;
    g.lara_item = 0x37AE30; g.level_number = 0x15E228; g.level_timer = 0x530FAC; g.room_count = 0x432FB0; g.rooms = 0x45D160; g.floor_data = 0x432DD8;
    g.flip_status = 0x43309C; g.items = 0x530980; g.anims = 0x45D168; g.objects = 0x45D180; g.camera_pos = 0x4330A0; g.camera_target = 0x4330B0;
    g.inv_request = 0x3B460; g.get_floor = 0xDE80; g.get_height = 0xE290; g.save_game = 0x26BF0; g.save_data = 0x5309A0; g.host = 0x433130;
    g.vehicle = 0x37ACA8; g.cameras = 0x433108; g.boxes = 0x433060; g.overlaps = 0x433070; g.fly_zones = 0x433080; g.box_count = 0x433098;
    g.sight = 0x8AD60; g.angry = 0x15E224; g.calculate_target = 0x4EB0;
    return g;
}();
inline constexpr Game TR3_GOLD = [] {
    Game g = TR3;
    g.lara_item = 0x3D4D30; g.level_number = 0x1B782C; g.level_timer = 0x593088; g.room_count = 0x494090; g.rooms = 0x494F60; g.floor_data = 0x493EB8;
    g.flip_status = 0x494118; g.items = 0x4BEF88; g.anims = 0x4BEF90; g.objects = 0x4BEFA0; g.camera_pos = 0x494EE0; g.camera_target = 0x494EF0;
    g.inv_request = 0x4FC00; g.get_floor = 0x22910; g.get_height = 0x22DF0; g.save_game = 0x3E400; g.save_data = 0x5927E0; g.host = 0x494EB8;
    g.vehicle = 0x3D4BA8; g.secrets = 0x59309C; g.cameras = 0x494F48; g.sight = 0xD3F10; g.plus = 0x5930B4;
    return g;
}();

inline const Game* now = &TR1;     // the one that runs: set once, as the mod starts
// trml::game() and trml::build() say which one that is.
constexpr const Game& game(uint32_t bit, uint32_t build) {
    const int n = bit == TRML_GAME_TR3 ? 2 : bit == TRML_GAME_TR2 ? 1 : 0;
    const Game* const steam[3] = {&TR1, &TR2, &TR3}, *const gog[3] = {&TR1_GOG, &TR2_GOG, &TR3_GOG}, *const gold[3] = {&TR1, &TR2_GOLD, &TR3_GOLD};
    return *(build == TRML_BUILD_GOLD ? gold : build == TRML_BUILD_GOG ? gog : steam)[n];
}

}  // namespace tomb
