// Text on a picture of premultiplied BGRA pixels, in the menu's typefaces, with a soft shadow. The drawing thread only.
#pragma once
#include <cstdint>

struct Picture {
    uint32_t* pix;
    int w, h;
};
enum Face { FACE_TITLE, FACE_TEXT };
enum Align { ALIGN_LEFT, ALIGN_CENTRE };

void text_language(const char* code);         // "ja" and "zh" have typefaces of their own
int text_width(const char* utf8, Face face, int px);
// x: its left edge or its middle; y: its middle; colour 0xRRGGBB.
void draw_text(const Picture& p, const char* utf8, Face face, int px, int x, int y, Align align, uint32_t colour);
