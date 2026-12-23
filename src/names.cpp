#include "names.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <map>
#include <vector>

#include "games.h"

namespace {

std::string read(const std::wstring& path) {
    std::string s;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return s;
    const DWORD size = GetFileSize(f, nullptr);
    if (size < (4u << 20)) {             // (they are 40 KB)
        s.resize(size);
        DWORD got = 0;
        if (!ReadFile(f, s.data(), size, &got, nullptr)) got = 0;
        s.resize(got);
    }
    CloseHandle(f);
    return s;
}

std::vector<std::string> names(const std::string& file) {
    std::vector<std::string> v(std::size(tomb::now->level_names));
    for (size_t at = 0; at < file.size();) {
        const size_t end = std::min(file.find('\n', at), file.size());
        const std::string line = file.substr(at, end - at);
        at = end + 1;
        const size_t cut = line.find('=');
        if (cut == std::string::npos) continue;
        for (size_t i = 0; i < v.size(); ++i)
            if (tomb::now->level_names[i] && line.compare(0, cut, tomb::now->level_names[i]) == 0) {
                v[i] = line.substr(cut + 1);
                while (!v[i].empty() && strchr("\r \t", v[i].back())) v[i].pop_back();
            }
    }
    return v;
}

}  // namespace

const std::string& level_name(const std::wstring& text, const char* language, int number) {
    static const std::string none;
    static std::map<std::string, std::vector<std::string>> known;
    if (number < 0 || number >= static_cast<int>(std::size(tomb::now->level_names))) return none;
    const auto found = known.find(language);
    if (found != known.end()) return found->second[number];
    // The folder is the code in capitals, but for Chinese.
    std::wstring folder;
    for (const char* c = strcmp(language, "zh") ? language : "cn"; *c; ++c) folder += static_cast<wchar_t>(*c & ~0x20);
    return (known[language] = names(read(text + L"\\" + folder + L"\\STRINGS.TXT")))[number];
}
