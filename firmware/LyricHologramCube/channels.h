// The channels besides the lyrics: snow, rain on a window, starflight, a clock and planets made of characters.
#pragma once
#include <LovyanGFX.hpp>
#include <time.h>

enum Channel { CHANNEL_LYRICS, CHANNEL_SNOW, CHANNEL_RAIN, CHANNEL_STARS, CHANNEL_CLOCK, CHANNEL_PLANETS, CHANNEL_COUNT };
extern const char* const CHANNEL_NAMES[CHANNEL_COUNT];

// seconds = time since the last picture. now = local time, or nullptr if it is not known yet.
void renderChannel(LGFX_Sprite& c, int channel, float seconds, const struct tm* now, bool german);
void renderChannelName(LGFX_Sprite& c, int channel);  // small label right after switching
