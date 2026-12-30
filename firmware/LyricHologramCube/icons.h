// Pixel pictures: 32 x 32 pixels, 4 bits per pixel, 4 frames each. Made by tools/make_icons.py.
#pragma once
#include <stdint.h>
enum Icon {
  ICON_NOTE,
  ICON_HEART,
  ICON_BROKEN_HEART,
  ICON_FIRE,
  ICON_RAIN,
  ICON_NIGHT,
  ICON_WAVES,
  ICON_SUN,
  ICON_TEAR,
  ICON_DISCO,
  ICON_CAR,
  ICON_BIRD,
  ICON_HOUSE,
  ICON_CLOCK,
  ICON_COINS,
  ICON_SNOW,
  ICON_CROWN,
  ICON_PHONE,
  ICON_COUNT
};
static const int ICON_SIZE = 32, ICON_FRAMES = 4;
extern const uint8_t ICON_COLORS[16][3];
extern const uint8_t ICON_DATA[ICON_COUNT][ICON_FRAMES][ICON_SIZE * ICON_SIZE / 2];
