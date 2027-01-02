// The map and the minimap. Nothing is on them until she has been there: as she goes, the floor around her is filled in, as
// far as she can see. The level is read by level.cpp, drawn by map_core.cpp; here are the menu page and the two views.
// Follows Tomb Raider Remastered Remastered (src/map.cpp; linerec, MIT).
#include <windows.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <vector>

#include "../sdk/trml.hpp"
#include "level.h"
#include "names.h"
#include "text.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

TRML_MOD("map", "Map", "1.2.0", "linerec, TRR Mod", TRML_GAME_TR1 | TRML_GAME_TR2 | TRML_GAME_TR3, TRML_BUILD_STEAM | TRML_BUILD_GOG | TRML_BUILD_GOLD)

using trml::tr;

namespace {

constexpr double kTurn = 6.283185307179586 / 65536;

trml::Value map_key, reveal, marks_on, items_on, blocks_on, climbs_on, secrets_on, vehicles_on, dangers_on, letters_on, beings_on, pins_on, mini_on, corner, mini_size, mini_blocks, turns;
std::wstring game_text;                  // the game's folder of texts

trmap::Show show_now() {
    return {static_cast<bool>(marks_on), static_cast<bool>(items_on), static_cast<bool>(secrets_on), static_cast<bool>(vehicles_on), static_cast<bool>(dangers_on),
            static_cast<bool>(letters_on), static_cast<bool>(blocks_on), static_cast<bool>(climbs_on)};
}
double as_number(const trmap::Show& s) {
    return s.marks + s.items * 2 + s.secrets * 4 + s.vehicles * 8 + s.dangers * 16 + s.letters * 32 + s.blocks * 64 + s.climbs * 128;
}

// Has what is drawn from these numbers changed?
struct Signature {
    uint64_t now = 0, last = 0;
    void begin() { now = 1469598103934665603ull; }
    void add(double v) { now = (now ^ static_cast<uint64_t>(std::llround(v))) * 1099511628211ull; }
    bool changed() const { return now != last; }
    void drawn() { last = now; }
};

// How its texts look: as the menu's do. So with the game's old graphics they are in its own letters, on its own boxes; the loader has those.
struct Look {
    const TrmlFrame& f;
    const bool old = trml::classic();
    const TrmlTheme& c = old ? trml::classic_theme() : trml::theme();
    const uint32_t title = old ? c.title : c.hi, sign = old ? c.base : c.ink, rim = old ? 0x909090 : c.hi;   // (the last two 0xRRGGBB in both)

    static int digit(int px) { return std::max(8, (px * 7 + 5) / 10); }
    int width(const std::string& s, int px) const { return old ? trml::written_width(s.c_str(), digit(px)) : text_width(s.c_str(), FACE_TEXT, px); }
    // y: its middle. bare: with nothing but the map behind it, not on a box.
    void write(const std::string& s, Face face, int px, int x, int y, Align align, uint32_t colour, bool bare = false) const {
        if (!old) return draw_text({f.pixels, f.w, f.h}, s.c_str(), face, px, x, y, align, colour);
        trml::write(f, s.c_str(), x, y, {.digit = digit(px), .colour = colour, .align = align == ALIGN_LEFT ? TRML_LEFT : align == ALIGN_CENTRE ? TRML_CENTRE : TRML_RIGHT,
                                          .edge = bare ? std::max(1, px / 10) : 0});
    }
    // Under them, only as the old games had it: a box from left, top to right, bottom.
    void box(int left, int top, int right, int bottom) const {
        left = std::max(0, left), top = std::max(0, top), right = std::min(f.w, right), bottom = std::min(f.h, bottom);
        if (old && right > left && bottom > top) trml::box(f, {left, top, right - left, bottom - top}, TRML_PANEL, 215);
    }
};

// ---------------------------------------------------------------- the map

double cx = 0, cz = 0;                   // the world position in its middle
double zoom = 0;                         // pixels a world unit; 0 = not chosen yet
int storey = 0;                          // the one it shows: 0 hers, 1 the next one up...
bool pad_used = false;                   // the help line names the pad's buttons

bool map_ready() { return trml::in_level() && level::now().level; }

void centre(const level::Pose& p) {
    cx = p.x;
    cz = p.z;
    storey = 0;
}

void map_shown(bool open) {
    if (open) centre(level::now().pose);
    else level::save_soon();
}

// The key to the markers, bottom left: a line for each sort she has found, with how many there are (not of the dangers, slopes and waters).
void paint_legend(const Picture& p, const Look& style, const trmap::Level& level, int margin, const trmap::Show& show, const std::vector<trmap::Being>& beings) {
    using namespace trmap;
    struct Line { const char* name; uint8_t kind, lock; bool have, done; };   // (lock: of an item, its sort)
    static const Line k[] = {
        {"Keyhole: you have the key", kMarkKeyhole, 0, true, false},
        {"Slot: you have the piece", kMarkPuzzle, 0, true, false},
        {"Lever: not pulled yet", kMarkLever, 0, false, false},
        {"Keyhole: key not found yet", kMarkKeyhole, 0, false, false},
        {"Slot: piece not found yet", kMarkPuzzle, 0, false, false},
        {"Locked door: needs a key", kMarkDoor, kLockKey, false, false},
        {"Locked door: needs a piece", kMarkDoor, kLockPuzzle, false, false},
        {"Locked door: a lever opens it", kMarkDoor, kLockLever, false, false},
        {"Locked door: opens some other way", kMarkDoor, kLockOther, false, false},
        {"Door: shut", kMarkDoor, kLockWalk, false, false},
        {"Door: open", kMarkDoor, kLockWalk, false, true},
        {"Trapdoor: shut", kMarkHatch, 0, false, false},
        {"Trapdoor: open", kMarkHatch, 0, false, true},
        {"Keyhole: used", kMarkKeyhole, 0, false, true},
        {"Slot: used", kMarkPuzzle, 0, false, true},
        {"Lever: pulled", kMarkLever, 0, false, true},
        {"Enemies", kMarkEnemy, 0, false, false},
        {"Allies", kMarkAlly, 0, false, false},
        {"Pushable blocks", kMarkBlock, 0, false, false},
        {"Vehicle", kMarkVehicle, 0, false, false},
        {"Key to pick up", kMarkItem, kItemKey, false, false},
        {"Piece to pick up", kMarkItem, kItemPiece, false, false},
        {"Secret", kMarkItem, kItemSecret, false, false},
        {"Secret", kMarkFloor, 0, false, false},
        {"Weapon", kMarkItem, kItemWeapon, false, false},
        {"Medipack", kMarkItem, kItemMedipack, false, false},
        {"Ammo", kMarkItem, kItemAmmo, false, false},
        {"Flares", kMarkItem, kItemFlares, false, false},
        {"Deadly floor", kMarkFloor, kDeadly, false, false},
        {"Spikes", kMarkFloor, kSpikes, false, false},
        {"Trap", kMarkFloor, kKeyTrap, false, false},
        {"Walls to climb", kMarkFloor, kKeyClimb, false, false},
        {"Ceiling with bars", kMarkFloor, kKeyBars, false, false},
        {"Slope: she slides", kMarkFloor, kKeySlide, false, false},
        {"Water: she wades", kMarkFloor, kKeyWade, false, false},
        {"Water: she swims", kMarkFloor, kKeySwim, false, false},
        {"Current: it pushes her", kMarkFloor, kKeyFlow, false, false},
    };
    int count[std::size(k)] = {};
    const uint32_t seen = show.secrets ? secrets_seen(level) & ~level.secrets_found : 0;
    uint32_t dangers = (show.dangers ? dangers_seen(level) : 0) | floors_seen(level);
    if (!show.letters) dangers &= ~(1u << kKeyFlow | 1u << kKeyTrap);
    if (!show.dangers) dangers &= ~(1u << kKeyTrap);
    if (!show.climbs) dangers &= ~(1u << kKeyClimb | 1u << kKeyBars);
    for (size_t i = 0; i < std::size(k); ++i)
        if (k[i].kind == kMarkFloor)
            count[i] = k[i].lock ? static_cast<int>(dangers >> k[i].lock & 1) : std::popcount(seen);
        else if (k[i].kind == kMarkEnemy || k[i].kind == kMarkAlly)
            count[i] = static_cast<int>(std::count_if(beings.begin(), beings.end(), [&](const Being& b) { return b.ally == (k[i].kind == kMarkAlly); }));
    for (const Mark& m : level.marks) {
        if (!mark_shown(m) || !show.of(m)) continue;
        const uint8_t kind = m.kind;
        const bool done = kind == kMarkLever ? m.used : m.done;
        const uint8_t lock = kind == kMarkItem ? m.sub : kind != kMarkDoor ? uint8_t(0) : done ? uint8_t(kLockWalk) : m.lock;
        for (size_t i = 0; i < std::size(k); ++i)
            if (k[i].kind == kind && k[i].done == done && k[i].lock == lock && (done || k[i].have == m.have)) {
                ++count[i];
                break;
            }
    }
    int step = std::max(20, p.h * 30 / 1000);
    const int px = std::max(11, p.h * 19 / 1000);
    // On a darker ground: it often lies over light floors.
    const auto text = [&](size_t i) { return std::string(tr(k[i].name)) + (k[i].kind == kMarkFloor && k[i].lock ? "" : "  " + std::to_string(count[i])); };
    int lines = 0, wide = 0;
    for (size_t i = 0; i < std::size(k); ++i)
        if (count[i]) ++lines, wide = std::max(wide, style.width(text(i), px));
    if (!lines) return;
    int y = p.h - margin - step * 2;
    // (a long one is closer together, so that it ends below the title)
    if (const int room = y - margin - p.h * 95 / 1000; lines > 1 && step * (lines - 1) > room) step = std::max(px, room / (lines - 1));
    const double s = step * 0.30;
    const int pad = step / 3, right = std::min(p.w, static_cast<int>(margin + s * 4.2) + wide + pad), top = y - step * (lines - 1) - step / 2 - pad;
    const uint32_t ground = style.c.bottom;
    const int bottom = std::min(p.h, y + step / 2 + pad);
    style.box(margin - pad, top, right, bottom);
    for (int j = std::max(0, top); j < bottom && !style.old; ++j)
        for (int x = std::max(0, margin - pad); x < right; ++x) {
            uint32_t &d = p.pix[static_cast<size_t>(j) * p.w + x], out = 0;
            for (int c = 0; c < 32; c += 8) out |= (((d >> c & 0xFF) + 3 * (c == 24 ? 0xFF : ground >> c & 0xFF)) / 4) << c;
            d = out;
        }
    for (int i = static_cast<int>(std::size(k)) - 1; i >= 0; --i) {
        if (!count[i]) continue;
        Mark look;
        look.kind = k[i].kind;
        look.found = true;
        look.have = k[i].kind == kMarkFloor ? show.letters : k[i].have;
        look.done = look.used = k[i].done;
        look.lock = k[i].lock;
        if (look.kind == kMarkItem) look.sub = k[i].lock;
        mark_icon(p.pix, p.w, p.h, margin + s * 1.6, y, s, look);
        style.write(text(i), FACE_TEXT, px, static_cast<int>(margin + s * 4.2), y, ALIGN_LEFT, mark_urgent(look) ? style.c.hi : style.c.ink);
        y -= step;
    }
}

bool map_draw(const TrmlFrame& f) {
    level::Now now = level::now();
    if (!now.level) return false;
    const TrmlInput& in = *f.input;
    const auto held = [&](std::initializer_list<int> keys) {
        return std::any_of(keys.begin(), keys.end(), [&](int vk) { return in.keys[vk] & 1; });
    };
    // Where it looks: three quarters of its height a second; the zoom doubles in a third of one.
    const double least = f.h / (160.0 * trmap::kSector), most = f.h / (6.0 * trmap::kSector);
    if (zoom <= 0) zoom = f.h / (32.0 * trmap::kSector);
    const double in_out = held({VK_ADD, VK_OEM_PLUS, 'E'}) - held({VK_SUBTRACT, VK_OEM_MINUS, 'Q'}) +
                          in.trigger_r - in.trigger_l;
    const bool by_storey = held({VK_SHIFT});              // (the wheel)
    zoom = std::clamp(zoom * std::pow(1.25, by_storey ? 0 : in.wheel) * std::exp2(in_out * in.dt * 3), least, most);
    const double step = 0.75 * f.h / zoom * in.dt;
    cx += (held({'D', VK_RIGHT}) - held({'A', VK_LEFT}) + in.stick_x) * step;
    cz += (held({'W', VK_UP}) - held({'S', VK_DOWN}) + in.stick_y) * step;
    if (in.left_held) {
        cx -= in.mouse_dx / zoom;
        cz += in.mouse_dy / zoom;
    }
    if (in.right_pressed || (in.keys[VK_SPACE] & 2) || (in.keys['C'] & 2) || (in.pad_pressed & 0x1000)) centre(now.pose);
    if (in.pad_held || in.stick_x != 0 || in.stick_y != 0 || in_out != std::round(in_out)) pad_used = true;
    else if (in.mouse_dx || in.mouse_dy || in.wheel || held({'W', 'A', 'S', 'D', VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_PRIOR, VK_NEXT, 'P', VK_RETURN, VK_DELETE, VK_BACK})) pad_used = false;

    int hers = 0;
    std::vector<int> heights;
    storey += ((in.keys[VK_PRIOR] & 2) || (in.pad_pressed & 0x200)) - ((in.keys[VK_NEXT] & 2) || (in.pad_pressed & 0x100)) + (by_storey ? in.wheel : 0);

    const trmap::Show show = show_now();
    trmap::View v;
    v.cx = cx;
    v.cz = cz;
    v.ppu = zoom;
    v.w = f.w;
    v.h = f.h;
    v.lara = true;
    v.lara_x = now.pose.x;
    v.lara_y = now.pose.y;
    v.lara_z = now.pose.z;
    v.lara_yaw = now.pose.yaw;
    v.show = show;                           // (no pings: the game stands still)
    const auto look = [&] {
        heights = trmap::storeys(*now.level, now.pose.y, &hers);
        storey = std::clamp(storey, -hers, static_cast<int>(heights.size()) - 1 - hers);
        v.storey = storey != 0;
        v.from_y = heights[hers + storey];
    };
    // The pin in the middle, and the height of the floor there.
    const auto middle = [&](int* y) {
        *y = trmap::height_at(*now.level, static_cast<int>(std::floor(cx)), static_cast<int>(std::floor(cz)), v.from_y);
        return trmap::pin_at(*now.pins, trmap::mark_view(v), *y);
    };
    const bool put = (in.keys['P'] & 2) || (in.keys[VK_RETURN] & 2) || (in.pad_pressed & 0x4000);
    const bool take = (in.keys[VK_DELETE] & 2) || (in.keys[VK_BACK] & 2) || (in.pad_pressed & 0x8000);
    if (pins_on && (put || take)) {
        look();
        int y;
        const int i = middle(&y);
        std::vector<trmap::Pin> pins = *now.pins;
        if (i >= 0 && take) pins.erase(pins.begin() + i);
        else if (i >= 0) pins[i].kind = static_cast<uint8_t>((pins[i].kind + 1) % trmap::kPinKinds);
        else if (put && pins.size() < trmap::kMostPins) pins.push_back({static_cast<int>(std::floor(cx)), y, static_cast<int>(std::floor(cz)), trmap::kPinAgain});
        if (pins != *now.pins) {
            level::set_pins(std::move(pins));
            now = level::now();
            if (!now.level) return false;
        }
    }

    const char* const language = trml::language();
    const Look style = {f};
    static Signature sig;
    sig.begin();
    for (const double v : {double(static_cast<bool>(pins_on)), double(static_cast<bool>(beings_on)), double(style.old), double(language[0] * 256 + language[1]), cx * 4, cz * 4, zoom * 1e7, double(now.version), double(now.pose.x), double(now.pose.z),
                           double(now.pose.yaw), as_number(show), double(pad_used), double(storey)})
        sig.add(v);
    if (!f.fresh && !sig.changed()) return false;
    sig.drawn();

    text_language(language);
    const Picture p = {f.pixels, f.w, f.h};
    look();
    v.secrets = show.secrets;
    v.dangers = show.dangers;
    v.letters = show.letters;
    v.climbs = show.climbs;
    v.bg = style.c.bottom;
    trmap::paint(*now.level, v, f.pixels);
    int chosen = -1;
    static const std::vector<trmap::Being> nobody;
    const std::vector<trmap::Being>& beings = beings_on ? *now.beings : nobody;     // (as they were when the game stopped)
    trmap::paint_beings(beings, trmap::mark_view(v), f.pixels, f.w, f.h);
    if (pins_on) {
        int y;
        chosen = middle(&y);
        trmap::paint_pins(*now.pins, trmap::mark_view(v), f.pixels, f.w, f.h, chosen);
        // (her arrow marks the middle well enough)
        if (storey || cx != now.pose.x || cz != now.pose.z) trmap::cross(f.pixels, f.w, f.h, f.w * 0.5, f.h * 0.5, std::max(9.0, f.h * 0.016));
    }

    const int margin = std::max(18, f.h * 30 / 1000), small = std::max(11, f.h * 19 / 1000);
    char other[64];
    snprintf(other, sizeof other, tr("Level %d"), now.level->number);
    std::string name = level_name(game_text, language, now.level->number), which;
    if (name.empty()) name = other;
    if (heights.size() > 1) {
        snprintf(other, sizeof other, storey ? tr("Storey: %+d") : tr("Storey: Lara's"), storey);
        which = std::string(other) + "   \xC2\xB7   " + (pad_used ? "LB / RB" : "PgUp / PgDn");
    }
    const int large = std::max(18, f.h * 40 / 1000), pad = small * 2 / 3;
    if (style.old) style.box(margin - pad, margin - f.h * 9 / 1000, margin + pad + std::max(style.width(name, large), which.empty() ? 0 : style.width(which, small)), margin + f.h * (which.empty() ? 44 : 70) / 1000);
    style.write(name, FACE_TITLE, large, margin, margin + f.h * 17 / 1000, ALIGN_LEFT, style.title);
    if (!which.empty()) style.write(which, FACE_TEXT, small, margin, margin + f.h * 54 / 1000, ALIGN_LEFT, storey ? style.c.hi : style.c.muted);
    const double cs = std::max(14.0, f.h * 0.022), nx = f.w - margin - cs, ny = margin + cs * 1.9;
    const uint32_t north = style.sign;
    trmap::arrow(p.pix, p.w, p.h, nx, ny, 0, cs, (north >> 16) / 255.f, (north >> 8 & 255) / 255.f, (north & 255) / 255.f);
    style.write("N", FACE_TEXT, small, static_cast<int>(nx), static_cast<int>(ny - cs * 1.25), ALIGN_CENTRE, north, true);
    std::string help;
    const auto say = [&](const std::string& what) { help += (help.empty() ? "" : "   \xC2\xB7   ") + what; };
    if (chosen >= 0) {
        for (const char* what : pad_used ? std::initializer_list<const char*>{tr("X: next symbol"), tr("Y: remove the pin")} : std::initializer_list<const char*>{tr("P: next symbol"), tr("Del: remove the pin")}) say(what);
    } else if (pad_used) {
        for (const char* what : {tr("left stick: move"), tr("LT / RT: zoom"), "A: Lara"}) say(what);
        if (pins_on) say(tr("X: pin"));
    } else {
        for (const char* what : {tr("drag / W A S D: move"), tr("wheel / + -: zoom"), tr("right click / Space: Lara")}) say(what);
        if (pins_on) say(tr("P: pin"));
    }
    say(pad_used ? tr("B: close") : (map_key ? map_key.shown() + " / " : "") + tr("Esc: close"));
    if (style.old) {
        const int half = style.width(help, small) / 2 + pad, high = f.h * 16 / 1000;
        style.box(f.w / 2 - half, f.h - margin - high, f.w / 2 + half, f.h - margin + high);
    }
    style.write(help, FACE_TEXT, small, f.w / 2, f.h - margin, ALIGN_CENTRE, style.c.muted);
    paint_legend(p, style, *now.level, margin, show, beings);
    return true;
}

// ---------------------------------------------------------------- the minimap

bool mini_place(int w, int h, TrmlRect& r) {
    if (!mini_on || !level::now().level) return false;
    const int size = std::clamp(static_cast<int>(h * mini_size.get() / 100), 96, 600) & ~1, m = std::max(12, h * 25 / 1000);
    const int c = corner.index();        // 0 top left, 1 top right, 2 bottom left, 3 bottom right
    r = {(c & 1) ? w - size - m : m, (c & 2) ? h - size - m : m, size, size};
    return true;
}

bool mini_draw(const TrmlFrame& f) {
    static uint64_t drawn = 0;
    if (!f.fresh && f.now_ms - drawn < 30) return false;     // (the game moves 30 times a second)
    const level::Now now = level::now();
    if (!now.level) return false;
    const int size = f.w;
    const level::Pose& at = now.pose;
    const uint32_t ms = static_cast<uint32_t>(f.now_ms);
    const double up = turns ? at.camera : 0, blocks = mini_blocks.get();
    const trmap::Show show = show_now();
    const bool ping = trmap::marks_pinging(*now.level, ms, show);
    const Look style = {f};
    static Signature sig;
    sig.begin();
    const bool pins = pins_on && !now.pins->empty(), beings = beings_on && !now.beings->empty();
    if (beings)
        for (const trmap::Being& b : *now.beings)
            for (const double v : {double(b.x / 16), double(b.y / 64), double(b.z / 16), double(b.yaw / 512 * 2 + b.ally)}) sig.add(v);
    for (const double v : {double(pins), double(style.old), double(at.x / 8), double(at.y / 64), double(at.z / 8), double(at.yaw / 64), up * 360, blocks,
                           double(now.version), as_number(show), ping ? double(ms) : 0.0})
        sig.add(v);
    if (!f.fresh && !sig.changed()) return false;
    sig.drawn();
    drawn = f.now_ms;

    static std::vector<uint32_t> north_up;
    const int d = size + 4;
    north_up.resize(static_cast<size_t>(d) * d);
    trmap::View v;
    v.cx = v.lara_x = at.x;
    v.cz = v.lara_z = at.z;
    v.lara_y = at.y;
    v.ppu = size / (blocks * trmap::kSector);
    v.w = v.h = d;
    v.lara = true;
    v.marker = false;
    v.secrets = show.secrets;
    v.dangers = show.dangers;
    v.letters = show.letters;
    v.climbs = show.climbs;
    v.turn = up;
    v.bg = style.c.bottom;
    v.bg_alpha = 0.62f;
    trmap::paint(*now.level, v, north_up.data());
    trmap::minimap(north_up.data(), d, up, at.yaw * kTurn, size, f.pixels, style.rim);
    if (show.any() || pins || beings) {
        trmap::MarkView mv;
        mv.show = show;
        mv.cx = at.x;
        mv.cz = at.z;
        mv.ox = mv.oy = size * 0.5;
        mv.ppu = v.ppu;
        mv.rot = up;
        mv.clip = size * 0.5 - 5.5;
        mv.lara_y = at.y;
        mv.icon = std::clamp(size * 0.032, 5.5, 11.0);
        mv.now_ms = ms;
        trmap::paint_marks(*now.level, mv, f.pixels, size, size);
        if (beings) trmap::paint_beings(*now.beings, mv, f.pixels, size, size);
        if (pins) trmap::paint_pins(*now.pins, mv, f.pixels, size, size);
        // Her arrow stays on top of a marker she stands on.
        trmap::arrow(f.pixels, size, size, size * 0.5, size * 0.5, at.yaw * kTurn - up, std::clamp(size * 0.075, 9.0, 20.0), 1.f, 0.66f, 0.20f);
    }
    double nx, ny;
    trmap::minimap_north(up, size, &nx, &ny);
    style.write("N", FACE_TEXT, std::max(10, size * 8 / 100), static_cast<int>(size * 0.5 + nx), static_cast<int>(size * 0.5 + ny), ALIGN_CENTRE, style.sign, true);
    return true;
}

std::wstring dll_folder() {              // mods
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), path, MAX_PATH);
    const std::wstring p = path;
    return p.substr(0, p.rfind(L'\\'));
}

}  // namespace

bool mod_init(trml::Mod& mod) {
    tomb::now = &tomb::game(trml::game(), trml::build());
    mod.page("Map", "The places Lara has seen");
    const std::wstring mods = dll_folder();
    level::init(mods + L"\\map");
    level::follow_saves(mod);
    game_text = mods.substr(0, mods.rfind(L'\\')) + L"\\TEXT";

    mod.heading("Map");
    map_key = mod.key("map_key", "Map key", 'M',
                      {.desc = "Opens and closes the map. The game stands still while it is open."});
    mod.button("open", "Open the map", "Open",
               {.desc = "In a level. Handy with the controller.",
                .pressed = [] { if (map_ready()) trml::show("map"); }});
    reveal = mod.slider("reveal", "View range (blocks)", {1, 20, 1, 0, ""}, 6,
                        {.desc = "How much floor around her goes on the map. Walls, high floors and low ceilings stop her view."});
    marks_on = mod.toggle("marks", "Markers", true,
                          {.desc = "Keyholes, puzzle slots, levers and doors, once she has seen them. What is ready to use glows."});

    items_on = mod.toggle("items", "Items", true,
                          {.desc = "Keys, medipacks, weapons and the like that she has seen and not picked up yet."});
    blocks_on = mod.toggle("pushable", "Pushable blocks", true,
                           {.desc = "The blocks she can push and pull, where they are now, once she has seen them."});
    if (tomb::now->bit != TRML_GAME_TR1)
        climbs_on = mod.toggle("climbs", "Walls to climb", true,
                               {.desc = tomb::now->bit == TRML_GAME_TR3 ? "Rungs along the walls she can climb, and the bars on the ceilings she can swing from."
                                                                        : "Rungs along the walls she can climb."});
    dangers_on = mod.toggle("dangers", "Dangers", true,
                            {.desc = "Floors that kill her, in red, and spikes, in purple, once she has seen them."});
    secrets_on = mod.toggle("secrets", "Secrets", false,        // (seen from afar, it would give them away)
                            {.desc = "What gives a secret, once she has seen it: a star, or a floor of another colour with an S."});
    if (tomb::now->vehicle)
        vehicles_on = mod.toggle("vehicles", "Vehicles", true,
                                 {.desc = "Snowmobiles, boats and the like that she has seen, where she left them."});

    letters_on = mod.toggle("letters", "Letters and arrows", true,
                            {.desc = "Written on the floors: S a secret, T a trap, an arrow where a slope or a current takes her."});

    if (tomb::now->friends[0].count)
        beings_on = mod.toggle("beings", "Enemies and allies", true,
                               {.desc = "Those she or the camera has in sight, not behind walls and shut doors: in red the enemies, in green those who are on her side."});
    else
        beings_on = mod.toggle("beings", "Enemies", true, {.desc = "Those she or the camera has in sight, not behind walls and shut doors, in red."});
    pins_on = mod.toggle("pins", "Your pins", true,
                         {.desc = "Your own marks. With the map open, P places one at the centre (X on the controller); pressed again on a pin, it changes its symbol."});

    mod.heading("Minimap");
    mini_on = mod.toggle("minimap", "Minimap", true);
    mod.key("minimap_key", "Key to show or hide it", 0,
            {.pressed = [] { mini_on.set(mini_on ? 0 : 1); }});
    corner = mod.choice("corner", "Corner",
                        {"Top left", "Top right",
                         "Bottom left", "Bottom right"}, 2);
    mini_size = mod.slider("size", "Size", {10, 40, 1, 0, "%"}, 22,
                           {.desc = "As a percentage of the height of the game's window."});
    mini_blocks = mod.slider("blocks", "Area shown (blocks)", {6, 40, 2, 0, ""}, 14,
                             {.desc = "How many blocks it shows across: the fewer, the larger they look."});
    turns = mod.toggle("turns", "Turns with the camera", true,
                       {.desc = "Off: north is always up."});

    mod.screen("map", {.key = "map_key", .ready = map_ready, .draw = map_draw, .shown = map_shown});
    mod.hud("minimap", {.place = mini_place, .draw = mini_draw});
    mod.on_tick([](int phase) {
        if (phase == TRML_TICK_PRE) level::tick(reveal.index() * trmap::kSector);
    });
    return true;
}
