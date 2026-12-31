// The finished mod in the finished loader, beside a copy of a game's own DLL that is not started (its exports are replaced in
// memory; then its function that saves is called, with an exe of our own that refuses): loaded_test <the game: 1, 2, 3> <the loader's dist folder> <the mod's DLL> <the game's DLL>, in an empty folder.
#include <windows.h>

#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "../src/games.h"
#include "build.h"
#include "check.h"

static void* replace(void* fn, void* with) {
    uint8_t jump[12] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};
    memcpy(jump + 2, &with, 8);
    DWORD old;
    VirtualProtect(fn, sizeof jump, PAGE_EXECUTE_READWRITE, &old);
    return memcpy(fn, jump, sizeof jump);
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 5) return 2;
    const std::wstring n = argv[1], dist = std::wstring(argv[2]) + L"\\" + n + L"\\", file = wcsrchr(argv[3], L'\\') + 1;
    const std::wstring tomb = L"tomb" + n + L".dll", orig = L"tomb" + n + L"_orig.dll";
    CreateDirectoryW(L"mods", nullptr);
    CHECK(CopyFileW((dist + tomb).c_str(), tomb.c_str(), TRUE) && CopyFileW((dist + L"trml.dll").c_str(), L"trml.dll", TRUE));
    CHECK(CopyFileW(argv[3], (L"mods\\" + file).c_str(), TRUE) && CopyFileW(argv[4], orig.c_str(), TRUE));
    const std::string name(file.begin(), file.end());
    std::ofstream("loader.ini") << "[mods]\n" << name << "=1\n";

    wchar_t path[MAX_PATH];
    GetFullPathNameW(tomb.c_str(), MAX_PATH, path, nullptr);
    HMODULE loader = LoadLibraryW(path), game = GetModuleHandleW(orig.c_str());
    CHECK(loader && game);
    if (!loader || !game) return finish();
    static bool reached = false;
    replace(reinterpret_cast<void*>(GetProcAddress(game, "run")), reinterpret_cast<void*>(+[] { reached = true; }));
    static uint8_t shared[0x1000] = {};   // what the exe gives to `run`; its language is English
    reinterpret_cast<void (*)(void*)>(reinterpret_cast<void*>(GetProcAddress(loader, "run")))(shared);
    CHECK(reached);

    // The game's own function, through the mod's: it hands the exe what games.h says, and nothing of that is changed after it.
    const tomb::Game& g = tomb::game(1u << (_wtoi(argv[1]) - 1), build_of(_wtoi(argv[1])));
    auto* const base = reinterpret_cast<uint8_t*>(game);
    static uint8_t *data, seen[0x6800];
    static int slot = -1, times = 0;
    data = base + g.save_data;
    const auto set = [&](uint32_t at, auto v) { memcpy(shared + at, &v, sizeof v); };
    set(0x18, +[]() -> uint32_t { return 0; });         // which of the three games' saves
    set(0xD8, +[](int s, const uint8_t* from) -> int {
        ++times;
        slot = from == data ? s : -1;
        memcpy(seen, from, sizeof seen);
        return 0;
    });
    set(0x7FC, int32_t(77));                            // the number of the next save
    uint8_t* const host = shared;
    memcpy(base + g.host, &host, sizeof host);          // (`run` does that)
    const int32_t ticks = 4321;
    memcpy(base + g.level_timer, &ticks, sizeof ticks);
    const uint8_t* const entry = base + g.save_game;
    CHECK(memcmp(entry, tomb::SAVE_GAME_BYTES, 5) != 0);   // hooked
    CHECK(reinterpret_cast<int (*)(int)>(base + g.save_game)(5) == 0);
    int32_t used, number, timer;
    memcpy(&used, seen + tomb::SAVE_USED, 4);
    memcpy(&number, seen + tomb::SAVE_NUMBER, 4);
    memcpy(&timer, seen + g.level_timer - g.save_data, 4);
    CHECK(times == 1 && slot == 5 && used == 1 && number == 77 && timer == ticks);
    CHECK(!memcmp(seen, data, sizeof seen));

    std::stringstream text;
    text << std::ifstream("loader.log").rdbuf();
    const std::string log = text.str();
    CHECK(log.find("(" + name + "): running") != std::string::npos);
    for (const char* bad : {"refused", "cannot", "crashed", "switched off", "another version"}) CHECK(log.find(bad) == std::string::npos);
    if (g_failed) printf("%s\n", log.c_str());
    const int code = finish();
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(code));   // (the game's DLL is not asked to clean up)
}
