// Permanent Marker by Font Diner, Apache License 2.0 (see FONT_LICENSE.txt). Made by tools/make_font.py.
#pragma once
#include <stdint.h>
static const int LYRIC_FONT_COUNT = 5;  // largest first
struct LyricFont { const uint8_t* data; uint32_t size; int capHeight; };
extern const LyricFont LYRIC_FONTS[LYRIC_FONT_COUNT];
