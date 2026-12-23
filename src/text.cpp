#include "text.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <tuple>

namespace {

HDC g_dc = nullptr;                      // white on black: the brightness is how much of a pixel the text covers
HBITMAP g_bmp = nullptr;
uint32_t* g_bits = nullptr;
int g_w = 0, g_h = 0;
const wchar_t* g_asian = nullptr;         // the typeface for Japanese or Chinese

std::wstring wide(const char* s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    std::wstring w(n > 1 ? static_cast<size_t>(n) - 1 : 0, 0);
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s, -1, w.data(), n);
    return w;
}

SIZE begin(const std::wstring& s, Face face, int px) {
    if (!g_dc) {
        g_dc = CreateCompatibleDC(nullptr);
        SetBkMode(g_dc, TRANSPARENT);
        SetTextColor(g_dc, RGB(255, 255, 255));
    }
    static std::map<std::tuple<int, int, const wchar_t*>, HFONT> fonts;
    if (fonts.size() > 32) {             // (a window that keeps being resized)
        SelectObject(g_dc, GetStockObject(SYSTEM_FONT));
        for (auto& f : fonts) DeleteObject(f.second);
        fonts.clear();
    }
    HFONT& f = fonts[{face, px, g_asian}];
    if (!f)
        f = CreateFontW(-px, 0, 0, 0, face == FACE_TITLE ? FW_NORMAL : FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                        CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                        g_asian ? g_asian : face == FACE_TITLE ? L"Palatino Linotype" : L"Segoe UI");
    SelectObject(g_dc, f);
    SIZE size = {};
    GetTextExtentPoint32W(g_dc, s.c_str(), static_cast<int>(s.size()), &size);
    return size;
}

bool room_for(int w, int h) {
    if (g_bmp && w <= g_w && h <= g_h) return true;
    w = std::max(w, g_w);
    h = std::max(h, g_h);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP b = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!b) return false;
    SelectObject(g_dc, b);
    if (g_bmp) DeleteObject(g_bmp);
    g_bmp = b;
    g_bits = static_cast<uint32_t*>(bits);
    g_w = w;
    g_h = h;
    return true;
}

}  // namespace

void text_language(const char* code) {
    g_asian = !strcmp(code, "ja") ? L"Yu Gothic UI" : !strcmp(code, "zh") ? L"Microsoft YaHei UI" : nullptr;
}

int text_width(const char* utf8, Face face, int px) { return begin(wide(utf8), face, px).cx; }

void draw_text(const Picture& p, const char* utf8, Face face, int px, int x, int y, Align align, uint32_t colour) {
    const std::wstring s = wide(utf8);
    if (s.empty()) return;
    const SIZE size = begin(s, face, px);
    const int m = 2, w = size.cx + 2 * m, h = size.cy + 2 * m;   // (some letters reach out of their box)
    if (!room_for(w, h)) return;
    for (int i = 0; i < h; ++i) std::fill_n(g_bits + static_cast<size_t>(i) * g_w, w, 0u);
    TextOutW(g_dc, m, m, s.c_str(), static_cast<int>(s.size()));
    GdiFlush();
    if (align == ALIGN_CENTRE) x -= size.cx / 2;
    else if (align == ALIGN_RIGHT) x -= size.cx;
    x -= m;
    y -= h / 2;
    const uint32_t rgb[2] = {0, colour};
    const int drop = std::max(1, px / 16);
    for (int pass = 0; pass < 2; ++pass) {
        const int ox = x + (pass ? 0 : drop), oy = y + (pass ? 0 : drop);
        for (int i = std::max(0, -oy); i < h && oy + i < p.h; ++i)
            for (int j = std::max(0, -ox); j < w && ox + j < p.w; ++j) {
                uint32_t a = g_bits[static_cast<size_t>(i) * g_w + j] & 0xFF;
                if (!a) continue;
                if (!pass) a = a * 4 / 5;
                uint32_t& d = p.pix[static_cast<size_t>(oy + i) * p.w + ox + j];
                const uint32_t src = rgb[pass] | 0xFF000000u;
                uint32_t out = 0;
                for (int c = 0; c < 32; c += 8)
                    out |= ((((src >> c) & 0xFF) * a + ((d >> c) & 0xFF) * (255 - a) + 127) / 255) << c;
                d = out;
            }
    }
}
