#pragma once
#include <Arduino.h>
#include "lyrics_core.h"

struct Settings {
  String wifiName, wifiPassword;
  String clientId, clientSecret, refreshToken;
  uint32_t loginTime = 0;      // seconds since 1970, 0 = unknown
  int offsetMs = 0;            // lyrics too late: e.g. 400, too early: e.g. -400
  int rotation = 4;            // 0-3 normal, 4-7 mirrored for the cube
  int brightness = 200;        // 10-255
  int grey = 110;              // brightness before a word is sung, 0-255
  bool showIcons = true;
  LyricOptions lyrics;

  void load();
  void save() const;
  static void erase();
};
