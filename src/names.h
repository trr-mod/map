// The levels' names as the game itself says them, from its TEXT\<language>\STRINGS.TXT.
#pragma once
#include <string>

// UTF-8; "" if the game has none. `text` is the game's folder TEXT, `language` a code of the loader ("it"). One thread.
const std::string& level_name(const std::wstring& text, const char* language, int number);
