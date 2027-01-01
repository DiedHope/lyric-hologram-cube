// The supported boards. To add one: copy the block, change the values, give it a new BOARD_ID
// and build with its name defined. The drawing fits itself to LCD_WIDTH and LCD_HEIGHT.
// A board needs an ESP32-S3 with 16 MB flash and 8 MB PSRAM (OPI) to work with these build settings.
#pragma once

#define BOARD_WAVESHARE_S3_LCD_1_3   // the board this firmware is built for

#if defined(BOARD_WAVESHARE_S3_LCD_1_3)
#define BOARD_ID     "waveshare-esp32-s3-lcd-1.3"   // updates are only installed if this name matches
#define BOARD_NAME   "Waveshare ESP32-S3-LCD-1.3"
#define LCD_PANEL    lgfx::Panel_ST7789
#define LCD_WIDTH    240
#define LCD_HEIGHT   240
#define LCD_MEMORY_WIDTH  240   // size of the memory in the display chip, often larger than the display
#define LCD_MEMORY_HEIGHT 320
#define LCD_OFFSET_X 0
#define LCD_OFFSET_Y 0
#define LCD_INVERT   true
#define PIN_LCD_SCLK 40
#define PIN_LCD_MOSI 41
#define PIN_LCD_CS   39
#define PIN_LCD_DC   38
#define PIN_LCD_RST  42
#define PIN_LCD_BL   20   // also a USB data line: "USB CDC On Boot" must stay disabled
#define PIN_BUTTON    0   // BOOT button: short = next channel, 5 seconds = change the Wi-Fi
#define PIN_IMU_SDA  47   // motion sensor QMI8658
#define PIN_IMU_SCL  48
#else
#error "Choose a board in boards.h"
#endif
