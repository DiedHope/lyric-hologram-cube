#pragma once
#include <Arduino.h>
#include "lyrics_core.h"

struct Settings {
  String wifiName, wifiPassword;
  String clientId, clientSecret, refreshToken;
  uint32_t loginTime = 0;      // seconds since 1970, 0 = unknown
  int offsetMs = 0;            // lyrics too late: e.g. 400, too early: e.g. -400
  int rotation = 4;            // quarter turns 0-3, plus 4 = mirrored for the cube
  int brightness = 200;        // 10-255
  int grey = 110;              // brightness before a word is sung, 0-255
  bool showIcons = true;
  LyricOptions lyrics;

  int channel = 0;             // see channels.h
  bool autoLyrics = false;     // switch to the lyrics while music is playing
  int offMinutes = 0;          // other channels: display off after this time, 0 = never
  int tapLevel = 3;            // 0 = off, 1 = firm tap, 5 = light tap
  int timeZone = 0;            // position in TIME_ZONES
  bool germanDate = true;
  bool autoUpdate = false;     // install new versions while no music is playing

  void load();
  void save() const;
  void saveChannel() const;
  static void erase();
};

struct TimeZone { const char* name; const char* rule; };
static const TimeZone TIME_ZONES[] = {
  {"Berlin, Vienna, Zurich, Paris, Madrid, Rome", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"London, Dublin, Lisbon", "GMT0BST,M3.5.0/1,M10.5.0"},
  {"Helsinki, Athens, Kyiv", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
  {"New York, Toronto", "EST5EDT,M3.2.0,M11.1.0"},
  {"Chicago", "CST6CDT,M3.2.0,M11.1.0"},
  {"Denver", "MST7MDT,M3.2.0,M11.1.0"},
  {"Los Angeles, Vancouver", "PST8PDT,M3.2.0,M11.1.0"},
  {"Sao Paulo", "<-03>3"},
  {"India", "IST-5:30"},
  {"Tokyo, Seoul", "JST-9"},
  {"Sydney, Melbourne", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
  {"UTC", "UTC0"},
};
static const int TIME_ZONE_COUNT = sizeof(TIME_ZONES) / sizeof(TIME_ZONES[0]);
