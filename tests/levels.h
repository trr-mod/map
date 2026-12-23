// A level file of an original game (.PHD, .TR2; Tomb Raider III's too are .TR2) laid out in memory the way the running game has it (src/games.h): only what
// the map reads.
#pragma once
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "../src/games.h"

template <class T> void put(uint8_t* p, size_t off, T v) { memcpy(p + off, &v, sizeof(T)); }

struct LevelFile {
    std::vector<uint8_t> rooms, items;
    std::vector<std::vector<uint8_t>> sectors;
    std::vector<uint16_t> floor_data;
    int room_count = 0, item_count = 0;
    int x = 0, y = 0, z = 0, room = -1;      // where Lara starts

    bool load(const char* path) {
        std::ifstream f(path, std::ios::binary);
        d_.assign(std::istreambuf_iterator<char>(f), {});
        at_ = 0;
        const uint32_t version = get<uint32_t>();
        const bool third = version == 0xFF180038 || version == 0xFF180034, second = version == 0x2D || third;   // (much of it is the same)
        if (version != 0x20 && !second) return false;
        if (second) {
            skip(768 + 1024);                 // palettes
            many(65536 + 131072);             // textures, in 8 and 16 bits
        } else {
            many(65536);
        }
        skip(4);
        room_count = get<uint16_t>();
        rooms.assign(static_cast<size_t>(room_count) * tomb::ROOM_SIZE, 0);
        sectors.resize(static_cast<size_t>(room_count));
        for (int i = 0; i < room_count; ++i) {
            uint8_t* r = rooms.data() + static_cast<size_t>(i) * tomb::ROOM_SIZE;
            put(r, tomb::ROOM_X, get<int32_t>());
            put(r, tomb::ROOM_Z, get<int32_t>());
            skip(8);
            many(2);                          // its mesh
            skip(size_t(32) * get<uint16_t>());   // portals
            const int nz = get<uint16_t>(), nx = get<uint16_t>();
            put(r, tomb::ROOM_NZ, static_cast<int16_t>(nz));
            put(r, tomb::ROOM_NX, static_cast<int16_t>(nx));
            auto& s = sectors[i];
            s.assign(static_cast<size_t>(nx) * nz * tomb::SECTOR_STRIDE, 0);
            for (int k = 0; k < nx * nz; ++k) {
                uint8_t* p = s.data() + static_cast<size_t>(k) * tomb::SECTOR_STRIDE;
                put(p, tomb::SECTOR_FD_INDEX, get<uint16_t>());
                skip(2);
                for (const uint32_t o : {tomb::SECTOR_PIT, tomb::SECTOR_FLOOR, tomb::SECTOR_SKY, tomb::SECTOR_CEILING}) put(p, o, get<uint8_t>());
            }
            put(r, tomb::ROOM_SECTORS, s.data());
            skip(third ? 4 : second ? 6 : 2);     // its light
            skip(size_t(second ? 24 : 18) * get<uint16_t>());   // lights
            skip(size_t(second ? 20 : 18) * get<uint16_t>());   // statics
            put(r, tomb::ROOM_FLIPPED, get<int16_t>());
            put(r, tomb::ROOM_FLAGS, get<uint16_t>());
            put(r, tomb::ROOM_ITEM_LIST, int16_t(-1));
            skip(third ? 3 : 0);                  // the kind of water, the echo
        }
        floor_data.resize(get<uint32_t>());
        if (at_ + floor_data.size() * 2 > d_.size()) return false;
        memcpy(floor_data.data(), d_.data() + at_, floor_data.size() * 2);
        skip(floor_data.size() * 2);
        // meshes, pointers, animations, changes, dispatches, commands, trees, frames, objects, statics, textures, sprites,
        // sequences, cameras, sound sources
        // (in TR3 the textures come after the animated ones)
        for (const size_t size : {2, 4, 32, 6, 8, 2, 4, 2, 18, 32, 20, 16, 8, 16, 16})
            if (!third || size != 20) many(size);
        const size_t boxes = get<uint32_t>();
        skip(boxes * (second ? 8 : 20));
        many(2);                              // overlaps
        skip(boxes * (second ? 20 : 12));     // zones
        many(2);                              // animated textures
        if (third) many(20);
        item_count = static_cast<int>(get<uint32_t>());
        if (item_count > 1024) return false;
        items.assign(static_cast<size_t>(item_count) * tomb::ITEM_STRIDE, 0);
        for (int i = 0; i < item_count; ++i) {
            uint8_t* it = items.data() + static_cast<size_t>(i) * tomb::ITEM_STRIDE;
            const auto object = get<int16_t>(), in = get<int16_t>();
            const auto px = get<int32_t>(), py = get<int32_t>(), pz = get<int32_t>();
            const auto angle = get<int16_t>();
            skip(second ? 6 : 4);
            if (in < 0 || in >= room_count) return false;
            put(it, tomb::ITEM_OBJECT, object);
            put(it, tomb::ITEM_ROOM, in);
            put(it, tomb::ITEM_POS_X, px);
            put(it, tomb::ITEM_POS_Y, py);
            put(it, tomb::ITEM_POS_Z, pz);
            put(it, tomb::ITEM_ROT_Y, angle);
            uint8_t* r = rooms.data() + static_cast<size_t>(in) * tomb::ROOM_SIZE;
            int16_t first;
            memcpy(&first, r + tomb::ROOM_ITEM_LIST, 2);
            put(it, tomb::ITEM_NEXT_ITEM, first);
            put(r, tomb::ROOM_ITEM_LIST, static_cast<int16_t>(i));
            if (object == 0) x = px, y = py, z = pz, room = in;
        }
        return room >= 0 && at_ <= d_.size();
    }

private:
    template <class T> T get() {
        T v = {};
        if (at_ + sizeof v <= d_.size()) memcpy(&v, d_.data() + at_, sizeof v);
        at_ += sizeof v;
        return v;
    }
    void skip(size_t n) { at_ += n; }
    void many(size_t each) { const size_t n = get<uint32_t>(); skip(n * each); }
    std::vector<uint8_t> d_;
    size_t at_ = 0;
};
