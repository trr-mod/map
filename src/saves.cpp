#include "saves.h"

#include <windows.h>

#include <algorithm>
#include <cwchar>

namespace saves {

namespace {

constexpr int kLate = 30;      // ticks: the first one after loading comes at once

struct File {
    std::wstring name;
    Id save;
    int day = -1;              // put aside on that day; -1 = not
};

// save_<number>_<timer>.map, and save_<number>_<timer>.map.<day> once put aside.
bool parse(const wchar_t* name, File* f) {
    int end = 0;
    if (swscanf(name, L"save_%d_%d.map%n", &f->save.number, &f->save.timer, &end) != 2 || end == 0) return false;
    if (name[end]) {
        int more = 0;
        if (swscanf(name + end, L".%d%n", &f->day, &more) != 1 || f->day < 0 || name[end + more]) return false;
    }
    f->name = name;
    return true;
}

std::vector<File> list(const std::wstring& folder) {
    std::vector<File> all;
    WIN32_FIND_DATAW d;
    const HANDLE h = FindFirstFileW((folder + L"\\save_*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return all;
    do {
        File f;
        if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && parse(d.cFileName, &f)) all.push_back(f);
    } while (FindNextFileW(h, &d));
    FindClose(h);
    return all;
}

}  // namespace

std::wstring path(const std::wstring& folder, Id save) {
    wchar_t b[64];
    swprintf(b, 64, L"\\save_%d_%d.map", save.number, save.timer);
    return folder + b;
}

std::wstring find(const std::wstring& folder, Id now) {
    Id best{now.number, -1};
    for (const File& f : list(folder))
        if (f.day < 0 && f.save.number == now.number && f.save.timer <= now.timer && now.timer - f.save.timer <= kLate)
            best.timer = std::max(best.timer, f.save.timer);
    return best.timer < 0 ? std::wstring() : path(folder, best);
}

void tidy(const std::wstring& folder, const std::vector<Id>& there, int today) {
    if (there.empty()) return;
    for (const File& f : list(folder)) {
        const bool kept = std::any_of(there.begin(), there.end(), [&](const Id& s) { return s.number == f.save.number && s.timer == f.save.timer; });
        const std::wstring now = folder + L"\\" + f.name, plain = path(folder, f.save);
        if (kept && f.day >= 0) MoveFileExW(now.c_str(), plain.c_str(), MOVEFILE_REPLACE_EXISTING);
        else if (!kept && f.day < 0) MoveFileExW(now.c_str(), (plain + L"." + std::to_wstring(today)).c_str(), MOVEFILE_REPLACE_EXISTING);
        else if (!kept && today - f.day >= kKeepDays) DeleteFileW(now.c_str());
    }
}

int today() {
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    return static_cast<int>(((static_cast<uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime) / 864000000000ull);
}

}  // namespace saves
