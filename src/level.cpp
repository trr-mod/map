// Follows Tomb Raider Remastered Remastered (src/map.cpp; linerec, MIT).
//
// Everything is worked out on a copy of the level that only the game's thread touches; what the drawing thread sees is a
// finished copy of that, swapped in. So neither ever waits for the other, whatever goes wrong in one of them.
#include "level.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "saves.h"

namespace level {

namespace {

constexpr int kFreshTicks = 30;          // a level seen first with less on its clock has just started from its beginning
constexpr int kSaveTicks = 300;
constexpr int kRefreshTicks = 60;
constexpr int kMarksTicks = 10;
constexpr int kLookTicks = 5;            // how often she looks round for whoever is there
constexpr int kStaysTicks = 30;          // who is out of sight is there for a second more: behind a pillar, round a corner
constexpr int kLookReach = 20 * trmap::kSector;

std::wstring g_folder;
std::atomic<bool> g_save_asked{false}, g_pins_set{false};

SRWLOCK g_lock = SRWLOCK_INIT;           // only around taking and swapping g_now
Now g_now;

// The game's thread:
trmap::Level g_level;                    // no rooms: this one could not be read
const uint8_t* g_rooms = nullptr;
int g_room_count = -1, g_number = -999, g_flip = -1, g_timer = -1;
bool g_tied = false;                     // the map goes with the saved games: the files of the levels are only read
int g_save = 0;                          // the number of the save she plays from, or made last
bool g_tidied = false;
int (*g_save_game)(int slot) = nullptr;  // the game's
Pose g_at;                               // where she was when she last looked round
int g_at_room = -1;
bool g_look = true, g_dirty = false;
int g_save_ticks = 0, g_refresh_ticks = 0, g_marks_ticks = 0, g_look_ticks = 0;
struct Watched { int item, ticks; };     // somebody she has seen, and for how long that is still so
std::vector<Watched> g_watched;
std::vector<trmap::Being> g_beings;      // as it was published
ULONGLONG g_since = 0;                   // in this level since: no pings in its first moments

template <class T> T rd(const uint8_t* p, size_t off) { return *reinterpret_cast<const T*>(p + off); }
template <class T> T game(uint32_t rva) { return rd<T>(trml::game_base(), rva); }

void publish(const Pose& pose, bool changed) {
    std::shared_ptr<const trmap::Level> next, old;
    if (changed && !g_level.rooms.empty()) next = std::make_shared<const trmap::Level>(g_level);
    AcquireSRWLockExclusive(&g_lock);
    g_now.pose = pose;
    if (changed) {
        old = std::move(g_now.level);    // (freed after the lock)
        g_now.level = std::move(next);
        ++g_now.version;
    }
    ReleaseSRWLockExclusive(&g_lock);
}

void publish(std::vector<trmap::Pin> pins) {
    auto next = std::make_shared<const std::vector<trmap::Pin>>(std::move(pins));
    AcquireSRWLockExclusive(&g_lock);
    g_now.pins.swap(next);               // (the old ones are freed after the lock)
    ++g_now.version;
    ReleaseSRWLockExclusive(&g_lock);
}

// ---- the file ----

std::wstring file_path(const trmap::Level& l) {
    wchar_t b[64];
    swprintf(b, 64, L"\\L%02d_%08X.map", l.number, l.hash);
    return g_folder + b;
}

// For the log. (The names of our files are plain letters; the folder can have any, and the log would lose the whole line.)
std::string file_name(const std::wstring& path) {
    const std::wstring name = path.substr(path.find_last_of(L'\\') + 1);
    return {name.begin(), name.end()};
}

void write(const std::wstring& path, const trmap::Level& l) {
    static bool told = false;
    const std::vector<uint8_t> data = trmap::save_seen(l, *now().pins);
    const std::wstring tmp = path + L".tmp";
    CreateDirectoryW(g_folder.c_str(), nullptr);
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD wrote = 0;
    bool ok = f != INVALID_HANDLE_VALUE;
    if (ok) {
        ok = WriteFile(f, data.data(), static_cast<DWORD>(data.size()), &wrote, nullptr) && wrote == data.size();
        ok = CloseHandle(f) && ok;
        ok = ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    if (ok) return;
    const DWORD error = GetLastError();
    if (f != INVALID_HANDLE_VALUE) DeleteFileW(tmp.c_str());
    if (!told) trml::log("%s cannot be written (%lu): what she has seen is not kept", file_name(path).c_str(), error);
    told = true;
}

void save() {
    g_dirty = false;
    g_save_ticks = 0;
    if (!g_tied && !g_level.rooms.empty()) write(file_path(g_level), g_level);
}

bool load(const std::wstring& path, trmap::Level& l, std::vector<trmap::Pin>* pins) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size = {};
    std::vector<uint8_t> data;
    if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (16 << 20)) {
        data.resize(static_cast<size_t>(size.QuadPart));
        DWORD got = 0;
        if (!ReadFile(f, data.data(), static_cast<DWORD>(data.size()), &got, nullptr) || got != data.size()) data.clear();
    }
    CloseHandle(f);
    const bool ok = !data.empty() && trmap::load_seen(l, data.data(), data.size(), pins);
    if (!ok) {
        trmap::clear_seen(l);            // (a file cut short: not half of it)
        trml::log("%s does not fit this level: it starts empty", file_name(path).c_str());
    }
    return ok;
}

// ---- the markers ----

// The state an object's items start in: that of its first animation. -1 unknown.
int16_t start_state(int object) {
    const auto* anims = game<const uint8_t*>(tomb::now->anims);
    if (!anims || object < 0 || object >= tomb::now->object_count) return -1;
    const uint8_t* o = trml::game_base() + tomb::now->objects + static_cast<size_t>(object) * tomb::OBJECT_STRIDE;
    const auto a = rd<int16_t>(o, tomb::OBJECT_ANIM_INDEX);
    return a < 0 ? int16_t(-1) : rd<int16_t>(anims + static_cast<size_t>(a) * tomb::ANIM_STRIDE, tomb::ANIM_STATE);
}

// How each of them stands now. True when something that is drawn has changed.
bool update_marks(trmap::Level& l) {
    const auto* items = game<const uint8_t*>(tomb::now->items);
    if (!items) return false;
    bool changed = false;
    for (trmap::Mark& m : l.marks) {
        if (trmap::loose(m)) continue;     // (read_items)
        const uint8_t* it = items + static_cast<size_t>(m.item) * tomb::ITEM_STRIDE;
        const auto object = rd<int16_t>(it, tomb::ITEM_OBJECT), state = rd<int16_t>(it, tomb::ITEM_STATE);
        const int status = rd<uint16_t>(it, tomb::ITEM_FLAGS) & tomb::ITEM_STATUS_MASK;
        const bool hidden = status == tomb::ITEM_STATUS_MASK || trmap::mark_kind(object, nullptr) != m.kind;
        bool done = m.done, have = m.have, used = m.used;
        switch (m.kind) {
            case trmap::kMarkKeyhole:
                done = status != 0 || used;      // (a used keyhole becomes active, never before)
                have = !done && carried(tomb::now->key1 + m.sub) > 0;
                if (object == tomb::now->gong && m.have && !have) used = done = true;
                break;
            case trmap::kMarkPuzzle:
                done = (object >= tomb::now->puzzle_done1 && object < tomb::now->puzzle_done1 + 4) || status != 0;
                have = !done && carried(tomb::now->puzzle1 + m.sub) > 0;
                break;
            case trmap::kMarkLever:
                if (m.start_state < 0) m.start_state = start_state(m.object);
                done = m.start_state >= 0 && state != m.start_state;
                used = used || done;
                break;
            default: done = state == tomb::DOOR_STATE_OPEN; break;
        }
        if (done == m.done && have == m.have && used == m.used && hidden == m.hidden) continue;
        g_dirty |= used != m.used;       // (kept in the file)
        m.done = done;
        m.have = have;
        m.used = used;
        m.hidden = hidden;
        changed = true;
    }
    return changed;
}

// Whom she has in sight, or the camera has.
void look_round(const uint8_t* lara) {
    const auto* rooms = game<const uint8_t*>(tomb::now->rooms);
    const auto* items = game<const uint8_t*>(tomb::now->items);
    if (!rooms || !items || g_level.rooms.empty()) return g_watched.clear();
    const int count = game<int16_t>(tomb::now->room_count), number = game<int32_t>(tomb::now->level_number);
    const bool angry = tomb::now->angry && game<int32_t>(tomb::now->angry), plus = tomb::now->plus && game<uint8_t>(tomb::now->plus);
    const auto sort = [&](const uint8_t* it) {
        const int object = rd<int16_t>(it, tomb::ITEM_OBJECT);
        if (it == lara || object < 0 || object >= tomb::now->object_count) return trmap::kNoBeing;
        return trmap::being_sort(it, trml::game_base() + tomb::now->objects + static_cast<size_t>(object) * tomb::OBJECT_STRIDE, number, angry, plus);
    };
    const auto at = [](const uint8_t* it) { return Point{rd<int32_t>(it, tomb::ITEM_POS_X), rd<int32_t>(it, tomb::ITEM_POS_Y), rd<int32_t>(it, tomb::ITEM_POS_Z), rd<int16_t>(it, tomb::ITEM_ROOM)}; };
    for (Watched& w : g_watched) --w.ticks;
    if (++g_look_ticks >= kLookTicks) {
        g_look_ticks = 0;
        Point eyes[2] = {at(lara), {game<int32_t>(tomb::now->camera_pos), game<int32_t>(tomb::now->camera_pos + 4), game<int32_t>(tomb::now->camera_pos + 8), game<int16_t>(tomb::now->camera_pos + 12)}};
        const Point her = eyes[0];
        eyes[0].y -= 700;
        const auto seen = [&](const Point& p) {
            for (const Point& eye : eyes)
                for (const int up : {384, 64})   // (its body, and what is near the floor or hangs under a ceiling)
                    if (eye.room >= 0 && eye.room < count && in_sight(eye, {p.x, p.y - up, p.z, p.room}) && !trmap::floor_between(g_level, eye.x, eye.y, eye.z, p.x, p.y - up, p.z)) return true;
            return false;
        };
        int left = 0x8000;                       // (more than there can be: a list that goes round has an end too)
        for (int r = 0; r < count; ++r)
            for (int i = rd<int16_t>(rooms + static_cast<size_t>(r) * tomb::ROOM_SIZE, tomb::ROOM_ITEM_LIST); i >= 0 && left-- > 0;) {
                const uint8_t* it = items + static_cast<size_t>(i) * tomb::ITEM_STRIDE;
                const Point p = at(it);
                if (sort(it) && std::hypot(double(p.x) - her.x, double(p.y) - her.y, double(p.z) - her.z) <= kLookReach && seen(p)) {
                    const auto w = std::find_if(g_watched.begin(), g_watched.end(), [&](const Watched& o) { return o.item == i; });
                    if (w == g_watched.end()) g_watched.push_back({i, kStaysTicks});
                    else w->ticks = kStaysTicks;
                }
                i = rd<int16_t>(it, tomb::ITEM_NEXT_ITEM);
            }
    }
    std::erase_if(g_watched, [&](const Watched& w) { return w.ticks <= 0 || !sort(items + static_cast<size_t>(w.item) * tomb::ITEM_STRIDE); });
}

// They are where they are now, for the views.
void show_beings() {
    std::vector<trmap::Being> beings;
    const auto* items = game<const uint8_t*>(tomb::now->items);
    const int number = game<int32_t>(tomb::now->level_number);
    const bool angry = tomb::now->angry && game<int32_t>(tomb::now->angry), plus = tomb::now->plus && game<uint8_t>(tomb::now->plus);
    for (const Watched& w : g_watched) {
        const uint8_t* it = items + static_cast<size_t>(w.item) * tomb::ITEM_STRIDE;
        const uint8_t* object = trml::game_base() + tomb::now->objects + static_cast<size_t>(rd<int16_t>(it, tomb::ITEM_OBJECT)) * tomb::OBJECT_STRIDE;
        beings.push_back({rd<int32_t>(it, tomb::ITEM_POS_X), rd<int32_t>(it, tomb::ITEM_POS_Y), rd<int32_t>(it, tomb::ITEM_POS_Z), static_cast<uint16_t>(rd<int16_t>(it, tomb::ITEM_ROT_Y)),
                          trmap::being_sort(it, object, number, angry, plus) == trmap::kAlly});
    }
    if (beings == g_beings) return;
    g_beings = beings;
    set_beings(std::move(beings));
}

// The secrets, what kills, the currents, what can be climbed.
void read_floors(trmap::Level& l, const uint8_t* rooms, int count, const uint16_t* floor_data, int flip) {
    trmap::Currents c;
    c.cameras = game<const uint8_t*>(tomb::now->cameras);
    if (tomb::now->boxes) {
        c.boxes = game<const uint8_t*>(tomb::now->boxes);
        c.overlaps = game<const uint16_t*>(tomb::now->overlaps);
        c.zones = game<const int16_t*>(tomb::now->fly_zones + (flip ? 8 : 0));
        c.box_count = std::min(game<int32_t>(tomb::now->box_count), tomb::NO_BOX);
        if (!c.boxes || !c.overlaps || !c.zones) c = {};
    }
    trmap::read_floors(rooms, count, floor_data, game<const uint8_t*>(tomb::now->items), c, &l);
}

// What lies about, the vehicles, the blocks, the traps. True when something that is drawn has changed.
bool read_items(trmap::Level& l) {
    return trmap::read_items(game<const uint8_t*>(tomb::now->rooms), game<int16_t>(tomb::now->room_count), game<const uint8_t*>(tomb::now->items), &l,
                             tomb::now->vehicle ? game<int16_t>(tomb::now->vehicle) : -1);
}

// ---- the saved games ----

int save_number() { return game<int32_t>(tomb::now->save_data + tomb::SAVE_NUMBER); }

// What the map was when the save was made that has just been loaded; without the saves, what the level's file has. Says where it is from;
// null: from nowhere (a save from before the mod, or from another PC, has no map).
const char* restore(trmap::Level& l, int timer, std::vector<trmap::Pin>* pins) {
    if (!g_tied) return load(file_path(l), l, pins) ? "from its file" : nullptr;
    const std::wstring path = saves::find(g_folder, {save_number(), timer});
    return !path.empty() && load(path, l, pins) ? "from its saved game" : nullptr;
}

// Puts aside the maps of the saves that are no more. The game has all its saves in memory; they are only looked at.
void tidy() {
    const auto* host = game<const uint8_t*>(tomb::now->host);
    const auto slot = host ? rd<const uint8_t* (*)(int)>(host, tomb::HOST_READ_SLOT) : nullptr;
    if (!slot) return;
    std::vector<saves::Id> there;
    for (int i = 0; i < tomb::SAVE_SLOTS; ++i) {
        const uint8_t* s = slot(i);
        if (s && rd<int32_t>(s, tomb::SAVE_USED))
            there.push_back({rd<int32_t>(s, tomb::SAVE_NUMBER), rd<int32_t>(s, tomb::now->level_timer - tomb::now->save_data)});
    }
    saves::tidy(g_folder, there, saves::today());
}

// The game has just saved: so does the map. (A save made as a level begins has nothing to keep: it starts empty.)
void saved(bool well) {
    const int timer = game<int32_t>(tomb::now->level_timer);
    g_save = save_number();
    if (!well) return;
    if (timer >= kFreshTicks && !g_level.rooms.empty() && game<int32_t>(tomb::now->level_number) == g_number &&
        game<const uint8_t*>(tomb::now->rooms) == g_rooms) {
        trmap::Level l = g_level;
        update_marks(l);                 // (they are up to a third of a second old)
        write(saves::path(g_folder, {g_save, timer}), l);
    }
    tidy();
}

// Runs instead of the game's function, and is that one: the map only comes after it, whatever happens to the map.
int save_game(int slot) {
    const int well = g_save_game(slot);
    try {
        saved(well != 0);
    } catch (...) {
    }
    return well;
}

}  // namespace

int (*carried)(int) = [](int object) {
    return reinterpret_cast<int (*)(int)>(trml::game_base() + tomb::now->inv_request)(object);
};

bool (*in_sight)(Point, Point) = [](Point from, Point to) {
    return reinterpret_cast<int (*)(Point*, Point*)>(trml::game_base() + tomb::now->sight)(&from, &to) != 0;
};

void set_beings(std::vector<trmap::Being> beings) {
    auto next = std::make_shared<const std::vector<trmap::Being>>(std::move(beings));
    AcquireSRWLockExclusive(&g_lock);
    g_now.beings.swap(next);
    ReleaseSRWLockExclusive(&g_lock);
}

void init(const std::wstring& folder) { g_folder = folder; }
void save_soon() { g_save_asked = true; }
void set_pins(std::vector<trmap::Pin> pins) {
    publish(std::move(pins));
    g_pins_set = true;
}

void follow_saves(trml::Mod& mod) {
    const uint8_t* b = tomb::SAVE_GAME_BYTES;
    g_tied = mod.hook(tomb::now->save_game, {b[0], b[1], b[2], b[3], b[4]}, save_game, &g_save_game);
    if (!g_tied) trml::log("the map does not go with the saved games: one file a level");
}

Now now() {
    AcquireSRWLockShared(&g_lock);
    Now n = g_now;
    ReleaseSRWLockShared(&g_lock);
    return n;
}

void tick(int radius) {
    const auto* lara = game<const uint8_t*>(tomb::now->lara_item);
    if (!lara || !trml::in_level()) return;       // (not in the demos on the title screen)
    const auto* rooms = game<const uint8_t*>(tomb::now->rooms);
    const auto* floor_data = game<const uint16_t*>(tomb::now->floor_data);
    const int count = game<int16_t>(tomb::now->room_count), number = game<int32_t>(tomb::now->level_number);
    const int timer = game<int32_t>(tomb::now->level_timer), flip = game<int32_t>(tomb::now->flip_status);
    bool changed = false;
    g_dirty |= g_pins_set.exchange(false);
    if (g_tied && !g_tidied) {
        g_tidied = true;
        tidy();
    }
    // A save of the same level loaded: another number than the last one, or (she died) the clock goes back.
    const bool reloaded = g_tied && timer >= kFreshTicks && (save_number() != g_save || timer < g_timer);
    // Started again from its beginning, in the same memory: everything is as at first, also what a flip map or a trapdoor had changed.
    const bool again = timer < g_timer && timer < kFreshTicks;

    if (rooms != g_rooms || count != g_room_count || number != g_number || reloaded || again) {
        if (g_dirty) save();
        g_rooms = rooms;
        g_room_count = count;
        g_number = number;
        trmap::Level l;
        std::vector<trmap::Pin> pins;
        l.number = number;
        if (trmap::read_rooms(rooms, count, floor_data, &l)) {
            read_floors(l, rooms, count, floor_data, flip);
            l.hash = trmap::level_hash(l);
            trmap::read_marks(rooms, count, floor_data, game<const uint8_t*>(tomb::now->items), &l);
            read_items(l);
            const bool fresh = timer < kFreshTicks;
            const char* const from = fresh ? nullptr : restore(l, timer, &pins);
            publish(std::move(pins));
            trml::log("level %d: %d rooms, %zu markers; %s, %d sectors seen", number, count, l.marks.size(),
                      fresh ? "from its beginning" : from ? from : "no file yet", trmap::count_seen(l));
            g_level = std::move(l);
            update_marks(g_level);       // (first: things are not found through a shut trapdoor)
            if (from) trmap::find_marks(g_level, 0);
            if (fresh) save();           // (what an earlier game has in the level's file must not come back)
        } else {
            trml::log("level %d: its %d rooms cannot be read: no map here", number, count);
            g_level = {};
            publish(std::move(pins));
        }
        g_since = GetTickCount64();
        g_look = changed = true;
        g_refresh_ticks = g_marks_ticks = 0;
        g_watched.clear();
    } else if (flip != g_flip || ++g_refresh_ticks >= kRefreshTicks) {
        // Doors open and shut (a shut one's sectors are walls), blocks get pushed, a flip map changes whole rooms.
        g_refresh_ticks = 0;
        const uint32_t before = trmap::geometry_sig(g_level);
        if (!g_level.rooms.empty() && trmap::read_rooms(rooms, count, floor_data, &g_level) &&
            (flip != g_flip || before != trmap::geometry_sig(g_level))) {
            if (flip != g_flip) read_floors(g_level, rooms, count, floor_data, flip);
            g_look = changed = true;
        }
    }
    const uint32_t secrets = tomb::now->secrets ? game<uint16_t>(tomb::now->secrets) : 0u;
    changed |= secrets != g_level.secrets_found;
    g_level.secrets_found = secrets;
    g_timer = timer;
    g_flip = flip;
    if (g_tied) g_save = save_number();

    Pose p;
    p.x = rd<int32_t>(lara, tomb::ITEM_POS_X);
    p.y = rd<int32_t>(lara, tomb::ITEM_POS_Y);
    p.z = rd<int32_t>(lara, tomb::ITEM_POS_Z);
    p.yaw = static_cast<uint16_t>(rd<int16_t>(lara, tomb::ITEM_ROT_Y));
    const double dx = double(game<int32_t>(tomb::now->camera_target)) - game<int32_t>(tomb::now->camera_pos);
    const double dz = double(game<int32_t>(tomb::now->camera_target + 8)) - game<int32_t>(tomb::now->camera_pos + 8);
    p.camera = dx != 0 || dz != 0 ? std::atan2(dx, dz) : p.yaw * (6.283185307179586 / 65536);

    const int room = rd<int16_t>(lara, tomb::ITEM_ROOM);
    if (g_look || room != g_at_room || std::abs(p.x - g_at.x) + std::abs(p.y - g_at.y) + std::abs(p.z - g_at.z) >= 128) {
        g_look = false;
        g_at = p;
        g_at_room = room;
        if (!g_level.rooms.empty() && trmap::reveal(g_level, p.x, p.y, p.z, room, radius)) {
            const ULONGLONG ms = GetTickCount64();
            trmap::find_marks(g_level, ms - g_since > 2000 ? static_cast<uint32_t>(ms) | 1u : 0u);
            g_dirty = changed = true;
        }
    }
    if (++g_marks_ticks >= kMarksTicks) {
        g_marks_ticks = 0;
        if (update_marks(g_level)) {
            changed = true;
            g_refresh_ticks = kRefreshTicks;     // (a door that has just shut is a wall from the next tick on)
        }
        if (!g_level.rooms.empty()) {
            if (read_items(g_level)) {
                changed = true;
                g_refresh_ticks = kRefreshTicks;     // (a block has been pushed: the floor is higher where it is now)
            }
            // An enemy has dropped something, his snowmobile is hers now, a trapdoor has opened.
            if (trmap::find_marks(g_level, static_cast<uint32_t>(GetTickCount64()) | 1u)) g_dirty = changed = true;
        }
    }
    look_round(lara);
    show_beings();
    publish(p, changed);
    const bool asked = g_save_asked.exchange(false);
    if (g_dirty && (asked || ++g_save_ticks >= kSaveTicks)) save();
}

}  // namespace level
