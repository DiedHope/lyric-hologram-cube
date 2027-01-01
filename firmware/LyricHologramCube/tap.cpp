#include "tap.h"
#include <Arduino.h>
#include <Wire.h>
#include "config.h"

// Motion sensor QMI8658
static const uint8_t REG_WHO = 0x00, REG_CTRL1 = 0x02, REG_CTRL2 = 0x03, REG_CTRL5 = 0x06, REG_CTRL7 = 0x08, REG_DATA = 0x35;
static uint8_t address = 0;
static bool swapped = false;
static volatile int level = 3;
static volatile bool happened = false;

static bool writeReg(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

static bool readRegs(uint8_t reg, uint8_t* data, size_t n) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(address, (uint8_t)n) != n) return false;
  for (size_t i = 0; i < n; i++) data[i] = Wire.read();
  return true;
}

static bool readG(float* g, bool swap) {
  uint8_t b[6];
  if (!readRegs(REG_DATA, b, 6)) return false;
  for (int i = 0; i < 3; i++) {
    const int16_t raw = swap ? (int16_t)(b[i * 2] << 8 | b[i * 2 + 1]) : (int16_t)(b[i * 2 + 1] << 8 | b[i * 2]);
    g[i] = raw / 8192.0f;  // range +-4 g
  }
  return true;
}

static void task(void*) {
  TapDetector detector;
  int used = -1;
  TickType_t next = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&next, pdMS_TO_TICKS(4));
    if (used != level) detector.setSensitivity(used = level);
    float g[3];
    if (level && readG(g, swapped) && detector.feed(g[0], g[1], g[2], millis())) happened = true;
  }
}

bool tapBegin() {
  Wire.begin(PIN_IMU_SDA, PIN_IMU_SCL, 400000);
  Wire.setTimeOut(20);
  static const uint8_t PLACES[] = {0x6B, 0x6A};
  for (int i = 0; i < 2 && !address; i++) {
    uint8_t who = 0;
    address = PLACES[i];
    if (!readRegs(REG_WHO, &who, 1) || who != 0x05) address = 0;
  }
  if (!address) return false;
  // Step through registers, +-4 g at about 450 Hz, no filter, only the accelerometer
  if (!writeReg(REG_CTRL1, 0x60) || !writeReg(REG_CTRL2, 0x14) || !writeReg(REG_CTRL5, 0x00) || !writeReg(REG_CTRL7, 0x01)) return false;
  delay(60);
  // A resting cube measures 1 g. This also tells the byte order.
  for (int order = 0; order < 2; order++) {
    int good = 0;
    for (int n = 0; n < 9; n++, delay(5)) {
      float g[3];
      if (!readG(g, order)) continue;
      const float all = sqrtf(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
      if (all > 0.8f && all < 1.2f) good++;
    }
    if (good < 6) continue;
    swapped = order;
    xTaskCreatePinnedToCore(task, "tap", 3072, nullptr, 3, nullptr, 0);
    return true;
  }
  return false;
}

void tapSensitivity(int value) { level = value; }

bool tapHappened() {
  if (!happened) return false;
  happened = false;
  return true;
}
