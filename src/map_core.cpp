// The explored-area map: data, sight rays, file format, drawing. See map_core.h.
// From Tomb Raider Remastered Remastered (src/map_core.cpp; linerec, MIT).
#include "map_core.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>

namespace trmap {

namespace {

constexpr double kPi = 3.14159265358979323846;

template <class T> T rd(const uint8_t* p, size_t off) {
    T v;
    memcpy(&v, p + off, sizeof(T));
    return v;
}
int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// The sector of room R at world (x, z), clamped into the grid the way GetFloor clamps it: the edge rows (walls and
// openings) only from their inner side.
int engine_index(const Room& R, int x, int z) {
    int zi = (z - R.z) >> 10, xi = (x - R.x) >> 10;
    const int inner_hi = R.nx - 2 >= 1 ? R.nx - 2 : 1;
    if (zi <= 0) {
        zi = 0;
        xi = clampi(xi, 1, inner_hi);
    } else if (zi >= R.nz - 1) {
        zi = R.nz - 1;
        xi = clampi(xi, 1, inner_hi);
    } else {
        xi = clampi(xi, 0, R.nx - 1);
    }
    return clampi(zi, 0, R.nz - 1) + clampi(xi, 0, R.nx - 1) * R.nz;
}

// The sector of room R at world (x, z), just kept inside the grid (going up or down through a floor or ceiling).
int plain_index(const Room& R, int x, int z) {
    return clampi((z - R.z) >> 10, 0, R.nz - 1) + clampi((x - R.x) >> 10, 0, R.nx - 1) * R.nz;
}

// Floor data entries by kind (the low 5 bits): those about the floor and the ceiling come first, each with a second word.
bool floor_kind(int k) { return k == 2 || k == 7 || k == 8 || (k >= 11 && k <= 14); }
bool ceil_kind(int k) { return k == 3 || k == 9 || k == 10 || (k >= 15 && k <= 18); }

// The two triangles of kinds 7 to 18: how much each is moved (5 bits each, signed), and the four corners (4 bits each).
struct Corners {
    int rise[2], c[4];
    Corners(uint16_t kind, uint16_t word) {
        const auto five = [](int v) { return (v & 0x1F) - ((v & 0x10) << 1); };
        rise[0] = five(kind >> 10);
        rise[1] = five(kind >> 5);
        for (int i = 0; i < 4; ++i) c[i] = word >> (4 * i) & 15;
    }
};

void read_floor(uint16_t kind, uint16_t word, int8_t floor, Shape* s) {
    const int k = kind & 0x1F;
    if (k == 2) {
        for (Side& p : s->floor) p.y = static_cast<int16_t>(floor * kClick), p.tilt_x = static_cast<int8_t>(word & 0xFF), p.tilt_z = static_cast<int8_t>(word >> 8);
    } else {
        const Corners q(kind, word);
        const int* c = q.c;
        const bool sum = k == 7 || k == 11 || k == 12;
        s->floor_cut = sum ? kCutSum : kCutEven;
        s->floor[0].tilt_z = static_cast<int8_t>(c[2] - c[1]);
        s->floor[0].tilt_x = static_cast<int8_t>(sum ? c[0] - c[1] : c[3] - c[2]);
        s->floor[1].tilt_z = static_cast<int8_t>(c[3] - c[0]);
        s->floor[1].tilt_x = static_cast<int8_t>(sum ? c[3] - c[2] : c[0] - c[1]);
        for (int i = 0; i < 2; ++i) s->floor[i].y = static_cast<int16_t>((floor + q.rise[i]) * kClick);
        s->floor[0].solid = k == 12 || k == 14;
        s->floor[1].solid = k == 11 || k == 13;
    }
    for (Side& p : s->floor) p.lip = static_cast<int16_t>(p.y + (std::abs(p.tilt_x) + std::abs(p.tilt_z)) * kClick);
}

void read_ceil(uint16_t kind, uint16_t word, int8_t ceil, Shape* s) {
    const int k = kind & 0x1F;
    int rise[2] = {}, slope[2];
    if (k == 3) {
        slope[0] = slope[1] = std::abs(static_cast<int8_t>(word & 0xFF)) + std::abs(static_cast<int8_t>(word >> 8));
    } else {
        const Corners q(kind, word);
        const auto edge = [&](int a, int b) { return std::abs(q.c[a] - q.c[b]); };
        const bool sum = k == 9 || k == 15 || k == 16;
        s->ceil_cut = sum ? kCutSum : kCutEven;
        slope[0] = edge(2, 1) + (sum ? edge(3, 2) : edge(0, 1));
        slope[1] = edge(3, 0) + (sum ? edge(0, 1) : edge(3, 2));
        for (int i = 0; i < 2; ++i) rise[i] = q.rise[i];
        s->ceil[0].solid = k == 16 || k == 18;
        s->ceil[1].solid = k == 15 || k == 17;
    }
    for (int i = 0; i < 2; ++i) s->ceil[i].lip = static_cast<int16_t>((ceil + rise[i] - slope[i]) * kClick);
}

int floor_lip(const Room& r, int idx, int fx, int fz) {
    const Shape* s = r.shape_of(idx);
    return s ? s->floor_at(fx, fz).lip : r.floor[idx] * kClick;
}
int ceil_lip(const Room& r, int idx, int fx, int fz) {
    const Shape* s = r.shape_of(idx);
    return s ? s->ceil_at(fx, fz).lip : r.ceil[idx] * kClick;
}

}  // namespace

bool read_rooms(const uint8_t* rooms, int count, const uint16_t* fd, Level* out) {
    if (!rooms || !fd || count <= 0 || count > tomb::MAX_ROOMS_SANITY) return false;
    std::vector<Room> next(static_cast<size_t>(count));
    std::vector<uint8_t> twin(static_cast<size_t>(count), 0);
    for (int i = 0; i < count; ++i) {
        const int16_t f = rd<int16_t>(rooms + static_cast<size_t>(i) * tomb::ROOM_SIZE, tomb::ROOM_FLIPPED);
        if (f >= 0 && f < count) twin[f] = 1;
    }
    for (int i = 0; i < count; ++i) {
        const uint8_t* r = rooms + static_cast<size_t>(i) * tomb::ROOM_SIZE;
        Room& R = next[i];
        R.x = rd<int32_t>(r, tomb::ROOM_X);
        R.z = rd<int32_t>(r, tomb::ROOM_Z);
        R.nz = rd<int16_t>(r, tomb::ROOM_NZ);
        R.nx = rd<int16_t>(r, tomb::ROOM_NX);
        if (R.nx < 1 || R.nz < 1 || R.nx > 256 || R.nz > 256) return false;
        const uint16_t flags = rd<uint16_t>(r, tomb::ROOM_FLAGS);
        R.water = (flags & 1) != 0;
        R.swamp = tomb::now->triangles && (flags & 0x80) != 0;
        R.twin = twin[i] != 0;
        const uint8_t* sec = rd<const uint8_t*>(r, tomb::ROOM_SECTORS);
        if (!sec) return false;
        const int n = R.sectors();
        R.floor.resize(n);
        R.ceil.resize(n);
        R.tilt_x.assign(n, 0);
        R.tilt_z.assign(n, 0);
        R.pit.resize(n);
        R.sky.resize(n);
        R.door.assign(n, -1);
        R.shape.assign(n, -1);
        for (int k = 0; k < n; ++k) {
            const uint8_t* s = sec + static_cast<size_t>(k) * tomb::SECTOR_STRIDE;
            R.floor[k] = rd<int8_t>(s, tomb::SECTOR_FLOOR);
            R.ceil[k] = rd<int8_t>(s, tomb::SECTOR_CEILING);
            R.pit[k] = rd<uint8_t>(s, tomb::SECTOR_PIT);
            R.sky[k] = rd<uint8_t>(s, tomb::SECTOR_SKY);
            const uint16_t fdi = rd<uint16_t>(s, tomb::SECTOR_FD_INDEX);
            if (!fdi) continue;
            // As GetFloor reads them: [the floor] [the ceiling] [an opening], then all the rest.
            const uint16_t* p = fd + fdi;
            Shape shape;
            for (Side& f : shape.floor) f.lip = f.y = static_cast<int16_t>(R.floor[k] * kClick);
            for (Side& c : shape.ceil) c.lip = static_cast<int16_t>(R.ceil[k] * kClick);
            bool more = true, shaped = false;
            const auto next = [&] { more = !(p[0] & 0x8000); p += 2; };
            const auto floor_entry = [&] {
                if ((p[0] & 0x1F) == 2) {
                    R.tilt_x[k] = static_cast<int8_t>(p[1] & 0xFF);
                    R.tilt_z[k] = static_cast<int8_t>(p[1] >> 8);
                }
                if (R.floor[k] != kWall) read_floor(p[0], p[1], R.floor[k], &shape);
                shaped = true;
                next();
            };
            const bool first = floor_kind(p[0] & 0x1F);
            if (first) floor_entry();
            if (more && ceil_kind(p[0] & 0x1F)) {
                if (R.ceil[k] != kWall) read_ceil(p[0], p[1], R.ceil[k], &shape);
                shaped = true;
                next();
                // The other way round, as some sectors of the Gold Edition's levels have them: GetHeight finds the floor wherever it is, but
                // GetFloor looks for no opening behind it.
                if (more && !first && floor_kind(p[0] & 0x1F)) floor_entry(), more = false;
            }
            if (more && (p[0] & 0x1F) == 1 && p[1] != 0xFF && p[1] < count) R.door[k] = static_cast<int16_t>(p[1]);
            if (shaped && tomb::now->triangles) {
                R.shape[k] = static_cast<int32_t>(R.shapes.size());
                R.shapes.push_back(shape);
            }
        }
        const bool keep = static_cast<size_t>(i) < out->rooms.size() && out->rooms[i].nx == R.nx &&
                          out->rooms[i].nz == R.nz && out->rooms[i].seen.size() == static_cast<size_t>(n);
        if (keep) R.seen = out->rooms[i].seen;
        else R.seen.assign(n, 0);
        if (keep) R.secret = out->rooms[i].secret;
        else R.secret.assign(n, kNoSecret);
        if (keep) R.danger = out->rooms[i].danger;
        else R.danger.assign(n, kNoDanger);
        if (keep) R.flow = out->rooms[i].flow;
        else R.flow.assign(n, -1);
        if (keep) R.trap = out->rooms[i].trap;
        else R.trap.assign(n, 0);
        if (keep) R.climb = out->rooms[i].climb;
        else R.climb.assign(n, 0);
    }
    out->rooms.swap(next);
    return true;
}

uint32_t level_hash(const Level& L) {
    uint32_t sum = 0;
    for (const Room& R : L.rooms) {
        uint32_t h = 2166136261u;
        for (int v : {R.x, R.z, R.nx, R.nz}) {
            for (int b = 0; b < 4; ++b) {
                h ^= static_cast<uint32_t>(v >> (8 * b)) & 0xFF;
                h *= 16777619u;
            }
        }
        sum += h;   // a sum: the same whichever index a flip-map pair's halves sit at
    }
    uint32_t h = sum ^ (static_cast<uint32_t>(L.rooms.size()) * 2654435761u);
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return h;
}

uint32_t geometry_sig(const Level& L) {
    uint32_t h = 2166136261u;
    auto mix = [&](const void* p, size_t n) {
        const uint8_t* b = static_cast<const uint8_t*>(p);
        for (size_t i = 0; i < n; ++i) {
            h ^= b[i];
            h *= 16777619u;
        }
    };
    for (const Room& R : L.rooms) {
        mix(R.floor.data(), R.floor.size());
        mix(R.ceil.data(), R.ceil.size());
        mix(R.pit.data(), R.pit.size());
        mix(R.sky.data(), R.sky.size());
        mix(R.door.data(), R.door.size() * sizeof(int16_t));
    }
    return h;
}

int floor_y(const Room& r, int idx, int fx, int fz) {
    fx &= 1023;
    fz &= 1023;
    const Shape* s = r.shape_of(idx);
    const Side* side = s ? &s->floor_at(fx, fz) : nullptr;
    int h = side ? side->y : r.floor[idx] * kClick;
    const int tx = side ? side->tilt_x : r.tilt_x[idx], tz = side ? side->tilt_z : r.tilt_z[idx];
    // As GetHeight: each slope adds from 0 at its high edge.
    h += tz < 0 ? -((fz * tz) >> 2) : (((1023 - fz) * tz) >> 2);
    h += tx < 0 ? -((fx * tx) >> 2) : (((1023 - fx) * tx) >> 2);
    return h;
}

int room_below(const Room& r, int idx, int fx, int fz) {
    const Shape* s = r.shape_of(idx);
    return s && s->floor_at(fx, fz).solid ? kNoRoom : r.pit[idx];
}
int room_above(const Room& r, int idx, int fx, int fz) {
    const Shape* s = r.shape_of(idx);
    return s && s->ceil_at(fx, fz).solid ? kNoRoom : r.sky[idx];
}

bool locate(const Level& L, int x, int y, int z, int* room, int* idx) {
    const int n = static_cast<int>(L.rooms.size());
    int r = *room;
    if (r < 0 || r >= n) return false;
    int k = 0;
    for (int hops = 0;; ++hops) {
        const Room& R = L.rooms[r];
        if (R.sectors() <= 0) return false;
        k = engine_index(R, x, z);
        const int d = R.door[k];
        if (d < 0 || d >= n || hops >= 64) break;
        r = d;
    }
    const Room* R = &L.rooms[r];
    const auto floor = [&] { return floor_lip(*R, k, x - R->x, z - R->z); };
    const auto ceil = [&] { return ceil_lip(*R, k, x - R->x, z - R->z); };
    if (y < floor()) {
        for (int g = 0; g < 64 && y < ceil(); ++g) {
            const int above = room_above(*R, k, x - R->x, z - R->z);
            if (above == kNoRoom || above >= n) break;
            r = above;
            R = &L.rooms[r];
            k = plain_index(*R, x, z);
        }
    } else {
        for (int g = 0; g < 64; ++g) {
            const int below = room_below(*R, k, x - R->x, z - R->z);
            if (below == kNoRoom || below >= n) break;
            r = below;
            R = &L.rooms[r];
            k = plain_index(*R, x, z);
            if (y < floor()) break;
        }
    }
    *room = r;
    *idx = k;
    return true;
}

// How many rays: the farther she sees, the more, or they would leave out floors between them (at the end they are less than half a block apart).
// A multiple of 8, so that some go along the diagonals.
static int rays(int radius) { return std::max(3, radius / kSector) * 16; }

int reveal(Level& L, int x, int y, int z, int room, int radius) {
    if (room < 0 || room >= static_cast<int>(L.rooms.size())) return 0;
    const int probe = y - kClick;   // just above her feet: the game's own floor lookups go from her body too
    int r0 = room, k0 = 0;
    if (!locate(L, x, probe, z, &r0, &k0)) return 0;
    // Her eyes (about 700 above her feet), but never above the ceiling over her: swimming through a low tunnel her
    // feet are mid-water and the tunnel ceiling is below where her eyes would be standing.
    int eye = y - 700;
    const int over = L.rooms[r0].ceil[k0] * kClick + 128;
    if (L.rooms[r0].floor[k0] != kWall && eye < over) eye = over < y ? over : y;
    int added = 0, r = r0;
    // A ray comes to (px, pz): the floor there is seen. false: it goes no further.
    const auto enter = [&](int px, int pz) {
        // Level sight goes from room to room through openings in the walls only. A hole in a step before her, or in a low ceiling, is
        // seen from this side of it: what is in the room below or above is behind the step.
        int rr = r, k = engine_index(L.rooms[r], px, pz);
        if (L.rooms[r].door[k] >= 0 && !locate(L, px, probe, pz, &rr, &k)) return false;
        Room& R = L.rooms[rr];
        if (R.floor[k] == kWall) return false;
        r = rr;
        if (!R.seen[k]) {
            R.seen[k] = 1;
            ++added;
        }
        return floor_y(R, k, px - R.x, pz - R.z) >= eye      // (a floor above her eyes: its edge, not past it)
               && R.ceil[k] * kClick <= eye;                 // (a ceiling below her eyes)
    };
    const auto sector = [](double v) { return static_cast<int>(std::floor(v / kSector)); };
    const int n = rays(radius);
    for (int a = 0; a < n; ++a) {
        const double th = a * (2.0 * kPi / n), sx = std::sin(th), sz = std::cos(th);
        r = r0;
        int lx = x, lz = z;                                  // where it was a step before
        for (int d = 0; d <= radius; d += kClick) {
            const int px = x + static_cast<int>(std::lround(sx * d));
            const int pz = z + static_cast<int>(std::lround(sz * d));
            // A step across a corner goes through a third sector: without it she would see between two walls that only touch there.
            if (const int cx = sector(px), cz = sector(pz), ox = sector(lx), oz = sector(lz); cx != ox && cz != oz) {
                const double to_x = (std::max(cx, ox) * kSector - lx) / double(px - lx), to_z = (std::max(cz, oz) * kSector - lz) / double(pz - lz);
                const int mx = (to_x < to_z ? cx : ox) * kSector, mz = (to_x < to_z ? oz : cz) * kSector;
                const double half = (to_x + to_z) / 2;
                if (!enter(std::clamp(lx + static_cast<int>((px - lx) * half), mx, mx + kSector - 1), std::clamp(lz + static_cast<int>((pz - lz) * half), mz, mz + kSector - 1))) break;
            }
            if (!enter(px, pz)) break;
            lx = px;
            lz = pz;
        }
    }
    return added;
}

// ---- markers ----

int mark_kind(int o, int* sub) {
    for (const tomb::Marked& m : tomb::now->marked) {
        if (o < m.first || o >= m.first + m.count) continue;
        if (sub) *sub = m.sub + (m.kind == kMarkKeyhole || m.kind == kMarkPuzzle ? o - m.first : 0);
        return m.kind;
    }
    if (sub) *sub = 0;
    return 0;
}

BeingSort being_sort(const uint8_t* it, const uint8_t* object, int level, bool angry, bool plus) {
    if (!(rd<uint16_t>(object, tomb::OBJECT_FLAGS) & 2) || (rd<uint16_t>(it, tomb::ITEM_FLAGS) & tomb::ITEM_STATUS_MASK) != tomb::ITEM_STATUS_ACTIVE) return kNoBeing;
    const int is = rd<int16_t>(it, tomb::ITEM_OBJECT);
    const bool lives = rd<int16_t>(it, tomb::ITEM_HITPOINTS) > 0;
    for (const tomb::Friend& f : tomb::now->friends) {
        if (is < f.first || is >= f.first + f.count) continue;
        if (f.sort == tomb::kNobody) return kNoBeing;
        if (f.sort == tomb::kFriend) return kAlly;       // (who cannot be killed has no hit points)
        if (!lives) return kNoBeing;
        if (f.sort == tomb::kFriendOfAll) return angry ? kEnemy : kAlly;
        if (f.sort == tomb::kFriendGuard && (level == tomb::GUARDS_FIGHT_IN || (plus && level < tomb::NO_PLUS_FROM))) return kEnemy;
        const auto* creature = rd<const uint8_t*>(it, tomb::ITEM_CREATURE);
        return creature && creature[tomb::CREATURE_FLAGS] & tomb::CREATURE_HURT ? kEnemy : kAlly;
    }
    return lives ? kEnemy : kNoBeing;
}

bool loose(const Mark& m) { return m.kind == kMarkItem || m.kind == kMarkVehicle || m.kind == kMarkBlock; }

bool mark_shown(const Mark& m) {
    if (!m.found || m.hidden) return false;
    return (m.kind != kMarkDoor && m.kind != kMarkHatch) || m.lock != kLockNone;
}

bool mark_urgent(const Mark& m) {
    if (m.done || !mark_shown(m)) return false;
    if (m.kind == kMarkKeyhole || m.kind == kMarkPuzzle) return m.have;
    return m.kind == kMarkLever && !m.used;
}

bool mark_locked(const Mark& m) {
    return (m.kind == kMarkDoor || m.kind == kMarkHatch) && !m.done && m.lock >= kLockOther;
}

namespace {

// Trigger types (the floor data's trigger entry, bits 8-14) and actions (bits 10-14 of each action word).
enum { kTrigTrigger = 0, kTrigPad = 1, kTrigSwitch = 2, kTrigKey = 3, kTrigPickup = 4, kTrigHeavy = 5, kTrigAntipad = 6,
       kTrigCombat = 7, kTrigDummy = 8, kTrigAnti = 9, kTrigHeavySwitch = 10, kTrigHeavyAnti = 11, kTrigMonkey = 12 };
constexpr int kActObject = 0, kActCamera = 1, kActCurrent = 2, kActSecret = 10;
constexpr int kFloorKills = -1, kFloorClimb = -2;   // (no actions of the game: what each_trigger says of a floor that kills, of what can be climbed)

// What opens item `target`, from one trigger: its type and (switch, key, pickup) the item that sets it off.
uint8_t lock_of(int type, int ref_object) {
    int sub = 0;
    switch (type) {
        case kTrigTrigger:
        case kTrigPad:
        case kTrigMonkey:                        // (hanging from the bars above it)
            return kLockWalk;
        case kTrigSwitch:
            return kLockLever;
        case kTrigKey: {
            const int k = mark_kind(ref_object, &sub);
            return k == kMarkKeyhole ? kLockKey : (k == kMarkPuzzle ? kLockPuzzle : kLockOther);
        }
        case kTrigDummy:
        case kTrigAnti:                          // (these only shut)
        case kTrigHeavyAnti:
            return kLockNone;
        default:
            return kLockOther;
    }
}

// Every trigger in the floor data of every room (the unused flip-map halves too): calls fn(type, ref, action, target, room, sector, once) for
// each thing it does (ref: the item a switch / key / pickup trigger is about, -1 for the others). The entries are read
// as TestTriggers reads them: [floor] [ceiling] [door] and others, then the trigger: its setup word, the item word for
// switch / key / pickup triggers, then action words until one with the end bit; a camera action has a second word
// that carries the end bit instead. Before the trigger there are other entries: a floor that kills, fn(-1, -1, kFloorKills, 0, room, sector,
// false); walls and bars to climb, the same with kFloorClimb and bits of Climb.
template <class Fn> void each_trigger(const uint8_t* rooms, int count, const uint16_t* fd, Fn fn) {
    for (int i = 0; i < count; ++i) {
        const uint8_t* r = rooms + static_cast<size_t>(i) * tomb::ROOM_SIZE;
        const int nz = rd<int16_t>(r, tomb::ROOM_NZ), nx = rd<int16_t>(r, tomb::ROOM_NX);
        const uint8_t* sec = rd<const uint8_t*>(r, tomb::ROOM_SECTORS);
        if (!sec || nx < 1 || nz < 1 || nx > 256 || nz > 256) continue;
        for (int k = 0; k < nx * nz; ++k) {
            const uint16_t fdi = rd<uint16_t>(sec + static_cast<size_t>(k) * tomb::SECTOR_STRIDE, tomb::SECTOR_FD_INDEX);
            if (!fdi) continue;
            const uint16_t* p = fd + fdi;
            for (int guard = 0; guard < 8; ++guard) {
                const uint16_t e = *p++;
                const int fn_type = e & 0x1F;
                if (fn_type == 1 || floor_kind(fn_type) || ceil_kind(fn_type)) {
                    ++p;
                } else if (fn_type == 5) {
                    fn(-1, -1, kFloorKills, 0, i, k, false);
                } else if (fn_type == 6 && tomb::now->bit != TRML_GAME_TR1) {
                    fn(-1, -1, kFloorClimb, e >> 8 & kClimbWalls, i, k, false);
                } else if (fn_type == 19 && tomb::now->bit == TRML_GAME_TR3) {
                    fn(-1, -1, kFloorClimb, int(kClimbBars), i, k, false);
                } else if (fn_type == 4) {
                    const int type = (e >> 8) & 0x3F;
                    const bool once = (*p++ & 0x100) != 0;   // (the rest: its timer, its mask)
                    int ref = -1;
                    bool end = false;
                    if (type == kTrigSwitch || type == kTrigKey || type == kTrigPickup) {
                        const uint16_t w = *p++;
                        ref = w & 0x3FF;
                        end = (w & 0x8000) != 0;
                    }
                    for (int a = 0; !end && a < 64; ++a) {
                        const uint16_t w = *p++;
                        const int act = (w >> 10) & 0x1F;
                        end = (w & 0x8000) != 0;
                        fn(type, ref, act, w & 0x3FF, i, k, once);
                        if (act == kActCamera) end = (*p++ & 0x8000) != 0;
                    }
                } else if (fn_type < 5 || (fn_type > 6 && fn_type < 19) || fn_type > 21) {   // (20, 21: for the mine cart)
                    break;   // no entry of these games: stop here
                }
                if (e & 0x8000) break;
            }
        }
    }
}

}  // namespace

void read_marks(const uint8_t* rooms, int count, const uint16_t* fd, const uint8_t* items, Level* out) {
    std::vector<Mark> next;
    std::vector<char> taken;   // items seen in the rooms' lists (index): the item array reaches at least that far
    if (rooms && items && count > 0 && count <= tomb::MAX_ROOMS_SANITY) {
        for (int i = 0; i < count; ++i) {
            int16_t idx = rd<int16_t>(rooms + static_cast<size_t>(i) * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST);
            for (int guard = 0; idx >= 0 && guard < 1024; ++guard) {
                const uint8_t* it = items + static_cast<size_t>(idx) * tomb::ITEM_STRIDE;
                if (static_cast<size_t>(idx) >= taken.size()) taken.resize(static_cast<size_t>(idx) + 1, 0);
                if (taken[idx]) break;   // (a list running in a circle)
                taken[idx] = 1;
                Mark m;
                int sub = 0;
                m.object = rd<int16_t>(it, tomb::ITEM_OBJECT);
                m.kind = static_cast<uint8_t>(mark_kind(m.object, &sub));
                if (m.kind && !loose(m)) {
                    m.item = idx;
                    m.sub = static_cast<uint8_t>(sub);
                    m.x = rd<int32_t>(it, tomb::ITEM_POS_X);
                    m.y = rd<int32_t>(it, tomb::ITEM_POS_Y);
                    m.z = rd<int32_t>(it, tomb::ITEM_POS_Z);
                    m.room = rd<int16_t>(it, tomb::ITEM_ROOM);
                    m.yaw = static_cast<uint16_t>(rd<int16_t>(it, tomb::ITEM_ROT_Y));
                    next.push_back(m);
                }
                idx = rd<int16_t>(it, tomb::ITEM_NEXT_ITEM);
            }
        }
        std::sort(next.begin(), next.end(), [](const Mark& a, const Mark& b) { return a.item < b.item; });
        if (fd) {
            each_trigger(rooms, count, fd, [&](int type, int ref, int action, int target, int, int, bool) {
                if (action != kActObject) return;
                auto t = std::lower_bound(next.begin(), next.end(), target,
                                          [](const Mark& m, int v) { return m.item < v; });
                if (t == next.end() || t->item != target || (t->kind != kMarkDoor && t->kind != kMarkHatch)) return;
                int ref_object = -1;
                if (ref >= 0 && static_cast<size_t>(ref) < taken.size()) {
                    ref_object = rd<int16_t>(items + static_cast<size_t>(ref) * tomb::ITEM_STRIDE, tomb::ITEM_OBJECT);
                    // A filled puzzle slot is still the slot (a save loaded after it was filled).
                    int s = 0;
                    if (mark_kind(ref_object, &s) == kMarkPuzzle) ref_object = tomb::now->puzzle_hole1 + s;
                }
                t->lock = std::max(t->lock, lock_of(type, ref_object));
            });
        }
    }
    out->marks.swap(next);
}

namespace {

struct Box { int z0, z1, x0, x1; };
Box box_of(const Currents& c, int n) {
    const uint8_t* b = c.boxes + static_cast<size_t>(n) * tomb::BOX_STRIDE;
    Box q = {rd<int32_t>(b, 0), rd<int32_t>(b, 4), rd<int32_t>(b, 8), rd<int32_t>(b, 12)};
    if (tomb::now->bit != TRML_GAME_TR1) q = {q.z0 * kSector, q.z1 * kSector - 1, q.x0 * kSector, q.x1 * kSector - 1};
    return q;
}

// From each box the next one on the way to box `to`, -1 = none: as SearchLOT finds them, for one who swims.
std::vector<int> ways_to(const Currents& c, int to) {
    std::vector<int> next(c.box_count, -1), queue = {to};
    std::vector<char> known(c.box_count, 0);
    known[to] = 1;
    for (size_t i = 0; i < queue.size(); ++i) {
        const uint16_t* o = c.overlaps + (rd<uint16_t>(c.boxes + static_cast<size_t>(queue[i]) * tomb::BOX_STRIDE, tomb::BOX_OVERLAP) & 0x3FFF);
        for (int i_of = 0; i_of < c.box_count; ++i_of, ++o) {
            const int b = *o & 0x7FF;                              // (a box with nothing next to it has any numbers here)
            if (b < c.box_count && !known[b] && c.zones[b] == c.zones[to]) {
                known[b] = 1;
                next[b] = queue[i];
                queue.push_back(b);
            }
            if (*o & 0x8000) break;
        }
    }
    return next;
}

// CalculateTarget. The boxes one after the other, as long as she can go straight along one axis: 1, 2 = to +z, -z; 4, 8 = to +x, -x; 15 = not
// decided yet; 16 = she has to go round a corner.
bool target_by(const Currents& c, const std::vector<int>& next, int x, int z, int box, int to, int end_x, int end_z, int* to_x, int* to_z) {
    constexpr int kHalf = kSector / 2;
    int tx = x, tz = z, free = 15;
    Box all = box_of(c, box);
    const auto done = [&] {
        *to_x = tx;
        *to_z = tz;
        return true;
    };
    for (int hops = 0; hops <= c.box_count; ++hops) {
        const Box b = box_of(c, box);
        const bool in_z = z >= b.z0 && z <= b.z1, in_x = x >= b.x0 && x <= b.x1;
        if (in_z && in_x) all = b;
        if (!in_z) {
            const bool up = z < b.z0;
            const int way = up ? 1 : 2;
            if ((free & way) && in_x) {
                tz = up ? std::max(tz, b.z0 + kHalf) : std::min(tz, b.z1 - kHalf);
                if (free & 16) return done();
                all.x0 = std::max(all.x0, b.x0);
                all.x1 = std::min(all.x1, b.x1);
                free = way;
            } else if (free != way) {
                tz = up ? all.z1 - kHalf : all.z0 + kHalf;
                if (free != 15) return done();
                free = 31;
            }
        }
        if (!in_x) {
            const bool up = x < b.x0;
            const int way = up ? 4 : 8;
            if ((free & way) && in_z) {
                tx = up ? std::max(tx, b.x0 + kHalf) : std::min(tx, b.x1 - kHalf);
                if (free & 16) return done();
                all.z0 = std::max(all.z0, b.z0);
                all.z1 = std::min(all.z1, b.z1);
                free = way;
            } else if (free != way) {
                tx = up ? all.x1 - kHalf : all.x0 + kHalf;
                if (free != 15) return done();
                free = 31;
            }
        }
        if (box == to) {
            const auto within = [&](int v, int lo, int hi) { return v < lo + kHalf ? lo + kHalf : v > hi - kHalf ? hi - kHalf : v; };
            if (free & 3) tz = end_z;
            else if (!(free & 16)) tz = within(tz, b.z0, b.z1);
            if (free & 12) tx = end_x;
            else if (!(free & 16)) tx = within(tx, b.x0, b.x1);
            return done();
        }
        box = next[box];
        if (box < 0) return false;
    }
    return false;
}

}  // namespace

bool current_target(const Currents& c, int x, int z, int box, int camera, int* to_x, int* to_z) {
    const uint8_t* cam = c.cameras + static_cast<size_t>(camera) * tomb::CAMERA_STRIDE;
    *to_x = rd<int32_t>(cam, 0);
    *to_z = rd<int32_t>(cam, 8);
    if (!c.boxes) return true;
    const int to = rd<int16_t>(cam, tomb::CAMERA_BOX);
    if (to < 0 || to >= c.box_count || box < 0 || box >= c.box_count) return false;
    return target_by(c, ways_to(c, to), x, z, box, to, *to_x, *to_z, to_x, to_z);
}

void read_floors(const uint8_t* rooms, int count, const uint16_t* fd, const uint8_t* items, const Currents& currents, Level* out) {
    if (!rooms || !fd || count != static_cast<int>(out->rooms.size())) return;
    for (Room& R : out->rooms) {
        std::fill(R.secret.begin(), R.secret.end(), kNoSecret);
        std::fill(R.danger.begin(), R.danger.end(), kNoDanger);
        std::fill(R.flow.begin(), R.flow.end(), -1);
        std::fill(R.climb.begin(), R.climb.end(), uint8_t(0));
    }
    std::vector<std::vector<int>> ways;                            // (by camera: many floors go to each)
    out->named.assign(0x400, 0);
    each_trigger(rooms, count, fd, [&](int type, int, int action, int target, int room, int k, bool once) {
        Room& R = out->rooms[room];
        if (action == kActObject) {
            const bool off = type == kTrigAnti || type == kTrigAntipad || type == kTrigHeavyAnti;
            out->named[target] |= kNamed | (type == kTrigSwitch || (off && once) ? kNamedOff : off ? kNamedPassing : 0);
        }
        if (k >= R.sectors() || R.pit[k] != kNoRoom) return;       // (the game goes by the lowest floor: over a hole nothing happens)
        if (action == kFloorClimb) R.climb[k] |= static_cast<uint8_t>(target);
        if (action == kActCurrent && currents.cameras && (type == kTrigTrigger || type == kTrigAnti)) {
            const int x = R.x + k / R.nz * kSector + 512, z = R.z + k % R.nz * kSector + 512;
            const uint8_t* cam = currents.cameras + static_cast<size_t>(target) * tomb::CAMERA_STRIDE;
            int tx = rd<int32_t>(cam, 0), tz = rd<int32_t>(cam, 8);
            R.flow[k] = -1;
            if (currents.boxes) {
                const uint8_t* sectors = rd<const uint8_t*>(rooms + static_cast<size_t>(room) * tomb::ROOM_SIZE, tomb::ROOM_SECTORS);
                const int box = rd<uint16_t>(sectors + static_cast<size_t>(k) * tomb::SECTOR_STRIDE, tomb::SECTOR_BOX), to = rd<int16_t>(cam, tomb::CAMERA_BOX);
                if (box >= currents.box_count || to < 0 || to >= currents.box_count) return;
                if (static_cast<size_t>(target) >= ways.size()) ways.resize(static_cast<size_t>(target) + 1);
                if (ways[target].empty()) ways[target] = ways_to(currents, to);
                if (!target_by(currents, ways[target], x, z, box, to, tx, tz, &tx, &tz)) return;
                // It takes her as fast along x as along z, until she is level with it: where she is a block further on.
                tx = x + clampi(tx - x, -kSector, kSector);
                tz = z + clampi(tz - z, -kSector, kSector);
            }
            if (tx != x || tz != z) R.flow[k] = static_cast<int32_t>(std::lround(std::atan2(tx - x, tz - z) * (32768 / kPi))) & 0xFFFF;
        }
        if (action == kFloorKills) R.danger[k] = kDeadly;
        if (action == kActSecret && tomb::now->secrets && target < 16) R.secret[k] = static_cast<uint8_t>(target);
    });
    for (int i = 0; items && i < count; ++i) {
        if (out->rooms[i].twin) continue;
        int16_t idx = rd<int16_t>(rooms + static_cast<size_t>(i) * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST);
        for (int guard = 0; idx >= 0 && guard < 1024; ++guard) {
            const uint8_t* it = items + static_cast<size_t>(idx) * tomb::ITEM_STRIDE;
            idx = rd<int16_t>(it, tomb::ITEM_NEXT_ITEM);
            if (rd<int16_t>(it, tomb::ITEM_OBJECT) != tomb::now->spikes) continue;
            if ((rd<uint16_t>(it, tomb::ITEM_FLAGS) & tomb::ITEM_STATUS_MASK) == tomb::ITEM_STATUS_MASK) continue;
            const int x = rd<int32_t>(it, tomb::ITEM_POS_X), z = rd<int32_t>(it, tomb::ITEM_POS_Z);
            // The floor under them, down through the holes.
            int r = i, k = plain_index(out->rooms[r], x, z);
            for (int down = 0, below; down < 16 && (below = room_below(out->rooms[r], k, x - out->rooms[r].x, z - out->rooms[r].z)) != kNoRoom; ++down) {
                r = below;
                k = plain_index(out->rooms[r], x, z);
            }
            Room& R = out->rooms[r];
            if (R.floor[k] != kWall && std::abs(floor_y(R, k, x - R.x & 1023, z - R.z & 1023) - rd<int32_t>(it, tomb::ITEM_POS_Y)) <= 2 * kClick && R.danger[k] == kNoDanger)
                R.danger[k] = kSpikes;
        }
    }
}

uint32_t dangers_seen(const Level& L) {
    uint32_t bits = 0;
    for (int r = 0; r < static_cast<int>(L.rooms.size()); ++r) {
        const Room& R = L.rooms[r];
        for (int k = 0; k < R.sectors() && !R.twin; ++k) {
            if (!R.seen[k]) continue;
            if (R.danger[k] != kNoDanger) bits |= 1u << R.danger[k];
            if (R.pit[k] == kNoRoom || R.floor[k] == kWall) continue;
            int sr, sk;                                                 // water that kills is so from above too
            if (ground_at(L, r, k, &sr, &sk) != kHole && L.rooms[sr].danger[sk] == kDeadly) bits |= 1u << kDeadly;
        }
    }
    return bits;
}

uint32_t secrets_seen(const Level& L) {
    uint32_t bits = 0;
    for (const Room& R : L.rooms)
        for (int k = 0; k < R.sectors() && !R.twin; ++k)
            if (R.seen[k] && R.secret[k] != kNoSecret) bits |= 1u << R.secret[k];
    return bits;
}

namespace {

// The trap an item is, null = none. (Slabs are traps too, but read_items knows them already.)
const tomb::Trap* trap_of(int object, int level) {
    for (const tomb::Trap& t : tomb::now->traps)
        if (object >= t.first && object < t.first + t.count) return t.not_in && t.not_in == level ? nullptr : &t;
    return nullptr;
}

// Has it been switched off? Most traps wait for her until a trigger on her way switches them on: those that wait are traps all the same, and
// so are those that stop whenever she walks away. `named`: what the triggers do with it.
bool switched_off(const uint8_t* it, const tomb::Trap& t, int named) {
    if (t.sort == tomb::kTrapOnce || t.sort == tomb::kTrapAlways) return false;
    const int bits = rd<uint16_t>(it, tomb::ITEM_BITS);
    const bool all = (bits & tomb::ITEM_BITS_ALL) == tomb::ITEM_BITS_ALL, reversed = (bits & tomb::ITEM_BITS_REVERSED) != 0;
    if (all) return (t.sort == tomb::kTrapFan && (bits & tomb::ITEM_BITS_ONCE)) || (reversed && rd<int16_t>(it, tomb::ITEM_TIMER) != -1);
    // (its status says that it has been on)
    return !reversed && (rd<uint16_t>(it, tomb::ITEM_FLAGS) & tomb::ITEM_STATUS_MASK) != 0 && (named & (kNamedPassing | kNamedOff)) != kNamedPassing;
}

// Adds the sectors where she meets a trap that is at (x, y, z) in `room`: the floor below it, and the surface of the water in between, or
// that it floats on.
void add_trap(const Level& L, int room, int x, int y, int z, std::vector<uint32_t>* to) {
    const int n = static_cast<int>(L.rooms.size());
    const auto at = [&](int r) { return plain_index(L.rooms[r], x, z); };
    const auto add = [&](int r) {
        const int k = at(r);
        if (L.rooms[r].floor[k] != kWall && L.rooms[r].door[k] < 0) to->push_back(static_cast<uint32_t>(r) << 16 | static_cast<uint32_t>(k));
    };
    const auto wet = [&](int r) { return L.rooms[r].water || L.rooms[r].swamp; };
    if (wet(room) && y - L.rooms[room].ceil[at(room)] * kClick <= 2 * kClick)
        if (const int above = L.rooms[room].sky[at(room)]; above != kNoRoom && above < n && !wet(above)) add(above);
    for (int down = 0; down < 16; ++down) {
        const Room& R = L.rooms[room];
        const int below = room_below(R, at(room), x - R.x, z - R.z);
        if (below == kNoRoom || below >= n) break;
        if (wet(below) && !wet(room)) add(room);
        room = below;
    }
    add(room);
}

// The same for one that goes back and forth: the whole way, on both sides up to a wall or a step.
void add_lane(const Level& L, int room, int x, int y, int z, int yaw, std::vector<uint32_t>* to) {
    const int side = (yaw + 0x2000) >> 14 & 3;     // north, east, south, west
    const int dx = ((side == 1) - (side == 3)) * kSector, dz = ((side == 0) - (side == 2)) * kSector;
    for (const int way : {1, -1}) {
        int r = room, k = 0, height = y;
        for (int i = way > 0 ? 0 : 1; i < 64; ++i) {
            const int px = x + dx * way * i, pz = z + dz * way * i;
            if (!locate(L, px, height - kClick, pz, &r, &k) || L.rooms[r].floor[k] == kWall) break;
            const int floor = floor_y(L.rooms[r], k, 512, 512);
            if (std::abs(floor - height) > 2 * kClick) break;
            height = floor;
            add_trap(L, r, px, floor, pz, to);
        }
    }
}

}  // namespace

int Deck::y_at(int fx, int fz) const {
    const int down = side == 0 ? 1023 - fx : side == 1 ? fz : side == 2 ? fx : 1023 - fz;
    return y + (down * fall >> 2);
}

// Adds a bridge at (x, z), whose item is in `room`: where she stands on it, and the holes over it, as far up as things are seen through one.
static void add_deck(const Level& L, int room, int x, int z, Deck d, std::vector<Deck>* to) {
    const int n = static_cast<int>(L.rooms.size()), y = d.y_at(512, 512);
    int r = room, k = 0;
    if (!locate(L, x, y - kClick, z, &r, &k)) return;
    for (int up = 0; up < 8; ++up) {
        const Room& R = L.rooms[r];
        if (R.floor[k] == kWall || R.door[k] >= 0 || R.water || R.swamp || (up && y - R.floor[k] * kClick > 6 * kClick)) break;
        d.room = r;
        d.idx = k;
        to->push_back(d);
        const int above = R.sky[k];
        if (above == kNoRoom || above >= n) break;
        r = above;
        k = plain_index(L.rooms[r], x, z);
    }
}

const Deck* deck_at(const Level& L, int room, int idx, int y) {
    const auto before = [](const Deck& d, const std::pair<int, int>& at) { return d.room != at.first ? d.room < at.first : d.idx < at.second; };
    const Room& R = L.rooms[room];
    const Deck* best = nullptr;
    int far = R.pit[idx] == kNoRoom ? std::abs(floor_y(R, idx, 512, 512) - y) : 0x7FFFFFFF;
    for (auto d = std::lower_bound(L.decks.begin(), L.decks.end(), std::pair(room, idx), before); d != L.decks.end() && d->room == room && d->idx == idx; ++d)
        if (const int dist = std::abs(d->y_at(512, 512) - y); dist <= far) {
            far = dist;
            best = &*d;
        }
    return best;
}

bool read_items(const uint8_t* rooms, int count, const uint8_t* items, Level* out, int riding) {
    std::vector<Mark> next;
    std::vector<uint32_t> traps;
    std::vector<Deck> decks;
    const std::vector<Level::Slab> slabs = std::move(out->slabs);
    out->slabs.clear();
    if (rooms && items && count == static_cast<int>(out->rooms.size())) {
        for (int i = 0; i < count; ++i) {
            if (out->rooms[i].twin) continue;
            int16_t idx = rd<int16_t>(rooms + static_cast<size_t>(i) * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST);
            for (int guard = 0; idx >= 0 && guard < 1024; ++guard) {
                const uint8_t* it = items + static_cast<size_t>(idx) * tomb::ITEM_STRIDE;
                Mark m;
                int sub = 0;
                m.object = rd<int16_t>(it, tomb::ITEM_OBJECT);
                m.kind = static_cast<uint8_t>(mark_kind(m.object, &sub));
                const int status = rd<uint16_t>(it, tomb::ITEM_FLAGS) & tomb::ITEM_STATUS_MASK;
                const int x = rd<int32_t>(it, tomb::ITEM_POS_X), y = rd<int32_t>(it, tomb::ITEM_POS_Y), z = rd<int32_t>(it, tomb::ITEM_POS_Z);
                if (m.object >= tomb::now->slab && m.object < tomb::now->slab + tomb::now->slabs && status == 0) {
                    out->slabs.push_back({x, y, z});
                    // (she steps on it where it is, whatever is below)
                    const Room& R = out->rooms[i];
                    const int k = plain_index(R, x, z);
                    if (R.floor[k] != kWall && R.door[k] < 0) traps.push_back(static_cast<uint32_t>(i) << 16 | static_cast<uint32_t>(k));
                }
                const int side = (rd<uint16_t>(it, tomb::ITEM_ROT_Y) + 0x2000) >> 14 & 3;
                const int named = static_cast<size_t>(idx) < out->named.size() ? out->named[idx] : kNamed;
                if (named && m.object >= tomb::now->bridge && m.object < tomb::now->bridge + 3) {
                    // (turned by 0 its lower edge is the west one, by a quarter the north one...)
                    add_deck(*out, i, x, z, {-1, 0, y, static_cast<uint8_t>(m.object - tomb::now->bridge), static_cast<uint8_t>(side)}, &decks);
                } else if (tomb::now->drawbridge && m.object == tomb::now->drawbridge && rd<int16_t>(it, tomb::ITEM_STATE) == tomb::DOOR_STATE_OPEN) {
                    for (const int far : {1, 2})
                        add_deck(*out, i, x + ((side == 3) - (side == 1)) * far * kSector, z + ((side == 2) - (side == 0)) * far * kSector, {-1, 0, y, 0, 0}, &decks);
                }
                if (const tomb::Trap* t = trap_of(m.object, out->number); t && status != tomb::ITEM_STATUS_MASK && !(t->sort == tomb::kTrapOnce && status == tomb::ITEM_STATUS_DONE) &&
                                                                 !switched_off(it, *t, named)) {
                    if (t->sort == tomb::kTrapLane) add_lane(*out, i, x, y, z, static_cast<uint16_t>(rd<int16_t>(it, tomb::ITEM_ROT_Y)), &traps);
                    else add_trap(*out, i, x, y, z, &traps);
                }
                if (loose(m) && status != tomb::ITEM_STATUS_MASK) {
                    m.item = idx;
                    m.sub = static_cast<uint8_t>(sub);
                    m.x = rd<int32_t>(it, tomb::ITEM_POS_X);
                    m.y = rd<int32_t>(it, tomb::ITEM_POS_Y);
                    m.z = rd<int32_t>(it, tomb::ITEM_POS_Z);
                    m.room = i;
                    m.hidden = m.kind == kMarkVehicle && idx == riding;
                    m.used = m.kind == kMarkBlock && status == tomb::ITEM_STATUS_ACTIVE;
                    next.push_back(m);
                }
                idx = rd<int16_t>(it, tomb::ITEM_NEXT_ITEM);
            }
        }
        std::sort(next.begin(), next.end(), [](const Mark& a, const Mark& b) { return a.item < b.item; });
    }
    std::sort(traps.begin(), traps.end());
    traps.erase(std::unique(traps.begin(), traps.end()), traps.end());
    std::sort(decks.begin(), decks.end(), [](const Deck& a, const Deck& b) { return a.room != b.room ? a.room < b.room : a.idx != b.idx ? a.idx < b.idx : a.y < b.y; });
    const bool floors = slabs != out->slabs || traps != out->traps || decks != out->decks;
    out->traps.swap(traps);
    out->decks.swap(decks);
    for (Room& R : out->rooms) std::fill(R.trap.begin(), R.trap.end(), uint8_t(0));
    for (const uint32_t t : out->traps) out->rooms[t >> 16].trap[t & 0xFFFF] = 1;
    const auto first = std::find_if(out->marks.begin(), out->marks.end(), loose);
    const auto same = [](const Mark& a, const Mark& b) {
        if (a.item != b.item || a.object != b.object || a.hidden != b.hidden) return false;
        if (a.kind == kMarkBlock) return a.x == b.x && a.y == b.y && a.z == b.z && a.room == b.room && a.used == b.used;
        // (a boat rocks on the water: that is no move)
        return a.hidden || (std::abs(a.x - b.x) < 64 && std::abs(a.y - b.y) < 128 && std::abs(a.z - b.z) < 64 && a.room == b.room);
    };
    if (std::equal(first, out->marks.end(), next.begin(), next.end(), same)) return floors;
    for (Mark& m : next)
        for (auto o = first; o != out->marks.end(); ++o)
            if (o->item == m.item && o->object == m.object) {
                m.found = o->found;
                m.found_ms = o->found_ms;
            }
    for (Mark& m : next) m.found |= m.hidden;     // (she cannot ride it without having seen it)
    out->marks.erase(first, out->marks.end());
    out->marks.insert(out->marks.end(), next.begin(), next.end());
    return true;
}

// Is the block of (x, z) covered between the heights `top` and `bottom` (y grows downward) by a shut trapdoor or a slab? As in the game, a
// trapdoor covers its own block and the one it faces.
static bool covered(const Level& L, int x, int z, int top, int bottom) {
    const auto between = [&](int y) { return y >= top - kClick / 2 && y <= bottom - kClick / 2; };
    const int bx = x >> 10, bz = z >> 10;
    for (const Mark& m : L.marks) {
        if (m.kind != kMarkHatch || m.done || m.hidden || !between(m.y)) continue;
        const int side = (m.yaw + 0x2000) >> 14 & 3;     // north, east, south, west
        const int cx = m.x >> 10, cz = m.z >> 10;
        if ((bx == cx && bz == cz) || (bx == cx + (side == 1) - (side == 3) && bz == cz + (side == 0) - (side == 2))) return true;
    }
    for (const Level::Slab& s : L.slabs)
        if (s.x >> 10 == bx && s.z >> 10 == bz && between(s.y)) return true;
    return false;
}

bool floor_between(const Level& L, int x0, int y0, int z0, int x1, int y1, int z1) {
    const auto on_it = [&](int y) {
        if ((y < y0) == (y < y1)) return false;
        const double t = static_cast<double>(y - y0) / (y1 - y0);
        return covered(L, x0 + static_cast<int>(t * (x1 - x0)), z0 + static_cast<int>(t * (z1 - z0)), y, y + kClick);
    };
    return std::any_of(L.marks.begin(), L.marks.end(), [&](const Mark& m) { return m.kind == kMarkHatch && !m.done && !m.hidden && on_it(m.y); }) ||
           std::any_of(L.slabs.begin(), L.slabs.end(), [&](const Level::Slab& s) { return on_it(s.y); });
}

// From a sector to that of the room above or below it there. False: there is none (or it has no water, if it must).
static bool go(const Level& L, bool up, int* room, int* idx, bool wet = false) {
    const Room& R = L.rooms[*room];
    const int next = (up ? R.sky : R.pit)[*idx];
    if (next == kNoRoom || next >= static_cast<int>(L.rooms.size())) return false;
    const Room& N = L.rooms[next];
    const int xi = *idx / R.nz + ((R.x - N.x) >> 10), zi = *idx % R.nz + ((R.z - N.z) >> 10);
    if (xi < 0 || xi >= N.nx || zi < 0 || zi >= N.nz || (wet && !N.water && !N.swamp)) return false;
    *room = next;
    *idx = zi + xi * N.nz;
    return true;
}

// Is there a wall on that side of a sector, or a step up, of two clicks at least?
static bool rises(const Level& L, int room, int idx, int dx, int dz) {
    const Room* R = &L.rooms[room];
    const int mine = floor_y(*R, idx, 512, 512);
    int xi = idx / R->nz + dx, zi = idx % R->nz + dz;
    if (xi < 0 || xi >= R->nx || zi < 0 || zi >= R->nz) return true;
    if (const int d = R->door[zi + xi * R->nz]; d >= 0 && d < static_cast<int>(L.rooms.size())) {
        const Room& N = L.rooms[d];
        xi += (R->x - N.x) >> 10;
        zi += (R->z - N.z) >> 10;
        if (xi < 0 || xi >= N.nx || zi < 0 || zi >= N.nz) return false;
        R = &N;
    }
    const int k = zi + xi * R->nz;
    return R->floor[k] == kWall || mine - floor_y(*R, k, 512, 512) >= 2 * kClick;
}

uint8_t climb_at(const Level& L, int room, int idx) {
    int r = room, k = idx;
    for (int hops = 0; hops < 32 && go(L, false, &r, &k); ++hops) {}
    const uint8_t all = L.rooms[r].climb[k];
    if (!all) return 0;
    const int floor = floor_y(L.rooms[r], k, 512, 512);
    int above = room, above_k = idx, below = room, below_k = idx;
    const bool up = go(L, true, &above, &above_k), down = go(L, false, &below, &below_k);
    uint8_t some = 0;
    for (int i = 0; i < 4; ++i) {                        // north, east, south, west
        const int dx = (i == 1) - (i == 3), dz = (i == 0) - (i == 2);
        if ((all >> i & 1) && (rises(L, room, idx, dx, dz) || (up && rises(L, above, above_k, dx, dz)) || (down && rises(L, below, below_k, dx, dz)))) some |= 1 << i;
    }
    if (all & kClimbBars) {
        for (int hops = 0; hops < 32 && go(L, true, &above, &above_k); ++hops) {}
        if (floor - L.rooms[above].ceil[above_k] * kClick >= 4 * kClick) some |= kClimbBars;
    }
    return some;
}

Ground ground_at(const Level& L, int room, int idx, int* stand_room, int* stand_idx) {
    const Room* R = &L.rooms[room];
    const int x = R->x + idx / R->nz * kSector + 512, z = R->z + idx % R->nz * kSector + 512;
    int r = room, k = idx;
    const int lip = R->floor[idx] * kClick;
    const bool open = R->pit[idx] != kNoRoom && !covered(L, x, z, lip - 128, lip + 384);
    if (open)
        for (int hops = 0; hops < 32 && go(L, false, &r, &k, true); ++hops) {}
    *stand_room = r;
    *stand_idx = k;
    if (open && r == room) return kHole;
    R = &L.rooms[r];
    const bool wet = R->water || R->swamp;
    const int y = floor_y(*R, k, 512, 512);
    // (762: she stands; 400: she crawls or swims)
    if (R->sky[k] == kNoRoom && y - R->ceil[k] * kClick < (wet || tomb::now->triangles ? 400 : 762)) return kTight;
    if (!wet) return kFloor;
    if (R->swamp) return kWade;
    for (int hops = 0; hops < 32 && go(L, true, &r, &k, true); ++hops) {}
    // (full up to the ceiling: there is no air to walk in)
    if (L.rooms[r].sky[k] == kNoRoom || !tomb::now->swim_depth) return kSwim;
    return y - L.rooms[r].ceil[k] * kClick <= tomb::now->swim_depth ? kWade : kSwim;
}

bool slides(const Room& r, int idx, int side, int* dx, int* dz) {
    const Shape* s = r.shape_of(idx);
    const int tx = s ? s->floor[side].tilt_x : r.tilt_x[idx], tz = s ? s->floor[side].tilt_z : r.tilt_z[idx];
    *dx = *dz = 0;
    if (std::abs(tx) <= 2 && std::abs(tz) <= 2) return false;
    if (std::abs(tz) > std::abs(tx)) *dz = tz > 0 ? -1 : 1;
    else *dx = tx > 0 ? -1 : 1;
    return true;
}

int flow_at(const Level& L, int room, int idx, bool* trap) {
    int sr, sk;
    const Ground g = ground_at(L, room, idx, &sr, &sk);
    const Room& T = L.rooms[sr];
    // (over a hole: a floor that falls, higher than the hole's edge)
    *trap = (g != kHole && T.seen[sk] && (T.trap[sk] || T.danger[sk] == kSpikes)) || L.rooms[room].trap[idx];
    // (a boat goes with it also where the water is too low to be any)
    return g == kWade || g == kSwim || (g != kHole && T.danger[sk] == kDeadly) ? T.flow[sk] : -1;
}

uint32_t floors_seen(const Level& L) {
    uint32_t bits = 0;
    for (int r = 0; r < static_cast<int>(L.rooms.size()); ++r) {
        const Room& R = L.rooms[r];
        for (int k = 0; k < R.sectors() && !R.twin; ++k) {
            if (!R.seen[k] || R.floor[k] == kWall || R.door[k] >= 0) continue;
            int sr, sk, dx, dz;
            const Ground g = ground_at(L, r, k, &sr, &sk);
            if (g == kWade) bits |= 1u << kKeyWade;
            if (g == kSwim) bits |= 1u << kKeySwim;
            const uint8_t climb = climb_at(L, r, k);
            if (climb & kClimbWalls) bits |= 1u << kKeyClimb;
            if (climb & kClimbBars) bits |= 1u << kKeyBars;
            const Room& T = L.rooms[sr];
            bool trap;
            if (flow_at(L, r, k, &trap) >= 0) bits |= 1u << kKeyFlow;
            if (trap && T.danger[sk] != kSpikes) bits |= 1u << kKeyTrap;   // (the spikes have a line of their own)
            if ((g == kFloor || g == kWade) && (slides(T, sk, 0, &dx, &dz) || slides(T, sk, 1, &dx, &dz))) bits |= 1u << kKeySlide;
        }
    }
    return bits;
}

// Has she seen the place of a thing (not of a door)? False in `known` when it has none: it is in a wall.
static bool place_seen(const Level& L, const Mark& m, bool* known) {
    *known = false;
    const int n = static_cast<int>(L.rooms.size());
    if (m.room < 0 || m.room >= n) return false;
    const auto sector = [&](int r) {                     // -1: none
        const Room& R = L.rooms[r];
        const int xi = (m.x - R.x) >> 10, zi = (m.z - R.z) >> 10;
        if (xi < 0 || xi >= R.nx || zi < 0 || zi >= R.nz) return -1;
        const int k = zi + xi * R.nz;
        return R.floor[k] == kWall || R.door[k] >= 0 ? -1 : k;
    };
    const int own = sector(m.room);
    if (own < 0) return false;
    *known = true;
    if (L.rooms[m.room].seen[own]) return true;
    // Through the openings above it, then those below it.
    for (const bool up : {true, false}) {
        int r = m.room, k = own;
        for (int hops = 0; hops < 8; ++hops) {
            const Room& R = L.rooms[r];
            const int next = up ? room_above(R, k, m.x - R.x, m.z - R.z) : room_below(R, k, m.x - R.x, m.z - R.z);
            if (next == kNoRoom || next >= n || (k = sector(next)) < 0) break;
            r = next;
            const int y = floor_y(L.rooms[r], k, 512, 512);
            if (std::abs(y - m.y) > 6 * kClick || covered(L, m.x, m.z, std::min(y, m.y), std::max(y, m.y))) break;
            if (L.rooms[r].seen[k]) return true;
        }
    }
    return false;
}

// Has she seen a block: its top, or the floor on one of its sides? (Where it is as high as the room it is a wall on the map.)
static bool block_seen(const Level& L, const Mark& m) {
    if (m.room < 0 || m.room >= static_cast<int>(L.rooms.size())) return false;
    const auto seen = [&](int r, int k) { return L.rooms[r].floor[k] != kWall && L.rooms[r].door[k] < 0 && L.rooms[r].seen[k]; };
    if (seen(m.room, plain_index(L.rooms[m.room], m.x, m.z))) return true;
    for (int i = 0; i < 4; ++i) {
        int r = m.room, k = 0;
        if (locate(L, m.x + ((i == 1) - (i == 3)) * kSector, m.y - 2 * kClick, m.z + ((i == 0) - (i == 2)) * kSector, &r, &k) && seen(r, k) &&
            std::abs(floor_y(L.rooms[r], k, 512, 512) - m.y) <= 6 * kClick)
            return true;
    }
    return false;
}

int find_marks(Level& L, uint32_t now_ms) {
    int added = 0;
    for (Mark& m : L.marks) {
        if (m.found) continue;
        bool known = m.kind == kMarkBlock, hit = false;
        if (known) hit = block_seen(L, m);
        else if (m.kind != kMarkDoor && m.kind != kMarkHatch) hit = place_seen(L, m, &known);
        // A door: explored floor in the block of 3 x 3 sectors round it, not far above or below it: that is either side of it.
        const int cx = m.x >> 10, cz = m.z >> 10;
        for (const Room& R : L.rooms) {
            if (known || R.twin || hit) continue;
            const int x0 = R.x >> 10, z0 = R.z >> 10;
            if (cx + 1 < x0 || cx - 1 >= x0 + R.nx || cz + 1 < z0 || cz - 1 >= z0 + R.nz) continue;
            for (int dx = -1; dx <= 1 && !hit; ++dx)
                for (int dz = -1; dz <= 1 && !hit; ++dz) {
                    const int xi = cx + dx - x0, zi = cz + dz - z0;
                    if (xi < 0 || xi >= R.nx || zi < 0 || zi >= R.nz) continue;
                    const int k = zi + xi * R.nz;
                    if (!R.seen[k] || R.floor[k] == kWall || R.door[k] >= 0) continue;
                    hit = std::abs(floor_y(R, k, 512, 512) - m.y) <= 6 * kClick;
                }
        }
        if (hit) {
            m.found = true;
            m.found_ms = now_ms;
            ++added;
        }
    }
    return added;
}

void clear_seen(Level& L) {
    for (Room& R : L.rooms) std::fill(R.seen.begin(), R.seen.end(), static_cast<uint8_t>(0));
    for (Mark& m : L.marks) {
        m.found = m.used = false;
        m.found_ms = 0;
    }
}

int count_seen(const Level& L) {
    int n = 0;
    for (const Room& R : L.rooms)
        for (uint8_t s : R.seen) n += s ? 1 : 0;
    return n;
}

// File: "TRRM", version 3, level number, level hash, room count (each uint32), then for every room uint16 nx, uint16
// nz and its seen bits (index k at byte k / 8, bit k % 8); then uint32 marker count and for each marker uint16 item, uint16
// object (as read with the level), uint8 bits (1 found, 2 used); then, if there are any, the pins: uint32 count and for each
// int32 x, y, z, uint8 kind.
namespace {
constexpr uint32_t kMagic = 0x4D525254;   // "TRRM"
constexpr uint32_t kVersion = 3;
void put32(std::vector<uint8_t>& v, uint32_t x) {
    for (int b = 0; b < 4; ++b) v.push_back(static_cast<uint8_t>(x >> (8 * b)));
}
}  // namespace

std::vector<uint8_t> save_seen(const Level& L, const std::vector<Pin>& pins) {
    std::vector<uint8_t> v;
    put32(v, kMagic);
    put32(v, kVersion);
    put32(v, static_cast<uint32_t>(L.number));
    put32(v, L.hash);
    put32(v, static_cast<uint32_t>(L.rooms.size()));
    for (const Room& R : L.rooms) {
        v.push_back(static_cast<uint8_t>(R.nx));
        v.push_back(static_cast<uint8_t>(R.nx >> 8));
        v.push_back(static_cast<uint8_t>(R.nz));
        v.push_back(static_cast<uint8_t>(R.nz >> 8));
        const size_t base = v.size();
        v.resize(base + (static_cast<size_t>(R.sectors()) + 7) / 8, 0);
        for (int k = 0; k < R.sectors(); ++k)
            if (R.seen[k]) v[base + k / 8] |= static_cast<uint8_t>(1u << (k % 8));
    }
    put32(v, static_cast<uint32_t>(L.marks.size()));
    for (const Mark& m : L.marks) {
        v.push_back(static_cast<uint8_t>(m.item));
        v.push_back(static_cast<uint8_t>(m.item >> 8));
        v.push_back(static_cast<uint8_t>(m.object));
        v.push_back(static_cast<uint8_t>(m.object >> 8));
        v.push_back(static_cast<uint8_t>((m.found ? 1 : 0) | (m.used ? 2 : 0)));
    }
    if (pins.empty()) return v;
    put32(v, static_cast<uint32_t>(pins.size()));
    for (const Pin& p : pins) {
        for (const int at : {p.x, p.y, p.z}) put32(v, static_cast<uint32_t>(at));
        v.push_back(p.kind);
    }
    return v;
}

bool load_seen(Level& L, const uint8_t* data, size_t n, std::vector<Pin>* pins) {
    if (pins) pins->clear();
    auto get32 = [&](size_t off) {
        uint32_t x = 0;
        for (int b = 0; b < 4; ++b) x |= static_cast<uint32_t>(data[off + b]) << (8 * b);
        return x;
    };
    if (!data || n < 20 || get32(0) != kMagic || get32(4) != kVersion) return false;
    if (get32(8) != static_cast<uint32_t>(L.number) || get32(12) != L.hash || get32(16) != L.rooms.size()) return false;
    size_t off = 20;
    for (Room& R : L.rooms) {
        if (off + 4 > n) return false;
        const int nx = data[off] | (data[off + 1] << 8), nz = data[off + 2] | (data[off + 3] << 8);
        off += 4;
        const size_t bytes = (static_cast<size_t>(nx) * nz + 7) / 8;
        if (off + bytes > n) return false;
        if (nx == R.nx && nz == R.nz)
            for (int k = 0; k < R.sectors(); ++k) R.seen[k] = (data[off + k / 8] >> (k % 8)) & 1;
        off += bytes;
    }
    if (off + 4 > n) return false;
    const uint32_t marks = get32(off);
    off += 4;
    if (marks > (n - off) / 5) return false;
    for (uint32_t i = 0; i < marks; ++i, off += 5) {
        const int item = data[off] | (data[off + 1] << 8);
        const int object = static_cast<int16_t>(data[off + 2] | (data[off + 3] << 8));
        const int kind = mark_kind(object, nullptr);
        for (Mark& m : L.marks)
            if (m.item == item && m.kind == kind) {
                m.found = (data[off + 4] & 1) != 0;
                m.used = (data[off + 4] & 2) != 0;
                m.found_ms = 0;
            }
    }
    if (!pins || off + 4 > n) return true;
    const uint32_t count = get32(off);
    off += 4;
    if (count > kMostPins || count > (n - off) / 13) return true;
    for (uint32_t i = 0; i < count; ++i, off += 13)
        if (data[off + 12] < kPinKinds)
            pins->push_back({static_cast<int>(get32(off)), static_cast<int>(get32(off + 4)), static_cast<int>(get32(off + 8)), data[off + 12]});
    return true;
}

// ---- drawing ----

namespace {

struct Rgb { float r, g, b; };

uint32_t premul(float r, float g, float b, float a) {
    a = clampf(a, 0.f, 1.f);
    auto c = [&](float v) { return static_cast<uint32_t>(clampf(v, 0.f, 1.f) * a * 255.f + 0.5f); };
    return c(b) | (c(g) << 8) | (c(r) << 16) | (static_cast<uint32_t>(a * 255.f + 0.5f) << 24);
}

// Premultiplied src over dst.
inline void over(uint32_t& d, uint32_t s) {
    const uint32_t a = s >> 24;
    if (a == 0) return;
    if (a == 255) { d = s; return; }
    const uint32_t ia = 255 - a;
    uint32_t out = 0;
    for (int sh = 0; sh < 32; sh += 8) {
        const uint32_t dc = (d >> sh) & 0xFF, sc = (s >> sh) & 0xFF;
        uint32_t v = sc + (dc * ia + 127) / 255;
        if (v > 255) v = 255;
        out |= v << sh;
    }
    d = out;
}

void fill_rect(uint32_t* pix, int w, int h, int x0, int y0, int x1, int y1, uint32_t c) {
    x0 = clampi(x0, 0, w);
    x1 = clampi(x1, 0, w);
    y0 = clampi(y0, 0, h);
    y1 = clampi(y1, 0, h);
    for (int y = y0; y < y1; ++y) {
        uint32_t* row = pix + static_cast<size_t>(y) * w;
        for (int x = x0; x < x1; ++x) over(row[x], c);
    }
}

// How much of a sector `dist` units above or below her feet shows: her own level fully, other levels faded. `alone`: hardly at all.
constexpr int kStorey = 1280;
float layer_alpha(int dist, bool alone) {
    if (dist <= kStorey) return 1.f;
    if (alone) return 0.13f;
    return clampf(1.f - (dist - kStorey) / 4096.f * 0.75f, 0.25f, 1.f);
}

// Brightness of a floor `up` units above her feet (negative: below): higher floors lighter, as seen from above.
float shade(int up) { return 1.f + clampf(up / 3072.f, -0.42f, 0.28f); }

const Rgb kSand = {0.78f, 0.69f, 0.52f};
const Rgb kShallow = {0.52f, 0.78f, 0.88f};           // she wades
const Rgb kDeep = {0.15f, 0.33f, 0.64f};              // she swims
const Rgb kDark = {0.12f, 0.11f, 0.10f};              // a hole
const Rgb kLow = {0.33f, 0.30f, 0.27f};               // no room to stand there
const Rgb kSteep = {0.50f, 0.47f, 0.45f};             // mixed into the floor's own: she slides
constexpr float kSteepMix = 0.55f;
const Rgb kSecretFloor = {0.98f, 0.70f, 0.16f};      // mixed into the floor's own: still to be found
constexpr float kSecretMix = 0.42f;                   // so much of it
const Rgb kDeadlyFloor = {0.93f, 0.10f, 0.05f};
const Rgb kSpikesFloor = {0.62f, 0.24f, 0.86f};
constexpr float kDangerMix = 0.62f;
Rgb mix(Rgb a, Rgb b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
const Rgb kWallCol = {0.98f, 0.93f, 0.80f};
const Rgb kFlowCol = {0.70f, 0.90f, 1.00f};          // what is written on deep water and over holes
const Rgb kClimbCol = {0.45f, 0.95f, 0.45f};

Rgb steep(Rgb c) { return mix(c, kSteep, kSteepMix); }

// Point in the (possibly concave) polygon p[0..n-1], by crossings.
bool inside(const double (*p)[2], int n, double x, double y) {
    bool in = false;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        if ((p[i][1] > y) != (p[j][1] > y) &&
            x < (p[j][0] - p[i][0]) * (y - p[i][1]) / (p[j][1] - p[i][1]) + p[i][0])
            in = !in;
    }
    return in;
}

void poly(uint32_t* pix, int w, int h, const double (*p)[2], int n, float r, float g, float b, float a) {
    double x0 = p[0][0], x1 = x0, y0 = p[0][1], y1 = y0;
    for (int i = 1; i < n; ++i) {
        x0 = std::min(x0, p[i][0]); x1 = std::max(x1, p[i][0]);
        y0 = std::min(y0, p[i][1]); y1 = std::max(y1, p[i][1]);
    }
    for (int y = std::max(0, static_cast<int>(y0) - 1); y <= std::min(h - 1, static_cast<int>(y1) + 1); ++y)
        for (int x = std::max(0, static_cast<int>(x0) - 1); x <= std::min(w - 1, static_cast<int>(x1) + 1); ++x) {
            int hit = 0;
            for (int sy = 0; sy < 4; ++sy)
                for (int sx = 0; sx < 4; ++sx) hit += inside(p, n, x + (sx + 0.5) / 4.0, y + (sy + 0.5) / 4.0);
            if (hit) over(pix[static_cast<size_t>(y) * w + x], premul(r, g, b, a * hit / 16.f));
        }
}

// A plain arrow `size` long round (cx, cy), to (dx, dz) on the map (of length 1).
void way(uint32_t* pix, int w, int h, double cx, double cy, double size, double dx, double dz, Rgb c, float a) {
    static const double at[7][2] = {{0.0, -0.5}, {0.36, -0.08}, {0.11, -0.08}, {0.11, 0.5}, {-0.11, 0.5}, {-0.11, -0.08}, {-0.36, -0.08}};
    double p[7][2];
    for (int i = 0; i < 7; ++i) {                        // (its tip is at -y: turned to where it goes)
        p[i][0] = cx + (at[i][0] * dz - at[i][1] * dx) * size;
        p[i][1] = cy + (at[i][0] * dx + at[i][1] * dz) * size;
    }
    poly(pix, w, h, p, 7, c.r, c.g, c.b, a);
}

void glow(uint32_t* pix, int w, int h, double cx, double cy, double rad, float r, float g, float b, float a) {
    for (int y = std::max(0, static_cast<int>(cy - rad)); y <= std::min(h - 1, static_cast<int>(cy + rad)); ++y)
        for (int x = std::max(0, static_cast<int>(cx - rad)); x <= std::min(w - 1, static_cast<int>(cx + rad)); ++x) {
            const double d = std::hypot(x + 0.5 - cx, y + 0.5 - cy) / rad;
            if (d >= 1.0) continue;
            over(pix[static_cast<size_t>(y) * w + x], premul(r, g, b, static_cast<float>(a * (1.0 - d) * (1.0 - d))));
        }
}

}  // namespace

// Rungs along side `side` (0 west, 1 east, 2 north, 3 south) of the sector drawn from (x0, y0) to (x1, y1): a wall she can climb.
static void rungs(uint32_t* pix, int w, int h, int x0, int y0, int x1, int y1, int side, float a) {
    const int size = x1 - x0, deep = std::max(2, (size * 24 + 50) / 100), steps = size >= 26 ? 5 : size >= 13 ? 4 : size >= 8 ? 3 : 0;
    const uint32_t ground = premul(0.05f, 0.07f, 0.05f, 0.85f * a), rung = premul(kClimbCol.r, kClimbCol.g, kClimbCol.b, a);
    // (from `from` to `to` along the side)
    const auto put = [&](int from, int to, uint32_t c) {
        if (side == 0) fill_rect(pix, w, h, x0, y0 + from, x0 + deep, y0 + to, c);
        else if (side == 1) fill_rect(pix, w, h, x1 - deep, y0 + from, x1, y0 + to, c);
        else if (side == 2) fill_rect(pix, w, h, x0 + from, y0, x0 + to, y0 + deep, c);
        else fill_rect(pix, w, h, x0 + from, y1 - deep, x0 + to, y1, c);
    };
    put(0, side < 2 ? y1 - y0 : size, steps ? ground : rung);
    for (int i = 0; i < steps; ++i) {
        const int from = (4 * i + 1) * size / (4 * steps);
        put(from, std::max(from + 1, (4 * i + 3) * size / (4 * steps)), rung);
    }
}
// Bars across it: they are on the ceiling.
static void bars(uint32_t* pix, int w, int h, int x0, int y0, int x1, int y1, float a) {
    const int size = y1 - y0, thick = std::max(1, (size * 9 + 50) / 100), n = size >= 9 ? 3 : 1;
    for (int i = 0; i < n; ++i) {
        const int y = y0 + (2 * i + 1) * size / (2 * n) - thick / 2;
        fill_rect(pix, w, h, x0, y + thick, x1, y + 2 * thick, premul(0.05f, 0.07f, 0.05f, 0.5f * a));
        fill_rect(pix, w, h, x0, y, x1, y + thick, premul(kClimbCol.r, kClimbCol.g, kClimbCol.b, 0.9f * a));
    }
}

std::vector<int> storeys(const Level& L, int y, int* hers) {
    std::vector<int> at;                                 // the height of every floor she has seen
    for (int r = 0; r < static_cast<int>(L.rooms.size()); ++r) {
        const Room& R = L.rooms[r];
        for (int k = 0; k < R.sectors() && !R.twin; ++k) {
            if (!R.seen[k] || R.floor[k] == kWall || R.door[k] >= 0) continue;
            int sr, sk;
            if (const Deck* d = deck_at(L, r, k, y)) at.push_back(d->y_at(512, 512));
            else if (ground_at(L, r, k, &sr, &sk) != kHole) at.push_back(floor_y(R, k, 512, 512));
        }
    }
    std::sort(at.begin(), at.end());
    // From hers on: the next floors out of sight from there, with those up to a block further on; from the middle of them. Fewer than four are no storey.
    const auto go = [&](bool up) {
        std::vector<int> found;
        for (int from = y;;) {
            const int edge = up ? from - kStorey : from + kStorey;
            // (y grows downward: up is towards the beginning)
            size_t i = up ? std::lower_bound(at.begin(), at.end(), edge) - at.begin() : std::upper_bound(at.begin(), at.end(), edge) - at.begin();
            if (up ? i == 0 : i == at.size()) return found;
            if (up) --i;
            size_t end = i, count = 0;
            while (std::abs(at[end] - at[i]) <= kSector) {
                ++count;
                if (up ? end == 0 : end + 1 == at.size()) break;
                up ? --end : ++end;
            }
            if (count >= 4) {
                from = at[up ? i - count / 2 : i + count / 2];
                found.push_back(from);
            } else {
                from = up ? at[i] - 1 + kStorey : at[i] + 1 - kStorey;       // (past that one only)
            }
        }
    };
    std::vector<int> all = go(false);
    std::reverse(all.begin(), all.end());
    *hers = static_cast<int>(all.size());
    all.push_back(y);
    for (const int up : go(true)) all.push_back(up);
    return all;
}

void arrow(uint32_t* pix, int w, int h, double cx, double cy, double yaw, double size, float r, float g, float b) {
    const double dx = std::sin(yaw), dy = -std::cos(yaw);   // forward, on screen
    const double px = -dy, py = dx;                          // to its right
    auto shape = [&](double s, double (*out)[2]) {
        const double pts[4][2] = {{0.60, 0.0}, {-0.42, 0.42}, {-0.16, 0.0}, {-0.42, -0.42}};
        for (int i = 0; i < 4; ++i) {
            out[i][0] = cx + (dx * pts[i][0] + px * pts[i][1]) * s;
            out[i][1] = cy + (dy * pts[i][0] + py * pts[i][1]) * s;
        }
    };
    double outline[4][2], body[4][2];
    shape(size * 1.28, outline);
    shape(size, body);
    poly(pix, w, h, outline, 4, 0.06f, 0.05f, 0.04f, 0.85f);
    poly(pix, w, h, body, 4, r, g, b, 1.f);
}

// ---- markers ----

namespace {

const Rgb kKeyCol = {1.00f, 0.80f, 0.30f};
const Rgb kPuzzleCol = {0.80f, 0.64f, 1.00f};
const Rgb kLeverCol = {0.40f, 0.93f, 0.84f};
const Rgb kUwLeverCol = {0.50f, 0.78f, 1.00f};
const Rgb kDoneCol = {0.62f, 0.62f, 0.60f};
const Rgb kLockCol = {0.97f, 0.33f, 0.26f};
const Rgb kShutCol = {0.95f, 0.91f, 0.82f};
const Rgb kOpenCol = {0.48f, 0.86f, 0.48f};
const Rgb kInk = {0.07f, 0.06f, 0.05f};
const Rgb kMediCol = {1.00f, 0.52f, 0.56f};
const Rgb kGunCol = {0.93f, 0.94f, 0.96f};
const Rgb kAmmoCol = {0.86f, 0.66f, 0.46f};
const Rgb kFlareCol = {1.00f, 0.58f, 0.24f};
const Rgb kSecretCol = {1.00f, 0.86f, 0.16f};
const Rgb kVehicleCol = {0.74f, 0.93f, 0.36f};
const Rgb kBlockCol = {0.66f, 0.71f, 0.78f};
constexpr uint32_t kPingMs = 1500;   // how long a marker just found sends out rings

// Anti-aliased shapes, by distance (premultiplied, over).
template <class Cov> void shade_box(uint32_t* pix, int w, int h, double x0, double y0, double x1, double y1, Rgb c, float a,
                                    Cov cov) {
    for (int y = std::max(0, static_cast<int>(std::floor(y0))); y <= std::min(h - 1, static_cast<int>(std::ceil(y1))); ++y)
        for (int x = std::max(0, static_cast<int>(std::floor(x0))); x <= std::min(w - 1, static_cast<int>(std::ceil(x1))); ++x) {
            const float k = cov(x + 0.5, y + 0.5);
            if (k > 0.f) over(pix[static_cast<size_t>(y) * w + x], premul(c.r, c.g, c.b, a * std::min(1.f, k)));
        }
}
void disc(uint32_t* pix, int w, int h, double cx, double cy, double r, Rgb c, float a) {
    shade_box(pix, w, h, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, c, a, [&](double x, double y) {
        return clampf(static_cast<float>(r + 0.5 - std::hypot(x - cx, y - cy)), 0.f, 1.f);
    });
}
void ring(uint32_t* pix, int w, int h, double cx, double cy, double r, double t, Rgb c, float a) {
    shade_box(pix, w, h, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1, c, a, [&](double x, double y) {
        const double d = std::hypot(x - cx, y - cy);
        return clampf(static_cast<float>(r + 0.5 - d), 0.f, 1.f) * clampf(static_cast<float>(d - (r - t) + 0.5), 0.f, 1.f);
    });
}
// A line t pixels thick with round ends.
void seg(uint32_t* pix, int w, int h, double x0, double y0, double x1, double y1, double t, Rgb c, float a) {
    const double r = t * 0.5, vx = x1 - x0, vy = y1 - y0, len2 = std::max(1e-9, vx * vx + vy * vy);
    shade_box(pix, w, h, std::min(x0, x1) - r - 1, std::min(y0, y1) - r - 1, std::max(x0, x1) + r + 1,
              std::max(y0, y1) + r + 1, c, a, [&](double x, double y) {
                  const double u = clampf(static_cast<float>(((x - x0) * vx + (y - y0) * vy) / len2), 0.f, 1.f);
                  return clampf(static_cast<float>(r + 0.5 - std::hypot(x - (x0 + u * vx), y - (y0 + u * vy))), 0.f, 1.f);
              });
}
void shape(uint32_t* pix, int w, int h, double cx, double cy, double s, const double (*pts)[2], int n, Rgb c, float a) {
    double p[10][2];
    for (int i = 0; i < n && i < 10; ++i) {
        p[i][0] = cx + pts[i][0] * s;
        p[i][1] = cy + pts[i][1] * s;
    }
    poly(pix, w, h, p, n, c.r, c.g, c.b, a);
}

Rgb kind_colour(const Mark& m) {
    switch (m.kind) {
        case kMarkKeyhole: return kKeyCol;
        case kMarkPuzzle: return kPuzzleCol;
        case kMarkLever: return m.sub ? kUwLeverCol : kLeverCol;
        case kMarkVehicle: return kVehicleCol;
        case kMarkBlock: return kBlockCol;
        case kMarkItem:
            switch (m.sub) {
                case kItemKey: return kKeyCol;
                case kItemPiece: return kPuzzleCol;
                case kItemMedipack: return kMediCol;
                case kItemWeapon: return kGunCol;
                case kItemAmmo: return kAmmoCol;
                case kItemFlares: return kFlareCol;
                default: return kSecretCol;
            }
        default: return kShutCol;
    }
}

// Doors and trapdoors. Red is a door she cannot get through; a shut trapdoor is a floor like any other, and on a floor red is what kills.
Rgb door_colour(const Mark& m) { return m.done ? kOpenCol : mark_locked(m) && m.kind == kMarkDoor ? kLockCol : kShutCol; }

// The glyphs, s = the badge radius.
void glyph_keyhole(uint32_t* pix, int w, int h, double cx, double cy, double s, Rgb c, float a) {
    disc(pix, w, h, cx, cy - 0.20 * s, 0.25 * s, c, a);
    const double body[4][2] = {{-0.11, -0.10}, {0.11, -0.10}, {0.21, 0.46}, {-0.21, 0.46}};
    shape(pix, w, h, cx, cy, s, body, 4, c, a);
}
void glyph_gem(uint32_t* pix, int w, int h, double cx, double cy, double s, Rgb c, float a) {
    const double outer[4][2] = {{0.0, -0.52}, {0.44, 0.0}, {0.0, 0.52}, {-0.44, 0.0}};
    const double inner[4][2] = {{0.0, -0.20}, {0.17, 0.0}, {0.0, 0.20}, {-0.17, 0.0}};
    shape(pix, w, h, cx, cy, s, outer, 4, c, a);
    shape(pix, w, h, cx, cy, s, inner, 4, kInk, a * 0.75f);
}
void glyph_lever(uint32_t* pix, int w, int h, double cx, double cy, double s, Rgb c, float a, bool moved) {
    const double t = std::max(1.4, 0.15 * s);
    seg(pix, w, h, cx - 0.40 * s, cy + 0.40 * s, cx + 0.40 * s, cy + 0.40 * s, t * 1.15, c, a);
    const double ex = cx + (moved ? 0.34 : -0.34) * s, ey = cy - 0.36 * s;
    seg(pix, w, h, cx, cy + 0.36 * s, ex, ey, t, c, a);
    disc(pix, w, h, ex, ey, std::max(1.5, 0.17 * s), c, a);
}
void glyph_padlock(uint32_t* pix, int w, int h, double cx, double cy, double s, Rgb c, float a) {
    ring(pix, w, h, cx, cy - 0.10 * s, 0.26 * s, std::max(1.2, 0.11 * s), c, a);
    const double body[4][2] = {{-0.34, -0.02}, {0.34, -0.02}, {0.34, 0.44}, {-0.34, 0.44}};
    shape(pix, w, h, cx, cy, s, body, 4, c, a);
}

void glyph_item(uint32_t* pix, int w, int h, double cx, double cy, double s, uint8_t sort, Rgb c, float a) {
    const double t = std::max(1.3, 0.17 * s);
    switch (sort) {
        case kItemKey:
            ring(pix, w, h, cx - 0.30 * s, cy, 0.27 * s, t, c, a);
            seg(pix, w, h, cx - 0.04 * s, cy, cx + 0.52 * s, cy, t, c, a);
            seg(pix, w, h, cx + 0.46 * s, cy, cx + 0.46 * s, cy + 0.27 * s, t, c, a);
            seg(pix, w, h, cx + 0.20 * s, cy, cx + 0.20 * s, cy + 0.22 * s, t, c, a);
            break;
        case kItemPiece: glyph_gem(pix, w, h, cx, cy, s, c, a); break;
        case kItemMedipack: {
            const double cross[2][4][2] = {{{-0.17, -0.52}, {0.17, -0.52}, {0.17, 0.52}, {-0.17, 0.52}}, {{-0.52, -0.17}, {0.52, -0.17}, {0.52, 0.17}, {-0.52, 0.17}}};
            for (const auto& bar : cross) shape(pix, w, h, cx, cy, s, bar, 4, c, a);
            break;
        }
        case kItemWeapon: {
            const double gun[6][2] = {{-0.55, -0.34}, {0.55, -0.34}, {0.55, -0.04}, {-0.12, -0.04}, {-0.20, 0.46}, {-0.52, 0.46}};
            shape(pix, w, h, cx, cy, s, gun, 6, c, a);
            break;
        }
        case kItemAmmo:
            for (const double x : {-0.36, 0.0, 0.36}) {
                const double round[5][2] = {{x - 0.12, -0.22}, {x, -0.50}, {x + 0.12, -0.22}, {x + 0.12, 0.46}, {x - 0.12, 0.46}};
                shape(pix, w, h, cx, cy, s, round, 5, c, a);
            }
            break;
        case kItemFlares:
            seg(pix, w, h, cx - 0.38 * s, cy + 0.42 * s, cx + 0.12 * s, cy - 0.10 * s, t * 1.4, c, a);
            disc(pix, w, h, cx + 0.28 * s, cy - 0.28 * s, 0.23 * s, {1.f, 0.90f, 0.62f}, a);
            break;
        default: break;
    }
}
// A secret: a star with a dark edge, and no badge round it.
void star(uint32_t* pix, int w, int h, double cx, double cy, double s, Rgb c, float a) {
    double p[10][2];
    for (int i = 0; i < 10; ++i) {
        const double r = i % 2 ? 0.52 : 1.0, turn = i * kPi / 5;
        p[i][0] = r * std::sin(turn);
        p[i][1] = -r * std::cos(turn);
    }
    shape(pix, w, h, cx, cy, s * 1.30 + 2.4, p, 10, kInk, 0.92f * a);
    shape(pix, w, h, cx, cy, s * 1.30, p, 10, c, a);
}
// A letter, s pixels high, turned by `turn` (radians, clockwise). In one go: where its strokes meet it is no darker.
constexpr double kLetterS[11][2] = {{0.27, -0.33}, {0.13, -0.46}, {-0.13, -0.46}, {-0.27, -0.32}, {-0.22, -0.13}, {0.0, 0.0},
                                    {0.22, 0.13}, {0.27, 0.32}, {0.13, 0.46}, {-0.13, 0.46}, {-0.27, 0.33}};
constexpr double kLetterT[4][2] = {{-0.33, -0.45}, {0.33, -0.45}, {0.0, -0.45}, {0.0, 0.47}};
template <int N> void letter(uint32_t* pix, int w, int h, double cx, double cy, double s, const double (&at)[N][2], double turn, Rgb c, float a, double thick = 0.13) {
    double p[N][2];
    const double cs = std::cos(turn), sn = std::sin(turn), r = std::max(1.0, s * thick) * 0.5;
    for (int i = 0; i < N; ++i) {
        p[i][0] = cx + (at[i][0] * cs - at[i][1] * sn) * s;
        p[i][1] = cy + (at[i][0] * sn + at[i][1] * cs) * s;
    }
    shade_box(pix, w, h, cx - s * 0.6, cy - s * 0.6, cx + s * 0.6, cy + s * 0.6, c, a, [&](double x, double y) {
        double best = 1e9;
        for (int i = 0; i + 1 < N; ++i) {
            const double vx = p[i + 1][0] - p[i][0], vy = p[i + 1][1] - p[i][1];
            const double u = std::clamp(((x - p[i][0]) * vx + (y - p[i][1]) * vy) / (vx * vx + vy * vy), 0.0, 1.0);
            best = std::min(best, std::hypot(x - p[i][0] - u * vx, y - p[i][1] - u * vy));
        }
        return clampf(static_cast<float>(r + 0.5 - best), 0.f, 1.f);
    });
}
// A steering wheel: the badge's rim, a hub and three spokes.
void glyph_wheel(uint32_t* pix, int w, int h, double cx, double cy, double s, Rgb c, float a) {
    const double t = std::max(1.4, 0.20 * s);
    for (const double turn : {-kPi / 2, kPi / 2, kPi}) seg(pix, w, h, cx, cy, cx + 0.86 * s * std::sin(turn), cy - 0.86 * s * std::cos(turn), t, c, a);
    disc(pix, w, h, cx, cy, 0.30 * s, c, a);
}

// A block from above, `half` pixels to each side, turned as the map is (the cosine and the sine): stone, with arrowheads to where it goes.
void block(uint32_t* pix, int w, int h, double cx, double cy, double half, double cs, double sn, float a) {
    const auto put = [&](const double (*at)[2], int n, double size, int quarter, Rgb c, float k) {
        double p[4][2];
        for (int i = 0; i < n; ++i) {
            double x = at[i][0], y = at[i][1];
            for (int q = 0; q < quarter; ++q) std::swap(x, y), x = -x;
            p[i][0] = x * cs + y * sn;
            p[i][1] = y * cs - x * sn;
        }
        shape(pix, w, h, cx, cy, size, p, n, c, k);
    };
    static const double square[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}, head[3][2] = {{0, -0.80}, {0.34, -0.36}, {-0.34, -0.36}};
    put(square, 4, half, 0, kInk, 0.9f * a);
    put(square, 4, half - std::max(1.0, half * 0.14), 0, kBlockCol, a);
    for (int q = 0; q < 4; ++q) put(head, 3, half, q, kInk, 0.8f * a);
}

const Rgb kPinCol[kPinKinds] = {{0.36f, 0.38f, 0.95f}, {0.88f, 0.20f, 0.16f}, {0.14f, 0.56f, 0.27f}, {0.42f, 0.45f, 0.50f}};
constexpr double kPinHigh = 2.0;          // from its tip to the middle of its head, in radii of the head
const Rgb kEnemyCol = {0.96f, 0.20f, 0.16f}, kAllyCol = {0.22f, 0.84f, 0.36f};

// How far a point is from the edge of a drop (negative inside): a circle of radius r round (cx, cy), drawn out to a point `high` pixels from there,
// towards (ux, uy), a direction.
double drop(double x, double y, double cx, double cy, double r, double high, double ux, double uy) {
    const double lean = r / high, side = std::sqrt(1 - lean * lean);
    const double px = std::abs((x - cx) * uy - (y - cy) * ux), py = (x - cx) * ux + (y - cy) * uy, k = -lean * px + side * py;
    return k < 0 ? std::hypot(px, py) - r : k > side * high ? std::hypot(px, py - high) : side * px + lean * py - r;
}

// Somebody, `s` as a marker's: turn: where it faces on the picture, radians from up, clockwise.
void being(uint32_t* pix, int w, int h, double cx, double cy, double s, double turn, bool ally, float a) {
    const double r = std::max(2.6, s * 0.52), high = r * 1.9, ux = std::sin(turn), uy = -std::cos(turn), reach = high + 3;
    const auto fill = [&](double more, Rgb c, float k) {
        shade_box(pix, w, h, cx - reach, cy - reach, cx + reach, cy + reach, c, k * a,
                  [&](double x, double y) { return clampf(static_cast<float>(more + 0.5 - drop(x, y, cx, cy, r, high, ux, uy)), 0.f, 1.f); });
    };
    fill(1.5, kInk, 0.92f);
    fill(0, ally ? kAllyCol : kEnemyCol, 1.f);
    if (ally) disc(pix, w, h, cx, cy, r * 0.42, {0.96f, 1.f, 0.96f}, a);
}

// A pin whose tip is at (cx, cy) and whose head is `r` pixels wide each way: ?, !, a tick or an x on it.
void pin(uint32_t* pix, int w, int h, double cx, double cy, double r, uint8_t kind, float a) {
    const double high = kPinHigh * r, top = cy - high;

    const auto fill = [&](double more, Rgb c, float k) {
        shade_box(pix, w, h, cx - r - more - 1, top - r - more - 1, cx + r + more + 1, cy + more + 1, c, k * a,
                  [&](double x, double y) { return clampf(static_cast<float>(more + 0.5 - drop(x, y, cx, top, r, high, 0, 1)), 0.f, 1.f); });
    };
    const Rgb white = {0.98f, 0.98f, 0.96f};
    const double rim = std::max(1.0, r * 0.15);
    fill(1.2, kInk, 0.9f);
    fill(0, white, 1.f);
    fill(-rim, kPinCol[kind], 1.f);
    const double s = r * 1.24, thick = 0.19;
    static const double hook[8][2] = {{-0.25, -0.25}, {-0.17, -0.42}, {0.0, -0.49}, {0.18, -0.41}, {0.24, -0.24}, {0.15, -0.08}, {0.0, 0.03}, {0.0, 0.16}},
                        stroke[2][2] = {{0.0, -0.48}, {0.0, 0.13}}, tick[3][2] = {{-0.38, 0.02}, {-0.10, 0.32}, {0.40, -0.34}},
                        one[2][2] = {{-0.30, -0.30}, {0.30, 0.30}}, other[2][2] = {{-0.30, 0.30}, {0.30, -0.30}};
    if (kind == kPinAgain) letter(pix, w, h, cx, top, s, hook, 0.0, white, a, thick);
    if (kind == kPinCareful) letter(pix, w, h, cx, top, s, stroke, 0.0, white, a, thick);
    if (kind == kPinAgain || kind == kPinCareful) disc(pix, w, h, cx, top + 0.43 * s, std::max(0.6, 0.12 * s), white, a);
    if (kind == kPinDone) letter(pix, w, h, cx, top, s, tick, 0.0, white, a, thick);
    if (kind == kPinNothing) letter(pix, w, h, cx, top, s, one, 0.0, white, a, thick), letter(pix, w, h, cx, top, s, other, 0.0, white, a, thick);
}

// On the circle, towards what is outside it: `turn` radians from up, clockwise.
void pointer(uint32_t* pix, int w, int h, const MarkView& v, double turn, Rgb c) {
    const double s = v.icon, r = v.clip - s * 0.55, fx = std::sin(turn), fy = -std::cos(turn);   // outward
    const double tip[3][2] = {{fx * 0.75, fy * 0.75}, {-fy * 0.55 - fx * 0.35, fx * 0.55 - fy * 0.35}, {fy * 0.55 - fx * 0.35, -fx * 0.55 - fy * 0.35}};
    double outline[3][2];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 2; ++j) outline[i][j] = tip[i][j] * 1.35;
    shape(pix, w, h, v.ox + fx * r, v.oy + fy * r, s, outline, 3, kInk, 0.85f);
    shape(pix, w, h, v.ox + fx * r, v.oy + fy * r, s, tip, 3, c, 1.f);
}

// From a world point to one on the picture, from (ox, oy): north up, then turned as minimap() turns it.
struct Spot { double x, y; };
Spot spot(const MarkView& v, double x, double z) {
    const double ux = (x - v.cx) * v.ppu, uy = -(z - v.cz) * v.ppu, cs = std::cos(v.rot), sn = std::sin(v.rot);
    return {ux * cs + uy * sn, -ux * sn + uy * cs};
}
double pin_size(const MarkView& v) { return v.icon * 0.95; }

// Is there a floor on the map on that sector? *deck: the bridge that is there instead, looking from the height `y`; *fy: how high it is.
bool drawn(const Level& L, int r, int k, int y, const Deck** deck, int* fy) {
    const Room& R = L.rooms[r];
    if (R.twin || !R.seen[k] || R.floor[k] == kWall || R.door[k] >= 0) return false;
    *deck = deck_at(L, r, k, y);
    *fy = *deck ? (*deck)->y_at(512, 512) : floor_y(R, k, 512, 512);
    return true;
}

// A round badge (dark disc, coloured rim) for keyholes, slots, levers and the lock on a door.
void badge(uint32_t* pix, int w, int h, double cx, double cy, double s, Rgb rim, float a) {
    disc(pix, w, h, cx, cy, s + 1.2, kInk, 0.88f * a);
    ring(pix, w, h, cx, cy, s, std::max(1.3, s * 0.15), rim, a);
}

void lock_glyph(uint32_t* pix, int w, int h, double cx, double cy, double s, uint8_t lock, float a) {
    switch (lock) {
        case kLockKey: glyph_keyhole(pix, w, h, cx, cy, s, kKeyCol, a); break;
        case kLockPuzzle: glyph_gem(pix, w, h, cx, cy, s, kPuzzleCol, a); break;
        case kLockLever: glyph_lever(pix, w, h, cx, cy, s, kLeverCol, a, false); break;
        default: glyph_padlock(pix, w, h, cx, cy, s, kLockCol, a); break;
    }
}

}  // namespace

void mark_icon(uint32_t* pix, int w, int h, double cx, double cy, double s, const Mark& m, float alpha) {
    const bool spent = m.kind == kMarkLever ? m.used : m.done;
    const Rgb c = spent ? kDoneCol : kind_colour(m);
    if (m.kind == kMarkHatch) {
        // A trapdoor seen on its own (the key): a small frame.
        const double r = s * 0.8;
        const double k[5][2] = {{-r, -r}, {r, -r}, {r, r}, {-r, r}, {-r, -r}};
        for (const bool ink : {true, false})
            for (int i = 0; i < 4; ++i)
                seg(pix, w, h, cx + k[i][0], cy + k[i][1], cx + k[i + 1][0], cy + k[i + 1][1], std::max(1.6, s * 0.28) + (ink ? 2.0 : 0.0), ink ? kInk : door_colour(m), alpha);
        return;
    }
    if (m.kind == kMarkDoor) {
        // A door seen on its own (the key): a short bar, and the lock's badge on it when it is locked.
        const Rgb bc = door_colour(m);
        seg(pix, w, h, cx - s * 1.1, cy, cx + s * 1.1, cy, std::max(4.0, s * 0.62), kInk, 0.85f * alpha);
        seg(pix, w, h, cx - s * 1.1, cy, cx + s * 1.1, cy, std::max(2.5, s * 0.40), bc, (m.done ? 0.7f : 1.f) * alpha);
        if (mark_locked(m) && m.lock != kLockOther) {
            badge(pix, w, h, cx, cy, s * 0.72, kLockCol, alpha);
            lock_glyph(pix, w, h, cx, cy, s * 0.72, m.lock, alpha);
        }
        return;
    }
    if (m.kind == kMarkFloor) {
        const Rgb col = m.lock == kKeySlide ? steep(kSand) : m.lock == kKeyWade ? kShallow : m.lock == kKeySwim || m.lock == kKeyFlow ? kDeep
                        : m.lock == kKeyTrap || m.lock == kKeyClimb || m.lock == kKeyBars ? kSand : m.lock ? mix(kSand, m.lock == kDeadly ? kDeadlyFloor : kSpikesFloor, kDangerMix) : mix(kSand, kSecretFloor, kSecretMix);
        const double p[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        shape(pix, w, h, cx, cy, s, p, 4, col, alpha);
        const int x0 = static_cast<int>(std::lround(cx - s)), y0 = static_cast<int>(std::lround(cy - s)), size = static_cast<int>(std::lround(2 * s));
        if (m.lock == kKeyClimb) rungs(pix, w, h, x0, y0, x0 + size, y0 + size, 0, alpha);
        if (m.lock == kKeyBars) bars(pix, w, h, x0, y0, x0 + size, y0 + size, alpha);
        if (!m.have) return;
        if (!m.lock) letter(pix, w, h, cx, cy, s * 1.4, kLetterS, 0.0, kInk, 0.6f * alpha);
        if (m.lock == kKeyTrap || m.lock == kSpikes) letter(pix, w, h, cx, cy, s * 1.4, kLetterT, 0.0, kInk, 0.7f * alpha);
        if (m.lock == kKeySlide) way(pix, w, h, cx, cy, s * 1.5, 1, 0, kInk, 0.6f * alpha);
        if (m.lock == kKeyFlow) way(pix, w, h, cx, cy, s * 1.5, 1, 0, kFlowCol, 0.8f * alpha);
        return;
    }
    if (m.kind == kMarkBlock) return block(pix, w, h, cx, cy, s, 1, 0, alpha);
    if (m.kind == kMarkEnemy || m.kind == kMarkAlly) return being(pix, w, h, cx, cy + s * 0.3, s * 1.2, 0, m.kind == kMarkAlly, alpha);
    if (m.kind == kMarkItem && m.sub == kItemSecret) return star(pix, w, h, cx, cy, s, c, alpha);
    if (m.kind == kMarkItem) {
        // Square, where what she uses in its place is round.
        const auto square = [&](double r, Rgb q, float k) {
            const double p[4][2] = {{-r, -r}, {r, -r}, {r, r}, {-r, r}};
            shape(pix, w, h, cx, cy, s, p, 4, q, k * alpha);
        };
        square(0.90 + 1.0 / s, kInk, 0.88f);
        square(0.90, c, 0.85f);
        square(0.90 - std::max(1.0, s * 0.12) / s, kInk, 1.f);
        glyph_item(pix, w, h, cx, cy, s, m.sub, c, alpha);
        return;
    }
    // Ready (she has what fits, a lever not pulled yet): a halo and a second rim. Waiting for a key or piece she has
    // not found: a dimmer rim and glyph.
    if (mark_urgent(m)) {
        glow(pix, w, h, cx, cy, s * 2.7, c.r, c.g, c.b, 0.9f * alpha);
        ring(pix, w, h, cx, cy, s * 1.45, std::max(1.2, s * 0.13), c, 0.95f * alpha);
    }
    const bool waiting = (m.kind == kMarkKeyhole || m.kind == kMarkPuzzle) && !m.have && !m.done;
    const float ga = waiting ? 0.55f : 1.f;
    const Rgb rim = waiting ? Rgb{c.r * 0.62f, c.g * 0.62f, c.b * 0.62f} : c;
    badge(pix, w, h, cx, cy, s, rim, (spent ? 0.75f : 1.f) * alpha);
    switch (m.kind) {
        case kMarkKeyhole: glyph_keyhole(pix, w, h, cx, cy, s, c, ga * alpha); break;
        case kMarkPuzzle: glyph_gem(pix, w, h, cx, cy, s, c, ga * alpha); break;
        case kMarkLever: glyph_lever(pix, w, h, cx, cy, s, c, alpha, m.done); break;
        case kMarkVehicle: glyph_wheel(pix, w, h, cx, cy, s, c, alpha); break;
        default: break;
    }
}

bool marks_pinging(const Level& L, uint32_t now_ms, const Show& show) {
    for (const Mark& m : L.marks)
        if (m.found_ms && show.of(m) && mark_shown(m) && now_ms - m.found_ms < kPingMs) return true;
    return false;
}

void paint_marks(const Level& L, const MarkView& v, uint32_t* pix, int w, int h) {
    const double cs = std::cos(v.rot), sn = std::sin(v.rot);
    // World offset -> picture offset (north-up offset (ux, uy), then turned as minimap() turns the picture).
    auto to_screen = [&](double dx, double dz, double* sx, double* sy) {
        const double ux = dx * v.ppu, uy = -dz * v.ppu;
        *sx = ux * cs + uy * sn;
        *sy = -ux * sn + uy * cs;
    };
    const double s = v.icon;
    const double S = kSector * v.ppu;
    struct Pip { double d, ang; const Mark* m; };
    std::vector<Pip> pips;
    // Doors, hatches and blocks first (under the badges), then the rest; urgent ones last.
    for (int pass = 0; pass < 3; ++pass)
        for (const Mark& m : L.marks) {
            if (!mark_shown(m) || !v.show.of(m)) continue;
            const bool door = m.kind == kMarkDoor || m.kind == kMarkHatch, under = door || m.kind == kMarkBlock;
            if ((pass == 0) != under || (pass == 2) != (!under && mark_urgent(m))) continue;
            double ox, oy;
            to_screen(m.x - v.cx, m.z - v.cz, &ox, &oy);
            if (m.kind == kMarkItem) {
                // Several on the same block: round its place, so that each can be told.
                int n = 0, mine = 0;
                for (const Mark& o : L.marks) {
                    if (o.kind != kMarkItem || !mark_shown(o) || !v.show.of(o) || o.x >> 10 != m.x >> 10 || o.z >> 10 != m.z >> 10 || o.room != m.room) continue;
                    if (&o == &m) mine = n;
                    ++n;
                }
                if (n > 1) {
                    const double turn = 2.0 * kPi * mine / n - kPi / 2, r = s * (n == 2 ? 0.8 : 1.05);
                    ox += r * std::sin(turn);
                    oy -= r * std::cos(turn);
                }
            }
            const double px = v.ox + ox, py = v.oy + oy, dist = std::hypot(ox, oy);
            if (v.clip > 0.0 && dist > v.clip - s * 0.7) {
                if (mark_urgent(m)) pips.push_back({dist, std::atan2(ox, -oy), &m});
                continue;
            }
            if (v.clip <= 0.0 && (px < -4 * s || py < -4 * s || px > w + 4 * s || py > h + 4 * s)) continue;
            const float la = std::max(v.storey ? 0.16f : 0.45f, layer_alpha(std::abs(m.y - v.lara_y), v.storey));
            if (door) {
                // A bar across the doorway (along the door's face), a square for a hatch in the floor or ceiling.
                const Rgb bc = door_colour(m);
                const double th = m.yaw * (2.0 * kPi / 65536.0);
                const double half = std::max(s * 1.1, S * 0.46);
                const double t = clampf(static_cast<float>(S * 0.16), 3.f, static_cast<float>(s * 0.75));
                if (m.kind == kMarkDoor) {
                    double ax, ay;
                    to_screen(std::cos(th), -std::sin(th), &ax, &ay);   // along the door's face, 1 unit
                    const double l = std::max(1e-6, std::hypot(ax, ay));
                    ax /= l;
                    ay /= l;
                    const double x0 = px - ax * half, y0 = py - ay * half, x1 = px + ax * half, y1 = py + ay * half;
                    if (m.done) {
                        seg(pix, w, h, x0, y0, x1, y1, t * 0.55 + 2.0, kInk, 0.45f * la);
                        seg(pix, w, h, x0, y0, x1, y1, t * 0.55, bc, 0.75f * la);
                    } else {
                        seg(pix, w, h, x0, y0, x1, y1, t + 2.4, kInk, 0.9f * la);
                        seg(pix, w, h, x0, y0, x1, y1, t, bc, la);
                    }
                } else {
                    double c4[4][2];
                    const double k[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
                    for (int i = 0; i < 4; ++i) {
                        double qx, qy;
                        to_screen(k[i][0] * half * 0.8 / v.ppu, k[i][1] * half * 0.8 / v.ppu, &qx, &qy);
                        c4[i][0] = px + qx;
                        c4[i][1] = py + qy;
                    }
                    for (int i = 0; i < 4; ++i) {
                        const int j = (i + 1) % 4;
                        seg(pix, w, h, c4[i][0], c4[i][1], c4[j][0], c4[j][1], (m.done ? t * 0.5 : t) + 2.0, kInk,
                            (m.done ? 0.45f : 0.85f) * la);
                    }
                    for (int i = 0; i < 4; ++i) {
                        const int j = (i + 1) % 4;
                        seg(pix, w, h, c4[i][0], c4[i][1], c4[j][0], c4[j][1], m.done ? t * 0.5 : t, bc,
                            (m.done ? 0.75f : 1.f) * la);
                    }
                }
                if (mark_locked(m) && m.lock != kLockOther) {
                    badge(pix, w, h, px, py, s * 0.78, bc, la);
                    lock_glyph(pix, w, h, px, py, s * 0.78, m.lock, la);
                }
            } else if (m.kind == kMarkBlock) {
                block(pix, w, h, px, py, std::max(s * 0.7, S * 0.46), cs, sn, la);
            } else {
                mark_icon(pix, w, h, px, py, m.kind == kMarkItem ? s * 0.85 : s, m, la);
            }
            // Just found: two rings going out from it.
            if (m.found_ms && v.now_ms - m.found_ms < kPingMs) {
                const Rgb c = door ? door_colour(m) : kind_colour(m);
                for (int r = 0; r < 2; ++r) {
                    const double f = (static_cast<double>(v.now_ms - m.found_ms) - r * 350.0) / (kPingMs - 350.0);
                    if (f < 0.0 || f > 1.0) continue;
                    ring(pix, w, h, px, py, s * (1.2 + 2.8 * f), std::max(1.5, s * 0.22 * (1.0 - f) + 1.0), c,
                         static_cast<float>(0.9 * (1.0 - f)));
                }
            }
        }
    // Urgent ones beyond the minimap's edge: a small pointer on the rim toward each (the nearest few).
    std::sort(pips.begin(), pips.end(), [](const Pip& a, const Pip& b) { return a.d < b.d; });
    for (size_t i = 0; i < pips.size() && i < 6; ++i) pointer(pix, w, h, v, pips[i].ang, kind_colour(*pips[i].m));
}

int height_at(const Level& L, int x, int z, int y) {
    int best = -1, high = y;
    for (int r = 0; r < static_cast<int>(L.rooms.size()); ++r) {
        const Room& R = L.rooms[r];
        const int xi = (x - R.x) >> 10, zi = (z - R.z) >> 10;
        const Deck* deck;
        int fy;
        if (xi < 0 || xi >= R.nx || zi < 0 || zi >= R.nz || !drawn(L, r, zi + xi * R.nz, y, &deck, &fy)) continue;
        if (best >= 0 && std::abs(fy - y) > best) continue;     // (of two as near, the later one is on top)
        best = std::abs(fy - y);
        high = fy;
    }
    return high;
}

int pin_at(const std::vector<Pin>& pins, const MarkView& v, int y) {
    const double r = pin_size(v), reach = std::max(r * 1.15, kSector * v.ppu * 0.5);
    double nearest = reach;
    int found = -1;
    for (size_t i = 0; i < pins.size(); ++i) {
        if (std::min(std::abs(pins[i].y - y), std::abs(pins[i].y - v.lara_y)) > kStorey) continue;
        // (its tip, its head, or what is between them)
        const Spot at = spot(v, pins[i].x, pins[i].z);
        const double away = std::hypot(at.x, at.y - std::clamp(at.y, 0.0, kPinHigh * r));
        if (away > nearest) continue;
        nearest = away;
        found = static_cast<int>(i);
    }
    return found;
}

void paint_pins(const std::vector<Pin>& pins, const MarkView& v, uint32_t* pix, int w, int h, int chosen) {
    struct Placed { Spot at; int i; };
    std::vector<Placed> in, out;
    const double r = pin_size(v);
    for (size_t i = 0; i < pins.size(); ++i) {
        const Spot at = spot(v, pins[i].x, pins[i].z);
        const bool outside = v.clip > 0.0 && std::max(std::hypot(at.x, at.y), std::hypot(at.x, at.y - kPinHigh * r) + r) > v.clip;
        if (!outside) in.push_back({at, static_cast<int>(i)});
        else if (pins[i].kind == kPinAgain || pins[i].kind == kPinCareful) out.push_back({at, static_cast<int>(i)});
    }
    // From the top down: the lower ones stand in front.
    std::sort(in.begin(), in.end(), [](const Placed& a, const Placed& b) { return a.at.y != b.at.y ? a.at.y < b.at.y : a.i < b.i; });
    for (const Placed& p : in) {
        const double x = v.ox + p.at.x, y = v.oy + p.at.y;
        if (x < -4 * r || y < -4 * r || x > w + 4 * r || y > h + 4 * r) continue;
        const float la = std::max(v.storey ? 0.16f : 0.45f, layer_alpha(std::abs(pins[p.i].y - v.lara_y), v.storey));
        if (p.i == chosen) glow(pix, w, h, x, y - kPinHigh * r, r * 2.8, 1.f, 1.f, 0.9f, 0.8f);
        pin(pix, w, h, x, y, p.i == chosen ? r * 1.2 : r, pins[p.i].kind, p.i == chosen ? 1.f : la);
    }
    std::sort(out.begin(), out.end(), [](const Placed& a, const Placed& b) { return std::hypot(a.at.x, a.at.y) < std::hypot(b.at.x, b.at.y); });
    for (size_t i = 0; i < out.size() && i < 6; ++i) pointer(pix, w, h, v, std::atan2(out[i].at.x, -out[i].at.y), kPinCol[pins[out[i].i].kind]);
}

void paint_beings(const std::vector<Being>& beings, const MarkView& v, uint32_t* pix, int w, int h) {
    std::vector<Spot> out;
    for (const bool ally : {true, false})                // (enemies on top)
        for (const Being& b : beings) {
            if (b.ally != ally) continue;
            const Spot at = spot(v, b.x, b.z);
            if (v.clip > 0.0 && std::hypot(at.x, at.y) > v.clip - v.icon * 0.7) {
                if (!ally) out.push_back(at);
                continue;
            }
            const double x = v.ox + at.x, y = v.oy + at.y;
            if (x < -4 * v.icon || y < -4 * v.icon || x > w + 4 * v.icon || y > h + 4 * v.icon) continue;
            const float la = std::max(v.storey ? 0.16f : 0.45f, layer_alpha(std::abs(b.y - v.lara_y), v.storey));
            being(pix, w, h, x, y, v.icon, b.yaw * (2.0 * kPi / 65536.0) - v.rot, ally, la);
        }
    std::sort(out.begin(), out.end(), [](const Spot& a, const Spot& b) { return std::hypot(a.x, a.y) < std::hypot(b.x, b.y); });
    for (size_t i = 0; i < out.size() && i < 6; ++i) pointer(pix, w, h, v, std::atan2(out[i].x, -out[i].y), kEnemyCol);
}

void cross(uint32_t* pix, int w, int h, double cx, double cy, double size) {
    for (const bool ink : {true, false})
        for (int i = 0; i < 4; ++i) {
            const double fx = (i == 1) - (i == 3), fy = (i == 2) - (i == 0);
            seg(pix, w, h, cx + fx * size * 0.45, cy + fy * size * 0.45, cx + fx * size, cy + fy * size, size * 0.14 + (ink ? 2.4 : 0.0), ink ? kInk : kWallCol, ink ? 0.8f : 1.f);
        }
}

MarkView mark_view(const View& v) {
    MarkView mv;
    mv.show = v.show;
    mv.cx = v.cx;
    mv.cz = v.cz;
    mv.ox = v.w * 0.5;
    mv.oy = v.h * 0.5;
    mv.ppu = v.ppu;
    mv.lara_y = v.storey ? v.from_y : v.lara ? v.lara_y : 0;
    mv.storey = v.storey;
    mv.icon = clampf(static_cast<float>(kSector * v.ppu * 0.30), 7.f, 13.f);
    return mv;
}

void paint(const Level& L, const View& v, uint32_t* pix) {
    const int w = v.w, h = v.h;
    if (w <= 0 || h <= 0) return;
    const uint32_t bg = premul((v.bg >> 16) / 255.f, (v.bg >> 8 & 255) / 255.f, (v.bg & 255) / 255.f, v.bg_alpha);
    for (size_t i = 0, n = static_cast<size_t>(w) * h; i < n; ++i) pix[i] = bg;

    // Every explored floor, the farthest from her height first, so her own level ends up on top.
    struct Cell { int dist; int room; int idx; int fy; const Deck* deck; };
    std::vector<Cell> cells;
    const int ref = v.storey ? v.from_y : v.lara ? v.lara_y : 0;
    for (int r = 0; r < static_cast<int>(L.rooms.size()); ++r) {
        const Deck* deck;
        int fy;
        for (int k = 0; k < L.rooms[r].sectors(); ++k)
            if (drawn(L, r, k, ref, &deck, &fy)) cells.push_back({std::abs(fy - ref), r, k, fy, deck});
    }
    std::sort(cells.begin(), cells.end(), [](const Cell& a, const Cell& b) {
        if (a.dist != b.dist) return a.dist > b.dist;
        return a.room != b.room ? a.room < b.room : a.idx < b.idx;
    });

    const double S = kSector * v.ppu;   // pixels a sector
    const int tw = std::max(2, static_cast<int>(std::lround(S * 0.10)));   // wall line
    const int tl = std::max(1, static_cast<int>(std::lround(S * 0.05)));   // ledge line
    const bool grid = S >= 12.0;
    for (const Cell& c : cells) {
        const Room& R = L.rooms[c.room];
        const int xi = c.idx / R.nz, zi = c.idx % R.nz;
        const double wx = R.x + static_cast<double>(xi) * kSector, wz = R.z + static_cast<double>(zi) * kSector;
        const double sx0 = (wx - v.cx) * v.ppu + w * 0.5, sy1 = h * 0.5 - (wz - v.cz) * v.ppu;
        const int X0 = static_cast<int>(std::floor(sx0 + 0.5)), X1 = static_cast<int>(std::floor(sx0 + S + 0.5));
        const int Y0 = static_cast<int>(std::floor(sy1 - S + 0.5)), Y1 = static_cast<int>(std::floor(sy1 + 0.5));
        if (X1 <= 0 || X0 >= w || Y1 <= 0 || Y0 >= h || X1 <= X0 || Y1 <= Y0) continue;
        const float la = layer_alpha(c.dist, v.storey);
        // (a bridge is a floor like any other, and hides what is under it)
        int sr = c.room, sk = c.idx;
        const Ground ground = c.deck ? kFloor : ground_at(L, c.room, c.idx, &sr, &sk);
        const Shape* const shape = c.deck ? nullptr : R.shape_of(c.idx);
        const bool cut = shape && shape->floor_cut != kWhole;           // (half of it can be a hole)
        const bool under = sr != c.room;                                // water seen from above: what is at its bottom counts, once seen
        const bool halved = cut && (ground == kHole || under);
        const Room& T = L.rooms[halved ? c.room : sr];
        const int tk = halved ? c.idx : sk;
        const bool hole = ground == kHole, known = T.seen[tk] != 0;
        const Rgb wet = ground == kWade ? kShallow : kDeep;
        const Rgb below = under ? wet : kDark;                          // in the open half of it
        // (one she has already is a floor like any other)
        const uint8_t secret = v.secrets && known && T.secret[tk] != kNoSecret && !(L.secrets_found >> T.secret[tk] & 1) ? T.secret[tk] : kNoSecret;
        // (water that kills does so wherever she falls into it: its surface is enough)
        const uint8_t danger = v.dangers && !c.deck && (known || T.danger[tk] == kDeadly) ? T.danger[tk] : uint8_t(kNoDanger);
        // Its colour, and that of each half where she slides. The higher the lighter, but water much less: how light it is says how deep.
        Rgb whole = halved ? (R.water ? kDeep : kSand) : ground == kTight ? kLow : ground == kWade || ground == kSwim ? wet : kSand;
        const float deep = !halved && (ground == kWade || ground == kSwim) ? 0.35f : 1.f;
        const auto bright = [&](int up) { return 1.f + (shade(up) - 1.f) * deep; };
        struct { bool on; int dx, dz; } slide[2] = {};
        Rgb half[2] = {whole, whole};
        for (int i = 0; i < 2; ++i) {
            slide[i].on = danger != kDeadly && !c.deck && (halved ? shape->floor[i].solid && !R.water : ground == kFloor || ground == kWade) &&
                          slides(T, tk, i, &slide[i].dx, &slide[i].dz);
            if (slide[i].on) half[i] = steep(whole);
            if (secret != kNoSecret) half[i] = mix(half[i], kSecretFloor, kSecretMix);
            // (over the colour of dry floor also in water: with the blue, the red would be the other's purple)
            if (danger != kNoDanger) half[i] = mix(kSand, danger == kDeadly ? kDeadlyFloor : kSpikesFloor, kDangerMix);
        }
        const Rgb base = hole ? kDark : halved ? below : half[0];
        const float fa = la * (hole ? 0.55f : 0.96f);
        const Shape* const form = c.deck ? nullptr : T.shape_of(tk);
        const bool sloped = S >= 6.0 && (c.deck ? c.deck->fall != 0 : halved || (!hole && ((form && form->floor_cut != kWhole) || T.tilt_x[tk] || T.tilt_z[tk])));
        // (seen from above, water is as high as its surface)
        const auto height = [&](int fx, int fz) { return c.deck ? c.deck->y_at(fx, fz) : under && !halved ? c.fy : floor_y(T, tk, fx, fz); };
        const int ys = std::max(0, Y0), ye = std::min(h, Y1), xs = std::max(0, X0), xe = std::min(w, X1);
        if (!sloped) {
            const float k = hole ? 1.f : bright(ref - c.fy);
            const uint32_t col = premul(base.r * k, base.g * k, base.b * k, fa);
            const uint32_t line = premul(base.r * k * 0.82f, base.g * k * 0.82f, base.b * k * 0.82f, fa);
            for (int y = ys; y < ye; ++y) {
                uint32_t* row = pix + static_cast<size_t>(y) * w;
                for (int x = xs; x < xe; ++x) over(row[x], grid && (x == X0 || y == Y0) ? line : col);
            }
        } else {
            for (int y = ys; y < ye; ++y) {
                uint32_t* row = pix + static_cast<size_t>(y) * w;
                const int fz = clampi(static_cast<int>((sy1 - (y + 0.5)) / S * kSector), 0, 1023);
                for (int x = xs; x < xe; ++x) {
                    const int fx = clampi(static_cast<int>((x + 0.5 - sx0) / S * kSector), 0, 1023);
                    const bool open = halved && room_below(R, c.idx, fx, fz) != kNoRoom;
                    const Rgb col = open ? below : half[form ? Shape::side(form->floor_cut, fx, fz) : 0];
                    float k = open ? 1.f : bright(ref - height(fx, fz));
                    if (grid && (x == X0 || y == Y0)) k *= 0.82f;
                    over(row[x], premul(col.r * k, col.g * k, col.b * k, la * (open && !under ? 0.55f : 0.96f)));
                }
            }
        }
        const uint8_t climb = v.climbs ? climb_at(L, c.room, c.idx) : uint8_t(0);
        if (climb & kClimbBars) bars(pix, w, h, X0, Y0, X1, Y1, la);
        // What is written on it, one thing only: a secret, a trap, where she slides to, where a current pushes her.
        const bool room_for = v.letters && S >= 9.0;
        bool trap = false;
        const int flow = room_for && !c.deck ? flow_at(L, c.room, c.idx, &trap) : -1;
        if (c.deck) trap = R.trap[c.idx] != 0;
        const bool dark = danger == kNoDanger && (ground == kSwim || hole);
        if (!room_for) {
        } else if (secret != kNoSecret) {
            letter(pix, w, h, sx0 + S * 0.5, sy1 - S * 0.5, S * 0.56, kLetterS, v.turn, kInk, 0.45f * la);
        } else if (trap && v.dangers) {
            letter(pix, w, h, sx0 + S * 0.5, sy1 - S * 0.5, S * 0.56, kLetterT, v.turn, dark ? kFlowCol : kInk, (dark ? 0.75f : 0.62f) * la);
        } else if (danger == kNoDanger && (slide[0].on || slide[1].on)) {
            // One arrow, or one in each half that goes its own way.
            const float a = 0.42f * la;
            const auto put = [&](int i, double fx, double fz, double size) {
                way(pix, w, h, sx0 + S * fx, sy1 - S * fz, S * size, slide[i].dx, slide[i].dz, kInk, a);
            };
            if (slide[0].on && slide[1].on && slide[0].dx == slide[1].dx && slide[0].dz == slide[1].dz) {
                put(0, 0.5, 0.5, 0.52);
            } else {
                const bool sum = form && form->floor_cut == kCutSum;
                if (slide[0].on) put(0, 0.31, sum ? 0.31 : 0.69, 0.36);
                if (slide[1].on) put(1, 0.69, sum ? 0.69 : 0.31, 0.36);
            }
        } else if (flow >= 0) {
            const double to = flow * (2.0 * kPi / 65536.0);
            way(pix, w, h, sx0 + S * 0.5, sy1 - S * 0.5, S * 0.56, std::sin(to), std::cos(to), dark ? kFlowCol : kInk, (dark ? 0.70f : 0.45f) * la);
        }
        // Edges: a wall (no opening through it) gets a bright line, a drop of two clicks or more a dark one on the
        // higher side.
        const uint32_t wall = premul(kWallCol.r, kWallCol.g, kWallCol.b, 0.95f * la);
        const uint32_t ledge = premul(0.08f, 0.07f, 0.05f, 0.55f * la);
        struct Side { int dx, dz; };
        const Side sides[4] = {{-1, 0}, {1, 0}, {0, 1}, {0, -1}};   // west, east, north (up), south (down)
        for (int s = 0; s < 4; ++s) {
            const int nxi = xi + sides[s].dx, nzi = zi + sides[s].dz;
            int kind = 0;   // 0 nothing, 1 wall, 2 ledge
            int t = tw;
            if (nxi < 0 || nxi >= R.nx || nzi < 0 || nzi >= R.nz) {
                kind = 1;
            } else {
                const int nb = nzi + nxi * R.nz;
                if (R.door[nb] >= 0) kind = 0;
                else if (R.floor[nb] == kWall) kind = 1;
                else if (const Deck* other = c.deck || !hole ? deck_at(L, c.room, nb, ref) : nullptr; c.deck || other) {
                    // (beside a bridge: how high it is, and a hole is a drop too)
                    const int mine = c.deck ? c.fy : R.floor[c.idx] * kClick;
                    const int its = other ? other->y_at(512, 512) : R.pit[nb] != kNoRoom ? mine + 2 * kClick : R.floor[nb] * kClick;
                    if (!under && its - mine >= 2 * kClick) {
                        kind = 2;
                        t = tl;
                    }
                } else if (!hole && !under && R.pit[nb] == kNoRoom && (R.floor[nb] - R.floor[c.idx]) * kClick >= 2 * kClick) {
                    kind = 2;
                    t = tl;
                }
            }
            if (!kind) continue;
            const uint32_t col = kind == 1 ? wall : ledge;
            if (s == 0) fill_rect(pix, w, h, X0, Y0, X0 + t, Y1, col);
            else if (s == 1) fill_rect(pix, w, h, X1 - t, Y0, X1, Y1, col);
            else if (s == 2) fill_rect(pix, w, h, X0, Y0, X1, Y0 + t, col);
            else fill_rect(pix, w, h, X0, Y1 - t, X1, Y1, col);
        }
        static const uint8_t kSides[4] = {kClimbWest, kClimbEast, kClimbNorth, kClimbSouth};
        for (int s = 0; s < 4; ++s)
            if (climb & kSides[s]) rungs(pix, w, h, X0, Y0, X1, Y1, s, la);
    }

    if (v.show.any()) paint_marks(L, mark_view(v), pix, w, h);

    if (v.lara && v.marker) {
        const double lx = (v.lara_x - v.cx) * v.ppu + w * 0.5, ly = h * 0.5 - (v.lara_z - v.cz) * v.ppu;
        const double size = std::min(26.0, std::max(11.0, S * 0.62));
        glow(pix, w, h, lx, ly, size * 1.25, 1.f, 0.62f, 0.18f, 0.35f);
        arrow(pix, w, h, lx, ly, v.lara_yaw * (2.0 * kPi / 65536.0), size, 1.f, 0.66f, 0.20f);
    }
}

void minimap_north(double rot, int size, double* dx, double* dy) {
    const double r = size * 0.5 - 3.0 - size * 0.075;
    *dx = r * std::sin(-rot);
    *dy = -r * std::cos(-rot);
}

void minimap(const uint32_t* src, int d, double rot, double yaw, int size, uint32_t* out, uint32_t rim) {
    const double c = size * 0.5, R = c - 3.0, inner = R - 2.5, sc = d * 0.5;
    const double cs = std::cos(rot), sn = std::sin(rot);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const double dx = x + 0.5 - c, dy = y + 0.5 - c;
            const double r = std::sqrt(dx * dx + dy * dy);
            uint32_t p = 0;
            const float cin = clampf(static_cast<float>(inner + 0.5 - r), 0.f, 1.f);
            if (cin > 0.f) {
                // Up on the minimap is the direction `rot`: back into the north-up picture (pixel centres at +0.5).
                const double bx = sc + dx * cs - dy * sn - 0.5, by = sc + dy * cs + dx * sn - 0.5;
                const int x0 = static_cast<int>(std::floor(bx)), y0 = static_cast<int>(std::floor(by));
                const double fx = bx - x0, fy = by - y0;
                double acc[4] = {0, 0, 0, 0};
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i) {
                        const int sx = clampi(x0 + i, 0, d - 1), sy = clampi(y0 + j, 0, d - 1);
                        const double wgt = (i ? fx : 1.0 - fx) * (j ? fy : 1.0 - fy);
                        const uint32_t s = src[static_cast<size_t>(sy) * d + sx];
                        for (int ch = 0; ch < 4; ++ch) acc[ch] += wgt * ((s >> (8 * ch)) & 0xFF);
                    }
                for (int ch = 0; ch < 4; ++ch)
                    p |= static_cast<uint32_t>(std::min(255.0, acc[ch] * cin + 0.5)) << (8 * ch);
            }
            // A soft dark edge outside the rim, then the rim.
            const float shadow = clampf(static_cast<float>(c - 0.5 - r), 0.f, 1.f) * clampf(static_cast<float>(r - R + 0.5), 0.f, 1.f);
            if (shadow > 0.f) over(p, premul(0.f, 0.f, 0.f, 0.45f * shadow));
            const float ring = clampf(static_cast<float>(R + 0.5 - r), 0.f, 1.f) * clampf(static_cast<float>(r - inner + 0.5), 0.f, 1.f);
            if (ring > 0.f) over(p, premul((rim >> 16) / 255.f, (rim >> 8 & 255) / 255.f, (rim & 255) / 255.f, 0.92f * ring));
            out[static_cast<size_t>(y) * size + x] = p;
        }
    double nx, ny;
    minimap_north(rot, size, &nx, &ny);
    glow(out, size, size, c + nx, c + ny, size * 0.085, 0.f, 0.f, 0.f, 0.85f);
    const double a = std::min(20.0, std::max(9.0, size * 0.075));
    glow(out, size, size, c, c, a * 1.3, 1.f, 0.62f, 0.18f, 0.35f);
    arrow(out, size, size, c, c, yaw - rot, a, 1.f, 0.66f, 0.20f);
}

}  // namespace trmap
