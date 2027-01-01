// Recognizes a tap on the cube from the motion sensor.
#pragma once
#include <math.h>
#include <stdint.h>

// Pure logic without board code. Feed it the acceleration in g about 250 times per second.
class TapDetector {
 public:
  // sensitivity 0 = off, 1 = firm tap needed, 5 = very light tap
  void setSensitivity(int level) {
    static const float LIMITS[] = {0, 1.2f, 0.75f, 0.45f, 0.28f, 0.17f};
    limit = LIMITS[level < 0 ? 0 : level > 5 ? 5 : level];
  }
  // Returns true once per tap: a short knock with calm before and after. Shaking or carrying does not count.
  bool feed(float x, float y, float z, uint32_t ms) {
    if (!ready) { ax = x; ay = y; az = z; ready = true; quietSince = ms; }
    const float dx = x - ax, dy = y - ay, dz = z - az;
    ax += dx * 0.1f; ay += dy * 0.1f; az += dz * 0.1f;  // slow average = position of the cube
    const float knock = sqrtf(dx * dx + dy * dy + dz * dz);
    if (limit <= 0) { state = CALM; return false; }
    if (knock > limit * 0.5f) lastMove = ms;
    switch (state) {
      case CALM:
        if (knock > limit) {
          state = ms - quietSince >= 150 ? KNOCK : RESTLESS;
          started = ms;
        } else if (knock > limit * 0.5f) quietSince = ms;
        break;
      case KNOCK:
        if (ms - started > 160 && ms - lastMove < 40) state = RESTLESS;     // lasts too long for a tap
        else if (ms - lastMove >= 70) { state = PAUSE; started = ms; return true; }
        break;
      case RESTLESS:
        if (ms - lastMove >= 400) { state = CALM; quietSince = ms - 400; }
        break;
      case PAUSE:
        if (ms - started >= 300) { state = CALM; quietSince = ms - 150; }
        break;
    }
    return false;
  }

 private:
  enum State { CALM, KNOCK, RESTLESS, PAUSE } state = CALM;
  float limit = 0.45f, ax = 0, ay = 0, az = 0;
  uint32_t started = 0, lastMove = 0, quietSince = 0;
  bool ready = false;
};

bool tapBegin();                 // false = no motion sensor found
void tapSensitivity(int level);  // 0-5
bool tapHappened();              // true once after each tap
