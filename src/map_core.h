// The explored-area map's data, sight rays, file format and drawing (level.cpp runs it in the game; tests/map_test.cpp
// runs it on hand-made rooms). Nothing here touches the game.
// From Tomb Raider Remastered Remastered (src/map_core.h; linerec, MIT).
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "games.h"

namespace trmap {

constexpr int kSector = 1024;      // world units a sector (a "block")
constexpr int kClick = 256;        // floor / ceiling heights come in clicks
constexpr int8_t kWall = -127;     // a sector's floor value for a solid wall
constexpr uint8_t kNoRoom = 255;
constexpr uint8_t kNoSecret = 255;
// Floors that kill her: as she touches them (lava, but also the rapids of Madubu Gorge), or if she falls on their spikes.
enum Danger : uint8_t { kNoDanger = 0, kDeadly = 1, kSpikes = 2 };
// What a place is for her: a floor to walk on (also a shut trapdoor, or a floor that has not fallen yet), a hole, a floor with no room to
// stand (III: to crawl) on, water she wades through or swims in.
enum Ground : uint8_t { kFloor = 0, kHole = 1, kTight = 2, kWade = 3, kSwim = 4 };
// Of the floors, in the map's key only, after the dangers.
enum FloorKey : uint8_t { kKeySlide = 3, kKeyWade = 4, kKeySwim = 5, kKeyFlow = 6, kKeyTrap = 7, kKeyClimb = 8, kKeyBars = 9 };
// Tomb Raider II and III: the walls beside a floor that she can climb like a ladder; III: bars on the ceiling over it, to swing along.
enum Climb : uint8_t { kClimbNorth = 1, kClimbEast = 2, kClimbSouth = 4, kClimbWest = 8, kClimbWalls = 15, kClimbBars = 16 };

// Tomb Raider III: what a floor or a ceiling is like on either side of a diagonal of its sector (the same on both when it is in
// one piece), when it is not flat.
struct Side {
    int16_t lip = 0;                      // world y of its lowest corner (floor), its highest (ceiling)
    int16_t y = 0;                        // floor: at its highest corner, where the slope adds nothing
    int8_t tilt_x = 0, tilt_z = 0;        // floor
    bool solid = false;                   // no way through it to the room below / above
};
enum Cut : uint8_t { kWhole = 0, kCutSum = 1, kCutEven = 2 };   // the diagonal x + z = 1024, or x = z; side 0 is the smaller x
struct Shape {
    Cut floor_cut = kWhole, ceil_cut = kWhole;
    Side floor[2], ceil[2];
    static int side(Cut c, int fx, int fz) { return c == kCutSum ? fx > 1024 - fz : c == kCutEven ? fx > fz : 0; }
    const Side& floor_at(int fx, int fz) const { return floor[side(floor_cut, fx & 1023, fz & 1023)]; }
    const Side& ceil_at(int fx, int fz) const { return ceil[side(ceil_cut, fx & 1023, fz & 1023)]; }
};

struct Room {
    int x = 0, z = 0;                     // world position of the grid's corner
    int nx = 0, nz = 0;                   // sectors along x / z; sector (xi, zi) is index zi + xi * nz
    bool water = false, swamp = false;
    bool twin = false;                    // the unused half of a flip-map pair: nothing leads there, it is not drawn
    std::vector<int8_t> floor, ceil;      // clicks; floor kWall = a wall
    std::vector<int8_t> tilt_x, tilt_z;   // floor slope (the game's tilt bytes), 0 = flat
    std::vector<uint8_t> pit, sky;        // room below / above through the sector, kNoRoom = none
    std::vector<int16_t> door;            // room seen through a wall sector (an opening in the wall), -1 = none
    std::vector<uint8_t> seen;            // 1 = explored
    std::vector<uint8_t> secret;          // the secret that stepping there gives (0..15), kNoSecret = none
    std::vector<uint8_t> danger;          // Danger
    std::vector<int32_t> flow;            // where a current pushes her: 65536 = 360 degrees, 0 = +z, 0x4000 = +x; -1 = none there
    std::vector<uint8_t> trap;            // 1 = a trap that stays there (tomb::Trap; not the spikes, that are a Danger)
    std::vector<uint8_t> climb;           // Climb, as the level says it: of the lowest floor, for all the height over it (climb_at)
    std::vector<int32_t> shape;           // number in `shapes`, -1 = none (always, but in Tomb Raider III)
    std::vector<Shape> shapes;
    const Shape* shape_of(int idx) const { return shape[idx] < 0 ? nullptr : &shapes[shape[idx]]; }
    int sectors() const { return nx * nz; }
};

// Markers: the things she works with to get on (keyholes, puzzle slots, levers), the doors they open, vehicles and what lies about,
// shown once she has seen where they are, with how they stand now.
using tomb::MarkKind, tomb::kMarkKeyhole, tomb::kMarkPuzzle, tomb::kMarkLever, tomb::kMarkDoor, tomb::kMarkHatch, tomb::kMarkItem, tomb::kMarkVehicle, tomb::kMarkFloor,
      tomb::kMarkBlock, tomb::kMarkEnemy, tomb::kMarkAlly;
using tomb::kItemKey, tomb::kItemPiece, tomb::kItemMedipack, tomb::kItemWeapon, tomb::kItemAmmo, tomb::kItemFlares, tomb::kItemSecret;
// What opens a door or a hatch, from the level's triggers: the strongest of those that work on it. kLockNone: nothing
// does (scenery, or open from the start); kLockWalk: walking up to it (or past a spot); kLockOther: something else
// (a pushed block, a pickup, an enemy killed...).
enum MarkLock : uint8_t { kLockNone = 0, kLockWalk = 1, kLockOther = 2, kLockLever = 3, kLockPuzzle = 4, kLockKey = 5 };

struct Mark {
    int item = -1;
    int16_t object = -1;        // as read with the level (a puzzle hole becomes another object once it is filled)
    uint8_t kind = 0;
    uint8_t sub = 0;            // keyholes / puzzle slots: which key / puzzle item (0..3); levers: 1 = under water; items: an ItemSort
    int x = 0, y = 0, z = 0;    // world; y grows downward
    int room = -1;
    int yaw = 0;                // 65536 = 360 degrees, 0 = facing +z
    uint8_t lock = kLockNone;   // doors and hatches; kMarkFloor: a Danger, 0 = it gives a secret
    int16_t start_state = -1;   // levers: the state they start the level in (their object's first animation)
    // Kept up to date by the game thread:
    bool found = false;         // she has seen where it is (kept in the map file)
    bool used = false;          // levers: she has moved it at least once (kept in the file); blocks: it is moving
    bool done = false;          // keyhole / slot filled, door / hatch open, lever away from where it started
    bool have = false;          // keyholes / puzzle slots: she carries what fits
    bool hidden = false;        // not shown (gone from the level; a vehicle: she rides it)
    uint32_t found_ms = 0;      // the clock (ms) when she found it while playing, for the ping; 0 = before
};

// The marker kind of an object of the game that runs (0 = not one), and for keyholes / puzzle slots which key / puzzle (0..3).
int mark_kind(int object, int* sub);
// It comes, goes or moves: read_items reads it, again and again.
bool loose(const Mark& m);
// Shown on the map: found, not hidden, and (doors, hatches) something opens it.
bool mark_shown(const Mark& m);
// Wants her attention: a keyhole / slot she carries the key / piece for, a lever she has not moved yet.
bool mark_urgent(const Mark& m);
// A door or hatch she cannot just walk through: shut, and a key, a puzzle piece, a lever or something else opens it.
bool mark_locked(const Mark& m);

// A bridge, on one sector: where she stands on it, or where she sees it through the hole over it.
struct Deck {
    int room = -1, idx = 0;
    int y = 0;                            // world y of its highest edge
    uint8_t fall = 0;                     // clicks down from there to the other edge
    uint8_t side = 0;                     // the lower edge: 0 west, 1 north, 2 east, 3 south
    int y_at(int fx, int fz) const;
    bool operator==(const Deck&) const = default;
};

// Somebody alive that she has in sight. They come and go and move all the time, so they are no markers of the level.
struct Being {
    int x = 0, y = 0, z = 0;              // world
    int yaw = 0;                          // 65536 = 360 degrees, 0 = facing +z
    bool ally = false;                    // not after her
    bool operator==(const Being&) const = default;
};
enum BeingSort : uint8_t { kNoBeing = 0, kEnemy = 1, kAlly = 2 };
// What an item is to her now: `object` its OBJECT_INFO; angry, plus: what is at Game::angry, Game::plus. Only who is alive and has been set off: before
// that some are statues, or lie in wait.
BeingSort being_sort(const uint8_t* item, const uint8_t* object, int level, bool angry, bool plus);

// The player's own pins, put on the big map by hand: a place to come back to, one to be careful at, one that is done with, one where there is nothing.
enum PinKind : uint8_t { kPinAgain = 0, kPinCareful = 1, kPinDone = 2, kPinNothing = 3, kPinKinds = 4 };
struct Pin {
    int x = 0, y = 0, z = 0;              // world: its tip, y the height of the floor under it
    uint8_t kind = kPinAgain;
    bool operator==(const Pin&) const = default;
};
constexpr size_t kMostPins = 100;         // on a level

struct Level {
    int number = -1;
    uint32_t hash = 0;
    std::vector<Room> rooms;
    std::vector<Mark> marks;
    struct Slab {
        int x, y, z;
        bool operator==(const Slab&) const = default;
    };
    std::vector<Slab> slabs;              // floors that fall when she steps on them, those still there
    std::vector<uint32_t> traps;          // the sectors with a Room::trap, room * 65536 + index, in order
    std::vector<Deck> decks;              // by room and index
    std::vector<uint8_t> named;           // by item: Named, 0 = no trigger names it. Then a bridge is only to be looked at
    uint32_t secrets_found = 0;           // a bit for each: hers already
};

// What the triggers that name an item do with it.
enum Named : uint8_t { kNamed = 1, kNamedPassing = 2,     // switch it off as she walks by (and most often on again as she comes back)
                       kNamedOff = 4 };                   // a lever, or something that happens only once, switches it off

// What of all that the map shows.
struct Show {
    bool marks = false, items = false, secrets = false, vehicles = false, dangers = false;
    bool letters = true;                  // what is written on the floors: the S, the T, the arrows
    bool blocks = false, climbs = false;
    bool any() const { return marks || items || secrets || vehicles || dangers || blocks; }   // (of the markers)
    bool of(const Mark& m) const {
        return m.kind == kMarkVehicle ? vehicles : m.kind == kMarkBlock ? blocks : m.kind != kMarkItem ? marks : m.sub == kItemSecret ? secrets : items;
    }
};

// Reads the game's rooms (`count` ROOM structs at `rooms`, floor data `fd`; layout in games.h) into `out`. The seen
// bits already in `out` (and what read_floors has read) are kept for every room whose grid is the same size (a rebuild after a flip map), the rest
// start unexplored. False when the data makes no sense; `out` is then unchanged.
bool read_rooms(const uint8_t* rooms, int count, const uint16_t* fd, Level* out);
// What the game's currents go by (games.h). No cameras: no currents; no boxes: straight to the camera.
struct Currents {
    const uint8_t* cameras = nullptr;
    const uint8_t* boxes = nullptr;
    const uint16_t* overlaps = nullptr;
    const int16_t* zones = nullptr;
    int box_count = 0;
};
// Where a swimmer at (x, z), in box `box`, is pushed to at first on her way to camera `camera`, as the game works it out: from box to box.
// False when there is no way.
bool current_target(const Currents& c, int x, int z, int box, int camera, int* to_x, int* to_z);
// Reads which floors give a secret and which kill, the currents and what can be climbed, from the floor data and the spikes among the items:
// once a level, and again when a flip map swaps its rooms.
void read_floors(const uint8_t* rooms, int count, const uint16_t* fd, const uint8_t* items, const Currents& currents, Level* out);
// The secrets with a floor on the map, a bit for each, also those she has found; the dangers on it, bit 1 << Danger.
uint32_t secrets_seen(const Level& L);
uint32_t dangers_seen(const Level& L);
// What sector `idx` of room `room` is for her. *stand_room, *stand_idx: the sector she would stand on there, for water its bottom.
Ground ground_at(const Level& L, int room, int idx, int* stand_room, int* stand_idx);
// The bridge to be drawn on that sector when looking from the height `y`: the nearest to it, null if the floor is nearer or there is none.
const Deck* deck_at(const Level& L, int room, int idx, int y);
// The storeys of what she has seen: heights to look from, hers (`y`) and those above and below it, from the lowest to the highest.
// *hers: which one is hers.
std::vector<int> storeys(const Level& L, int y, int* hers);
// Does she slide down that side (0, 1: Shape) of the floor? *dx, *dz: where to, one of the four directions, as the game does it.
bool slides(const Room& r, int idx, int side, int* dx, int* dz);
// Where a current pushes her on sector `idx` of room `room`, as Room::flow: that at the bottom of the water. *trap: is there one, at the bottom
// if she has seen it, or at the surface?
int flow_at(const Level& L, int room, int idx, bool* trap);
// What she can climb from sector `idx` of room `room`, bits of Climb: the walls and steps on its sides (or on those of the room right above or
// below it there, where a ladder begins or ends), the bars over it if there is room to hang from them.
uint8_t climb_at(const Level& L, int room, int idx);
// The sorts of floors on the map that have a line in its key, bit 1 << FloorKey.
uint32_t floors_seen(const Level& L);
// The same number for the same level, whichever halves of its flip-map pairs are in use.
uint32_t level_hash(const Level& L);
// A checksum of what the rooms look like now (floors, ceilings, openings, holes): changes when a door opens or shuts
// (the game turns a shut door's sectors into walls) or a block is pushed.
uint32_t geometry_sig(const Level& L);

// World y (grows downward) of the floor of sector `idx` at (fx, fz) inside it (0..1023), slope included.
int floor_y(const Room& r, int idx, int fx, int fz);
// The room below / above through sector `idx` there, kNoRoom = none.
int room_below(const Room& r, int idx, int fx, int fz);
int room_above(const Room& r, int idx, int fx, int fz);
// The sector at world (x, y, z) starting from room *room, found the way the game's GetFloor does: through openings in
// the walls, then down through holes in the floor while y is below it, or up through the ceiling while above it.
bool locate(const Level& L, int x, int y, int z, int* room, int* idx);
// Marks what Lara sees around her feet at (x, y, z) in `room` as explored, out to `radius` units: 36 rays, each going
// on until a wall, a floor above her eyes or a ceiling below them. Returns how many sectors were new.
int reveal(Level& L, int x, int y, int z, int room, int radius, std::vector<int>* marked = nullptr);
// (marked: if given, gets room * 65536 + sector index of every sector newly marked.)

// Reads the level's markers into out->marks: the keyholes, puzzle slots, levers, doors and hatches in the rooms' item
// lists (`count` ROOM structs at `rooms`, the items `items`, games.h ITEM_STRIDE apart), and from every trigger in the
// floor data `fd` what opens each door and hatch. found / used of a marker for the same item already in out->marks are
// kept. The live state (done, have, hidden, start_state) is the caller's.
void read_marks(const uint8_t* rooms, int count, const uint16_t* fd, const uint8_t* items, Level* out);
// Reads what lies about to be picked up, the vehicles and the blocks into out->marks, after the others, and the slabs, traps (not those that
// have been switched off) and bridges: what is in the rooms' item lists now, so
// what she has picked up is gone, what an enemy has dropped is there, and a vehicle is where she left it. `riding`: the item of the
// one she is on, -1 none: hidden, she is there herself. found is kept. True when anything that is shown is different.
bool read_items(const uint8_t* rooms, int count, const uint8_t* items, Level* out, int riding = -1);
// Marks as found every marker she has seen (`now_ms`: the clock, for the ping; 0 = no ping): the floor it stands on is explored, or
// that of the opening above or below it, if no shut trapdoor and no slab is in between; a block: also the floor on one of its sides; a door, a
// trapdoor: explored floor next to it, of about its height. Returns how many were new.
int find_marks(Level& L, uint32_t now_ms);

// Is a shut trapdoor, or a floor that falls when she steps on it, on the straight line between two points? (The game's own sight goes through them.)
bool floor_between(const Level& L, int x0, int y0, int z0, int x1, int y1, int z1);

// clear_seen forgets the markers that were found and the levers that were used too.
void clear_seen(Level& L);
int count_seen(const Level& L);
// The seen bits and the markers found / used as a file, and back. load_seen refuses a file of another level (number,
// hash, room count); a room whose grid size differs is skipped, a marker whose item is now another kind of thing too.
// Files of version 1 (no markers) still load. The pins come last, if there are any: versions of the mod without them do not look there.
std::vector<uint8_t> save_seen(const Level& L, const std::vector<Pin>& pins = {});
bool load_seen(Level& L, const uint8_t* data, size_t n, std::vector<Pin>* pins = nullptr);

struct View {
    double cx = 0.0, cz = 0.0;   // world x / z in the middle of the picture
    double ppu = 0.02;           // pixels per world unit
    int w = 0, h = 0;
    bool lara = false;           // she is known: shade heights from her feet (otherwise from y 0) and draw her marker
    bool marker = true;          // (the minimap draws its own marker after turning the picture)
    uint32_t bg = 0x08090D;      // the background, 0xRRGGBB
    float bg_alpha = 0.90f;      // the background's opacity
    int lara_x = 0, lara_y = 0, lara_z = 0;
    int lara_yaw = 0;            // 65536 = 360 degrees; 0 = +z (up on the map), 0x4000 = +x (right)
    bool storey = false;         // look from the height `from_y` instead of hers, with all that is not near it barely visible
    int from_y = 0;
    Show show;                   // draw these markers (under her marker)
    bool secrets = false;        // the floors that give a secret she has not found yet in another colour, with an S
    bool dangers = false;        // those that kill in red, those with spikes in purple, a T where there is a trap
    bool letters = true;         // draw the S, the T and the arrows
    bool climbs = false;         // rungs along the walls she can climb, bars where they are on the ceiling
    double turn = 0.0;           // the picture will be turned by this (minimap()): so that an S stays upright
    uint32_t now_ms = 0;         // the clock, for the ping of a marker just found
};
// Draws the map into pix (w x h premultiplied BGRA, top-down), background included: north (+z) up, east (+x) right.
void paint(const Level& L, const View& v, uint32_t* pix);

// Where markers go on a picture: the world point (cx, cz) at pixel (ox, oy), `ppu` pixels a world unit, turned so that
// the world direction `rot` is up (radians, 0 = north, clockwise; the minimap's turn). clip > 0: only inside that
// radius round (ox, oy), and the urgent ones outside it as small pointers on that circle.
struct MarkView {
    double cx = 0.0, cz = 0.0, ox = 0.0, oy = 0.0, ppu = 0.02, rot = 0.0, clip = 0.0;
    int lara_y = 0;              // markers on other storeys are faded
    bool storey = false;         // as View's: much more so
    double icon = 9.0;           // icon radius, pixels
    uint32_t now_ms = 0;
    Show show;
};
void paint_marks(const Level& L, const MarkView& v, uint32_t* pix, int w, int h);
// The one that goes with a picture by paint().
MarkView mark_view(const View& v);
// The height of the floor that paint() has on top at (x, z), looking from the height `y`; `y` itself where there is none.
int height_at(const Level& L, int x, int z, int y);
// The pin in the middle of the picture, -1 = none. y: the height of the floor there (one on another storey is not meant).
int pin_at(const std::vector<Pin>& pins, const MarkView& v, int y);
// The pins, always upright. chosen: larger, with a glow. Those to come back to or to be careful at are pointers on the circle when they are outside it.
void paint_pins(const std::vector<Pin>& pins, const MarkView& v, uint32_t* pix, int w, int h, int chosen = -1);
// Those in sight, each with a tip where it faces: enemies red, allies green with a light middle. Enemies outside the circle are pointers on it.
void paint_beings(const std::vector<Being>& beings, const MarkView& v, uint32_t* pix, int w, int h);
// A small cross, open in the middle: where a pin would go.
void cross(uint32_t* pix, int w, int h, double cx, double cy, double size);
// One marker's icon at (cx, cy), radius s pixels (the big map's key uses it too; a floor's letter or arrow only with `have`).
void mark_icon(uint32_t* pix, int w, int h, double cx, double cy, double s, const Mark& m, float alpha = 1.f);
// True while some marker's ping is still going (`now_ms`): the minimap keeps drawing until it ends.
bool marks_pinging(const Level& L, uint32_t now_ms, const Show& show);
// Lara's arrow with its glow (the minimap draws it again over the markers).
void lara_arrow(uint32_t* pix, int w, int h, double cx, double cy, double yaw, double size);
// The minimap: `src`, a d x d picture from paint() (north up, her in the middle, d >= size), turned so that the world
// direction `rot` is up (radians, 0 = north, clockwise), into a round size x size picture `out` with a rim, a dark
// spot on the rim where north is (for an "N") and her arrow in the middle facing `yaw` (radians, 0 = north).
void minimap(const uint32_t* src, int d, double rot, double yaw, int size, uint32_t* out,
             uint32_t rim = 0xE6D4A8);
// Where the minimap's north spot is, from the middle of the picture (pixels, y down).
void minimap_north(double rot, int size, double* dx, double* dy);
// An arrowhead pointing `yaw` (radians, 0 = up, clockwise) centred at (cx, cy), `size` pixels long (the compass
// and Lara's marker).
void arrow(uint32_t* pix, int w, int h, double cx, double cy, double yaw, double size, float r, float g, float b);

}  // namespace trmap
