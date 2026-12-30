// Board: Waveshare ESP32-S3-LCD-1.3 (240 x 240 pixels, ST7789)
#pragma once

#define FIRMWARE_VERSION "0.1.0"

#define PIN_LCD_SCLK 40
#define PIN_LCD_MOSI 41
#define PIN_LCD_CS   39
#define PIN_LCD_DC   38
#define PIN_LCD_RST  42
#define PIN_LCD_BL   20   // also a USB data line: "USB CDC On Boot" must stay disabled
#define PIN_BUTTON    0   // BOOT button, hold for 5 seconds to change the Wi-Fi

#define SETUP_WIFI_NAME "Lyric-Cube-Setup"
#define HOST_NAME       "lyric-cube"     // http://lyric-cube.local
#define REDIRECT_URI    "http://127.0.0.1:8000/callback"
#define SPOTIFY_SCOPE   "user-read-currently-playing user-read-playback-state"
#define USER_AGENT      "LyricHologramCube/" FIRMWARE_VERSION " (personal hobby project)"

#define POLL_MS 4000      // how often Spotify is asked
