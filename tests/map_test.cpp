// The map mod, for each game: map_test <the game: 1, 2, 3>. With nothing more: map_core.cpp on hand-made rooms, then the whole
// mod, through the two functions the loader calls, with a game's memory and a loader of our own.
//   <level file> <number>: the mod in that level, with pictures.   texts <the game's folder TEXT>: the levels' names.
//   saves: the map with a game that saves and loads.
//   floors <the game's DLL> <level files>: where things are, asked to the mod and to the game's own functions.
// The hand-made rooms and their checks are from Tomb Raider Remastered Remastered (test/map_test.cpp; linerec, MIT).
// The level, in sectors (1024 units):
//   room 0: 7 x 7 at (0, 0), walls round the edge; floor 0. Two raised blocks (4 clicks up, above her eyes) at (1, 2)
//           and (2, 2); a solid wall across x = 4 from z = 1 to 5; a sloped sector at (5, 5); an opening in the east
//           wall at (6, 3) into room 1 (floor data: a flat tilt entry, then the door, as GetFloor reads it).
//   room 1: 5 x 7 at (5, 0) (its west wall column is room 0's last floor column, as in the game's levels); an opening
//           at (0, 3) back into room 0; a hole in the floor at (2, 3) into room 2. Water. Flip-map twin: room 3.
//   room 2: 5 x 7 at (5, 0), 8 clicks lower, under room 1; the ceiling at (2, 3) opens into room 1.
//   room 3: room 1's flip-map twin (the unused half).
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include <objidl.h>
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>

#include <bit>

#include "../src/level.h"
#include "../src/names.h"
#include "../src/saves.h"
#include "../src/text.h"
#include "../sdk/trml.h"
#include "build.h"
#include "check.h"
#include "levels.h"

static uint32_t g_build = TRML_BUILD_STEAM;               // Steam's game, GOG's or the Gold Edition's: that of the DLL build.ps1 has found
// Its row in a table of the tests' own addresses: Steam's, GOG's, the Gold Edition's.
static int build_row() { return g_build == TRML_BUILD_GOG ? 1 : g_build == TRML_BUILD_GOLD ? 2 : 0; }

static void check(bool ok, const char* what) {
    ++g_checks;
    if (ok) return;
    ++g_failed;
    printf("FAILED: %s\n", what);
}

// ---- the fake level in the game's own layout ----
static uint8_t g_rooms[4 * tomb::ROOM_SIZE];
static std::vector<uint8_t> g_sec[4];
static uint16_t g_fd[64];
static const int kNx[4] = {7, 5, 5, 5}, kNz[4] = {7, 7, 7, 7}, kX[4] = {0, 5, 5, 5};

static uint8_t* sector(int r, int xi, int zi) { return g_sec[r].data() + static_cast<size_t>(zi + xi * kNz[r]) * tomb::SECTOR_STRIDE; }
static void set_sector(int r, int xi, int zi, int8_t floor, int8_t ceil, uint8_t pit = 255, uint8_t sky = 255, uint16_t fd = 0) {
    uint8_t* s = sector(r, xi, zi);
    put<uint16_t>(s, tomb::SECTOR_FD_INDEX, fd);
    put<uint8_t>(s, tomb::SECTOR_PIT, pit);
    put<int8_t>(s, tomb::SECTOR_FLOOR, floor);
    put<uint8_t>(s, tomb::SECTOR_SKY, sky);
    put<int8_t>(s, tomb::SECTOR_CEILING, ceil);
}
static void build_level() {
    memset(g_rooms, 0, sizeof g_rooms);
    // floor data: [1] flat tilt (not last), [3] door to room 1 (last); [5] door to room 0; [7] tilt x = 2 (last)
    const uint16_t fd[16] = {0, 0x0002, 0x0000, 0x8001, 1, 0x8001, 0, 0x8002, 0x0002, 0, 0, 0, 0, 0, 0, 0};
    memset(g_fd, 0, sizeof g_fd);
    memcpy(g_fd, fd, sizeof fd);
    for (int r = 0; r < 4; ++r) {
        uint8_t* R = g_rooms + r * tomb::ROOM_SIZE;
        g_sec[r].assign(static_cast<size_t>(kNx[r]) * kNz[r] * tomb::SECTOR_STRIDE, 0);
        put<uint8_t*>(R, tomb::ROOM_SECTORS, g_sec[r].data());
        put<int32_t>(R, tomb::ROOM_X, kX[r] * 1024);
        put<int32_t>(R, tomb::ROOM_Z, 0);
        put<int16_t>(R, tomb::ROOM_NZ, static_cast<int16_t>(kNz[r]));
        put<int16_t>(R, tomb::ROOM_NX, static_cast<int16_t>(kNx[r]));
        put<int16_t>(R, tomb::ROOM_FLIPPED, -1);
        put<uint16_t>(R, tomb::ROOM_FLAGS, (r == 1 || r == 3) ? 1 : 0);
        const int8_t fl = r == 2 ? 8 : 0;
        for (int xi = 0; xi < kNx[r]; ++xi)
            for (int zi = 0; zi < kNz[r]; ++zi) {
                const bool edge = xi == 0 || zi == 0 || xi == kNx[r] - 1 || zi == kNz[r] - 1;
                set_sector(r, xi, zi, edge ? trmap::kWall : fl, edge ? trmap::kWall : static_cast<int8_t>(fl - 16));
            }
    }
    put<int16_t>(g_rooms + 1 * tomb::ROOM_SIZE, tomb::ROOM_FLIPPED, 3);
    set_sector(0, 1, 2, -4, -16);
    set_sector(0, 2, 2, -4, -16);
    for (int zi = 1; zi <= 5; ++zi) set_sector(0, 4, zi, trmap::kWall, trmap::kWall);
    set_sector(0, 5, 5, 0, -16, 255, 255, 7);
    set_sector(0, 6, 3, trmap::kWall, trmap::kWall, 255, 255, 1);
    set_sector(1, 0, 3, trmap::kWall, trmap::kWall, 255, 255, 5);
    set_sector(1, 2, 3, 0, -16, 2, 255);
    set_sector(2, 2, 3, 8, 0, 255, 1);
}
// World centre of sector (xi, zi) of room r.
static int wx(int r, int xi) { return kX[r] * 1024 + xi * 1024 + 512; }
static int wz(int zi) { return zi * 1024 + 512; }
static bool seen(const trmap::Level& L, int r, int xi, int zi) { return L.rooms[r].seen[zi + xi * kNz[r]] != 0; }

static void core_tests() {
    printf("1. Reading the rooms\n");
    build_level();
    trmap::Level L;
    L.number = 1;
    check(trmap::read_rooms(g_rooms, 4, g_fd, &L), "four rooms read");
    check(L.rooms.size() == 4 && L.rooms[0].nx == 7 && L.rooms[0].nz == 7 && L.rooms[1].x == 5120, "sizes and positions");
    check(L.rooms[3].twin && !L.rooms[1].twin && !L.rooms[0].twin, "room 3 is the flip-map twin");
    check(L.rooms[0].door[3 + 6 * 7] == 1, "the opening behind a tilt entry (GetFloor's order) leads to room 1");
    check(L.rooms[1].door[3 + 0 * 7] == 0, "and room 1's leads back");
    check(L.rooms[0].tilt_x[5 + 5 * 7] == 2 && L.rooms[0].tilt_z[5 + 5 * 7] == 0, "the slope");
    check(L.rooms[1].water && !L.rooms[0].water, "room 1 is water");
    check(L.rooms[1].pit[3 + 2 * 7] == 2 && L.rooms[2].sky[3 + 2 * 7] == 1, "the hole and the ceiling opening");
    check(trmap::count_seen(L) == 0, "nothing explored yet");
    trmap::Level bad = L;
    put<int16_t>(g_rooms, tomb::ROOM_NX, 0);
    check(!trmap::read_rooms(g_rooms, 4, g_fd, &bad) && bad.rooms.size() == 4, "a room of no size: refused, the old data kept");
    put<int16_t>(g_rooms, tomb::ROOM_NX, 7);
    check(trmap::floor_y(L.rooms[0], 5 + 5 * 7, 1023, 512) == 0 && trmap::floor_y(L.rooms[0], 5 + 5 * 7, 0, 512) == 511,
          "the slope's height as GetHeight works it out");

    {   // Tomb Raider III: the hole between rooms 1 and 2 is only half a sector; the other half is a floor of its own
        const tomb::Game* const was = tomb::now;
        tomb::now = &tomb::game(TRML_GAME_TR3, g_build);
        // [9] floor 11: halves along x + z = 1024, the second 2 clicks higher and solid, its corner 3 raised by 2; [11] ceiling 15
        g_fd[9] = 0x800B | 0x1E << 5;
        g_fd[10] = 2 << 12;
        g_fd[11] = 0x800F;
        put<uint16_t>(sector(1, 2, 3), tomb::SECTOR_FD_INDEX, 9);
        put<uint16_t>(sector(2, 2, 3), tomb::SECTOR_FD_INDEX, 11);
        trmap::Level T;
        check(trmap::read_rooms(g_rooms, 4, g_fd, &T), "rooms with triangles read");
        const int k = 3 + 2 * 7;
        check(trmap::floor_y(T.rooms[1], k, 100, 100) == 0 && trmap::floor_y(T.rooms[1], k, 1023, 1023) == -512 &&
              trmap::floor_y(T.rooms[1], k, 600, 600) == -512 + 2 * 211, "each half has its own height and slope");
        const auto where = [&](int room, int y, int f) {
            int r = room, at = 0;
            return trmap::locate(T, kX[1] * 1024 + 2048 + f, y, 3072 + f, &r, &at) && at == k ? r : -1;
        };
        check(where(1, 600, 100) == 2 && where(1, 600, 900) == 1, "down through the open half only");
        check(where(2, -600, 100) == 1 && where(2, -600, 900) == 2, "and up");
        check(where(1, -600, 100) == 1 && where(2, 1000, 900) == 2, "and nowhere without need");
        tomb::now = was;
        build_level();
    }

    printf("2. The level's number does not change with a flip map\n");
    L.hash = trmap::level_hash(L);
    {
        trmap::Level F = L;
        std::swap(F.rooms[1], F.rooms[3]);
        F.rooms[1].x += 0;  // the halves are only swapped
        check(trmap::level_hash(F) == L.hash, "rooms 1 and 3 swapped: same hash");
        F.rooms[2].x += 1024;
        check(trmap::level_hash(F) != L.hash, "a room moved: another hash");
    }

    printf("3. Finding the sector at a point (GetFloor)\n");
    int r = 0, k = 0;
    check(trmap::locate(L, wx(0, 1), -256, wz(3), &r, &k) && r == 0 && k == 3 + 1 * 7, "inside room 0");
    r = 0;
    check(trmap::locate(L, wx(0, 6), -256, wz(3), &r, &k) && r == 1 && k == 3 + 1 * 7, "through the opening into room 1");
    r = 1;
    check(trmap::locate(L, wx(1, 2), -256, wz(3), &r, &k) && r == 1 && k == 3 + 2 * 7, "above the hole: still room 1");
    r = 1;
    check(trmap::locate(L, wx(1, 2), 1024, wz(3), &r, &k) && r == 2, "below the hole's level: down into room 2");
    r = 2;
    check(trmap::locate(L, wx(2, 2), -256, wz(3), &r, &k) && r == 1, "above room 2's ceiling opening: up into room 1");

    printf("4. What she sees\n");
    int added = trmap::reveal(L, wx(0, 1), 0, wz(1), 0, 3072);
    check(added > 0 && seen(L, 0, 1, 1), "her own sector");
    check(seen(L, 0, 3, 1) && seen(L, 0, 2, 1), "the floor beside her");
    check(seen(L, 0, 1, 2) && seen(L, 0, 2, 2), "the raised blocks (their edges)");
    check(!seen(L, 0, 1, 4) && !seen(L, 0, 2, 4), "not what lies behind them (above her eyes)");
    check(!seen(L, 0, 5, 1) && !seen(L, 0, 5, 3), "not behind the wall");
    check(trmap::reveal(L, wx(0, 1), 0, wz(1), 0, 3072) == 0, "looking again from the same spot adds nothing");
    added = trmap::reveal(L, wx(0, 5), 0, wz(3), 0, 3072);
    check(added > 0 && seen(L, 0, 5, 3), "from the east side of the wall: there");
    check(seen(L, 1, 1, 3) && seen(L, 1, 2, 3), "through the opening into room 1, and the hole in its floor");
    check(trmap::count_seen(L) > 0 && !seen(L, 2, 2, 3) && !seen(L, 2, 1, 3), "but nothing of room 2 below");
    added = trmap::reveal(L, wx(2, 2), 2048, wz(3), 2, 2048);
    check(added > 0 && seen(L, 2, 2, 3) && seen(L, 2, 1, 3), "down in room 2: room 2");
    check(!L.rooms[3].seen[3 + 1 * 7], "the twin is never marked");
    {
        trmap::Level T = L;
        trmap::clear_seen(T);
        // A one-click-high water tunnel: her feet (mid-water) are far below where her eyes would be standing.
        for (int xi = 1; xi <= 3; ++xi) T.rooms[2].ceil[2 + xi * 7] = 7;
        trmap::reveal(T, wx(2, 1), 2048 - 64, wz(2), 2, 2048);
        check(T.rooms[2].seen[2 + 3 * 7] != 0, "a low tunnel: she still sees along it");
    }
    {   // The hole is in a step two clicks high: she sees that it is there, not the room under the step (a trapdoor may cover it).
        trmap::Level T = L;
        trmap::clear_seen(T);
        T.rooms[1].floor[3 + 2 * 7] = T.rooms[2].ceil[3 + 2 * 7] = -2;
        trmap::reveal(T, wx(1, 1), 0, wz(3), 1, 3072);
        check(seen(T, 1, 2, 3) && !seen(T, 2, 2, 3) && seen(T, 1, 3, 3), "a hole in a step: not what is under the step");
        trmap::clear_seen(T);
        trmap::reveal(T, wx(2, 1), 2048, wz(3), 2, 3072);
        check(seen(T, 2, 2, 3) && trmap::count_seen(T) > 3 && !seen(T, 1, 2, 3), "from below: not the room above");
    }

    // In the middle of a great empty hall: every floor there is as far as she sees, none left out, and nothing beyond.
    for (const int blocks : {1, 3, 6, 8, 13, 20}) {
        constexpr int SIDE = 47, MIDDLE = SIDE / 2;
        trmap::Level T;
        T.rooms.resize(1);
        trmap::Room& R = T.rooms[0];
        const size_t all = SIDE * SIDE;
        R.nx = R.nz = SIDE;
        R.floor.assign(all, 0), R.ceil.assign(all, -16), R.tilt_x.assign(all, 0), R.tilt_z.assign(all, 0);
        R.pit.assign(all, trmap::kNoRoom), R.sky.assign(all, trmap::kNoRoom), R.door.assign(all, -1), R.seen.assign(all, 0), R.shape.assign(all, -1);
        trmap::reveal(T, MIDDLE * 1024 + 300, 0, MIDDLE * 1024 + 700, 0, blocks * 1024);
        int missed = 0, beyond = 0;
        for (int xi = 0; xi < SIDE; ++xi)
            for (int zi = 0; zi < SIDE; ++zi) {
                const double away = std::hypot(xi * 1024 + 512 - (MIDDLE * 1024 + 300), zi * 1024 + 512 - (MIDDLE * 1024 + 700));
                missed += away <= (blocks - 0.5) * 1024 && !R.seen[static_cast<size_t>(zi + xi * SIDE)];
                beyond += away > (blocks + 0.75) * 1024 && R.seen[static_cast<size_t>(zi + xi * SIDE)];
            }
        check(!missed && !beyond, "a great hall: all the floors around her, as far as she sees");
        // A wall across it, of blocks that touch only at their corners: nothing of what is behind.
        std::fill(R.seen.begin(), R.seen.end(), static_cast<uint8_t>(0));
        for (int xi = 0; xi < SIDE; ++xi)
            if (const int zi = SIDE + 1 - xi; zi < SIDE) R.floor[static_cast<size_t>(zi + xi * SIDE)] = trmap::kWall;
        int behind = 0;
        for (const int from : {300, 512, 1000}) trmap::reveal(T, MIDDLE * 1024 + from, 0, MIDDLE * 1024 + 700, 0, blocks * 1024);
        for (int xi = 0; xi < SIDE; ++xi)
            for (int zi = SIDE + 2 - xi; zi < SIDE; ++zi) behind += zi >= 0 && R.seen[static_cast<size_t>(zi + xi * SIDE)];
        check(!behind && R.seen[MIDDLE + MIDDLE * SIDE], "a wall of blocks that touch at their corners: nothing behind it");
    }

    printf("5. Where she walks, slides, wades and swims\n");
    {
        const bool first = tomb::now->bit == TRML_GAME_TR1, third = tomb::now->bit == TRML_GAME_TR3;
        trmap::Level T = L;
        trmap::clear_seen(T);
        const auto ground = [&](int room, int xi, int zi, int stands) {
            int sr = -1, sk = -1;
            const trmap::Ground g = trmap::ground_at(T, room, zi + xi * kNz[room], &sr, &sk);
            check(sr == stands && sk == zi + xi * kNz[sr], "where she would stand");
            return g;
        };
        check(ground(0, 1, 1, 0) == trmap::kFloor, "a floor");
        T.rooms[0].ceil[1 + 1 * 7] = -2;
        check(ground(0, 1, 1, 0) == (third ? trmap::kFloor : trmap::kTight), "two clicks high: in III she crawls there");
        T.rooms[0].ceil[1 + 1 * 7] = 0;
        check(ground(0, 1, 1, 0) == trmap::kTight, "no height at all");
        T.rooms[1].water = false;
        check(ground(1, 2, 3, 1) == trmap::kHole, "a hole with a dry room below");
        trmap::Mark hatch;
        hatch.kind = trmap::kMarkHatch;
        hatch.x = wx(1, 2);
        hatch.z = wz(3);
        T.marks.push_back(hatch);
        check(ground(1, 2, 3, 1) == trmap::kFloor, "with a shut trapdoor on it: a floor");
        T.marks[0].done = true;
        check(ground(1, 2, 3, 1) == trmap::kHole, "an open one: a hole again");
        T.rooms[2].water = true;
        for (const int deep : {1, 2, 3, 8}) {
            T.rooms[2].floor[3 + 2 * 7] = static_cast<int8_t>(deep);
            const trmap::Ground want = first || deep > 2 ? trmap::kSwim : trmap::kWade;
            check(ground(2, 2, 3, 2) == want && ground(1, 2, 3, 2) == want, "water: how deep it is says it, from inside and from above; in I she always swims");
        }
        check(ground(2, 1, 3, 2) == trmap::kSwim, "water up to the ceiling: she swims");
        T.rooms[2].swamp = true;
        check(ground(1, 2, 3, 2) == trmap::kWade, "a swamp: she wades however deep it is");
        T.rooms[2].swamp = false;
        check(trmap::floors_seen(T) == 0, "none seen: none in the key");
        T.rooms[1].seen[3 + 2 * 7] = 1;
        check(trmap::floors_seen(T) == 1u << trmap::kKeySwim, "the water seen from above");
        T.rooms[2].danger[3 + 2 * 7] = trmap::kSpikes;
        check(trmap::dangers_seen(T) == 0, "spikes at its bottom: not seen from there");
        T.rooms[2].danger[3 + 2 * 7] = trmap::kDeadly;
        check(trmap::dangers_seen(T) == 1u << trmap::kDeadly, "water that kills: it is");

        // The slope of room 0's (5, 5), its two tilt bytes: more than 2 and she slides, down the steeper of the two.
        struct { int tx, tz, dx, dz; } const slopes[] = {{2, -2, 0, 0}, {3, 0, -1, 0}, {-3, 1, 1, 0}, {1, 4, 0, -1}, {0, -3, 0, 1}, {3, 3, -1, 0}, {-3, -4, 0, 1}};
        for (const auto& s : slopes) {
            g_fd[8] = static_cast<uint16_t>((s.tz & 0xFF) << 8 | (s.tx & 0xFF));
            trmap::Level Q;
            check(trmap::read_rooms(g_rooms, 4, g_fd, &Q), "read with that slope");
            const int k = 5 + 5 * 7;
            int dx = 9, dz = 9;
            check(trmap::slides(Q.rooms[0], k, 0, &dx, &dz) == (s.dx || s.dz) && dx == s.dx && dz == s.dz, "slides or not, and where to");
            check(trmap::floor_y(Q.rooms[0], k, 512 + 400 * dx, 512 + 400 * dz) >= trmap::floor_y(Q.rooms[0], k, 512, 512), "that is down");
            // Its picture: a greyer colour than a floor she walks on and an arrow, only if she slides.
            Q.rooms[0].seen[k] = 1;
            check(trmap::floors_seen(Q) == (s.dx || s.dz ? 1u << trmap::kKeySlide : 0u), "in the key if she slides");
            trmap::View v;
            v.cx = wx(0, 5);
            v.cz = wz(5);
            v.w = v.h = 64;
            v.ppu = 64.0 / 1024;
            std::vector<uint32_t> pix(64 * 64);
            trmap::paint(Q, v, pix.data());
            const auto dark = [&](int x, int y) { const uint32_t c = pix[static_cast<size_t>(y) * 64 + x]; return static_cast<int>(c >> 8 & 0xFF); };
            const uint32_t c = pix[10 * 64 + 10];
            check(((c & 0xFF) * 100 > (c >> 16 & 0xFF) * 72) == (s.dx || s.dz), "greyer if she slides");
            const int tip = dark(32 + 12 * dx, 32 - 12 * dz), beside = dark(32 + 12 * dx + 11 * dz, 32 - 12 * dz + 11 * dx);
            if (s.dx || s.dz) check(tip + 15 < beside, "the arrow's tip is where she goes");
        }
        g_fd[8] = 0x0002;
    }

    printf("6. The file\n");
    const int count = trmap::count_seen(L);
    std::vector<uint8_t> file = trmap::save_seen(L);
    trmap::Level M = L;
    trmap::clear_seen(M);
    check(trmap::load_seen(M, file.data(), file.size()) && trmap::count_seen(M) == count, "saved and read back");
    bool same = true;
    for (size_t i = 0; i < L.rooms.size(); ++i) same = same && L.rooms[i].seen == M.rooms[i].seen;
    check(same, "every bit the same");
    trmap::Level O = L;
    O.hash ^= 1;
    check(!trmap::load_seen(O, file.data(), file.size()), "another level's file: refused");
    check(!trmap::load_seen(M, file.data(), file.size() - 1), "a cut-off file: refused");
    {
        using Pins = std::vector<trmap::Pin>;
        const Pins two = {{-5, -2048, 70000, trmap::kPinDone}, {1024, 256, 3, trmap::kPinAgain}};
        Pins back = {{1, 2, 3, 0}};
        check(trmap::load_seen(M, file.data(), file.size(), &back) && back.empty(), "a file without pins: none");
        std::vector<uint8_t> with = trmap::save_seen(L, two);
        check(with.size() == file.size() + 4 + 2 * 13 && std::equal(file.begin(), file.end(), with.begin()), "the pins come after all the rest, which is as it was");
        check(trmap::load_seen(M, with.data(), with.size(), &back) && back == two && trmap::load_seen(M, with.data(), with.size()), "pins read back");
        check(trmap::load_seen(M, with.data(), with.size() - 1, &back) && back.empty() && trmap::count_seen(M) == count, "damaged ones: none, but the map is there");
        with[file.size() + 4 + 12] = trmap::kPinKinds;
        check(trmap::load_seen(M, with.data(), with.size(), &back) && back == Pins{two[1]}, "one of a kind there is not is left out");
        with[file.size() + 3] = 0x7F;
        check(trmap::load_seen(M, with.data(), with.size(), &back) && back.empty(), "a number of them that makes no sense: none");
    }
    trmap::Level G = L;
    trmap::clear_seen(G);
    G.rooms[2].nz = 6;
    G.rooms[2].seen.assign(30, 0);
    int in_room2 = 0;
    for (uint8_t s : L.rooms[2].seen) in_room2 += s;
    check(in_room2 > 0 && trmap::load_seen(G, file.data(), file.size()) && trmap::count_seen(G) == count - in_room2 &&
          G.rooms[0].seen == L.rooms[0].seen, "a room of another size is skipped, the rest read");

    printf("7. Drawing\n");
    {
        const int W = 400, H = 400;
        std::vector<uint32_t> pix(W * H, 0);
        trmap::View v;
        v.w = W;
        v.h = H;
        v.ppu = 40.0 / 1024.0;   // 40 pixels a sector
        v.cx = 4.0 * 1024;
        v.cz = 3.5 * 1024;
        v.lara = true;
        v.lara_x = wx(0, 5);
        v.lara_z = wz(3);
        v.lara_y = 0;
        v.lara_yaw = 0x4000;   // facing east
        trmap::paint(L, v, pix.data());
        auto at = [&](int x, int z) {   // the pixel at world (x, z)
            const int px = static_cast<int>((x - v.cx) * v.ppu + W / 2), py = static_cast<int>(H / 2 - (z - v.cz) * v.ppu);
            return pix[static_cast<size_t>(py) * W + px];
        };
        auto R = [](uint32_t c) { return static_cast<int>((c >> 16) & 0xFF); };
        auto B = [](uint32_t c) { return static_cast<int>(c & 0xFF); };
        auto A = [](uint32_t c) { return static_cast<int>(c >> 24); };
        const uint32_t bg = pix[0];
        check(A(bg) > 200 && R(bg) < 20, "a dark background");
        check(at(wx(0, 1), wz(4)) == bg, "an unexplored sector: background");
        const uint32_t floor = at(wx(0, 3) + 100, wz(1) + 100);
        check(A(floor) > 240 && R(floor) > B(floor) + 30, "an explored floor: sand");
        const uint32_t water = at(wx(1, 1) + 100, wz(3) - 300);
        check(A(water) > 200 && B(water) > R(water), "an explored floor in water: blue");
        const uint32_t block = at(wx(0, 1) + 100, wz(2) + 100), low = at(wx(0, 1) + 100, wz(1) + 100);
        check(R(block) > R(low), "a floor above her: lighter");
        const uint32_t wall = at(0 * 1024 + 1024 + 20, wz(1));   // the west wall of sector (1, 1), inside its edge
        check(R(wall) > 220 && B(wall) > 170, "a wall: a bright line");
        const uint32_t marker = at(wx(0, 5), wz(3));
        check(R(marker) > 200 && B(marker) < 120, "Lara's marker where she stands");
        const uint32_t ahead = at(wx(0, 5) + 250, wz(3)), behind = at(wx(0, 5) - 250, wz(3));
        check(B(ahead) < 90 && B(behind) > 90, "pointing the way she faces (east): its tip ahead, the floor behind");
    }

    printf("6b. The minimap: round, centred on her, turned with the camera\n");
    {
        const int size = 120, d = size + 4;
        std::vector<uint32_t> src(static_cast<size_t>(d) * d), out(static_cast<size_t>(size) * size);
        trmap::View v;
        v.w = v.h = d;
        v.ppu = size / (8.0 * 1024);   // 8 blocks across: 15 pixels a block
        v.cx = v.lara_x = wx(0, 5);
        v.cz = v.lara_z = wz(3);
        v.lara = true;
        v.marker = false;
        v.bg_alpha = 0.62f;
        trmap::paint(L, v, src.data());
        auto R = [](uint32_t c) { return static_cast<int>((c >> 16) & 0xFF); };
        auto B = [](uint32_t c) { return static_cast<int>(c & 0xFF); };
        auto A = [](uint32_t c) { return static_cast<int>(c >> 24); };
        auto px = [&](int x, int y) { return out[static_cast<size_t>(y) * size + x]; };
        const double kHalfPi = 1.5707963267948966;
        trmap::minimap(src.data(), d, 0.0, kHalfPi, size, out.data());   // north up, she faces east
        check(A(px(1, 1)) == 0 && A(px(size - 2, size - 2)) == 0, "outside the circle: nothing");
        check(R(px(60, 44)) > B(px(60, 44)) + 30 && A(px(60, 44)) > 200, "north up: the floor north of her is above");
        check(B(px(78, 61)) > R(px(78, 61)), "and room 1's water east of her to the right");
        check(R(px(62, 60)) > 200 && B(px(62, 60)) < 120, "her arrow in the middle");
        const uint32_t rim = px(60, 3);
        check(R(rim) > 180 && B(rim) > 120 && A(rim) > 200, "a rim");
        trmap::minimap(src.data(), d, kHalfPi, kHalfPi, size, out.data());   // the camera looks east
        check(B(px(61, 42)) > R(px(61, 42)), "camera east: the water east of her is above");
        check(R(px(44, 60)) > B(px(44, 60)) + 30, "and north is to the left");
        check(R(px(60, 57)) > 200 && B(px(60, 57)) < 120 && B(px(60, 63)) > B(px(60, 57)) + 40, "her arrow points up (she faces where the camera looks)");
        double nx, ny;
        trmap::minimap_north(kHalfPi, size, &nx, &ny);
        check(nx < -40 && std::abs(ny) < 1, "the N spot on the rim, to the left");
    }

}

// ---- a loader and a game of our own ----

struct FakeRow {
    TrmlRow row;
    double value;
};
static std::map<std::string, FakeRow> g_rows;
static std::map<std::string, TrmlView> g_views;
static TrmlTickFn g_tick = nullptr;
static uint8_t* g_base = nullptr;
static bool g_in_level = true;
static std::string g_lang = "en";
static std::map<std::string, std::string> g_words;      // of g_lang, from lang\*.txt as they are in the repository

static const char* const kLanguages[] = {"en", "de", "fr", "it", "es", "cs", "fi", "el", "hu", "nl",
                                         "pl", "pt", "ru", "uk", "sk", "sv", "tr", "da", "ja", "zh"};
static void speak(const char* language) {
    g_lang = language;
    g_words.clear();
    std::ifstream f("../../../lang/" + g_lang + ".txt");
    for (std::string l; std::getline(f, l);)
        if (const size_t cut = l.find(" = "); l[0] != ';' && cut != std::string::npos) g_words[l.substr(0, cut)] = l.substr(cut + 3);
    CHECK(g_words.empty() == (g_lang == "en"));
}
static const char* said(const char* english) {
    if (g_lang == "en") return english;
    const auto w = g_words.find(english);
    if (w == g_words.end()) printf("%s: no '%s'\n", g_lang.c_str(), english);
    CHECK(w != g_words.end());
    return w == g_words.end() ? english : w->second.c_str();
}
static std::string g_shown_by_mod;
static int g_keys = 0;
static int g_timer = 0;
static bool (*g_sight)(level::Point, level::Point) = nullptr;   // the game's, for whoever is there
static int g_looks = 0;                                 // how often it was asked
static bool g_hooks = false;                            // may the mod have the game's function?
static int (*g_save_hook)(int) = nullptr;               // what it put there
static int game_saves(int slot);

// The game's own letters and boxes are drawn by the loader, which has its own tests for them. Here a text is a line as wide as it says, a box is filled.
static bool g_old = false;                              // is it played with the old graphics?
static std::vector<std::string> g_lettered;
static int g_boxes = 0;
static int fake_write(const TrmlFrame* f, const TrmlText* t) {
    CHECK(t->size == sizeof(TrmlText) && t->digit >= 8);
    const int w = static_cast<int>(strlen(t->text)) * t->digit / 2, x = t->x - w * t->align / 2;
    if (!f) return w;
    g_lettered.push_back(t->text);
    for (int i = std::max(0, x); i < std::min(f->w, x + w); ++i) f->pixels[t->y * f->w + i] = 0xFFFFFFFF;
    return w;
}
static int fake_box(const TrmlFrame* f, const TrmlRect* r, int32_t, int32_t) {
    CHECK(r->x >= 0 && r->y >= 0 && r->w > 0 && r->h > 0 && r->x + r->w <= f->w && r->y + r->h <= f->h);
    ++g_boxes;
    for (int y = r->y; y < r->y + r->h; ++y) std::fill_n(f->pixels + y * f->w + r->x, r->w, 0xFF202020u);
    return 1;
}

extern "C" const TrmlModInfo* trml_mod_info(void);
extern "C" int trml_mod_init(const TrmlHost*, TrmlMod*);

static std::string g_logged;                              // all that the mod has written in the log

static const TrmlHost kHost = {
    sizeof(TrmlHost), TRML_API,
    [](TrmlMod*, const char* t) { printf("    log: %s\n", t); (g_logged += t) += '\n'; },
    [](TrmlMod*, const char*, const char*, int32_t) { return 1; },
    [](TrmlMod*, const TrmlRow* r) {
        if (r->kind != TRML_HEADING) CHECK(g_rows.insert({r->id, {*r, r->value}}).second);
        return 1;
    },
    [](TrmlMod*, const char* id) { return g_rows.at(id).value; },
    [](TrmlMod*, const char* id, double v) { g_rows.at(id).value = v; return 1; },
    [](TrmlMod*, const char*, const char*) { return 1; },
    [](TrmlMod*, const char*, int) { return 1; },
    [](TrmlMod*, TrmlTickFn f, void*) { g_tick = f; return 1; },
    [] { return g_in_level ? 1 : 0; },
    [] { return tomb::now->bit; },
    [] { return g_base; },
    [] { return g_lang.c_str(); },
    [](TrmlMod*, const TrmlView* v) { return g_views.insert({v->id, *v}).second ? 1 : 0; },
    [](TrmlMod*, const char* id, int) { g_shown_by_mod = id; return 1; },
    [](TrmlMod*, const char* id, char* out, int n) {
        const FakeRow& r = g_rows.at(id);
        if (r.row.kind == TRML_KEY) snprintf(out, n, "%c", static_cast<int>(r.value));
        else snprintf(out, n, "%g", r.value);
        return 1;
    },
    nullptr,                                             // (the mod's hook is an ordinary function: hook_kept)
    [](TrmlMod*, const char* en) { return said(en); },
    [](TrmlMod*, const char*, const char*) { return 1; },
    [] { return g_old ? 1 : 0; }, fake_write, fake_box,
    [] { return g_build; },
    [](TrmlMod*, uint32_t rva, const uint8_t* expect, int32_t size, const void* fn, void** original, int32_t result) {
        CHECK(rva == tomb::now->save_game && size == 5 && !memcmp(expect, tomb::SAVE_GAME_BYTES, 5) && result == TRML_RESULT_INT);
        if (!g_hooks) return 0;
        g_save_hook = reinterpret_cast<int (*)(int)>(const_cast<void*>(fn));
        *original = reinterpret_cast<void*>(game_saves);
        return 1;
    }};

static uint8_t g_lara[tomb::ITEM_STRIDE];
static void stand(int room, int x, int y, int z, int yaw = 0) {
    put<int32_t>(g_lara, tomb::ITEM_POS_X, x);
    put<int32_t>(g_lara, tomb::ITEM_POS_Y, y);
    put<int32_t>(g_lara, tomb::ITEM_POS_Z, z);
    put<int16_t>(g_lara, tomb::ITEM_ROOM, static_cast<int16_t>(room));
    put<int16_t>(g_lara, tomb::ITEM_ROT_Y, static_cast<int16_t>(yaw));
}
static void ticks(int n = 1) {
    for (int i = 0; i < n; ++i) {
        put<int32_t>(g_base, tomb::now->level_timer, g_timer++);
        g_tick(nullptr, TRML_TICK_PRE);
        g_tick(nullptr, TRML_TICK_POST);
    }
}
static void game_memory(void* rooms, int count, void* fd, void* items) {
    put(g_base, tomb::now->lara_item, g_lara);
    put(g_base, tomb::now->rooms, rooms);
    put(g_base, tomb::now->room_count, static_cast<int16_t>(count));
    put(g_base, tomb::now->floor_data, fd);
    put(g_base, tomb::now->items, items);
    if (tomb::now->vehicle) put<int16_t>(g_base, tomb::now->vehicle, -1);   // (she is on foot)
}
static void current_memory(void* cameras, void* boxes, void* overlaps, void* zones, int box_count) {
    put(g_base, tomb::now->cameras, cameras);
    if (!tomb::now->boxes) return;
    put(g_base, tomb::now->boxes, boxes);
    put(g_base, tomb::now->overlaps, overlaps);
    put(g_base, tomb::now->fly_zones, zones);
    put(g_base, tomb::now->fly_zones + 8, zones);
    put<int32_t>(g_base, tomb::now->box_count, box_count);
}
static trmap::Currents currents_of(const LevelFile& p) {
    trmap::Currents c;
    c.cameras = p.cameras.data();
    if (tomb::now->boxes) c = {p.cameras.data(), p.boxes.data(), p.overlaps.data(), p.zones.data(), p.box_count};
    return c;
}
static void start_mod() {
    g_base = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x600000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    CHECK(std::string(trml_mod_info()->id) == "map" && trml_mod_init(&kHost, nullptr) == 1);
    CHECK(g_tick && g_views.size() == 2 && g_views.at("map").kind == TRML_SCREEN && g_views.at("minimap").kind == TRML_HUD);
    CHECK(std::string(g_views.at("map").key) == "map_key" && g_rows.at("map_key").value == 'M');
    wchar_t dir[MAX_PATH];
    GetFullPathNameW(L"files", MAX_PATH, dir, nullptr);
    level::init(dir);                                   // (this run's own folder)
    level::carried = [](int object) { return object == tomb::now->key1 ? g_keys : 0; };
    level::in_sight = [](level::Point from, level::Point to) { return ++g_looks, g_sight && g_sight(from, to); };
}
static trmap::Level view() {
    const auto l = level::now().level;
    return l ? *l : trmap::Level();
}

// A view as the loader runs it.
struct Shown {
    TrmlView v;
    std::vector<uint32_t> pix;
    int w = 0, h = 0;
    uint8_t keys[256] = {};
    TrmlInput in = {};
    double ms = 0;                                      // what the last drawing took
    explicit Shown(const char* id) : v(g_views.at(id)) { in.size = sizeof in; in.keys = keys; in.dt = 0.016f; }
    bool draw(int nw, int nh, uint64_t now) {
        const bool fresh = nw != w || nh != h;
        w = nw;
        h = nh;
        if (fresh) pix.assign(static_cast<size_t>(w) * h, 0);
        const TrmlFrame f = {sizeof f, w, h, pix.data(), fresh, now, v.kind == TRML_SCREEN ? &in : nullptr};
        LARGE_INTEGER hz, a, b;
        QueryPerformanceFrequency(&hz);
        QueryPerformanceCounter(&a);
        const bool changed = v.draw(v.user, &f) != 0;
        QueryPerformanceCounter(&b);
        ms = static_cast<double>(b.QuadPart - a.QuadPart) * 1000 / static_cast<double>(hz.QuadPart);
        return changed;
    }
};

// ---- the mod on the hand-made level ----

static int16_t first_of(int kind) {
    for (const tomb::Marked& m : tomb::now->marked)
        if (m.kind == kind) return m.first;
    return -1;
}

static void mod_tests() {
    build_level();
    std::vector<uint8_t> no_items(8 * tomb::ITEM_STRIDE);
    for (int i = 0; i < 4; ++i) put<int16_t>(g_rooms + i * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, -1);
    game_memory(g_rooms, 4, g_fd, no_items.data());
    TrmlRect r = {};
    const TrmlView &map = g_views.at("map"), &mini = g_views.at("minimap");
    check(!map.place(map.user, 1280, 720, nullptr) && !mini.place(mini.user, 1280, 720, &r), "before any level: neither can be shown");
    put<int32_t>(g_base, tomb::now->level_number, 1);
    stand(0, wx(0, 1), 0, wz(1));
    g_in_level = false;
    ticks();
    check(!level::now().level, "a demo on the title screen: nothing is read");
    g_in_level = true;
    g_timer = 0;
    ticks();
    trmap::Level V = view();
    const int first = trmap::count_seen(V);
    check(V.number == 1 && V.rooms.size() == 4 && first > 0 && seen(V, 0, 1, 1), "level 1 read, her surroundings explored");
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"files\\L01_%08X.map", V.hash);
    check(GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES, "a fresh level writes its file at once");
    const unsigned version = level::now().version;
    ticks(5);
    check(trmap::count_seen(view()) == first && level::now().version == version, "standing still: nothing new, nothing to draw");
    stand(0, wx(0, 5), 0, wz(3));
    ticks();
    const int walked = trmap::count_seen(view());
    check(walked > first && seen(view(), 1, 1, 3), "walked on: more, room 1 through the opening");
    check(map.place(map.user, 1280, 720, nullptr) != 0, "now the map can be opened");

    put<int32_t>(g_base, tomb::now->level_number, 2);
    g_timer = 500;
    ticks();
    V = view();
    check(V.number == 2 && trmap::count_seen(V) > 0 && trmap::count_seen(V) < walked, "level 2, no file yet: only what she sees now");
    put<int32_t>(g_base, tomb::now->level_number, 1);
    g_timer = 900;
    stand(0, wx(0, 1), 0, wz(1));
    ticks();
    V = view();
    check(V.number == 1 && trmap::count_seen(V) == walked && seen(V, 1, 1, 3), "level 1 again: read from its file");

    uint8_t tmp[tomb::ROOM_SIZE], *a = g_rooms + tomb::ROOM_SIZE, *b = g_rooms + 3 * tomb::ROOM_SIZE;
    memcpy(tmp, a, sizeof tmp);
    memcpy(a, b, sizeof tmp);
    memcpy(b, tmp, sizeof tmp);
    put<int16_t>(a, tomb::ROOM_FLIPPED, 3);              // as FlipMap leaves them
    put<int16_t>(b, tomb::ROOM_FLIPPED, -1);
    put<int32_t>(g_base, tomb::now->flip_status, 1);
    ticks();
    V = view();
    check(trmap::count_seen(V) == walked && V.rooms[3].twin && seen(V, 1, 1, 3), "a flip map: read again, nothing lost");
    g_timer = 0;
    ticks();
    check(trmap::count_seen(view()) == first, "started again from its beginning: only what she sees there");

    // A door shuts and opens again (its sectors become walls meanwhile).
    stand(0, wx(0, 5), 0, wz(3));
    ticks();
    const int before = trmap::count_seen(view());
    uint8_t saved[tomb::SECTOR_STRIDE];
    memcpy(saved, sector(0, 6, 3), sizeof saved);
    set_sector(0, 6, 3, trmap::kWall, trmap::kWall);
    ticks(60);
    V = view();
    check(V.rooms[0].door[3 + 6 * 7] == -1 && trmap::count_seen(V) == before, "a door shuts: a wall within 2 s, nothing lost");
    memcpy(sector(0, 6, 3), saved, sizeof saved);
    ticks(60);
    check(view().rooms[0].door[3 + 6 * 7] == 1, "it opens: the opening is back");

    // Markers. Items: 0 keyhole 1 (room 0; 1, 5); 1 door (0; 6, 3); 2 lever (1; 2, 5); 3 door (0; 3, 6); 4 trapdoor nothing
    // opens (0; 2, 3); 5 puzzle slot 1 (0; 5, 1). Triggers in room 0: (1, 4) key trigger of item 0 -> door 1; (1, 3) pad ->
    // door 1; (2, 4) switch trigger of item 2 -> a camera (two words), door 3.
    static std::vector<uint8_t> items(8 * tomb::ITEM_STRIDE, 0);
    struct It { int16_t obj; int room, xi, zi; };
    const int16_t keyhole = tomb::now->marked[0].first, lever = first_of(trmap::kMarkLever), door = first_of(trmap::kMarkDoor);
    const It its[6] = {{keyhole, 0, 1, 5}, {door, 0, 6, 3}, {lever, 1, 2, 5}, {int16_t(door + 1), 0, 3, 6},
                       {first_of(trmap::kMarkHatch), 0, 2, 3}, {tomb::now->puzzle_hole1, 0, 5, 1}};
    auto item = [&](int i) { return items.data() + static_cast<size_t>(i) * tomb::ITEM_STRIDE; };
    int16_t last[4] = {-1, -1, -1, -1};
    for (int16_t i = 0; i < 6; ++i) {
        const It& t = its[i];
        put<int16_t>(item(i), tomb::ITEM_OBJECT, t.obj);
        put<int16_t>(item(i), tomb::ITEM_ROOM, static_cast<int16_t>(t.room));
        put<int32_t>(item(i), tomb::ITEM_POS_X, wx(t.room, t.xi));
        put<int32_t>(item(i), tomb::ITEM_POS_Z, wz(t.zi));
        put<int16_t>(item(i), tomb::ITEM_STATE, static_cast<int16_t>(t.obj == lever ? 1 : 0));
        put<int16_t>(item(i), tomb::ITEM_NEXT_ITEM, -1);
        if (last[t.room] < 0) put<int16_t>(g_rooms + t.room * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, i);
        else put<int16_t>(item(last[t.room]), tomb::ITEM_NEXT_ITEM, i);
        last[t.room] = i;
    }
    const uint16_t trig[] = {0x8304, 0x3E00, 0x0000, 0x8001, 0x8204, 0x3E00, 0x0002, 0x0400, 0x0000, 0x8003, 0x8104, 0x3E00, 0x8001};
    memcpy(g_fd + 16, trig, sizeof trig);
    set_sector(0, 1, 4, 0, -16, 255, 255, 16);
    set_sector(0, 2, 4, 0, -16, 255, 255, 20);
    set_sector(0, 1, 3, 0, -16, 255, 255, 26);
    static std::vector<uint8_t> anims(16 * tomb::ANIM_STRIDE, 0);   // the lever's object starts on animation 7, state 1
    put<int16_t>(anims.data() + 7 * tomb::ANIM_STRIDE, tomb::ANIM_STATE, 1);
    put(g_base, tomb::now->anims, anims.data());
    put<int16_t>(g_base + tomb::now->objects + lever * tomb::OBJECT_STRIDE, tomb::OBJECT_ANIM_INDEX, 7);
    put(g_base, tomb::now->items, items.data());
    auto mark = [&](int i) {
        for (const trmap::Mark& m : view().marks)
            if (m.item == i) return m;
        return trmap::Mark();
    };
    put<int32_t>(g_base, tomb::now->level_number, 3);
    g_timer = 0;
    stand(0, wx(0, 1), 0, wz(1));
    ticks();
    check(view().number == 3 && view().marks.size() == 6, "a new level: its six markers");
    check(mark(0).kind == trmap::kMarkKeyhole && mark(2).kind == trmap::kMarkLever && mark(5).kind == trmap::kMarkPuzzle &&
              mark(4).kind == trmap::kMarkHatch, "keyhole, lever, slot, trapdoor");
    check(mark(1).lock == trmap::kLockKey && mark(3).lock == trmap::kLockLever && mark(4).lock == trmap::kLockNone,
          "what opens each door");
    check(!mark(2).done && !mark(0).found && !mark(3).found, "the lever as it starts; nothing found behind the raised blocks");
    stand(0, wx(0, 1), 0, wz(4));
    ticks();
    check(mark(0).found && mark(3).found && !mark(1).found && !mark(5).found, "she walks up: what she sees is found");
    check(!trmap::mark_urgent(mark(0)) && trmap::mark_locked(mark(3)), "no key yet, the door locked");
    g_keys = 1;
    ticks(10);
    check(mark(0).have && trmap::mark_urgent(mark(0)), "she has the key: the keyhole wants her");
    put<uint16_t>(item(0), tomb::ITEM_FLAGS, tomb::ITEM_STATUS_ACTIVE);
    g_keys = 0;
    ticks(10);
    check(mark(0).done && !trmap::mark_urgent(mark(0)), "the key is used");
    put<int16_t>(item(1), tomb::ITEM_STATE, tomb::DOOR_STATE_OPEN);
    put<int16_t>(item(2), tomb::ITEM_STATE, 0);
    ticks(10);
    check(mark(1).done && !trmap::mark_locked(mark(1)) && mark(2).done && mark(2).used, "the door opens, the lever is pulled");
    put<int16_t>(item(2), tomb::ITEM_STATE, 1);
    put<uint16_t>(item(5), tomb::ITEM_FLAGS, tomb::ITEM_STATUS_MASK);
    ticks(10);
    check(!mark(2).done && mark(2).used && mark(5).hidden, "pulled back: still used; an invisible item: hidden");

    // Closing the map saves; the file has the markers too.
    map.shown(map.user, 0);
    ticks();
    put<int32_t>(g_base, tomb::now->level_number, 2);
    ticks();
    put<int32_t>(g_base, tomb::now->level_number, 3);
    stand(0, wx(0, 5), 0, wz(3));
    ticks();
    check(mark(0).found && mark(3).found && mark(2).used, "loaded again: found and used are back");

    // The big map: moved, zoomed, centred, and drawn only when something has changed.
    Shown big("map");
    big.v.shown(big.v.user, 1);
    check(big.draw(640, 360, 1000) && !big.draw(640, 360, 1016), "drawn once, not again");
    const auto start = big.pix;
    big.in.left_held = 1;
    big.in.mouse_dx = 80;
    check(big.draw(640, 360, 1032) && big.pix != start, "dragged");
    big.in.left_held = 0;
    check(!big.draw(640, 360, 1048), "the mouse alone moves nothing");
    big.in.mouse_dx = 0;
    big.keys[VK_SPACE] = 3;
    check(big.draw(640, 360, 1064) && big.pix == start, "Space: back to her");
    big.keys[VK_SPACE] = 0;
    big.in.wheel = 1;
    check(big.draw(640, 360, 1080), "zoomed in");
    big.in.wheel = -1;
    check(big.draw(640, 360, 1096) && big.pix == start, "and out again");
    big.in.wheel = 0;
    big.keys['W'] = 1;
    check(big.draw(640, 360, 1112), "W moves it");
    big.keys['W'] = 0;
    big.in.stick_x = 1;
    check(big.draw(640, 360, 1128), "so does the pad");
    big.in.stick_x = 0;
    g_rows.at("marks").value = 0;
    check(big.draw(640, 360, 1144), "the markers switched off");
    g_rows.at("marks").value = 1;
    big.draw(640, 360, 1146);
    {
        const auto as_now = big.pix;
        check(g_lettered.empty() && !g_boxes, "with the new graphics it writes by itself");
        g_old = true;
        check(big.draw(640, 360, 1148) && big.pix != as_now && !big.draw(640, 360, 1150), "with the old ones it is drawn again, once");
        const auto has = [](const char* part) { return std::any_of(g_lettered.begin(), g_lettered.end(), [&](const std::string& s) { return s.find(part) != std::string::npos; }); };
        // (the level's name, N, the help, the key's lines: the one that is not a marker, and four markers)
        check(g_lettered.size() == 8 && g_lettered[1] == "N" && has("B: close") && has("Lever: pulled  1") && g_boxes == 3, "all its texts in the game's letters, on three of its boxes");
        g_old = false;
        g_lettered.clear();
        check(big.draw(640, 360, 1152) && big.pix == as_now && g_lettered.empty(), "and back, as it was");
    }

    // The minimap: where, how large, when.
    check(mini.place(mini.user, 1280, 720, &r) && r.w == 158 && r.h == 158 && r.x == 18 && r.y == 720 - 158 - 18, "bottom left");
    g_rows.at("corner").value = 1;
    check(mini.place(mini.user, 1280, 720, &r) && r.x == 1280 - 158 - 18 && r.y == 18, "top right");
    Shown small("minimap");
    check(small.draw(158, 158, 5000) && !small.draw(158, 158, 5100), "drawn once, not again");
    stand(0, wx(0, 5) + 64, 0, wz(3));
    ticks();
    check(!small.draw(158, 158, 5020) && small.draw(158, 158, 5140), "she moves: again, at most 30 times a second");
    put<int32_t>(g_base, tomb::now->camera_target, 1000);
    ticks();
    check(small.draw(158, 158, 5200), "the camera turns");
    {
        const auto as_now = small.pix;
        g_old = true;
        check(small.draw(158, 158, 5300) && small.pix != as_now && g_lettered == std::vector<std::string>{"N"}, "the old graphics: its N in the game's letters");
        g_old = false;
        check(small.draw(158, 158, 5400) && small.pix == as_now, "and back");
    }
    g_rows.at("minimap_key").row.on_press(g_rows.at("minimap_key").row.user, "minimap_key");
    check(!mini.place(mini.user, 1280, 720, &r), "its key hides it");
    g_rows.at("open").row.on_press(g_rows.at("open").row.user, "open");
    check(g_shown_by_mod == "map", "the button of the page opens the map");
}

// What lies about, in room 0: 0 a key and 1 a medipack where she starts (1, 1); 2 a weapon at (3, 6), behind the raised blocks and
// not seen from there; 3 ammo an enemy carries (in no room's list); 4 a medipack in the unused half of the flip map.
static int16_t item_of(int sort) {
    for (const tomb::Marked& m : tomb::now->marked)
        if (m.kind == trmap::kMarkItem && m.sub == sort) return m.first;
    return -1;
}
static void items_tests() {
    build_level();
    static std::vector<uint8_t> items(8 * tomb::ITEM_STRIDE, 0);
    const auto item = [&](int i) { return items.data() + static_cast<size_t>(i) * tomb::ITEM_STRIDE; };
    const auto lay = [&](int i, int object, int room, int xi, int zi, int next) {
        put<int16_t>(item(i), tomb::ITEM_OBJECT, static_cast<int16_t>(object));
        put<int16_t>(item(i), tomb::ITEM_ROOM, static_cast<int16_t>(room));
        put<int32_t>(item(i), tomb::ITEM_POS_X, wx(room, xi));
        put<int32_t>(item(i), tomb::ITEM_POS_Z, wz(zi));
        put<int16_t>(item(i), tomb::ITEM_NEXT_ITEM, static_cast<int16_t>(next));
    };
    const auto list = [](int room, int first) { put<int16_t>(g_rooms + room * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, static_cast<int16_t>(first)); };
    lay(0, item_of(trmap::kItemKey), 0, 1, 1, 1);
    lay(1, item_of(trmap::kItemMedipack), 0, 1, 1, 2);
    lay(2, item_of(trmap::kItemWeapon), 0, 3, 6 - 1, -1);
    lay(3, item_of(trmap::kItemAmmo), 0, 1, 1, -1);
    lay(4, item_of(trmap::kItemMedipack), 3, 1, 1, -1);
    list(0, 0);
    list(1, -1);
    list(2, -1);
    list(3, 4);
    game_memory(g_rooms, 4, g_fd, items.data());
    const auto mark = [&](int i) {
        for (const trmap::Mark& m : view().marks)
            if (m.item == i) return m;
        return trmap::Mark();
    };
    put<int32_t>(g_base, tomb::now->level_number, 4);
    g_timer = 0;
    stand(0, wx(0, 1), 0, wz(1));
    ticks();
    check(view().marks.size() == 3, "three things lie about; not what an enemy has, nor what is in the unused half of a flip map");
    check(trmap::mark_shown(mark(0)) && trmap::mark_shown(mark(1)) && mark(0).sub == trmap::kItemKey && mark(1).sub == trmap::kItemMedipack, "the two before her are shown");
    check(mark(2).item == 2 && !trmap::mark_shown(mark(2)), "the one she has not seen is not");

    Shown big("map");
    big.v.shown(big.v.user, 1);
    big.draw(640, 360, 1000);
    const auto with = big.pix;
    g_rows.at("items").value = 0;
    check(big.draw(640, 360, 1016) && big.pix != with, "switched off: the map is drawn again, without them");
    const auto without = big.pix;
    g_rows.at("marks").value = 0;
    big.draw(640, 360, 1032);
    check(big.pix == without, "(there are no other markers here)");
    g_rows.at("items").value = 1;
    check(big.draw(640, 360, 1048) && big.pix == with, "on again, also without the other markers");
    g_rows.at("marks").value = 1;

    list(0, 1);                                         // as the game does when she picks the key up
    put<int16_t>(item(0), tomb::ITEM_NEXT_ITEM, -1);
    put<uint16_t>(item(0), tomb::ITEM_FLAGS, tomb::ITEM_STATUS_MASK);
    ticks(10);
    check(mark(0).item == -1 && trmap::mark_shown(mark(1)), "picked up: gone from the map, the other one stays");
    put<uint16_t>(item(1), tomb::ITEM_FLAGS, tomb::ITEM_STATUS_MASK);
    ticks(10);
    check(mark(1).item == -1, "invisible but still in the list: gone too");
    put<int16_t>(item(2), tomb::ITEM_NEXT_ITEM, 3);
    ticks(10);
    check(trmap::mark_shown(mark(3)) && mark(3).found_ms != 0 && !trmap::mark_shown(mark(2)), "an enemy drops something where she has been: there it is");
    const unsigned version = level::now().version;
    ticks(30);
    check(level::now().version == version, "nothing new: nothing to draw");
    for (int s = 0; s <= trmap::kItemSecret; ++s) {
        const int o = item_of(s);
        int sub = -1;
        if (o >= 0) check(trmap::mark_kind(o, &sub) == trmap::kMarkItem && sub == s, "each sort is known by its objects");
    }

    // Vehicles: 5 beside her, 6 where she has not been, 7 an enemy's snowmobile (II).
    const int16_t vehicle = first_of(trmap::kMarkVehicle);
    check((vehicle < 0) == (tomb::now->bit == TRML_GAME_TR1) && (vehicle < 0) == !tomb::now->vehicle, "II and III have vehicles");
    if (vehicle < 0) return;
    const bool second = tomb::now->bit == TRML_GAME_TR2;
    for (const int o : second ? std::vector<int>{13, 14} : std::vector<int>{14, 15, 16, 17, 19}) check(trmap::mark_kind(o, nullptr) == trmap::kMarkVehicle, "each vehicle is known");
    for (const int o : second ? std::vector<int>{12, 15, 51, 52} : std::vector<int>{13, 18, 20}) check(trmap::mark_kind(o, nullptr) == 0, "an enemy's, or a gun that stays where it is, is not");
    lay(5, vehicle, 0, 1, 1, 6);
    lay(6, vehicle, 0, 3, 6 - 1, second ? 7 : -1);
    lay(7, 51, 0, 1, 1, -1);
    list(0, 5);
    ticks(10);
    check(trmap::mark_shown(mark(5)) && mark(5).found_ms != 0 && !trmap::mark_urgent(mark(5)) && mark(6).item == 6 && !trmap::mark_shown(mark(6)), "a vehicle she has seen is shown, another is not");
    big.draw(640, 360, 2000);
    const auto parked = big.pix;
    for (const char* row : {"marks", "items", "dangers"}) g_rows.at(row).value = 0;
    big.draw(640, 360, 2016);
    check(big.pix == parked, "it does not go by the other switches");
    g_rows.at("vehicles").value = 0;
    check(big.draw(640, 360, 2032) && big.pix != parked, "but by its own");
    for (const char* row : {"marks", "items", "dangers", "vehicles"}) g_rows.at(row).value = 1;
    const unsigned still = level::now().version;
    put<int32_t>(item(5), tomb::ITEM_POS_Y, 40);
    ticks(30);
    check(level::now().version == still, "a boat that rocks on the water: nothing to draw");
    put<int32_t>(item(5), tomb::ITEM_POS_Y, 0);
    put<int16_t>(g_base, tomb::now->vehicle, 5);
    ticks(10);
    check(mark(5).item == 5 && !trmap::mark_shown(mark(5)), "while she rides it, it is not shown");
    stand(0, wx(0, 5), 0, wz(3));
    put<int32_t>(item(5), tomb::ITEM_POS_X, wx(0, 5));
    put<int32_t>(item(5), tomb::ITEM_POS_Z, wz(3));
    ticks(10);
    const uint32_t found = mark(5).found_ms;
    put<int16_t>(g_base, tomb::now->vehicle, -1);
    ticks(10);
    check(trmap::mark_shown(mark(5)) && mark(5).x == wx(0, 5) && mark(5).z == wz(3) && mark(5).found_ms == found, "she gets off: it is where she left it, and not new");
    if (!second) return;
    check(mark(7).item == -1, "an enemy's snowmobile is not on the map");
    put<int16_t>(item(7), tomb::ITEM_OBJECT, 13);
    put<uint16_t>(item(7), tomb::ITEM_FLAGS, 4);       // (as the game leaves it)
    ticks(10);
    check(trmap::mark_shown(mark(7)), "the enemy is dead: now it is");
}

// Floors that give a secret (I, III): (5, 4) of room 0, seen from (5, 3), number 3; one in the unused half of the flip map, number 1.
static void secrets_tests() {
    check((tomb::now->secrets == 0) == (tomb::now->bit == TRML_GAME_TR2), "in II secrets are things to pick up");
    check(g_rows.at("secrets").value == 0 && g_rows.at("dangers").value == 1, "the secrets are off until she who plays wants them, the dangers on");
    g_rows.at("secrets").value = 1;
    check(g_rows.count("secrets") == 1 && (g_rows.count("vehicles") == 1) == (tomb::now->bit != TRML_GAME_TR1), "a switch for the secrets; one for the vehicles where there are any");
    build_level();
    const uint16_t trigger[6] = {0x8004, 0, 0x8000 | 10 << 10 | 3, 0x8004, 0, 0x8000 | 10 << 10 | 1};
    memcpy(g_fd + 20, trigger, sizeof trigger);
    set_sector(0, 5, 4, 0, -16, 255, 255, 20);
    set_sector(3, 3, 3, 0, -16, 255, 255, 23);
    static std::vector<uint8_t> items(tomb::ITEM_STRIDE, 0);
    for (int i = 0; i < 4; ++i) put<int16_t>(g_rooms + i * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, -1);
    game_memory(g_rooms, 4, g_fd, items.data());
    const auto taken = [](int bits) { if (tomb::now->secrets) put<uint16_t>(g_base, tomb::now->secrets, static_cast<uint16_t>(bits)); };
    taken(0);
    put<int32_t>(g_base, tomb::now->level_number, 6);
    put<int32_t>(g_base, tomb::now->flip_status, 0);
    g_timer = 0;
    stand(0, wx(0, 1), 0, wz(1));
    ticks();
    check(trmap::secrets_seen(view()) == 0, "not seen yet");
    stand(0, wx(0, 5), 0, wz(3));
    ticks();
    Shown big("map");
    big.v.shown(big.v.user, 1);
    big.draw(640, 360, 1000);
    const auto with = big.pix;
    g_rows.at("secrets").value = 0;
    big.draw(640, 360, 1016);
    const auto without = big.pix;
    g_rows.at("secrets").value = 1;
    if (!tomb::now->secrets) {
        check(trmap::secrets_seen(view()) == 0 && with == without, "II: such a floor does nothing, and is like the others");
        return;
    }
    check(trmap::secrets_seen(view()) == 1u << 3 && view().secrets_found == 0, "seen: only the one in use, still to be found");
    check(with != without, "it has a colour of its own, until it is switched off");
    big.draw(640, 360, 1032);
    check(big.pix == with, "and on again");
    taken(1 << 3);
    ticks();
    check(view().secrets_found == 1u << 3 && big.draw(640, 360, 1048) && big.pix == without, "she steps on it: a floor like the others, at once, and no line in the key");
    const unsigned version = level::now().version;
    ticks(30);
    check(level::now().version == version, "nothing new: nothing to draw");
    taken(0);
    ticks();
    check(big.draw(640, 360, 1064) && big.pix == with, "an older save loaded: to be found again");

    // The unused half comes into use: the game swaps the two rooms.
    uint8_t a[tomb::ROOM_SIZE];
    uint8_t *one = g_rooms + tomb::ROOM_SIZE, *three = g_rooms + 3 * tomb::ROOM_SIZE;
    const auto sectors = [](uint8_t* r) { uint8_t* p; memcpy(&p, r + tomb::ROOM_SECTORS, sizeof p); return p; };
    uint8_t *of_one = sectors(one), *of_three = sectors(three);
    memcpy(a, one, sizeof a);
    put(one, tomb::ROOM_SECTORS, of_three);
    put(three, tomb::ROOM_SECTORS, of_one);
    put<int32_t>(g_base, tomb::now->flip_status, 1);
    ticks();
    const trmap::Level L = view();
    check(L.rooms[1].secret[3 + 3 * 7] == 1 && L.rooms[3].secret[3 + 3 * 7] == trmap::kNoSecret, "a flip map brings its own");
    put(one, tomb::ROOM_SECTORS, of_one);
    put(three, tomb::ROOM_SECTORS, of_three);
    put<int32_t>(g_base, tomb::now->flip_status, 0);
    ticks();
    check(view().rooms[1].secret[3 + 3 * 7] == trmap::kNoSecret, "and takes it away again");
}

// Floors that kill: (5, 2) of room 0 itself, (5, 4) has spikes, both seen from (5, 3); spikes in room 1 over the hole into room 2, on
// its floor; others where they do not count.
static void dangers_tests() {
    // On the ground red is what kills: a locked door is red, a trapdoor is not, whatever opens it, on the map and in its key.
    for (const uint8_t kind : {trmap::kMarkDoor, trmap::kMarkHatch})
        for (const uint8_t lock : {trmap::kLockOther, trmap::kLockLever, trmap::kLockPuzzle, trmap::kLockKey})
            for (const bool key : {false, true}) {
                trmap::Level one;
                trmap::Mark m;
                m.kind = kind;
                m.lock = lock;
                m.found = true;
                one.marks.push_back(m);
                std::vector<uint32_t> pix(64 * 64, 0xFF000000);
                trmap::MarkView v;
                v.ox = v.oy = 32;
                v.ppu = 40.0 / 1024;
                v.show.marks = true;
                if (key) trmap::mark_icon(pix.data(), 64, 64, 32, 32, 10, m);
                else trmap::paint_marks(one, v, pix.data(), 64, 64);
                const auto part = [](uint32_t c, int shift) { return static_cast<int>(c >> shift & 0xFF); };
                const auto red = std::count_if(pix.begin(), pix.end(), [&](uint32_t c) { return part(c, 16) > 120 && part(c, 16) > 2 * part(c, 8) && part(c, 16) > 2 * part(c, 0); });
                const auto drawn = std::count_if(pix.begin(), pix.end(), [&](uint32_t c) { return part(c, 16) > 120; });
                check(drawn > 20 && (kind == trmap::kMarkDoor ? red > 20 : red == 0), "a locked door is red, a trapdoor never");
            }

    build_level();
    const uint16_t kills[4] = {0x0005, 0x8004, 0, 0x8000 | 10 << 10 | 2};   // (and a trigger after it)
    memcpy(g_fd + 30, kills, sizeof kills);
    set_sector(0, 5, 2, 0, -16, 255, 255, 30);
    set_sector(3, 3, 3, 0, -16, 255, 255, 30);
    static std::vector<uint8_t> items(8 * tomb::ITEM_STRIDE, 0);
    const auto lay = [&](int i, int room, int xi, int zi, int y, int next, int flags = 0) {
        uint8_t* it = items.data() + static_cast<size_t>(i) * tomb::ITEM_STRIDE;
        put<int16_t>(it, tomb::ITEM_OBJECT, tomb::now->spikes);
        put<int16_t>(it, tomb::ITEM_ROOM, static_cast<int16_t>(room));
        put<int32_t>(it, tomb::ITEM_POS_X, wx(room, xi));
        put<int32_t>(it, tomb::ITEM_POS_Y, y);
        put<int32_t>(it, tomb::ITEM_POS_Z, wz(zi));
        put<uint16_t>(it, tomb::ITEM_FLAGS, static_cast<uint16_t>(flags));
        put<int16_t>(it, tomb::ITEM_NEXT_ITEM, static_cast<int16_t>(next));
    };
    const auto list = [](int room, int first) { put<int16_t>(g_rooms + room * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, static_cast<int16_t>(first)); };
    lay(0, 0, 5, 4, 0, 1);
    lay(1, 0, 5, 1, -3000, 2);                          // up on a wall
    lay(2, 0, 1, 1, 0, 3, tomb::ITEM_STATUS_MASK);      // invisible
    lay(3, 0, 5, 2, 0, -1);                             // on the floor that kills anyway
    lay(4, 1, 2, 3, 2048, -1);
    lay(5, 3, 1, 1, 0, -1);                             // in the unused half
    list(0, 0);
    list(1, 4);
    list(2, -1);
    list(3, 5);
    game_memory(g_rooms, 4, g_fd, items.data());
    put<int32_t>(g_base, tomb::now->level_number, 7);
    put<int32_t>(g_base, tomb::now->flip_status, 0);
    g_timer = 0;
    stand(0, wx(0, 1), 0, wz(1));
    ticks();
    const trmap::Level L = view();
    const auto at = [&](int r, int xi, int zi) { return L.rooms[r].danger[zi + xi * kNz[r]]; };
    check(at(0, 5, 2) == trmap::kDeadly && at(0, 5, 4) == trmap::kSpikes, "a floor that kills, and one with spikes");
    check(at(0, 5, 1) == 0 && at(0, 1, 1) == 0 && at(3, 1, 1) == 0, "not those on a wall, invisible or in the unused half");
    check(at(1, 2, 3) == 0 && at(2, 2, 3) == trmap::kSpikes, "over a hole: the floor below has them");
    check(trmap::dangers_seen(L) == 0, "not seen yet");
    stand(0, wx(0, 5), 0, wz(3));
    ticks();
    check((trmap::dangers_seen(view()) & 6) == 6, "both seen");
    check(L.rooms[0].secret[2 + 5 * 7] == (tomb::now->secrets ? 2 : trmap::kNoSecret), "what comes after it is read too");

    g_rows.at("secrets").value = 0;
    Shown big("map"), small("minimap");
    big.v.shown(big.v.user, 1);
    big.draw(640, 360, 1000);
    small.draw(158, 158, 1000);
    const auto with = big.pix, with_small = small.pix;
    g_rows.at("dangers").value = 0;
    check(big.draw(640, 360, 1100) && big.pix != with && small.draw(158, 158, 1100) && small.pix != with_small, "switched off: like the others, on both");
    g_rows.at("dangers").value = 1;
    check(big.draw(640, 360, 1200) && big.pix == with, "and on again");
    // Red and purple, in the middle of their blocks (32 blocks are as high as the map; she is in its middle).
    const auto colour = [&](int zi) { return big.pix[static_cast<size_t>(180 - (zi - 3) * 360 / 32 + 1) * 640 + 320 + 1]; };
    const auto part = [](uint32_t c, int shift) { return static_cast<int>(c >> shift & 0xFF); };
    check(part(colour(2), 16) > 2 * part(colour(2), 8) && part(colour(2), 16) > 2 * part(colour(2), 0), "what kills is red");
    check(part(colour(4), 0) > part(colour(4), 8) + 40 && part(colour(4), 16) > part(colour(4), 8) + 40, "the spikes are purple");
}

// What is written on the floors: currents in room 1 (water; its floor in two boxes, blocks 6 to 8 of row 1 and block 8 of rows 2 to 5, with
// the camera in the far corner of the second), traps in room 0.
static void letters_tests() {
    const bool first = tomb::now->bit == TRML_GAME_TR1, straight = !tomb::now->boxes;
    check(g_rows.at("letters").value == 1 && g_rows.at("dangers").value == 1, "the letters and arrows are on from the start");
    g_rows.at("secrets").value = 1;
    build_level();
    const uint16_t fd[] = {0x8004, 0, 0x8000 | 2 << 10 | 1, 0x8804, 0, 0x8000 | 2 << 10 | 1, 0x8004, 0, 0x8000 | 10 << 10 | 5};
    memcpy(g_fd + 40, fd, sizeof fd);                   // [40] a current to camera 1, [43] the same in a trigger that does nothing, [46] secret 5
    for (const int xi : {1, 2, 3}) set_sector(1, xi, 1, 0, -16, 255, 255, 40);
    set_sector(1, 3, 5, 0, -16, 255, 255, 40);
    set_sector(1, 1, 2, 0, -16, 255, 255, 43);
    set_sector(0, 5, 1, 0, -16, 255, 255, 40);          // in the dry
    set_sector(0, 5, 2, 0, -16, 255, 255, 46);
    static uint8_t cameras[2 * tomb::CAMERA_STRIDE] = {}, boxes[2 * tomb::BOX_STRIDE] = {};
    put<int32_t>(cameras + tomb::CAMERA_STRIDE, 0, 8 * 1024 + 512);
    put<int32_t>(cameras + tomb::CAMERA_STRIDE, 8, 5 * 1024 + 512);
    put<int16_t>(cameras + tomb::CAMERA_STRIDE, tomb::CAMERA_BOX, 1);
    const int sides[2][4] = {{1, 2, 6, 9}, {2, 6, 8, 9}};                   // z0, z1, x0, x1
    for (int b = 0; b < 2; ++b)
        for (int i = 0; i < 4; ++i) put<int32_t>(boxes + b * tomb::BOX_STRIDE, 4 * i, first ? sides[b][i] * 1024 - (i & 1) : sides[b][i]);
    put<int16_t>(boxes, tomb::BOX_OVERLAP, 0);
    put<int16_t>(boxes + tomb::BOX_STRIDE, tomb::BOX_OVERLAP, 1);
    static uint16_t overlaps[] = {0x8001, 0x8000};
    static int16_t zones[] = {7, 7};
    for (int xi = 1; xi <= 3; ++xi)
        for (int zi = 1; zi <= 5; ++zi) put<uint16_t>(sector(1, xi, zi), tomb::SECTOR_BOX, zi == 1 ? 0 : xi == 3 ? 1 : tomb::NO_BOX);

    // Items of room 0: 0 a blade over (5, 3), 1 one that falls on her at (5, 4), 2 a floor that falls at (3, 5), 3 a spindle at (2, 1) that goes
    // east and west, 4 spikes at (5, 5); in the unused half: 5.
    static std::vector<uint8_t> items;
    items.assign(8 * tomb::ITEM_STRIDE, 0);
    const auto item = [&](int i) { return items.data() + static_cast<size_t>(i) * tomb::ITEM_STRIDE; };
    const auto trap = [](int sort) {
        for (const tomb::Trap& t : tomb::now->traps)
            if (t.count && t.sort == sort) return t.first;
        return int16_t(-1);
    };
    check((trap(tomb::kTrapLane) < 0) == first && trap(tomb::kTrapFixed) > 0 && trap(tomb::kTrapOnce) > 0, "the sorts of traps");
    const auto lay = [&](int i, int object, int room, int xi, int zi, int y, int next) {
        put<int16_t>(item(i), tomb::ITEM_OBJECT, static_cast<int16_t>(object));
        put<int16_t>(item(i), tomb::ITEM_ROOM, static_cast<int16_t>(room));
        put<int32_t>(item(i), tomb::ITEM_POS_X, wx(room, xi));
        put<int32_t>(item(i), tomb::ITEM_POS_Y, y);
        put<int32_t>(item(i), tomb::ITEM_POS_Z, wz(zi));
        put<int16_t>(item(i), tomb::ITEM_NEXT_ITEM, static_cast<int16_t>(next));
    };
    lay(0, trap(tomb::kTrapFixed), 0, 5, 3, -2048, 1);
    lay(1, trap(tomb::kTrapOnce), 0, 5, 4, -2048, 2);
    lay(2, tomb::now->slab, 0, 3, 5, 0, 3);
    lay(3, trap(tomb::kTrapLane), 0, 2, 1, 0, 4);
    put<int16_t>(item(3), tomb::ITEM_ROT_Y, 0x4000);
    lay(4, tomb::now->spikes, 0, 5, 5, 0, -1);
    lay(5, trap(tomb::kTrapFixed), 3, 1, 1, 0, -1);
    for (int r = 0; r < 4; ++r) put<int16_t>(g_rooms + r * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, static_cast<int16_t>(r == 0 ? 0 : r == 3 ? 5 : -1));
    game_memory(g_rooms, 4, g_fd, items.data());
    current_memory(cameras, boxes, overlaps, zones, 2);
    put<int32_t>(g_base, tomb::now->level_number, 12);
    put<int32_t>(g_base, tomb::now->flip_status, 0);
    g_timer = 0;
    stand(1, wx(1, 2), 0, wz(3));
    ticks();

    const trmap::Level L = view();
    const auto flow = [&](int xi, int zi) { return L.rooms[1].flow[zi + xi * kNz[1]]; };
    bool t = true;
    const auto to = [&](int xi, int zi, int angle) { return flow(xi, zi) >= 0 && std::abs(static_cast<int16_t>(flow(xi, zi) - angle)) < 40; };   // (the last unit of a box is its 1023rd)
    check(to(1, 1, straight ? 4836 : 0x4000), "a current: straight to its camera, or by the boxes, first along the row");
    check(to(2, 1, straight ? 2555 : 0x4000) && to(3, 1, 0), "the next ones: the same, then up");
    check(flow(3, 5) == -1 && flow(1, 2) == -1 && flow(2, 3) == -1, "none where the camera is, by a trigger that does nothing, or without one");
    check(trmap::flow_at(L, 1, 1 + 1 * 7, &t) == flow(1, 1) && !t && trmap::flow_at(L, 0, 1 + 5 * 7, &t) == -1, "only in water does it push her");
    check(trmap::floors_seen(L) >> trmap::kKeyFlow & 1, "in the key");
    {
        trmap::Level Q = L;
        const int k = 3 + 2 * 7;
        check(trmap::flow_at(Q, 1, k, &t) == -1 && !t, "a hole");
        Q.rooms[1].trap[k] = 1;
        check(trmap::flow_at(Q, 1, k, &t) == -1 && t, "with a floor that falls high over it: a trap");
    }
    if (!straight) {
        int x = 0, z = 0;
        trmap::Currents c = {cameras, boxes, overlaps, zones, 2};
        zones[0] = 6;
        check(!trmap::current_target(c, wx(1, 1), wz(1), 0, 1, &x, &z), "boxes a swimmer cannot go between: no way");
        zones[0] = 7;
        check(trmap::current_target(c, wx(1, 1), wz(1), 0, 1, &x, &z) && std::abs(x - wx(1, 3)) <= 1 && std::abs(z - wz(1)) <= 1, "else to the corner");
        check(!trmap::current_target(c, wx(1, 1), wz(1), 900, 1, &x, &z), "a box that is not there: no way");
    }

    stand(0, wx(0, 5), 0, wz(3));
    ticks();
    stand(0, wx(0, 2), 0, wz(4));
    ticks(20);
    const auto traps = [](std::initializer_list<int> want) {                // (xi * 10 + zi, in order)
        std::vector<uint32_t> w;
        for (const int i : want) w.push_back(static_cast<uint32_t>(i % 10 + i / 10 * kNz[0]));
        return view().traps == w;
    };
    check(first ? traps({35, 53, 54}) : traps({11, 21, 31, 35, 53, 54}), "traps: under the blade, under what falls, the floor that falls, the spindle's way; not in the unused half");
    check(trmap::floors_seen(view()) >> trmap::kKeyTrap & 1, "in the key too");
    const unsigned version = level::now().version;
    put<int32_t>(item(3), tomb::ITEM_POS_X, wx(0, 3));
    ticks(20);
    check(level::now().version == version, "the spindle moves along its way: nothing to draw");

    // The pictures. She is far from what is looked at.
    Shown big("map"), small("minimap");
    big.v.shown(big.v.user, 1);
    const auto pictures = [&](uint64_t now) {
        big.draw(640, 360, now);
        small.draw(158, 158, now);
        return std::pair(big.pix, small.pix);
    };
    const auto with = pictures(1000);
    g_rows.at("letters").value = 0;
    const auto without = pictures(1100);
    check(with.first != without.first && with.second != without.second, "switched off: none, on both");
    // Which blocks are different (32 blocks are as high as the map; she is in its middle).
    const auto written = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int room, int xi, int zi) {
        const double S = 360 / 32.0;
        const int x0 = static_cast<int>(320 + (wx(room, xi) - wx(0, 2)) / 1024.0 * S), y0 = static_cast<int>(180 - (zi - 4) * S);
        int n = 0;
        for (int y = y0 - 4; y <= y0 + 4; ++y)
            for (int x = x0 - 4; x <= x0 + 4; ++x) n += a[static_cast<size_t>(y) * 640 + x] != b[static_cast<size_t>(y) * 640 + x];
        return n > 8;
    };
    const auto here = [&](int room, int xi, int zi) { return written(with.first, without.first, room, xi, zi); };
    check(here(0, 5, 3) && here(0, 5, 4) && here(0, 5, 5) && here(1, 1, 1) && !here(0, 5, 1) && !here(1, 1, 2), "traps, spikes and currents; nothing on the others");
    check(here(0, 5, 2) == (tomb::now->secrets != 0), "and a secret");
    g_rows.at("dangers").value = 0;
    const auto plain = pictures(1200);
    g_rows.at("letters").value = 1;
    const auto safe = pictures(1300);
    check(!written(safe.first, plain.first, 0, 5, 3) && written(safe.first, plain.first, 1, 1, 1), "without the dangers: no T, but the arrows");
    g_rows.at("dangers").value = 1;
    check(pictures(1400) == with, "all on again: as before");

    put<uint16_t>(item(1), tomb::ITEM_FLAGS, tomb::ITEM_STATUS_DONE);
    put<uint16_t>(item(0), tomb::ITEM_FLAGS, tomb::ITEM_STATUS_DONE);
    put<uint16_t>(item(2), tomb::ITEM_FLAGS, tomb::ITEM_STATUS_ACTIVE);
    put<uint16_t>(item(0), tomb::ITEM_BITS, tomb::ITEM_BITS_ALL);
    ticks(10);
    check(first ? traps({53}) : traps({11, 21, 31, 53}), "what has fallen is no trap any more, the blade still is");
    put<uint16_t>(item(0), tomb::ITEM_FLAGS, tomb::ITEM_STATUS_MASK);
    ticks(10);
    check(first ? traps({}) : traps({11, 21, 31}), "nor what is not to be seen");
    current_memory(nullptr, nullptr, nullptr, nullptr, 0);
    g_rows.at("secrets").value = 0;
}

// Bridges and storeys. Room 1 (dry here) has a hole two blocks wide, over room 2, 8 clicks deep: a flat bridge over one of them, a click under
// its edge, one that falls to the north over the other. Another bridge hangs in room 0, 6 clicks up; and one that no trigger names.
static void storeys_tests() {
    build_level();
    for (const int r : {1, 3}) put<uint16_t>(g_rooms + r * tomb::ROOM_SIZE, tomb::ROOM_FLAGS, 0);
    const uint16_t fd[] = {0x8004, 0, 0, 1, 0x8000 | 2};      // a trigger for items 0, 1 and 2
    memcpy(g_fd + 50, fd, sizeof fd);
    for (const int zi : {3, 4}) {
        set_sector(1, 2, zi, 0, -16, 2, 255);
        set_sector(2, 2, zi, 8, 0, 255, 1, 50);
    }
    static std::vector<uint8_t> items;
    items.assign(8 * tomb::ITEM_STRIDE, 0);
    const auto item = [&](int i) { return items.data() + static_cast<size_t>(i) * tomb::ITEM_STRIDE; };
    const auto lay = [&](int i, int object, int room, int xi, int zi, int y, int yaw, int next) {
        put<int16_t>(item(i), tomb::ITEM_OBJECT, static_cast<int16_t>(object));
        put<int16_t>(item(i), tomb::ITEM_ROOM, static_cast<int16_t>(room));
        put<int32_t>(item(i), tomb::ITEM_POS_X, wx(room, xi));
        put<int32_t>(item(i), tomb::ITEM_POS_Y, y);
        put<int32_t>(item(i), tomb::ITEM_POS_Z, wz(zi));
        put<int16_t>(item(i), tomb::ITEM_ROT_Y, static_cast<int16_t>(yaw));
        put<int16_t>(item(i), tomb::ITEM_NEXT_ITEM, static_cast<int16_t>(next));
    };
    const int bridge = tomb::now->bridge;
    lay(0, bridge, 2, 2, 3, 256, 0, 1);
    lay(1, bridge + 2, 2, 2, 4, 0, 0x4000, -1);
    lay(2, bridge, 0, 5, 3, -1536, 0, 3);
    lay(3, bridge, 0, 5, 2, -1536, 0, -1);
    for (int r = 0; r < 4; ++r) put<int16_t>(g_rooms + r * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, static_cast<int16_t>(r == 0 ? 2 : r == 2 ? 0 : -1));
    game_memory(g_rooms, 4, g_fd, items.data());
    put<int32_t>(g_base, tomb::now->level_number, 13);
    put<int32_t>(g_base, tomb::now->flip_status, 0);
    g_timer = 0;
    stand(1, wx(1, 1), 0, wz(3));
    ticks();
    trmap::Level L = view();
    const int flat = 3 + 2 * 7, falls = 4 + 2 * 7;
    const auto deck = [&](int room, int k, int y) { return trmap::deck_at(L, room, k, y); };
    check(L.decks.size() == 5, "each over its hole and in the room below, one in room 0; not the one no trigger names");
    check(deck(1, flat, 0) && deck(1, flat, 0)->y == 256 && deck(2, flat, 256) && !deck(2, flat, 2048), "from above the bridge, from the bottom the floor there");
    check(deck(1, falls, 0) && deck(1, falls, 0)->y_at(512, 0) == 0 && deck(1, falls, 0)->y_at(0, 1023) == 511, "it falls two clicks to the north");
    check(!deck(0, 3 + 5 * 7, 0) && deck(0, 3 + 5 * 7, -1536) && !deck(0, 2 + 5 * 7, -1536), "one overhead is not where she walks");

    // The pictures: the hole is sand where the bridge is.
    Shown big("map"), small("minimap");
    big.v.shown(big.v.user, 1);
    const auto pixel = [&](int room, int xi, int zi) {      // (she is in the middle; 32 blocks are as high as the map)
        const uint32_t c = big.pix[static_cast<size_t>(180 - (zi - 3) * 360 / 32 + 2) * 640 + 320 + (wx(room, xi) - wx(1, 1)) * 360 / 32 / 1024 + 2];
        return std::pair(static_cast<int>(c >> 16 & 0xFF), static_cast<int>(c & 0xFF));
    };
    big.draw(640, 360, 1000);
    check(pixel(1, 2, 3).first > 120 && pixel(1, 2, 3).first > pixel(1, 2, 3).second + 30, "a bridge is a floor");
    put<int16_t>(g_rooms + 2 * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, 1);
    ticks(10);
    check(big.draw(640, 360, 1016) && pixel(1, 2, 3).first < 80, "without it: a hole again, at once");
    put<int16_t>(g_rooms + 2 * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, 0);
    ticks(10);

    // The storeys: she sees the lower room, and goes back up.
    int hers = -1;
    check(trmap::storeys(view(), 0, &hers).size() == 1 && hers == 0, "one storey: nothing to choose");
    stand(2, wx(2, 2), 2048, wz(2));
    ticks();
    stand(1, wx(1, 1), 0, wz(3));
    ticks();
    L = view();
    const std::vector<int> all = trmap::storeys(L, 0, &hers);
    check(all.size() == 2 && hers == 1 && all[0] == 2048 && all[1] == 0, "two: the lower one and hers");
    check(trmap::storeys(L, 2048, &hers).size() == 2 && hers == 0, "from down there: hers and the upper one");
    small.draw(158, 158, 2000);
    const auto hers_small = small.pix;
    big.keys['W'] = 1;                                  // (the keyboard's help, whatever was used before)
    big.draw(640, 360, 1984);
    big.keys['W'] = 0;
    big.v.shown(big.v.user, 0);
    big.v.shown(big.v.user, 1);
    big.draw(640, 360, 2000);
    const auto mine = big.pix;
    big.keys[VK_NEXT] = 3;                              // (pressed)
    check(big.draw(640, 360, 2016) && big.pix != mine, "page down: the other storey");
    big.keys[VK_NEXT] = 1;                              // (held)
    check(!big.draw(640, 360, 2032), "holding it does nothing more");
    const auto lower = big.pix;
    big.keys[VK_NEXT] = 3;
    big.draw(640, 360, 2048);
    check(big.pix == lower, "there is no other further down");
    big.keys[VK_NEXT] = 0;
    small.draw(158, 158, 2100);
    check(small.pix == hers_small, "the minimap stays with her");
    big.keys[VK_PRIOR] = 3;
    check(big.draw(640, 360, 2064) && big.pix == mine, "page up: hers again");
    big.keys[VK_PRIOR] = 0;
    big.keys[VK_SHIFT] = 1;
    big.in.wheel = -1;
    big.draw(640, 360, 2080);
    check(big.pix == lower, "shift and the wheel: the same, without zooming");
    big.keys[VK_SHIFT] = 0;
    big.in.wheel = 0;
    big.keys[VK_SPACE] = 3;
    check(big.draw(640, 360, 2096) && big.pix == mine, "back to Lara: to her storey too");
    big.keys[VK_SPACE] = 0;
    big.in.pad_pressed = big.in.pad_held = 0x100;
    check(big.draw(640, 360, 2112) && big.pix != mine, "LB: down");
    big.in.pad_pressed = big.in.pad_held = 0;
    big.v.shown(big.v.user, 0);
    big.v.shown(big.v.user, 1);
    big.keys['W'] = 1;                                  // (the keyboard's help again)
    big.draw(640, 360, 2128);
    big.keys['W'] = 0;
    big.keys[VK_SPACE] = 3;
    big.draw(640, 360, 2144);
    check(big.pix == mine, "opened again: hers");
}

// Walls to climb and bars, in room 2 (dry), whose sector (2, 3) is open to room 1 above: north of it there is a wall, west of it a floor.
static void climbs_tests() {
    const bool first = tomb::now->bit == TRML_GAME_TR1, third = tomb::now->bit == TRML_GAME_TR3;
    check((g_rows.count("climbs") == 0) == first, "a switch for the walls to climb, but in I");
    build_level();
    for (const int r : {1, 3}) put<uint16_t>(g_rooms + r * tomb::ROOM_SIZE, tomb::ROOM_FLAGS, 0);
    set_sector(2, 2, 4, trmap::kWall, trmap::kWall);
    // [20] north and west, and (last) the bars of III
    g_fd[20] = 0x0006 | (trmap::kClimbNorth | trmap::kClimbWest) << 8;
    g_fd[21] = 0x8013;
    put<uint16_t>(sector(2, 2, 3), tomb::SECTOR_FD_INDEX, 20);
    static std::vector<uint8_t> items;
    items.assign(8 * tomb::ITEM_STRIDE, 0);
    for (int r = 0; r < 4; ++r) put<int16_t>(g_rooms + r * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, -1);
    game_memory(g_rooms, 4, g_fd, items.data());
    put<int32_t>(g_base, tomb::now->level_number, 14);
    put<int32_t>(g_base, tomb::now->flip_status, 0);
    g_timer = 0;
    stand(2, wx(2, 1), 2048, wz(3));
    ticks();
    trmap::Level L = view();
    const int k = 3 + 2 * 7, bars = third ? trmap::kClimbBars : 0, north = first ? 0 : trmap::kClimbNorth, west = first ? 0 : trmap::kClimbWest;
    check(trmap::climb_at(L, 2, k) == north + bars, "the wall to the north, not the open side; the bars in III");
    check(trmap::climb_at(L, 1, k) == north + bars, "from the room above: the ladder ends at its hole");
    check(trmap::climb_at(L, 2, 3 + 1 * 7) == 0 && trmap::climb_at(L, 1, 3 + 1 * 7) == 0, "nothing on the floors beside it");
    const uint32_t key = 1u << trmap::kKeyClimb | 1u << trmap::kKeyBars;
    check((trmap::floors_seen(L) & key) == (first ? 0 : third ? key : 1u << trmap::kKeyClimb), "in the key");
    {
        trmap::Level Q = L;
        Q.rooms[1].door[3 + 1 * 7] = 0;                 // (west of the hole an opening to room 0, whose floor is four clicks up)
        Q.rooms[0].floor[3 + 6 * 7] = Q.rooms[0].ceil[3 + 6 * 7] = 0;
        Q.rooms[0].shape[3 + 6 * 7] = -1;

        check(trmap::climb_at(Q, 1, k) == north + bars, "an opening on the level: no wall there");
        Q.rooms[0].floor[3 + 6 * 7] = -4;
        check(trmap::climb_at(Q, 1, k) == north + west + bars, "a step behind an opening: one more to climb");
        Q.rooms[1].ceil[k] = 5;
        check(trmap::climb_at(Q, 1, k) == north + west, "no room to hang from the bars");
    }
    Shown big("map");
    big.v.shown(big.v.user, 1);
    const auto green = [&] {                            // (she is in the middle; a block is 11 pixels)
        big.draw(1280, 720, 5000);
        int n = 0;
        for (int y = 360 - 6; y < 360 + 6; ++y)
            for (int x = 640 + 6; x < 640 + 17; ++x) {
                const uint32_t c = big.pix[static_cast<size_t>(y) * 1280 + x];
                n += static_cast<int>(c >> 8 & 0xFF) > static_cast<int>(c >> 16 & 0xFF) + 60 && static_cast<int>(c >> 8 & 0xFF) > static_cast<int>(c & 0xFF) + 60;
            }
        return n;
    };
    const int with = green();
    check(first ? with == 0 : with > (third ? 25 : 12), "rungs and bars in the picture");
    if (!first) {
        g_rows.at("climbs").value = 0;
        check(green() == 0, "without them");
        g_rows.at("climbs").value = 1;
    }
    big.v.shown(big.v.user, 0);
}

// Blocks, in room 0. Items: 0 one that she pushes, 1 one as high as the room, 2 the same behind the wall.
static void blocks_tests() {
    check(g_rows.at("pushable").value == 1, "the blocks are on from the start");
    build_level();
    static std::vector<uint8_t> items;
    items.assign(8 * tomb::ITEM_STRIDE, 0);
    const auto item = [&](int i) { return items.data() + static_cast<size_t>(i) * tomb::ITEM_STRIDE; };
    const auto lay = [&](int i, int xi, int zi, int next) {
        put<int16_t>(item(i), tomb::ITEM_OBJECT, static_cast<int16_t>(first_of(trmap::kMarkBlock) + i));
        put<int16_t>(item(i), tomb::ITEM_ROOM, 0);
        put<int32_t>(item(i), tomb::ITEM_POS_X, wx(0, xi));
        put<int32_t>(item(i), tomb::ITEM_POS_Z, wz(zi));
        put<int16_t>(item(i), tomb::ITEM_NEXT_ITEM, static_cast<int16_t>(next));
    };
    const auto mark = [&](int i) {
        for (const trmap::Mark& m : view().marks)
            if (m.item == i) return m;
        return trmap::Mark();
    };
    lay(0, 3, 3, 1);
    lay(1, 1, 5, 2);
    lay(2, 5, 1, -1);
    set_sector(0, 3, 3, -4, -16);
    set_sector(0, 1, 5, trmap::kWall, -4);
    set_sector(0, 5, 1, trmap::kWall, -4);
    for (int r = 0; r < 4; ++r) put<int16_t>(g_rooms + r * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, static_cast<int16_t>(r == 0 ? 0 : -1));
    game_memory(g_rooms, 4, g_fd, items.data());
    put<int32_t>(g_base, tomb::now->level_number, 15);
    put<int32_t>(g_base, tomb::now->flip_status, 0);
    g_timer = 0;
    stand(0, wx(0, 3), 0, wz(1));
    ticks(12);
    check(mark(0).kind == trmap::kMarkBlock && trmap::mark_shown(mark(0)) && !trmap::mark_urgent(mark(0)), "a block she sees");
    check(mark(1).item == 1 && !mark(1).found && mark(2).item == 2 && !mark(2).found, "those she does not");
    stand(0, wx(0, 2), 0, wz(4));
    ticks(12);
    check(mark(1).found && !mark(2).found, "one that is a wall: from the floor beside it, but not through a wall");
    {
        trmap::Level Q = view();
        const std::vector<uint8_t> file = trmap::save_seen(Q);
        trmap::clear_seen(Q);
        check(trmap::load_seen(Q, file.data(), file.size()), "saved and read back");
        int found = 0;
        for (const trmap::Mark& m : Q.marks) found += m.found;
        check(found == 2, "with the blocks she has seen");
    }
    // The picture: stone where it is.
    Shown big("map");
    big.v.shown(big.v.user, 1);
    const auto stone = [&](int xi, int zi) {            // (a point between the arrowheads; she is in the middle)
        const uint32_t c = big.pix[static_cast<size_t>(360 - (zi - 4) * 11.25 + 3) * 1280 + static_cast<size_t>(640 + (xi - 2) * 11.25 + 3)];
        return static_cast<int>(c & 0xFF) > static_cast<int>(c >> 16 & 0xFF) + 15 && static_cast<int>(c >> 16 & 0xFF) > 120;
    };
    big.draw(1280, 720, 1000);
    check(stone(3, 3) && stone(1, 5) && !stone(3, 4) && !stone(5, 1), "drawn where they stand");
    g_rows.at("pushable").value = 0;
    check(big.draw(1280, 720, 1016) && !stone(3, 3) && !stone(1, 5), "without them");
    g_rows.at("pushable").value = 1;

    // She pushes it to the north: it moves, then the floor is a block higher there.
    put<uint16_t>(item(0), tomb::ITEM_FLAGS, tomb::ITEM_STATUS_ACTIVE);
    set_sector(0, 3, 3, 0, -16);
    put<int32_t>(item(0), tomb::ITEM_POS_Z, wz(3) + 30);
    ticks(12);
    check(mark(0).z == wz(3) + 30 && mark(0).used && view().rooms[0].floor[3 + 3 * 7] == 0, "it moves: the map with it, the floor is free");
    put<int32_t>(item(0), tomb::ITEM_POS_Z, wz(4));
    ticks(10);
    put<uint16_t>(item(0), tomb::ITEM_FLAGS, 0);
    set_sector(0, 3, 4, -4, -16);
    ticks(12);
    check(mark(0).z == wz(4) && !mark(0).used && mark(0).found && view().rooms[0].floor[4 + 3 * 7] == -4, "at its new place, at once");
    big.draw(1280, 720, 1032);
    check(!stone(3, 3) && stone(3, 4), "in the picture too");
    const unsigned version = level::now().version;
    ticks(30);
    check(level::now().version == version, "it stands: nothing to draw");
    put<int16_t>(g_rooms, tomb::ROOM_ITEM_LIST, 1);
    ticks(12);
    check(mark(0).item == -1 && mark(1).found, "one that the level takes away is gone");
    big.v.shown(big.v.user, 0);
}

// Traps that have been switched off have no T. In room 0, a trap at (5, 3).
static void off_tests() {
    build_level();
    static std::vector<uint8_t> items;
    items.assign(8 * tomb::ITEM_STRIDE, 0);
    const auto trap = [](int sort) {
        for (const tomb::Trap& t : tomb::now->traps)
            if (t.count && t.sort == sort) return t.first;
        return int16_t(-1);
    };
    put<int16_t>(items.data(), tomb::ITEM_NEXT_ITEM, -1);
    put<int32_t>(items.data(), tomb::ITEM_POS_X, wx(0, 5));
    put<int32_t>(items.data(), tomb::ITEM_POS_Z, wz(3));
    for (int r = 0; r < 4; ++r) put<int16_t>(g_rooms + r * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, static_cast<int16_t>(r == 0 ? 0 : -1));
    game_memory(g_rooms, 4, g_fd, items.data());
    put<int32_t>(g_base, tomb::now->flip_status, 0);
    stand(0, wx(0, 5), 0, wz(2));
    // A level where that is the trap, and a floor with a trigger that works on it (the item a switch is about comes before).
    int number = 16;
    enum { kTrigger = 0, kSwitch = 2, kAnti = 9 };
    const auto level = [&](int sort, int type, bool once) {
        put<int16_t>(items.data(), tomb::ITEM_OBJECT, trap(sort));
        uint16_t* p = &g_fd[24];
        *p++ = static_cast<uint16_t>(0x8004 | type << 8);
        *p++ = static_cast<uint16_t>(0x3E00 | (once ? 0x100 : 0));
        if (type == kSwitch) *p++ = 5;
        *p++ = 0x8000;
        put<uint16_t>(sector(0, 1, 1), tomb::SECTOR_FD_INDEX, 24);
        put<int32_t>(g_base, tomb::now->level_number, number ^= 1);
        g_timer = 0;
        ticks();
    };
    const auto here = [&](int bits, int timer, int status) {
        put<uint16_t>(items.data(), tomb::ITEM_BITS, static_cast<uint16_t>(bits));
        put<int16_t>(items.data(), tomb::ITEM_TIMER, static_cast<int16_t>(timer));
        put<uint16_t>(items.data(), tomb::ITEM_FLAGS, static_cast<uint16_t>(status));
        ticks(11);
        return view().traps.size() == 1;
    };
    level(tomb::kTrapFixed, kSwitch, false);
    check(here(0, 0, 0), "a trap that waits for her");
    check(here(0x3E00, 0, 2), "it is on");
    check(!here(0, 0, 2) && !here(0x0600, 0, 2) && !here(0, 0, 4), "a lever has switched it off");
    check(here(0x3E00, 0, 2), "on again");
    check(here(0x3E00, 60, 2) && here(0x3E00, -1, 2), "on for a while: then it waits for her again");
    check(here(0x3F00, 0, 2), "on for good");
    check(here(0x4000, 0, 2), "on as the level begins");
    check(!here(0x7E00, 0, 2) && !here(0x7E00, 90, 2), "that one switched off, for good or for a while");
    check(here(0x7E00, -1, 2), "the while is over");
    level(tomb::kTrapFixed, kAnti, false);
    check(here(0x3E00, 0, 2) && here(0, 0, 2), "off because she has walked away: it will be on when she comes back");
    level(tomb::kTrapFixed, kAnti, true);
    check(here(0x3E00, 0, 2) && !here(0, 0, 2), "off once and for all");
    level(tomb::kTrapFixed, kTrigger, false);
    check(here(0, 0, 0) && here(0x3E00, 0, 2), "only a trigger that switches it on");
    if (tomb::now->bit == TRML_GAME_TR1) return;
    level(tomb::kTrapFan, kTrigger, false);
    check(here(0, 0, 0) && here(0x3E00, 0, 2) && !here(0x3F00, 0, 2), "a fan: a trigger that works only once stops it");
    level(tomb::kTrapAlways, kSwitch, false);
    check(here(0x3E00, 0, 2) && here(0, 0, 2), "one that nothing switches off");
}

// The player's own pins: put, changed and taken away on the big map, shown on both, kept in the level's file.
static void pins_tests() {
    check(g_rows.at("pins").value == 1, "the pins are on from the start");
    build_level();
    static std::vector<uint8_t> items;
    items.assign(8 * tomb::ITEM_STRIDE, 0);
    for (int r = 0; r < 4; ++r) put<int16_t>(g_rooms + r * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, -1);
    game_memory(g_rooms, 4, g_fd, items.data());
    put<int32_t>(g_base, tomb::now->level_number, 18);
    put<int32_t>(g_base, tomb::now->flip_status, 0);
    g_timer = 0;
    stand(2, wx(2, 2), 2048, wz(2));
    ticks();
    stand(1, wx(1, 1), 0, wz(3));
    ticks();
    const auto pins = [] { return *level::now().pins; };
    using Pins = std::vector<trmap::Pin>;
    check(pins().empty(), "none as a level begins");

    Shown big("map"), small("minimap");
    big.v.shown(big.v.user, 1);
    uint64_t clock = 1000;
    const auto press = [&](int key) {                   // (and lets it go)
        big.keys[key] = 3;
        const bool drew = big.draw(640, 360, clock += 16);
        big.keys[key] = 0;
        return drew;
    };
    const auto button = [&](uint32_t b) {
        big.in.pad_pressed = big.in.pad_held = b;
        big.draw(640, 360, clock += 16);
        big.in.pad_pressed = big.in.pad_held = 0;
    };
    const auto minimap = [&] {
        small.draw(158, 158, clock += 100);
        return small.pix;
    };
    big.keys['W'] = 1;                                  // (the keyboard's help)
    big.draw(640, 360, clock);
    big.keys['W'] = 0;
    press(VK_SPACE);
    const auto none = big.pix, none_small = minimap();
    check(!press(VK_DELETE) && pins().empty(), "nothing there to take away");
    const trmap::Pin hers = {wx(1, 1), 0, wz(3), trmap::kPinAgain};
    check(press('P') && pins() == Pins{hers} && big.pix != none, "P: one where she is, the middle of the map as it opens; there at once, though the game stands still");
    const auto one_small = minimap();
    check(one_small != none_small, "on the minimap too");
    big.keys['P'] = 1;
    check(!big.draw(640, 360, clock += 16) && pins() == Pins{hers}, "holding it does nothing more");
    big.keys['P'] = 0;
    for (const int kind : {1, 2, 3, 0}) {
        const auto before = big.pix;
        press('P');
        check(pins().size() == 1 && pins()[0].kind == kind && big.pix != before, "again on it: the next symbol");
    }

    // Somewhere else: half a second to the east.
    big.keys['D'] = 1;
    big.in.dt = 0.1f;
    for (int i = 0; i < 3; ++i) big.draw(640, 360, clock += 16);
    big.keys['D'] = 0;
    big.in.dt = 0.016f;
    press(VK_RETURN);
    check(pins().size() == 2 && pins()[1].x > wx(1, 1) + 3 * 1024 && pins()[1].z == wz(3) && pins()[1].y == 0, "a second one in the middle of the map, by Enter; where there is no floor, at her height");
    button(0x4000);
    check(pins()[1].kind == 1 && pins()[0] == hers, "X on the pad: the next symbol, of that one");
    button(0x8000);
    check(pins() == Pins{hers}, "Y: it is gone, the other is still there");

    // On the lower storey, on the same place as hers.
    press(VK_SPACE);
    press(VK_NEXT);
    press('P');
    check(pins().size() == 2 && pins()[1].y == 2048 && pins()[1].x == hers.x && pins()[0] == hers, "looking at the lower storey: another one, at that height");
    press(VK_DELETE);
    check(pins() == Pins{hers}, "taken away: that one, not the one above");
    press(VK_PRIOR);

    // The switch.
    press(VK_SPACE);
    g_rows.at("pins").value = 0;
    big.draw(640, 360, clock += 16);
    press('P');
    check(pins() == Pins{hers} && minimap() == none_small, "switched off: not to be seen nor changed");
    g_rows.at("pins").value = 1;
    big.draw(640, 360, clock += 16);
    check(minimap() == one_small, "on again: there it is");

    // Closing the map keeps them in the level's file; another level has its own.
    ticks(2);
    big.v.shown(big.v.user, 0);
    ticks(2);
    put<int32_t>(g_base, tomb::now->level_number, 19);
    g_timer = 0;
    ticks();
    check(pins().empty(), "another level: none");
    put<int32_t>(g_base, tomb::now->level_number, 18);
    g_timer = 5000;
    ticks();
    check(pins() == Pins{hers}, "back in the first: from its file");
    g_timer = 0;
    ticks();
    check(pins().empty(), "started again: none");

    // No more than there is room for.
    Pins many;
    for (size_t i = 0; i < trmap::kMostPins; ++i) many.push_back({wx(1, 1) + 1024 * 40, 0, wz(3) + static_cast<int>(i), 0});
    level::set_pins(many);
    big.v.shown(big.v.user, 1);
    press('P');
    check(pins() == many, "one more than there can be is not put");
    level::set_pins({});
    big.v.shown(big.v.user, 0);
    ticks(2);

    // Round the minimap: those that want something are pointers on its rim, the others are not there.
    trmap::MarkView v;
    v.ox = v.oy = 50;
    v.clip = 44.5;
    v.ppu = 0.01;
    v.icon = 6;
    const auto drawn = [&](trmap::Pin p) {
        std::vector<uint32_t> pix(100 * 100, 0);
        trmap::paint_pins({p}, v, pix.data(), 100, 100);
        int n = 0, out = 0;
        for (int y = 0; y < 100; ++y)
            for (int x = 0; x < 100; ++x)
                if (pix[static_cast<size_t>(y) * 100 + x] >> 24 > 40) ++n, out += std::hypot(x + 0.5 - 50, y + 0.5 - 50) > 50;
        check(!out, "nothing outside the minimap");
        return n;
    };
    const int whole = drawn({0, 0, 0, trmap::kPinDone});
    check(whole > 120 && drawn({3900, 0, 0, trmap::kPinDone}) == 0 && drawn({9000, 0, 9000, trmap::kPinNothing}) == 0, "one that is done with: only inside");
    const int far_off = drawn({9000, 0, 0, trmap::kPinAgain});
    check(far_off > 20 && far_off < whole * 2 / 3 && drawn({0, 0, 3500, trmap::kPinCareful}) > 20, "one to come back to: a pointer; also when only its head is outside");
}

// Enemies and allies. Items: 0 and 1 in room 0, 2 in room 1, 3 in room 2 under a hole of room 1, 4 the trapdoor over it.
static void beings_tests() {
    const bool first = tomb::now->bit == TRML_GAME_TR1, second = tomb::now->bit == TRML_GAME_TR2, third = tomb::now->bit == TRML_GAME_TR3;
    check(g_rows.at("beings").value == 1 && !tomb::now->friends[0].count == first, "they are on from the start; the first game has no allies");
    constexpr int kFoe = 20;                            // (an animal in all three)
    const auto object = [](int o) { return g_base + tomb::now->objects + static_cast<size_t>(o) * tomb::OBJECT_STRIDE; };
    std::vector<int> alive = {kFoe};
    for (const tomb::Friend& f : tomb::now->friends)
        for (int i = 0; i < f.count; ++i) alive.push_back(f.first + i);
    for (const int o : alive) put<uint16_t>(object(o), tomb::OBJECT_FLAGS, 3);
    put<uint16_t>(object(kFoe + 1), tomb::OBJECT_FLAGS, 1);
    put<uint16_t>(object(0), tomb::OBJECT_FLAGS, 3);    // (she is alive too)

    build_level();
    set_sector(1, 2, 3, 0, -16, 2, 255);
    set_sector(2, 2, 3, 4, 0, 255, 1);
    static std::vector<uint8_t> items;
    items.assign(8 * tomb::ITEM_STRIDE, 0);
    const auto item = [&](int i) { return items.data() + static_cast<size_t>(i) * tomb::ITEM_STRIDE; };
    const auto lay = [&](int i, int what, int room, int xi, int zi, int next) {
        put<int16_t>(item(i), tomb::ITEM_OBJECT, static_cast<int16_t>(what));
        put<int16_t>(item(i), tomb::ITEM_ROOM, static_cast<int16_t>(room));
        put<int32_t>(item(i), tomb::ITEM_POS_X, wx(room, xi));
        put<int32_t>(item(i), tomb::ITEM_POS_Y, room == 2 ? 1024 : 0);
        put<int32_t>(item(i), tomb::ITEM_POS_Z, wz(zi));
        put<int16_t>(item(i), tomb::ITEM_HITPOINTS, 20);
        put<uint16_t>(item(i), tomb::ITEM_FLAGS, tomb::ITEM_STATUS_ACTIVE);
        put<int16_t>(item(i), tomb::ITEM_NEXT_ITEM, static_cast<int16_t>(next));
    };
    lay(0, kFoe, 0, 3, 1, 1);
    lay(1, kFoe + 1, 0, 3, 3, -1);
    lay(2, kFoe, 1, 3, 3, 4);
    lay(3, kFoe, 2, 2, 3, -1);
    lay(4, first_of(trmap::kMarkHatch), 1, 2, 3, -1);
    for (const auto& [room, head] : {std::pair(0, 0), std::pair(1, 2), std::pair(2, 3), std::pair(3, -1)})
        put<int16_t>(g_rooms + room * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, static_cast<int16_t>(head));
    game_memory(g_rooms, 4, g_fd, items.data());
    put<int32_t>(g_base, tomb::now->level_number, 5);
    put<int32_t>(g_base, tomb::now->flip_status, 0);
    if (second) put<int32_t>(g_base, tomb::now->angry, 0);
    if (third) put<uint8_t>(g_base, tomb::now->plus, 0);
    put<int32_t>(g_base, tomb::now->camera_pos, wx(0, 1));
    put<int32_t>(g_base, tomb::now->camera_pos + 4, -900);
    put<int32_t>(g_base, tomb::now->camera_pos + 8, wz(1));
    put<int16_t>(g_base, tomb::now->camera_pos + 12, 0);
    static int from_room, open_to;                      // the game sees from this room, or from any (-1); to these rooms (bits)
    from_room = -1;
    open_to = 1;
    g_sight = [](level::Point from, level::Point to) { return (from_room < 0 || from.room == from_room) && (open_to >> to.room & 1); };
    const auto now = [] { return *level::now().beings; };
    using Beings = std::vector<trmap::Being>;
    g_timer = 0;
    stand(0, wx(0, 1), 0, wz(1));
    put<int16_t>(g_lara, tomb::ITEM_OBJECT, 0);
    ticks(6);
    const trmap::Being foe = {wx(0, 3), 0, wz(1), 0, false};
    check(now() == Beings{foe}, "the one she sees: an enemy; not a thing, nor one behind a wall");

    // It moves: at once, without the level being copied.
    const unsigned version = level::now().version;
    const auto level_before = level::now().level;
    put<int32_t>(item(0), tomb::ITEM_POS_X, wx(0, 3) + 100);
    put<int16_t>(item(0), tomb::ITEM_ROT_Y, -0x4000);
    ticks(1);
    check(now().size() == 1 && now()[0].x == wx(0, 3) + 100 && now()[0].yaw == 0xC000, "it moves and turns: at each tick");
    check(level::now().level == level_before && level::now().version == version, "the level's map is still the same");
    put<int32_t>(item(0), tomb::ITEM_POS_X, wx(0, 3));
    put<int16_t>(item(0), tomb::ITEM_ROT_Y, 0);
    ticks(5);

    // Out of sight for a moment, and for longer.
    open_to = 0;
    ticks(20);
    check(now().size() == 1, "out of sight: still there for a moment");
    ticks(15);
    check(now().empty(), "then no more");
    open_to = 1;
    ticks(5);
    check(now() == Beings{foe}, "in sight again");
    g_looks = 0;
    ticks(50);
    check(g_looks > 0 && g_looks <= 90, "the game is asked now and then only");   // (ten times: once for the one she sees, four times for each of the others)

    // Who does not count.
    const auto without = [&](const char* what) {
        ticks(6);
        check(now().empty(), what);
    };
    put<int16_t>(item(0), tomb::ITEM_HITPOINTS, 0);
    ticks(1);
    check(now().empty(), "dead: gone at once");
    put<int16_t>(item(0), tomb::ITEM_HITPOINTS, 20);
    for (const int status : {0, 4, 6}) {
        put<uint16_t>(item(0), tomb::ITEM_FLAGS, static_cast<uint16_t>(status));
        without("not set off yet, done with, or invisible: not there");
    }
    put<uint16_t>(item(0), tomb::ITEM_FLAGS, tomb::ITEM_STATUS_ACTIVE);
    put<int32_t>(item(0), tomb::ITEM_POS_X, wx(0, 1) + 21 * 1024);
    without("too far away");
    put<int32_t>(item(0), tomb::ITEM_POS_X, wx(0, 3));

    // From the camera, when she cannot see it herself.
    put<int16_t>(g_base, tomb::now->camera_pos + 12, 3);
    from_room = 3;
    ticks(6);
    check(now() == Beings{foe}, "the camera sees it, she does not");
    put<int16_t>(g_base, tomb::now->camera_pos + 12, -1);
    from_room = -1;
    ticks(6);
    check(now() == Beings{foe}, "(a camera that is nowhere is not asked)");
    put<int16_t>(g_base, tomb::now->camera_pos + 12, 1);

    // Under a shut trapdoor: the game's own sight goes through it.
    open_to = 4;
    stand(1, wx(1, 2), 0, wz(3));
    put<int32_t>(g_base, tomb::now->camera_pos, wx(1, 2) - 300);
    put<int32_t>(g_base, tomb::now->camera_pos + 8, wz(3) - 300);
    ticks(40);
    check(now().empty(), "under a shut trapdoor: not there");
    put<int16_t>(item(4), tomb::ITEM_STATE, tomb::DOOR_STATE_OPEN);
    ticks(16);
    check(now().size() == 1 && now()[0].y == 1024, "it opens: there it is");
    put<int16_t>(item(4), tomb::ITEM_STATE, 0);

    // On her side.
    open_to = 1;
    stand(0, wx(0, 1), 0, wz(1));
    put<int32_t>(g_base, tomb::now->camera_pos, wx(0, 1));
    put<int32_t>(g_base, tomb::now->camera_pos + 8, wz(1));
    put<int16_t>(g_base, tomb::now->camera_pos + 12, 0);
    static uint8_t creature[0x100];
    memset(creature, 0, sizeof creature);
    put<const uint8_t*>(item(0), tomb::ITEM_CREATURE, creature);
    const auto is = [&](int what) {                     // 0 not there, 1 an enemy, 2 an ally
        put<int16_t>(item(0), tomb::ITEM_OBJECT, static_cast<int16_t>(what));
        ticks(40);
        return now().empty() ? 0 : now()[0].ally ? 2 : 1;
    };
    check(is(kFoe) == 1, "an enemy");
    if (second) {
        check(is(53) == 2 && is(54) == 2, "the monks: allies");
        put<int32_t>(g_base, tomb::now->angry, 1);
        check(is(53) == 1 && is(54) == 1, "she has hurt one: all of them are enemies");
        put<int32_t>(g_base, tomb::now->angry, 0);
        put<int16_t>(item(0), tomb::ITEM_HITPOINTS, -16384);
        check(is(260) == 2, "Winston, who has no hit points");
        check(is(53) == 0, "a monk without any is dead");
    }
    if (third) {
        check(is(37) == 2 && is(62) == 2 && is(50) == 2, "soldiers, prisoners and the guards with a flamethrower: allies");
        put<uint8_t>(creature, tomb::CREATURE_FLAGS, tomb::CREATURE_HURT);
        check(is(37) == 1 && is(62) == 1 && is(50) == 1, "she has hurt it: an enemy");
        creature[tomb::CREATURE_FLAGS] = 0;
        put<uint8_t>(g_base, tomb::now->plus, 1);
        check(is(50) == 1 && is(37) == 2, "New Game+: the guards are enemies");
        put<int32_t>(g_base, tomb::now->level_number, 20);
        check(is(50) == 2, "but not in the last levels");
        put<uint8_t>(g_base, tomb::now->plus, 0);
        put<int32_t>(g_base, tomb::now->level_number, 19);
        check(is(50) == 1, "in the cavern they are too");
        put<const uint8_t*>(item(0), tomb::ITEM_CREATURE, nullptr);
        put<int32_t>(g_base, tomb::now->level_number, 5);
        check(is(50) == 2, "one that has done nothing yet: an ally");
        put<int16_t>(item(0), tomb::ITEM_HITPOINTS, -16384);
        check(is(360) == 2 && is(361) == 2, "Winston, who has no hit points");
        put<int16_t>(item(0), tomb::ITEM_HITPOINTS, 20);
        check(is(30) == 0, "a target to shoot at is nobody");
    }
    put<int16_t>(item(0), tomb::ITEM_HITPOINTS, 20);
    check(is(kFoe) == 1, "an enemy again");

    // The views.
    Shown big("map"), small("minimap");
    const auto red = [](const Shown& s) {
        int n = 0;
        for (const uint32_t c : s.pix) n += (c >> 16 & 0xFF) > 200 && (c >> 8 & 0xFF) < 90 && (c & 0xFF) < 90;
        return n;
    };
    big.v.shown(big.v.user, 1);
    big.draw(1280, 720, 1000);
    small.draw(158, 158, 1000);
    const int on_big = red(big), on_small = red(small);
    check(on_big > 20 && on_small > 10, "on the map and on the minimap");
    const auto before = small.pix;
    put<int32_t>(item(0), tomb::ITEM_POS_Z, wz(2));
    ticks(1);
    check(small.draw(158, 158, 1100) && small.pix != before, "the minimap goes with it");
    check(!small.draw(158, 158, 1200), "and rests when it does");
    g_rows.at("beings").value = 0;
    check(small.draw(158, 158, 1300) && !red(small) && big.draw(1280, 720, 1016) && red(big) < on_big / 2, "switched off: neither");
    g_rows.at("beings").value = 1;
    big.v.shown(big.v.user, 0);

    // Another level: nobody of the last one.
    g_sight = nullptr;
    put<int32_t>(g_base, tomb::now->level_number, 6);
    g_timer = 0;
    ticks(1);
    check(now().empty(), "another level: nobody");
    for (const int o : alive) put<uint16_t>(object(o), tomb::OBJECT_FLAGS, 0);
    put<uint16_t>(object(0), tomb::OBJECT_FLAGS, 0);

    // Round the minimap: an enemy is a pointer on its rim, an ally is not there.
    trmap::MarkView v;
    v.ox = v.oy = 50;
    v.clip = 44.5;
    v.ppu = 0.01;
    v.icon = 6;
    const auto drawn = [&](trmap::Being b) {
        std::vector<uint32_t> pix(100 * 100, 0);
        trmap::paint_beings({b}, v, pix.data(), 100, 100);
        int n = 0, out = 0;
        for (int y = 0; y < 100; ++y)
            for (int x = 0; x < 100; ++x)
                if (pix[static_cast<size_t>(y) * 100 + x] >> 24 > 40) ++n, out += std::hypot(x + 0.5 - 50, y + 0.5 - 50) > 50;
        check(!out, "nothing outside the minimap");
        return n;
    };
    check(drawn({0, 0, 0, 0, false}) > 30 && drawn({0, 0, 0, 0, true}) > 30, "inside, both");
    check(drawn({9000, 0, 0, 0, false}) > 20 && drawn({9000, 0, 0, 0, true}) == 0, "outside, only enemies");
}

// Behind what is shut. Rooms 0 and 1 with a door between; two holes in room 1's floor, room 2 four clicks below. Items: 0 a trapdoor
// over both holes, 1 and 2 medipacks under them, 3 one under the floor beside them, 4 a lever just behind the door, 5 the door, 6 a
// medipack in room 1, 7 nothing yet.
static void shut_tests() {
    const int16_t hatch = first_of(trmap::kMarkHatch), lever = first_of(trmap::kMarkLever), door = first_of(trmap::kMarkDoor);
    const int16_t medipack = item_of(trmap::kItemMedipack);
    static std::vector<uint8_t> items;
    const auto item = [&](int i) { return items.data() + static_cast<size_t>(i) * tomb::ITEM_STRIDE; };
    const auto lay = [&](int i, int object, int room, int xi, int zi, int next, int state = 0) {
        put<int16_t>(item(i), tomb::ITEM_OBJECT, static_cast<int16_t>(object));
        put<int16_t>(item(i), tomb::ITEM_ROOM, static_cast<int16_t>(room));
        put<int32_t>(item(i), tomb::ITEM_POS_X, wx(room, xi));
        put<int32_t>(item(i), tomb::ITEM_POS_Y, room == 2 ? 1024 : 0);
        put<int32_t>(item(i), tomb::ITEM_POS_Z, wz(zi));
        put<int16_t>(item(i), tomb::ITEM_STATE, static_cast<int16_t>(state));
        put<int16_t>(item(i), tomb::ITEM_NEXT_ITEM, static_cast<int16_t>(next));
    };
    const auto mark = [&](int i) {
        for (const trmap::Mark& m : view().marks)
            if (m.item == i) return m;
        return trmap::Mark();
    };
    uint8_t opening[tomb::SECTOR_STRIDE];
    const auto begin = [&](int number, int over_hole, int yaw) {
        build_level();
        for (int xi = 1; xi <= 3; ++xi)
            for (int zi = 1; zi <= 5; ++zi) set_sector(2, xi, zi, 4, 0);
        for (const int zi : {3, 4}) {
            set_sector(1, 2, zi, 0, -16, 2, 255);
            set_sector(2, 2, zi, 4, 0, 255, 1);
        }
        memcpy(opening, sector(0, 6, 3), sizeof opening);
        items.assign(8 * tomb::ITEM_STRIDE, 0);
        lay(0, over_hole, 1, 2, 3, 4);
        put<int16_t>(item(0), tomb::ITEM_ROT_Y, static_cast<int16_t>(yaw));
        lay(1, medipack, 2, 2, 3, 2);
        lay(2, medipack, 2, 2, 4, 3);
        lay(3, medipack, 2, 1, 3, -1);
        lay(4, lever, 1, 1, 3, 6, 1);
        lay(5, door, 0, 6, 3, -1);
        lay(6, medipack, 1, 3, 3, -1);
        for (const auto& [room, first] : {std::pair(0, 5), std::pair(1, 0), std::pair(2, 1), std::pair(3, -1)})
            put<int16_t>(g_rooms + room * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, static_cast<int16_t>(first));
        game_memory(g_rooms, 4, g_fd, items.data());
        put<int32_t>(g_base, tomb::now->level_number, number);
        put<int32_t>(g_base, tomb::now->flip_status, 0);
        g_timer = 0;
    };

    begin(8, hatch, 0);
    set_sector(0, 6, 3, trmap::kWall, trmap::kWall);
    stand(0, wx(0, 5), 0, wz(3));
    ticks(20);
    check(mark(5).found && !mark(4).found && !mark(6).found, "a shut door: she sees it, not the lever and the medipack behind it");
    memcpy(sector(0, 6, 3), opening, sizeof opening);
    put<int16_t>(item(5), tomb::ITEM_STATE, tomb::DOOR_STATE_OPEN);
    ticks(12);
    check(mark(4).found && mark(6).found, "it opens: there they are, at once");
    stand(1, wx(1, 1), 0, wz(3));
    ticks(20);
    check(seen(view(), 1, 2, 3) && seen(view(), 1, 2, 4) && !mark(1).found && !mark(2).found, "a shut trapdoor: nothing under either of its blocks");
    check(!mark(3).found, "nor under the floor");
    {
        trmap::Level L = view(), M = L;
        for (trmap::Mark& m : L.marks) m.found = m.used = true;
        std::vector<uint8_t> f = trmap::save_seen(L);
        check(trmap::load_seen(M, f.data(), f.size()) && std::all_of(M.marks.begin(), M.marks.end(), [](const trmap::Mark& m) { return m.found && m.used; }), "a map: as it was saved");
        f[4] = 2;
        check(!trmap::load_seen(M, f.data(), f.size()), "of another version of the file: refused");
    }
    put<int16_t>(item(0), tomb::ITEM_STATE, tomb::DOOR_STATE_OPEN);
    ticks(10);
    check(mark(1).found && mark(2).found && !mark(3).found, "the trapdoor opens: what is under it, while she stands still");
    stand(2, wx(2, 2), 1024, wz(3));
    ticks();
    check(mark(3).found, "down there: the last one too");

    begin(9, hatch, 0x4000);                            // over (2, 3) and the floor east of it
    stand(1, wx(1, 1), 0, wz(3));
    ticks(20);
    check(!mark(1).found && mark(2).found, "turned the other way: only one of the holes is covered");

    begin(10, tomb::now->slab, 0);
    stand(1, wx(1, 1), 0, wz(3));
    ticks(20);
    check(!mark(1).found && mark(2).found, "a floor that falls covers its own block");
    put<uint16_t>(item(0), tomb::ITEM_FLAGS, tomb::ITEM_STATUS_MASK);
    ticks(10);
    check(mark(1).found, "it has fallen: what was under it");

    begin(11, hatch, 0);                                // from below: what lies on the trapdoor
    lay(6, medipack, 1, 2, 3, -1);
    stand(2, wx(2, 1), 1024, wz(3));
    ticks(20);
    check(mark(1).found && !mark(6).found, "nor through it from below");

    // Started again from its beginning, in the same memory: a flip map and a trapdoor are as at first, at once.
    begin(12, hatch, 0);
    const uint16_t deadly = 0x8005;
    memcpy(g_fd + 9, &deadly, sizeof deadly);
    set_sector(1, 3, 3, 0, -16, 255, 255, 9);           // (not in its twin)
    std::vector<uint8_t> first(g_rooms, g_rooms + sizeof g_rooms);
    stand(1, wx(1, 1), 0, wz(3));
    ticks(20);
    const int k = 3 + 3 * 7, there_first = trmap::count_seen(view());
    check(view().rooms[1].danger[k] == trmap::kDeadly && !mark(1).found, "a floor that kills, a shut trapdoor");
    uint8_t* const a = g_rooms + tomb::ROOM_SIZE, * const b = g_rooms + 3 * tomb::ROOM_SIZE;
    std::swap_ranges(a, a + tomb::ROOM_SIZE, b);        // as FlipMap leaves them
    put<int16_t>(a, tomb::ROOM_FLIPPED, 3);
    put<int16_t>(b, tomb::ROOM_FLIPPED, -1);
    std::swap_ranges(a + tomb::ROOM_ITEM_LIST, a + tomb::ROOM_ITEM_LIST + 2, b + tomb::ROOM_ITEM_LIST);
    put<int32_t>(g_base, tomb::now->flip_status, 1);
    put<int16_t>(item(0), tomb::ITEM_STATE, tomb::DOOR_STATE_OPEN);
    ticks(20);
    check(view().rooms[1].danger[k] != trmap::kDeadly && view().rooms[3].twin && mark(0).done && mark(1).found, "the flip map: another floor there; the trapdoor opens, and she sees under it");
    std::copy(first.begin(), first.end(), g_rooms);
    put<int16_t>(item(0), tomb::ITEM_STATE, 0);
    put<int32_t>(g_base, tomb::now->flip_status, 0);
    g_timer = 0;
    ticks();
    check(view().rooms[1].danger[k] == trmap::kDeadly && !mark(0).done && !mark(1).found && trmap::count_seen(view()) == there_first, "started again: as when it began, from the first moment");
    ticks(100);
    check(view().rooms[1].danger[k] == trmap::kDeadly && !mark(1).found, "and so it stays");
}

// ---- the map and the saved games ----
// A game of our own that saves: save_data as the game has it, 32 slots, and a function that fills one as the game's does.

constexpr size_t kSlot = 0x6800;
static std::vector<uint8_t> g_slots(tomb::SAVE_SLOTS * kSlot, 0);
static int g_next_save = 1;
static bool g_save_fails = false;
static std::vector<uint8_t> g_written;                  // save_data as the game's function left it

static int game_saves(int slot) {
    uint8_t* data = g_base + tomb::now->save_data;
    put<int32_t>(data, tomb::SAVE_USED, 1);
    put<int32_t>(data, tomb::SAVE_NUMBER, g_next_save);
    g_written.assign(data, data + kSlot);
    if (g_save_fails) return 0;
    memcpy(g_slots.data() + slot * kSlot, data, kSlot);
    ++g_next_save;
    return 1;
}

static std::vector<uint8_t> file_bytes(const std::wstring& path) {
    std::vector<uint8_t> b(1 << 20);
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    DWORD got = 0;
    CHECK(f != INVALID_HANDLE_VALUE && ReadFile(f, b.data(), static_cast<DWORD>(b.size()), &got, nullptr) && got < b.size());
    CloseHandle(f);
    b.resize(got);
    return b;
}
static bool there(const std::wstring& file) { return GetFileAttributesW((L"files\\" + file).c_str()) != INVALID_FILE_ATTRIBUTES; }
static int files_like(const wchar_t* what) {
    WIN32_FIND_DATAW d;
    const HANDLE h = FindFirstFileW((std::wstring(L"files\\") + what).c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int n = 1;
    while (FindNextFileW(h, &d)) ++n;
    FindClose(h);
    return n;
}

static void saves_tests() {
    CHECK(g_save_hook != nullptr);
    if (!g_save_hook) return;
    static uint8_t host[0x400] = {};                    // the exe's table
    put<const uint8_t* (*)(int)>(host, tomb::HOST_READ_SLOT, [](int i) -> const uint8_t* { return g_slots.data() + i * kSlot; });
    put<uint8_t*>(g_base, tomb::now->host, host);
    build_level();
    static std::vector<uint8_t> items(8 * tomb::ITEM_STRIDE, 0), anims(16 * tomb::ANIM_STRIDE, 0);
    for (int i = 0; i < 4; ++i) put<int16_t>(g_rooms + i * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST, -1);
    const int16_t lever = first_of(trmap::kMarkLever);  // one lever, in room 0 beside where she starts
    put<int16_t>(g_rooms, tomb::ROOM_ITEM_LIST, 0);
    put<int16_t>(items.data(), tomb::ITEM_OBJECT, lever);
    put<int32_t>(items.data(), tomb::ITEM_POS_X, wx(0, 1));
    put<int32_t>(items.data(), tomb::ITEM_POS_Z, wz(1));
    put<int16_t>(items.data(), tomb::ITEM_STATE, 1);
    put<int16_t>(items.data(), tomb::ITEM_NEXT_ITEM, -1);
    put<int16_t>(anims.data() + 7 * tomb::ANIM_STRIDE, tomb::ANIM_STATE, 1);
    put(g_base, tomb::now->anims, anims.data());
    put<int16_t>(g_base + tomb::now->objects + lever * tomb::OBJECT_STRIDE, tomb::OBJECT_ANIM_INDEX, 7);
    game_memory(g_rooms, 4, g_fd, items.data());

    const auto start = [] { stand(0, wx(0, 1), 0, wz(1)); };
    const auto walk = [] { stand(0, wx(0, 5), 0, wz(3)); };
    const auto count = [] { return trmap::count_seen(view()); };
    const auto used = [] { const auto v = view(); return v.marks.size() == 1 && v.marks[0].used; };
    const auto pull = [&](int state) { put<int16_t>(items.data(), tomb::ITEM_STATE, static_cast<int16_t>(state)); };
    const auto save = [](int slot) { return g_save_hook(slot); };
    const auto file = [](int slot) {
        int32_t number, timer;
        memcpy(&number, g_slots.data() + slot * kSlot + tomb::SAVE_NUMBER, 4);
        memcpy(&timer, g_slots.data() + slot * kSlot + tomb::now->level_timer - tomb::now->save_data, 4);
        return L"save_" + std::to_wstring(number) + L"_" + std::to_wstring(timer) + L".map";
    };
    // As the game loads: the slot back in its place, the clock with it.
    const auto load = [&](int slot, int level, int late = 0) {
        memcpy(g_base + tomb::now->save_data, g_slots.data() + slot * kSlot, kSlot);
        memcpy(&g_timer, g_base + tomb::now->level_timer, 4);
        g_timer += late;
        put<int32_t>(g_base, tomb::now->level_number, level);
        pull(1);
        start();
        ticks();
    };

    // The first game.
    put<int32_t>(g_base, tomb::now->level_number, 1);
    start();
    ticks();
    const int at_start = count();
    ticks(100);
    check(save(0) == 1 && there(file(0)), "saved: a map beside it");
    check(!memcmp(g_base + tomb::now->save_data, g_written.data(), kSlot), "what the game saves is as it left it, byte for byte");
    walk();
    pull(0);
    ticks(40);
    const int walked = count();
    check(walked > at_start && used(), "she goes on and pulls the lever");
    check(save(1) == 1 && there(file(1)) && files_like(L"save_*.map") == 2, "a second save, a second map");
    check(files_like(L"L01_*") == 0, "no file of the level itself");
    const std::vector<uint8_t> slots = g_slots;

    load(0, 1);
    check(count() == at_start && !used(), "the older save: the map as it was then, the lever not pulled");
    load(1, 1);
    check(count() == walked && used(), "the newer one: all of it is back");
    load(1, 1, 1);
    check(count() == walked, "also when the clock has gone on by a tick");
    load(0, 1);
    walk();
    ticks(20);
    check(count() == walked, "from the older one she sees more...");
    load(0, 1);
    check(count() == at_start, "...dies, and loads it again: as in the save");
    g_save_fails = true;
    check(save(2) == 0 && files_like(L"save_*.map") == 2, "the game could not save: no map");
    g_save_fails = false;
    ticks(3);
    check(count() == at_start, "and the map stays");

    // The pins go with the saves too.
    {
        const auto pins = [] { return *level::now().pins; };
        const std::vector<trmap::Pin> one = {{wx(0, 1), 0, wz(1), trmap::kPinCareful}}, other = {one[0], {wx(0, 5), 0, wz(3), trmap::kPinAgain}};
        check(pins().empty(), "saves without pins: none");
        level::set_pins(one);
        ticks(2);
        check(save(4) == 1 && pins() == one, "one put, and the game saved");
        level::set_pins(other);
        ticks(2);
        check(save(5) == 1, "a second one, in another save");
        load(4, 1);
        check(pins() == one, "the first save: as they were in it");
        level::set_pins({});
        ticks(2);
        load(4, 1);
        check(pins() == one, "taken away and not saved: loading it brings it back");
        load(5, 1);
        check(pins() == other, "the second save has both");
        load(0, 1);
        check(pins().empty(), "one from before them has none");
    }

    // Another game: empty, and it takes nothing from the first.
    level::set_pins({{wx(0, 1), 0, wz(1), trmap::kPinDone}});
    g_timer = 0;
    start();
    ticks(50);
    check(count() == at_start && !used() && level::now().pins->empty(), "a new game: an empty map, no pins");
    check(save(2) == 1, "saved in a slot of its own");
    load(1, 1);
    check(count() == walked && used(), "the first game's save still has its own");
    g_timer = 0;
    put<int32_t>(g_base, tomb::now->level_number, 2);
    ticks();
    check(save(3) == 1 && !there(file(3)), "a save made as a level begins has no map");
    load(1, 1);
    check(count() == walked, "back from another level");
    check(!memcmp(g_slots.data(), slots.data(), 2 * kSlot), "the slots of the first two are as they were");

    // A save whose map is damaged, or gone.
    const auto whole = file_bytes((L"files\\" + file(1)).c_str());
    const auto becomes = [&](const std::wstring& name, const std::vector<uint8_t>& bytes) {
        const HANDLE f = CreateFileW((L"files\\" + name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD wrote = 0;
        CHECK(WriteFile(f, bytes.data(), static_cast<DWORD>(bytes.size()), &wrote, nullptr) && wrote == bytes.size());
        CloseHandle(f);
    };
    becomes(file(1), {whole.begin(), whole.end() - 3});
    g_logged.clear();
    ticks(2);
    load(1, 1);
    check(count() == at_start && !used(), "a map cut short: nothing of it, not half");
    check(g_logged.find("save_") != std::string::npos && g_logged.find("does not fit") != std::string::npos, "and the log says which");
    becomes(file(1), whole);
    CHECK(DeleteFileW((L"files\\" + file(0)).c_str()));
    load(0, 1);
    check(count() == at_start, "no map: only what she sees now");
    {   // The folder of the maps is a file: nothing can be written, no matter what letters are in its name.
        level::init(L"files\\\x{043A}\x{0430}\x{0440}\x{0442}\x{0430}");
        CloseHandle(CreateFileW(L"files\\\x{043A}\x{0430}\x{0440}\x{0442}\x{0430}", GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr));
        g_logged.clear();
        check(save(6) == 1 && g_logged.find("save_") != std::string::npos && g_logged.find("cannot be written (") != std::string::npos, "it cannot be written: said in the log, and the game goes on");
        level::init(L"files");
    }

    // Saved over.
    const std::wstring gone = file(1);
    walk();
    ticks(10);
    check(save(1) == 1 && there(file(1)) && !there(gone) && files_like((gone + L".*").c_str()) == 1, "saved over: the old map is put aside");

    // Putting aside, by the day.
    wchar_t dir[MAX_PATH];
    GetFullPathNameW(L"tidy", MAX_PATH, dir, nullptr);
    CreateDirectoryW(dir, nullptr);
    const std::wstring d = dir;
    const auto exists = [](const std::wstring& f) { return GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES; };
    const std::wstring one = saves::path(d, {1, 500}), two = saves::path(d, {2, 900}), other = d + L"\\L01_0000ABCD.map", odd = d + L"\\save_2_900.map.txt";
    for (const auto& f : {one, two, other, odd}) CloseHandle(CreateFileW(f.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr));
    saves::tidy(d, {}, 100);
    check(exists(one) && exists(two), "no save at all: nothing is touched");
    saves::tidy(d, {{1, 500}, {2, 901}}, 100);
    check(exists(one) && !exists(two) && exists(two + L".100"), "the number alone is not enough: put aside");
    check(saves::find(d, {2, 900}).empty() && saves::find(d, {1, 510}) == one && saves::find(d, {1, 499}).empty() && saves::find(d, {1, 531}).empty(), "found by its number and its clock");
    saves::tidy(d, {{1, 500}, {2, 900}}, 106);
    check(exists(two) && !exists(two + L".100"), "its save is back: so is the map");
    saves::tidy(d, {{1, 500}}, 200);
    saves::tidy(d, {{1, 500}}, 289);
    check(exists(two + L".200"), "89 days: still there");
    saves::tidy(d, {{1, 500}}, 290);
    check(!exists(two + L".200") && exists(one), "90 days: deleted");
    check(exists(other) && exists(odd), "files of another name are left alone");
}

// ---- the mod in a real level ----

static void write_png(const char* name, const std::vector<uint32_t>& pix, int w, int h) {
    using namespace Gdiplus;
    Bitmap b(w, h, PixelFormat32bppARGB);
    Graphics g(&b);
    g.Clear(Color(255, 70, 84, 78));                    // something of a game behind it
    Bitmap top(w, h, w * 4, PixelFormat32bppPARGB, reinterpret_cast<BYTE*>(const_cast<uint32_t*>(pix.data())));
    g.DrawImage(&top, 0, 0, w, h);
    const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    CHECK(b.Save(std::wstring(name, name + strlen(name)).c_str(), &png, nullptr) == Ok);
}

// The items of a level that are blocks and are there from its beginning.
static std::vector<uint8_t*> blocks_of(LevelFile& p) {
    std::vector<uint8_t*> found;
    for (int n = 0; n < p.item_count; ++n) {
        uint8_t* it = p.items.data() + static_cast<size_t>(n) * tomb::ITEM_STRIDE;
        int16_t object;
        uint16_t status;
        memcpy(&object, it + tomb::ITEM_OBJECT, 2);
        memcpy(&status, it + tomb::ITEM_FLAGS, 2);
        if (trmap::mark_kind(object, nullptr) == trmap::kMarkBlock && status != tomb::ITEM_STATUS_MASK) found.push_back(it);
    }
    return found;
}
// Puts the floor on top of the blocks, as the game does when a level begins.
static void raise_blocks(LevelFile& p) {
    trmap::Level L;
    CHECK(trmap::read_rooms(p.rooms.data(), p.room_count, p.floor_data.data(), &L));
    for (const uint8_t* it : blocks_of(p)) {
        int32_t at[3];
        int16_t in;
        memcpy(at, it + tomb::ITEM_POS_X, sizeof at);
        memcpy(&in, it + tomb::ITEM_ROOM, 2);
        int r = in, k = 0;
        CHECK(trmap::locate(L, at[0], at[1] - 1, at[2], &r, &k));
        uint8_t* s = p.sectors[r].data() + static_cast<size_t>(k) * tomb::SECTOR_STRIDE;
        int8_t& floor = reinterpret_cast<int8_t&>(s[tomb::SECTOR_FLOOR]);
        floor = static_cast<int8_t>(floor - 4);
        if (floor == static_cast<int8_t>(s[tomb::SECTOR_CEILING]) && s[tomb::SECTOR_SKY] == trmap::kNoRoom) floor = trmap::kWall;
    }
}

static void real_level(const char* file, int number) {
    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token;
    Gdiplus::GdiplusStartup(&token, &in, nullptr);
    LevelFile p;
    CHECK(p.load(file));
    if (p.room < 0) return;
    raise_blocks(p);
    game_memory(p.rooms.data(), p.room_count, p.floor_data.data(), p.items.data());
    current_memory(p.cameras.data(), p.boxes.data(), p.overlaps.data(), p.zones.data(), p.box_count);
    put<int32_t>(g_base, tomb::now->level_number, number);
    put<int32_t>(g_base, tomb::now->camera_pos, p.x - 1500);
    put<int32_t>(g_base, tomb::now->camera_pos + 8, p.z - 2500);
    put<int32_t>(g_base, tomb::now->camera_target, p.x);
    put<int32_t>(g_base, tomb::now->camera_target + 8, p.z);
    stand(p.room, p.x, p.y, p.z, 0x2000);
    ticks();
    const trmap::Level L = view();
    CHECK(static_cast<int>(L.rooms.size()) == p.room_count && !L.marks.empty() && trmap::count_seen(L) > 0);
    // She stands on every floor of the first two thirds of the rooms.
    double worst = 0, sum = 0;
    int n = 0;
    LARGE_INTEGER hz, a, b;
    QueryPerformanceFrequency(&hz);
    for (int r = 0; r < p.room_count * 2 / 3; ++r) {
        const trmap::Room& R = L.rooms[r];
        for (int k = 0; k < R.sectors() && !R.twin; ++k) {
            if (R.floor[k] == trmap::kWall || R.pit[k] != trmap::kNoRoom) continue;
            stand(r, R.x + k / R.nz * 1024 + 512, trmap::floor_y(R, k, 512, 512), R.z + k % R.nz * 1024 + 512);
            QueryPerformanceCounter(&a);
            ticks();
            QueryPerformanceCounter(&b);
            const double ms = static_cast<double>(b.QuadPart - a.QuadPart) * 1000 / static_cast<double>(hz.QuadPart);
            worst = std::max(worst, ms);
            sum += ms;
            ++n;
        }
    }
    stand(p.room, p.x, p.y, p.z, 0x2000);
    ticks();
    int found = 0;
    for (const trmap::Mark& m : view().marks) found += m.found;
    printf("%s: %d rooms, %zu markers, %d found; %d sectors seen; a tick %.2f ms, the longest %.2f\n", file, p.room_count,
           L.marks.size(), found, trmap::count_seen(view()), sum / n, worst);
    CHECK(sum / n < 5);                                 // (of the 33 a tick may last)

    speak("it");
    Shown big("map");
    big.v.shown(big.v.user, 1);
    CHECK(big.draw(1920, 1080, 1000));
    write_png("map.png", big.pix, big.w, big.h);
    if (number == 1)                                    // the other languages, to be looked at, on a small window
        for (const char* l : kLanguages) {
            speak(l);
            CHECK(big.draw(1024, 768, 1008));
            write_png((std::string("map_") + l + ".png").c_str(), big.pix, big.w, big.h);
        }
    speak("it");
    big.in.wheel = -5;
    CHECK(big.draw(1920, 1080, 1016));
    write_png("map_far.png", big.pix, big.w, big.h);
    printf("the map: %.1f ms at 1920x1080", big.ms);
    big.in.wheel = 0;
    CHECK(big.draw(3840, 2160, 1032));
    printf(", %.1f ms at 3840x2160\n", big.ms);
    Shown small("minimap");
    CHECK(small.draw(238, 238, 5000));
    write_png("minimap.png", small.pix, 238, 238);
    printf("the minimap: %.1f ms\n", small.ms);

    // Pins of all kinds round her, and one that the middle of the map is on.
    {
        std::vector<trmap::Pin> pins;
        for (int i = 0; i < 4; ++i) pins.push_back({p.x + (i * 3 - 4) * 1024, p.y, p.z + (i % 2 ? 3 : -2) * 1024, static_cast<uint8_t>(i)});
        pins.push_back({p.x - 12 * 1024, p.y, p.z, trmap::kPinAgain});
        pins.push_back({p.x + 12 * 1024, p.y, p.z, trmap::kPinCareful});
        pins.push_back({p.x + 1024, p.y, p.z + 512, trmap::kPinAgain});
        level::set_pins(pins);
        Shown chart("map");
        chart.v.shown(chart.v.user, 1);
        chart.in.mouse_dx = -30;
        chart.in.left_held = 1;
        chart.in.wheel = 5;
        CHECK(chart.draw(1280, 720, 7000));
        write_png("pins.png", chart.pix, chart.w, chart.h);
        chart.in.wheel = 0;
        chart.in.mouse_dx = -12;
        chart.in.mouse_dy = 20;
        CHECK(chart.draw(1280, 720, 7016));
        write_png("pin_chosen.png", chart.pix, chart.w, chart.h);
        chart.in.mouse_dx = chart.in.mouse_dy = 0;
        chart.in.wheel = -5;
        chart.draw(1280, 720, 7032);
        CHECK(small.draw(238, 238, 7100));
        write_png("pins_minimap.png", small.pix, 238, 238);
        level::set_pins({});
    }

    // Somebody of both sorts round her, two of them beyond the minimap.
    if (number == 1) {
        static std::vector<trmap::Being> beings;
        for (int i = 0; i < 6; ++i) beings.push_back({p.x + (i * 2 - 5) * 700, p.y, p.z + (i % 2 ? 1900 : -1500), i * 9000, i % 3 == 1});
        beings.push_back({p.x - 14 * 1024, p.y, p.z + 3000, 0, false});
        beings.push_back({p.x + 14 * 1024, p.y, p.z, 0, false});
        level::set_beings(beings);
        Shown chart("map");
        chart.v.shown(chart.v.user, 1);
        chart.in.wheel = 4;
        CHECK(chart.draw(1280, 720, 7200));
        write_png("beings.png", chart.pix, chart.w, chart.h);
        CHECK(small.draw(238, 238, 7300));
        write_png("beings_minimap.png", small.pix, 238, 238);
        printf("the minimap with them: %.1f ms\n", small.ms);
        level::set_beings({});
    }

    // Each storey, from where she starts.
    {
        Shown floor("map");
        floor.v.shown(floor.v.user, 1);
        int hers = 0;
        const int n = static_cast<int>(trmap::storeys(view(), p.y, &hers).size());
        printf("%d storeys, hers is %d\n", n, hers);
        CHECK(n < 40);
        CHECK(floor.draw(1280, 720, 8000));
        write_png("storey_hers.png", floor.pix, floor.w, floor.h);
        for (const int key : {VK_PRIOR, VK_NEXT})
            for (int i = 1; i <= 2; ++i) {
                floor.keys[key] = 3;
                if (key == VK_NEXT && i == 1) floor.keys[VK_SPACE] = 3;
                floor.draw(1280, 720, 8000 + 16 * i);
                floor.keys[key] = floor.keys[VK_SPACE] = 0;
                write_png((std::string(key == VK_PRIOR ? "storey_up" : "storey_down") + std::to_string(i) + ".png").c_str(), floor.pix, floor.w, floor.h);
            }
    }

    // On a floor that kills and on spikes, and two blocks from each secret, to be looked at (once to be found, once found).
    const trmap::Level now = view();
    g_rows.at("secrets").value = 1;
    // (3, 4: two blocks from a trap, where a current is)
    static const char* const kNames[] = {"", "deadly", "spikes", "trap", "current", "bridge", "climb", "bars", "block"};
    const auto stands = [&](size_t r, int k) {          // (a block, on one of the four sides)
        const trmap::Room& R = now.rooms[r];
        const int x = R.x + k / R.nz * 1024 + 512, z = R.z + k % R.nz * 1024 + 512;
        return std::any_of(now.marks.begin(), now.marks.end(), [&](const trmap::Mark& m) {
            return m.kind == trmap::kMarkBlock && m.room == static_cast<int>(r) && std::abs(m.x - x) + std::abs(m.z - z) == 1024;
        });
    };
    const auto bridged = [&](size_t r, int k) {
        return std::any_of(now.decks.begin(), now.decks.end(), [&](const trmap::Deck& d) { return d.room == static_cast<int>(r) && d.idx == k; });
    };
    for (const int danger : {1, 2, 3, 4, 5, 6, 7, 8})
        for (size_t r = 0, done = 0; r < now.rooms.size() && !done; ++r) {
            const trmap::Room& R = now.rooms[r];
            for (int k = 0; k < R.sectors() && !R.twin && !done; ++k) {
                if (!(danger == 3 ? R.trap[k] != 0 : danger == 4 ? R.flow[k] >= 0 : danger == 5 ? bridged(r, k) : danger == 8 ? stands(r, k) :
                      danger > 5 ? (trmap::climb_at(now, static_cast<int>(r), k) & (danger == 6 ? trmap::kClimbWalls : trmap::kClimbBars)) != 0 : R.danger[k] == danger) || R.floor[k] == trmap::kWall || !R.seen[k]) continue;
                done = 1;
                int on = trmap::floor_y(R, k, 512, 512);
                for (const trmap::Deck& d : now.decks)          // (on the bridge, not under it)
                    if (danger == 5 && d.room == static_cast<int>(r) && d.idx == k) on = d.y_at(512, 512);
                stand(static_cast<int>(r), R.x + k / R.nz * 1024 + 512, on, R.z + k % R.nz * 1024 + 512, 0x2000);
                ticks();
                Shown near_by("map"), round("minimap");
                near_by.v.shown(near_by.v.user, 1);
                CHECK(near_by.draw(1280, 720, 9000) && round.draw(238, 238, 9000));
                write_png((std::string(kNames[danger]) + ".png").c_str(), near_by.pix, near_by.w, near_by.h);
                write_png((std::string(kNames[danger]) + "_minimap.png").c_str(), round.pix, 238, 238);
            }
        }
    uint32_t drawn = 0;
    for (size_t r = 0; r < now.rooms.size(); ++r) {
        const trmap::Room& R = now.rooms[r];
        for (int k = 0; k < R.sectors() && !R.twin; ++k) {
            const uint8_t n = R.secret[k];
            if (n == trmap::kNoSecret || drawn >> n & 1) continue;
            drawn |= 1u << n;
            stand(static_cast<int>(r), R.x + k / R.nz * 1024 + 512, trmap::floor_y(R, k, 512, 512), R.z + k % R.nz * 1024 + 512, 0x2000);
            ticks();
            CHECK(trmap::secrets_seen(view()) >> n & 1);
            stand(static_cast<int>(r), R.x + k / R.nz * 1024 + 2560, trmap::floor_y(R, k, 512, 512), R.z + k % R.nz * 1024 + 512, 0x2000);
            for (const int found : {0, 1}) {
                put<uint16_t>(g_base, tomb::now->secrets, static_cast<uint16_t>(found << n));
                ticks();
                const std::string name = "secret" + std::to_string(n) + (found ? "_found" : "");
                Shown near_by("map"), round("minimap");
                near_by.v.shown(near_by.v.user, 1);
                CHECK(near_by.draw(1280, 720, 9000) && round.draw(238, 238, 9000));
                write_png((name + ".png").c_str(), near_by.pix, near_by.w, near_by.h);
                write_png((name + "_minimap.png").c_str(), round.pix, 238, 238);
            }
        }
    }
}

// The currents of a level: where the mod says that each floor's pushes her first, and what the game's own function says once it knows the way
// (it looks for it a bit at each call). How many there are.
static int currents_beside(const LevelFile& p, const trmap::Level& all, const char* name) {
    int flows = 0, asked = 0, other = 0, lost = 0;
    for (const trmap::Room& R : all.rooms) flows += static_cast<int>(std::count_if(R.flow.begin(), R.flow.end(), [](int32_t f) { return f >= 0; }));
    if (flows) printf("%s: %d floors with a current", name, flows);
    if (tomb::now->calculate_target && flows) {
        struct Node { int16_t exit, search, next, box; };
        struct Lot { Node* node; int16_t head, tail; uint16_t search, block, step, drop, fly, zones; int16_t target_box, required_box; int32_t target[3]; };
        const auto game_target = reinterpret_cast<int (*)(int32_t*, uint8_t*, Lot*)>(g_base + tomb::now->calculate_target);
        const trmap::Currents c = currents_of(p);
        current_memory(const_cast<uint8_t*>(p.cameras.data()), const_cast<uint8_t*>(p.boxes.data()), const_cast<uint16_t*>(p.overlaps.data()), const_cast<int16_t*>(p.zones.data()), p.box_count);
        put<int32_t>(g_base, tomb::now->flip_status, 0);
        std::vector<uint8_t> her(tomb::ITEM_STRIDE, 0);
        for (size_t cam = 0; cam * tomb::CAMERA_STRIDE < p.cameras.size(); ++cam) {
            const uint8_t* q = p.cameras.data() + cam * tomb::CAMERA_STRIDE;
            Lot lot = {};
            std::vector<Node> nodes(tomb::NO_BOX + 1, Node{tomb::NO_BOX, 0, tomb::NO_BOX, 0});
            lot.node = nodes.data();
            lot.head = lot.tail = lot.target_box = tomb::NO_BOX;
            lot.step = 20 * 1024;
            lot.drop = static_cast<uint16_t>(-20 * 1024);
            lot.fly = 256;
            memcpy(lot.target, q, sizeof lot.target);
            memcpy(&lot.required_box, q + tomb::CAMERA_BOX, 2);
            if (lot.required_box < 0 || lot.required_box >= p.box_count) continue;
            bool known = false;
            for (size_t r = 0; r < all.rooms.size(); ++r)
                for (int k = 0; k < all.rooms[r].sectors(); ++k) {
                    const trmap::Room& R = all.rooms[r];
                    if (R.flow[k] < 0) continue;             // (from wherever there is some current, to every camera)
                    uint16_t box;
                    memcpy(&box, p.sectors[r].data() + static_cast<size_t>(k) * tomb::SECTOR_STRIDE + tomb::SECTOR_BOX, 2);
                    const int x = R.x + k / R.nz * 1024 + 512, z = R.z + k % R.nz * 1024 + 512;
                    put<int32_t>(her.data(), tomb::ITEM_POS_X, x);
                    put<int32_t>(her.data(), tomb::ITEM_POS_Z, z);
                    put<uint16_t>(her.data(), 0x28, box);
                    int32_t to[3] = {};
                    for (int calls = known ? 1 : p.box_count; calls > 0; --calls) game_target(to, her.data(), &lot);
                    known = true;
                    const int way = game_target(to, her.data(), &lot);
                    int tx = 0, tz = 0;
                    const bool mine = trmap::current_target(c, x, z, box, static_cast<int>(cam), &tx, &tz);
                    ++asked;
                    lost += !mine;
                    // (1: it knows the way; without one it goes anywhere)
                    if (mine ? way != 1 && (tx != to[0] || tz != to[2]) : way == 1) ++other;
                    else if (mine && (tx != to[0] || tz != to[2])) ++other;
                }
        }
        printf("; %d ways, %d other than the game's, %d without one", asked, other, lost);
        CHECK(asked > 0 && !other);
    }
    if (flows) puts("");
    return flows;
}

// The bridges of a level: how high the mod says they are, and where the game's own functions put her feet when she stands there. How many.
static int bridges_beside(const trmap::Level& all, const char* name) {
    // What its objects say the floor is: the three bridges, the drawbridge (OBJECT_INFO + 0x20).
    static const uint32_t kFloors[3][3][4] = {{{0x33F40, 0x33F80, 0x34020, 0}, {0x60EA0, 0x60EE0, 0x60F80, 0x60A90}, {0x94FD0, 0x95030, 0x950F0, 0}},
                                              {{0x33D70, 0x33DB0, 0x33E50, 0}, {0x61560, 0x615A0, 0x61640, 0x61150}, {0x93630, 0x93690, 0x93750, 0}},
                                              {{0x33F40, 0x33F80, 0x34020, 0}, {0x61120, 0x61160, 0x61200, 0x60D10}, {0x94950, 0x949B0, 0x94A70, 0}}};   // (Steam's, GOG's, the Gold Edition's)
    const uint32_t* const fn = kFloors[build_row()][tomb::now->bit == TRML_GAME_TR1 ? 0 : tomb::now->bit == TRML_GAME_TR2 ? 1 : 2];
    const auto known = [&](bool on) {
        for (int i = 0; i < 4; ++i)
            if (fn[i]) put<uint8_t*>(g_base, tomb::now->objects + static_cast<size_t>(i < 3 ? tomb::now->bridge + i : tomb::now->drawbridge) * tomb::OBJECT_STRIDE + 0x20, on ? g_base + fn[i] : nullptr);
    };
    const auto get_floor = reinterpret_cast<const uint8_t* (*)(int, int, int, int16_t*)>(g_base + tomb::now->get_floor);
    const auto get_height = reinterpret_cast<int (*)(const uint8_t*, int, int, int)>(g_base + tomb::now->get_height);
    known(true);
    int asked = 0, other = 0, not_there = 0;
    for (const trmap::Deck& d : all.decks) {
        const trmap::Room& R = all.rooms[d.room];
        for (const auto& [fx, fz] : {std::pair(512, 512), std::pair(100, 300), std::pair(900, 200), std::pair(300, 1000)}) {
            const int x = R.x + d.idx / R.nz * 1024 + fx, z = R.z + d.idx % R.nz * 1024 + fz, y = d.y_at(fx, fz);
            int16_t room = static_cast<int16_t>(d.room);
            const uint8_t* s = get_floor(x, y - 8, z, &room);
            const int height = get_height(s, x, y - 8, z);
            ++asked;
            if (height == y) continue;
            if (height == trmap::floor_y(R, d.idx, fx, fz) || height > y + 1024) ++not_there;      // (nothing in the floor data says that there is one)
            else ++other;
            if (fx == 512) printf("  room %d, sector %d: %d, not %d\n", d.room, d.idx, height, y);
        }
    }
    known(false);
    if (asked) printf("%s: %zu sectors with a bridge; %d places, %d of another height, %d where the game has none\n", name, all.decks.size(), asked, other, not_there);
    CHECK(!other && !not_there);
    return static_cast<int>(all.decks.size());
}

// What can be climbed in a level: what the mod says of the lowest floors, and what the game finds in the floor data when she is there (it keeps
// where that begins).
static void climbs_beside(const LevelFile& p, const trmap::Level& all, const char* name, int* walls, int* bars) {
    static const uint32_t kFound[3][3] = {{0, 0x434EC0, 0x496C10}, {0, 0x433F80, 0x493CD0}, {0, 0x433140, 0x494E70}};   // (Steam's, GOG's, the Gold Edition's)
    const uint32_t found = kFound[build_row()][tomb::now->bit == TRML_GAME_TR1 ? 0 : tomb::now->bit == TRML_GAME_TR2 ? 1 : 2];
    const auto get_height = reinterpret_cast<int (*)(const uint8_t*, int, int, int)>(g_base + tomb::now->get_height);
    int asked = 0, other = 0, shown = 0, hung = 0;
    for (size_t r = 0; r < all.rooms.size(); ++r) {
        const trmap::Room& R = all.rooms[r];
        for (int k = 0; k < R.sectors(); ++k) {
            if (R.floor[k] == trmap::kWall || R.door[k] >= 0) continue;
            const uint8_t climb = R.twin ? 0 : trmap::climb_at(all, static_cast<int>(r), k);
            shown += std::popcount(static_cast<unsigned>(climb & trmap::kClimbWalls));
            hung += (climb & trmap::kClimbBars) != 0;
            if (!found || R.pit[k] != trmap::kNoRoom) continue;
            const int x = R.x + k / R.nz * 1024 + 512, z = R.z + k % R.nz * 1024 + 512;
            get_height(p.sectors[r].data() + static_cast<size_t>(k) * tomb::SECTOR_STRIDE, x, R.floor[k] * 256, z);
            const uint16_t* d;
            memcpy(&d, g_base + found, sizeof d);
            int its = 0;
            for (int guard = 0; d && guard < 8; ++guard, ++d) {
                const int kind = *d & 0x1F;
                if (kind == 4) break;
                if (kind == 6) its |= *d >> 8 & 15;
                if (kind == 19) its |= trmap::kClimbBars;
                if (*d & 0x8000) break;
            }
            ++asked;
            other += its != R.climb[k];
        }
    }
    if (shown || hung) printf("%s: %d walls to climb, %d floors under bars\n", name, shown, hung);
    if (other) printf("%s: %d of %d floors are other than the game's\n", name, other, asked);
    CHECK(!other);
    *walls += shown;
    *bars += hung;
}

// The blocks of a level, once the game itself has put the floor on top of them: each is found, also where it is as high as the room.
static int blocks_beside(LevelFile& p, trmap::Level all, const char* name) {
    static const uint32_t kRaise[3][3] = {{0x31C00, 0x5EB90, 0x925C0}, {0x31A10, 0x5F230, 0x90C10}, {0x31C00, 0x5EEE0, 0x91FE0}};   // (Steam's, GOG's, the Gold Edition's)
    static const uint32_t kBoxes[3] = {0x4C0D20, 0x4BDDE0, 0x4BEF80};                                                               // (III's)
    const int game = tomb::now->bit == TRML_GAME_TR1 ? 0 : tomb::now->bit == TRML_GAME_TR2 ? 1 : 2;
    const uint32_t raise = kRaise[build_row()][game];
    put(g_base, tomb::now->boxes ? tomb::now->boxes : kBoxes[build_row()], p.boxes.data());
    // As the game when a level begins (InitialiseMovingBlock), which leaves alone a block that is a block and a half or more from the floor of
    // its place: one that is up in the air, and in the Gold Edition's levels one that stands in a wall, where the sector has no box.
    const auto get_floor = reinterpret_cast<const uint8_t* (*)(int, int, int, int16_t*)>(g_base + tomb::now->get_floor);
    const auto get_height = reinterpret_cast<int (*)(const uint8_t*, int, int, int)>(g_base + tomb::now->get_height);
    std::vector<uint8_t*> blocks = blocks_of(p);
    std::erase_if(blocks, [&](const uint8_t* it) {
        int32_t at[3];
        int16_t room;
        memcpy(at, it + tomb::ITEM_POS_X, sizeof at);
        memcpy(&room, it + tomb::ITEM_ROOM, 2);
        const uint8_t* s = get_floor(at[0], at[1], at[2], &room);
        return std::abs(at[1] - get_height(s, at[0], at[1], at[2])) >= 0x600;
    });
    for (uint8_t* it : blocks) reinterpret_cast<void (*)(uint8_t*, int)>(g_base + raise)(it, -1024);
    CHECK(trmap::read_rooms(p.rooms.data(), p.room_count, p.floor_data.data(), &all));
    for (trmap::Mark& m : all.marks) m.found = false;
    trmap::find_marks(all, 0);
    int n = 0, walls = 0, behind = 0, lost = 0;
    for (const trmap::Mark& m : all.marks) {
        if (m.kind != trmap::kMarkBlock) continue;
        const trmap::Room& R = all.rooms[m.room];
        ++n;
        walls += R.floor[(m.z - R.z) / 1024 + (m.x - R.x) / 1024 * R.nz] == trmap::kWall;
        if (m.found) continue;
        // Other blocks are all round it: once they are out of the way it must be found.
        ++behind;
        trmap::Level Q = all;
        const auto move = [&](int by) {
            for (uint8_t* it : blocks)
                if (it != p.items.data() + static_cast<size_t>(m.item) * tomb::ITEM_STRIDE) reinterpret_cast<void (*)(uint8_t*, int)>(g_base + raise)(it, by);
        };
        move(1024);
        CHECK(trmap::read_rooms(p.rooms.data(), p.room_count, p.floor_data.data(), &Q));
        trmap::find_marks(Q, 0);
        move(-1024);
        for (const trmap::Mark& a : Q.marks)
            if (a.item == m.item && a.kind == trmap::kMarkBlock && !a.found) ++lost, printf("  block %d in room %d is never found\n", m.item, m.room);
    }
    if (n) printf("%s: %d blocks, %d as high as the room, %d behind others, %d never found\n", name, n, walls, behind, lost);
    CHECK(!lost && behind <= 1);
    return n;
}

// The game's own GetFloor and GetHeight, from a copy of its DLL that is not started, beside what the mod makes of the same
// places: the shapes of rooms, sectors and floor data are the ones in src/games.h.
// The game's own line of sight, as the mod asks for it: along the rows of a room, free from end to end or with a wall between.
static void sights_beside(const LevelFile& p, const trmap::Level& L, const char* name) {
    const auto game_sight = [](level::Point from, level::Point to) { return reinterpret_cast<int (*)(level::Point*, level::Point*)>(g_base + tomb::now->sight)(&from, &to) != 0; };
    const auto odd = [&](int r, int k) {                // is it a doorway, where the heights are those of the next room, or is its ceiling aslant?
        const trmap::Room& R = L.rooms[r];
        if (R.pit[k] != trmap::kNoRoom) {               // (or does the one of the room below stand up into this one, as a hedge does in III's garden?)
            const trmap::Room& Q = L.rooms[R.pit[k]];
            const int xi = (R.x - Q.x) / 1024 + k / R.nz, zi = (R.z - Q.z) / 1024 + k % R.nz;
            if (Q.floor[zi + xi * Q.nz] < R.floor[k]) return true;
        }
        uint16_t at;
        memcpy(&at, p.sectors[r].data() + static_cast<size_t>(k) * tomb::SECTOR_STRIDE, 2);
        for (bool more = at != 0; more; at += 2) {
            const uint16_t w = p.floor_data[at];
            const int sort = w & 0x1F;
            if (sort == 1 || sort == 3 || (sort >= 9 && sort <= 0x12 && sort != 0x0B && sort != 0x0C && sort != 0x0D && sort != 0x0E)) return true;
            if (sort > 0x12 || (sort > 3 && sort < 7)) return false;   // (what comes after the shapes)
            more = !(w & 0x8000);
        }
        return false;
    };
    int free = 0, walled = 0, wrong = 0;
    for (int r = 0; r < p.room_count; ++r) {
        const trmap::Room& R = L.rooms[r];
        for (int xi = 1; xi + 1 < R.nx && !R.twin; ++xi)
            for (int from = 1; from + 1 < R.nz; ++from)
                for (int to = from + 1; to + 1 < R.nz; ++to) {
                    const int a = from + xi * R.nz, b = to + xi * R.nz;
                    if (R.floor[a] == trmap::kWall || R.floor[b] == trmap::kWall) continue;
                    const int y = R.floor[a] * 256 - 600;
                    bool open = true, wall = false;
                    for (int k = a; k <= b; ++k) {
                        wall |= R.floor[k] == trmap::kWall && R.door[k] < 0;
                        open &= R.floor[k] != trmap::kWall && R.floor[k] * 256 - 500 >= y && R.ceil[k] * 256 + 300 <= y && !odd(r, k);
                    }
                    const bool ends = R.ceil[a] * 256 + 300 <= y && R.floor[b] * 256 - 500 >= y && R.ceil[b] * 256 + 300 <= y;
                    if (!ends || (!open && !wall)) continue;
                    const int x = R.x + xi * 1024 + 512;
                    const level::Point eye = {x, y, R.z + from * 1024 + 512, static_cast<int16_t>(r)}, it = {x, y, R.z + to * 1024 + 512, static_cast<int16_t>(r)};
                    ++(open ? free : walled);
                    wrong += game_sight(eye, it) != open;
                }
    }
    printf("%s: %d lines of sight free, %d with a wall between; the game thinks otherwise of %d\n", name, free, walled, wrong);
    CHECK(free + walled > 20 && !wrong);
}

static void floors(const char* dll, int count, char** files) {
    char path[MAX_PATH];
    GetFullPathNameA(dll, MAX_PATH, path, nullptr);
    g_base = reinterpret_cast<uint8_t*>(LoadLibraryA(path));
    setvbuf(stdout, nullptr, _IONBF, 0);
    CHECK(g_base != nullptr);
    if (!g_base) return;
    const auto get_floor = reinterpret_cast<const uint8_t* (*)(int, int, int, int16_t*)>(g_base + tomb::now->get_floor);
    const auto get_height = reinterpret_cast<int (*)(const uint8_t*, int, int, int)>(g_base + tomb::now->get_height);
    uint32_t seed = 1;
    const auto random = [&](int n) { return static_cast<int>((seed = seed * 1103515245 + 12345) >> 8) % n; };
    int all_vehicles = 0, all_secrets = 0, all_flows = 0, all_traps = 0, all_decks = 0, all_walls = 0, all_bars = 0, all_blocks = 0;
    for (int i = 0; i < count; ++i) {
        LevelFile p;
        trmap::Level L;
        CHECK(p.load(files[i]));
        if (p.room < 0) continue;
        for (int n = 0; n < p.item_count; ++n) {             // (its drawbridges open)
            uint8_t* it = p.items.data() + static_cast<size_t>(n) * tomb::ITEM_STRIDE;
            int16_t object;
            memcpy(&object, it + tomb::ITEM_OBJECT, 2);
            if (tomb::now->drawbridge && object == tomb::now->drawbridge) put<int16_t>(it, tomb::ITEM_STATE, tomb::DOOR_STATE_OPEN);
        }
        game_memory(p.rooms.data(), p.room_count, p.floor_data.data(), p.items.data());
        CHECK(trmap::read_rooms(p.rooms.data(), p.room_count, p.floor_data.data(), &L));
        // Once she has seen every floor, every vehicle of the level is on the map: also those on and under water.
        int vehicles = 0, shown = 0;
        trmap::Level all = L;
        for (trmap::Room& R : all.rooms) std::fill(R.seen.begin(), R.seen.end(), uint8_t(1));
        trmap::read_items(p.rooms.data(), p.room_count, p.items.data(), &all);
        trmap::find_marks(all, 0);
        for (const trmap::Mark& m : all.marks)
            if (m.kind == trmap::kMarkVehicle) ++vehicles, shown += trmap::mark_shown(m);
        if (vehicles) printf("%s: %d vehicles, %d shown\n", strrchr(files[i], '\\') + 1, vehicles, shown);
        CHECK(vehicles == shown);
        // And so is everything else (but for a few doors and trapdoors high above any floor).
        trmap::read_marks(p.rooms.data(), p.room_count, p.floor_data.data(), p.items.data(), &all);
        trmap::read_items(p.rooms.data(), p.room_count, p.items.data(), &all);
        trmap::find_marks(all, 0);
        int lost = 0;
        for (const trmap::Mark& m : all.marks)
            if (!m.found && !all.rooms[m.room].twin && m.kind != trmap::kMarkDoor && m.kind != trmap::kMarkHatch) ++lost, printf("  item %d (object %d, kind %d) in room %d is never found\n", m.item, m.object, m.kind, m.room);
        printf("%s: %zu markers, %d never found; %zu slabs\n", strrchr(files[i], '\\') + 1, all.marks.size(), lost, all.slabs.size());
        CHECK(!lost);
        all_vehicles += vehicles;
        trmap::read_floors(p.rooms.data(), p.room_count, p.floor_data.data(), p.items.data(), currents_of(p), &all);
        all_flows += currents_beside(p, all, strrchr(files[i], '\\') + 1);
        trmap::read_items(p.rooms.data(), p.room_count, p.items.data(), &all);
        all_decks += bridges_beside(all, strrchr(files[i], '\\') + 1);
        int traps = 0;
        for (const uint32_t t : all.traps) traps += all.rooms[t >> 16].trap[t & 0xFFFF] == 1 && all.rooms[t >> 16].floor[t & 0xFFFF] != trmap::kWall;
        if (traps) printf("%s: %d floors with a trap\n", strrchr(files[i], '\\') + 1, traps);
        CHECK(traps == static_cast<int>(all.traps.size()));
        all_traps += traps;
        int deadly = 0, spiked = 0, spikes = 0;
        for (const trmap::Room& R : all.rooms)
            for (int k = 0; k < R.sectors() && !R.twin; ++k) deadly += R.danger[k] == trmap::kDeadly, spiked += R.danger[k] == trmap::kSpikes;
        for (int n = 0; n < p.item_count; ++n) {
            int16_t object;
            memcpy(&object, p.items.data() + static_cast<size_t>(n) * tomb::ITEM_STRIDE + tomb::ITEM_OBJECT, 2);
            spikes += object == tomb::now->spikes;
        }
        if (deadly || spikes) printf("%s: %d floors kill, %d have spikes (%d items)\n", strrchr(files[i], '\\') + 1, deadly, spiked, spikes);
        const uint32_t secrets = trmap::secrets_seen(all);
        if (secrets) printf("%s: %d secrets\n", strrchr(files[i], '\\') + 1, std::popcount(secrets));
        all_secrets += std::popcount(secrets);
        int asked = 0, elsewhere = 0, other_height = 0, moved = 0;
        for (int r = 0; r < p.room_count; ++r) {
            const trmap::Room& R = L.rooms[r];
            for (int n = 0; n < 400; ++n) {
                const int k = random(R.sectors());
                if (R.floor[k] == trmap::kWall && R.door[k] < 0) continue;
                const int x = R.x + k / R.nz * 1024 + random(1024), z = R.z + k % R.nz * 1024 + random(1024);
                const int y = (R.floor[k] == trmap::kWall ? 0 : R.floor[k] * 256) + random(8192) - 6144;   // (also above and below it)
                int16_t room = static_cast<int16_t>(r);
                const uint8_t* s = get_floor(x, y, z, &room);
                int mine = r, at = 0;
                ++asked;
                if (!trmap::locate(L, x, y, z, &mine, &at) || mine != room || p.sectors[mine].data() + at * tomb::SECTOR_STRIDE != s) {
                    ++elsewhere;
                    continue;
                }
                moved += mine != r;
                const int height = get_height(s, x, y, z);
                for (int below; (below = trmap::room_below(L.rooms[mine], at, x - L.rooms[mine].x, z - L.rooms[mine].z)) != trmap::kNoRoom;) {
                    mine = below;
                    const trmap::Room& Q = L.rooms[mine];
                    at = std::clamp((z - Q.z) >> 10, 0, Q.nz - 1) + std::clamp((x - Q.x) >> 10, 0, Q.nx - 1) * Q.nz;
                }
                const trmap::Room& Q = L.rooms[mine];
                other_height += height != trmap::floor_y(Q, at, x - Q.x, z - Q.z);
            }
        }
        printf("%s: %d places, %d in another room, %d elsewhere, %d of another height\n", strrchr(files[i], '\\') + 1, asked, moved, elsewhere, other_height);
        CHECK(asked > 1000 && moved > 100 && !elsewhere && !other_height);
        sights_beside(p, L, strrchr(files[i], '\\') + 1);
        climbs_beside(p, all, strrchr(files[i], '\\') + 1, &all_walls, &all_bars);
        all_blocks += blocks_beside(p, all, strrchr(files[i], '\\') + 1);
    }
    printf("%d walls to climb, %d floors under bars, %d blocks in all\n", all_walls, all_bars, all_blocks);
    CHECK((all_walls > 100) == (tomb::now->bit != TRML_GAME_TR1) && (all_bars > 100) == (tomb::now->bit == TRML_GAME_TR3) && all_blocks > 30);
    CHECK((all_vehicles > 0) == (tomb::now->vehicle != 0));
    printf("%d floors with a current, %d with a trap in all\n", all_flows, all_traps);
    CHECK(all_flows > 100 && all_traps > 50 && all_decks > 20);
    printf("%d secrets in all\n", all_secrets);
    CHECK((all_secrets > 0) == (tomb::now->secrets != 0));
}

// The levels' names in every language of the game (its folder TEXT, or a copy), and the help line inside a small window.
static void texts(const std::wstring& folder) {
    const bool first = tomb::now->bit == TRML_GAME_TR1, second = tomb::now->bit == TRML_GAME_TR2;
    const int levels = first ? 20 : second ? 24 : 27;
    for (const char* l : kLanguages) {
        for (int n = 0; n < levels; ++n) {
            const std::string& name = level_name(folder, l, n);
            if (name.empty()) printf("%s: level %d has no name\n", l, n);
            CHECK(!name.empty() && name.find_first_of("=\r\n") == std::string::npos);
        }
        speak(l);
        text_language(l);
        const std::string dot = "   \xC2\xB7   ";
        const std::string keys = said("drag / W A S D: move") + dot + said("wheel / + -: zoom") + dot + said("right click / Space: Lara") +
                                 dot + said("P: pin") + dot + "M / " + said("Esc: close");
        const int w = text_width(keys.c_str(), FACE_TEXT, 768 * 19 / 1000), room = 1024 - 2 * 23;
        if (w > room) printf("%s: the help line is %d wide, not %d\n", l, w, room);
        CHECK(w <= room);
    }
    if (first) CHECK(level_name(folder, "en", 1) == "Caves" && level_name(folder, "de", 0) == "Laras Anwesen" && level_name(folder, "en", 19) == "The Hive");
    else if (second) CHECK(level_name(folder, "en", 1) == "The Great Wall" && level_name(folder, "it", 2) == "Venezia" && level_name(folder, "en", 23) == "Nightmare in Vegas");
    else CHECK(level_name(folder, "en", 0) == "Lara's Home" && level_name(folder, "en", 13) == "Nevada Desert" && level_name(folder, "en", 26) == "Reunion");
    CHECK(level_name(folder, "en", levels).empty() && level_name(folder, "en", -1).empty() && level_name(folder, "xx", 1).empty());
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    g_build = build_of(atoi(argv[1]));
    tomb::now = &tomb::game(1u << (atoi(argv[1]) - 1), g_build);
    if (argc > 4 && !strcmp(argv[2], "floors")) {
        floors(argv[3], argc - 4, argv + 4);
        const int code = finish();
        fflush(stdout);
        TerminateProcess(GetCurrentProcess(), static_cast<UINT>(code));   // (the game's DLL is not asked to clean up)
    }
    if (argc == 4 && !strcmp(argv[2], "texts")) {
        texts(std::wstring(argv[3], argv[3] + strlen(argv[3])));
        return finish();
    }
    if (argc == 4) {
        start_mod();
        real_level(argv[2], atoi(argv[3]));
        return finish();
    }
    if (argc == 3 && !strcmp(argv[2], "saves")) {
        g_hooks = true;
        start_mod();
        saves_tests();
        return finish();
    }
    core_tests();
    start_mod();
    mod_tests();
    items_tests();
    secrets_tests();
    dangers_tests();
    letters_tests();
    storeys_tests();
    climbs_tests();
    blocks_tests();
    off_tests();
    pins_tests();
    beings_tests();
    shut_tests();
    return finish();
}
