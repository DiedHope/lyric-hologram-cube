#pragma GCC optimize("O3")  // drawing should be quick
#include "channels.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include "earth_map.h"

const char* const CHANNEL_NAMES[CHANNEL_COUNT] = {"Lyrics", "Snow", "Rain", "Starflight", "Clock", "Planets"};

// Everything fits itself to the size of the canvas. S = 1 on a display with 240 x 240 pixels.
static const int MAX_SIDE = 800;
static int W = 0, H = 0;
static float S = 1, CX = 120, CY = 120;
static inline int px(float v) { return (int)lroundf(v * S); }  // a length of the 240 pixel drawing
static const float TAU = 6.2831853f;

// ---------- Helpers ----------
static uint32_t seed = 0x1234567;
static uint32_t rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static float rnd(float low, float high) { return low + (high - low) * (rnd() & 0xFFFF) / 65535.0f; }
static int clampInt(int v, int low, int high) { return v < low ? low : v > high ? high : v; }
static float clampf(float v, float low, float high) { return v < low ? low : v > high ? high : v; }

static inline uint16_t pack(int r, int g, int b) {  // the canvas stores the two bytes swapped
  uint16_t v = (r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3;
  return v << 8 | v >> 8;
}

// ---------- Snow ----------
struct Flake { float x, y, depth, angle, spin, phase; };
static const int MAX_FLAKES = 480;
static int FLAKES = 190;
static Flake flakes[MAX_FLAKES];
static float ground[MAX_SIDE];
static bool snowReady = false;

static void newFlake(Flake& f, bool anywhere) {
  f.depth = rnd(0, 1);
  f.depth *= f.depth;  // many small ones far away, few large ones in front
  f.x = rnd(-20, W + 20);
  f.y = anywhere ? rnd(-10, H) : rnd(-24, -8);
  f.angle = rnd(0, TAU);
  f.spin = rnd(-0.9f, 0.9f);
  f.phase = rnd(0, TAU);
}

static void drawFlake(LGFX_Sprite& c, const Flake& f) {
  const int light = 90 + (int)(165 * f.depth);
  const uint32_t color = c.color888(light - light / 8, light - light / 20, light);
  if (f.depth < 0.45f) {
    const float r = 0.7f + f.depth * 3.2f;
    if (r < 1.0f) c.drawPixel((int)f.x, (int)f.y, color);
    else c.fillSmoothCircle((int)f.x, (int)f.y, (int)(r + 0.5f), color);
    return;
  }
  const float r = 3.5f + (f.depth - 0.45f) * 13;  // six arms with small side branches
  for (int arm = 0; arm < 6; arm++) {
    const float a = f.angle + arm * TAU / 6, dx = cosf(a), dy = sinf(a);
    c.drawLine((int)f.x, (int)f.y, (int)lroundf(f.x + r * dx), (int)lroundf(f.y + r * dy), color);
    if (r < 6) continue;
    const float mx = f.x + r * 0.55f * dx, my = f.y + r * 0.55f * dy;
    for (int side = -1; side <= 1; side += 2)
      c.drawLine((int)lroundf(mx), (int)lroundf(my), (int)lroundf(mx + r * 0.36f * cosf(a + side * 0.9f)),
                 (int)lroundf(my + r * 0.36f * sinf(a + side * 0.9f)), color);
  }
}

static void snow(LGFX_Sprite& c, float dt) {
  static float clock = 0;
  clock += dt;
  if (!snowReady) {
    for (int i = 0; i < FLAKES; i++) newFlake(flakes[i], true);
    for (int x = 0; x < W; x++) ground[x] = 5 + 2 * sinf(x * 0.05f) + 1.5f * sinf(x * 0.13f + 1);
    snowReady = true;
  }
  c.fillScreen(0);
  const float wind = 10 * sinf(clock * 0.23f) + 6 * sinf(clock * 0.61f + 2);
  std::sort(flakes, flakes + FLAKES, [](const Flake& a, const Flake& b) { return a.depth < b.depth; });
  for (int i = 0; i < FLAKES; i++) {
    Flake& f = flakes[i];
    f.y += (14 + 52 * f.depth) * dt;
    f.x += (wind * (0.4f + f.depth) + 9 * sinf(clock * 1.3f + f.phase)) * dt;
    f.angle += f.spin * dt;
    if (f.x < -22) f.x += W + 44;
    if (f.x > W + 22) f.x -= W + 44;
    const int column = clampInt((int)f.x, 0, W - 1);
    if (f.y > H - ground[column] + 2) {  // it lands: the snow grows a little and spreads out
      const int w = 3 + (int)(f.depth * 6);
      for (int x = std::max(0, column - w); x <= std::min(W - 1, column + w); x++)
        ground[x] += (0.12f + 0.3f * f.depth) * (1 - fabsf((float)(x - column)) / (w + 1));
      newFlake(f, false);
      continue;
    }
    drawFlake(c, f);
  }
  float highest = 0;
  for (int x = 1; x < W - 1; x++) {
    ground[x] += ((ground[x - 1] + ground[x + 1]) / 2 - ground[x]) * 0.25f;
    highest = std::max(highest, ground[x]);
  }
  const float melt = highest > 30 ? 0.6f : 0.0f;  // never fills the whole display
  for (int x = 0; x < W; x++) {
    ground[x] = std::max(3.0f, ground[x] - melt * dt);
    const int top = H - (int)ground[x];
    c.drawFastVLine(x, top, 2, c.color888(245, 250, 255));
    c.drawFastVLine(x, top + 2, 4, c.color888(185, 205, 230));
    if (top + 6 < H) c.drawFastVLine(x, top + 6, H - top - 6, c.color888(120, 145, 185));
  }
}

// ---------- Rain on a window ----------
struct Drop { float x, y, r, vy, wobble, hold; bool runs; };
struct Light { float x, y, r, dx; uint8_t red, green, blue; };
static const int MAX_DROPS = 480, LIGHTS = 11;
static int DROPS = 210, HALF_W = 0, HALF_H = 0;      // the street behind the glass has half the resolution
static Drop drops[MAX_DROPS];
static Light lights[LIGHTS];
static uint8_t *back = nullptr, *wetness = nullptr;  // street lights outside (3 bytes each), wiped tracks

static void newDrop(Drop& d, float x, float y, float r) {
  d.x = x; d.y = y; d.r = r; d.vy = 0;
  d.wobble = rnd(0, TAU);
  d.hold = rnd(5.2f, 8.0f);  // from this size on it runs down
  d.runs = false;
}

static void startRain() {
  HALF_W = (W + 1) / 2;
  HALF_H = (H + 1) / 2;
  back = (uint8_t*)calloc(HALF_W * HALF_H, 4);
  if (!back) return;
  wetness = back + HALF_W * HALF_H * 3;
  static const uint8_t COLORS[6][3] = {{255, 170, 70}, {255, 120, 50}, {90, 150, 255}, {255, 60, 60}, {90, 220, 170}, {255, 220, 170}};
  for (int i = 0; i < LIGHTS; i++) {
    Light& l = lights[i];
    l.x = rnd(0, HALF_W); l.y = rnd(HALF_H * 0.3f, HALF_H * 0.95f); l.r = rnd(10, 24);
    l.dx = i < 4 ? rnd(2, 6) * (i & 1 ? 1 : -1) : 0;  // some belong to passing cars
    const uint8_t* k = COLORS[i % 6];
    l.red = k[0]; l.green = k[1]; l.blue = k[2];
  }
  for (int i = 0; i < DROPS; i++) newDrop(drops[i], rnd(0, W), rnd(0, H), rnd(1.4f, 6.0f));
}

static void paintPane(uint16_t* pixels) {
  memset(back, 0, HALF_W * HALF_H * 3);
  for (int i = 0; i < LIGHTS; i++) {  // blurred light discs, slightly brighter at the edge
    const Light& l = lights[i];
    for (int y = std::max(0, (int)(l.y - l.r)); y <= std::min(HALF_H - 1, (int)(l.y + l.r)); y++)
      for (int x = std::max(0, (int)(l.x - l.r)); x <= std::min(HALF_W - 1, (int)(l.x + l.r)); x++) {
        const float d = ((x - l.x) * (x - l.x) + (y - l.y) * (y - l.y)) / (l.r * l.r);
        if (d >= 1) continue;
        const float k = 0.62f * (1 - d) * (1 - d * 0.35f);
        uint8_t* b = back + (y * HALF_W + x) * 3;
        b[0] = std::min(255, b[0] + (int)(l.red * k));
        b[1] = std::min(255, b[1] + (int)(l.green * k));
        b[2] = std::min(255, b[2] + (int)(l.blue * k));
      }
  }
  for (int y = 0; y < HALF_H; y++)
    for (int x = 0; x < HALF_W; x++) {
      const uint8_t* b = back + (y * HALF_W + x) * 3;
      const int wet = wetness[y * HALF_W + x];               // 0 = misted glass, 255 = just wiped by a drop
      const int grain = (x * 5 + y * 11 + (x ^ y) * 3) & 7;  // hides the coarse color steps of the display
      const int mist = ((255 - wet) * (17 + y * 120 / HALF_H / 9) >> 8) + (wet < 128 ? grain : 0), clear = 120 + (wet * 110 >> 8);
      const uint16_t v = pack(std::min(255, (b[0] * clear >> 8) + mist * 3 / 4), std::min(255, (b[1] * clear >> 8) + mist),
                              std::min(255, (b[2] * clear >> 8) + mist * 5 / 4));
      uint16_t* p = pixels + y * 2 * W + x * 2;
      const bool right = x * 2 + 1 < W, below = y * 2 + 1 < H;
      p[0] = v;
      if (right) p[1] = v;
      if (below) p[W] = v;
      if (right && below) p[W + 1] = v;
    }
}

// A drop is a small lens: it shows the lights outside upside down, with a dark upper edge and a highlight.
static void drawDrop(uint16_t* pixels, const Drop& d) {
  const float stretch = d.runs ? 1.25f + std::min(0.45f, d.vy / 260) : 1.08f;
  const float ry = d.r * stretch;
  for (int y = std::max(0, (int)floorf(d.y - ry)); y <= std::min(H - 1, (int)ceilf(d.y + ry)); y++) {
    const float ny = (y - d.y) / ry;
    const float narrow = d.runs && ny < 0 ? 1 + ny * 0.35f : 1;  // running drops are pointed at the top
    const float rx = d.r * narrow;
    for (int x = std::max(0, (int)floorf(d.x - rx)); x <= std::min(W - 1, (int)ceilf(d.x + rx)); x++) {
      const float nx = (x - d.x) / rx, n = nx * nx + ny * ny;
      if (n > 1) continue;
      const int sx = clampInt((int)(d.x - nx * 46) / 2, 0, HALF_W - 1), sy = clampInt((int)(d.y - ny * 60) / 2 + 12, 0, HALF_H - 1);
      const uint8_t* b = back + (sy * HALF_W + sx) * 3;
      float glow = 14 + 120 * std::max(0.0f, ny) * n * n;          // light gathers at the lower edge
      if (ny < 0) glow *= 1 - 0.6f * n;
      int r = (int)(b[0] * 1.6f + glow * 0.85f), g = (int)(b[1] * 1.6f + glow), bl = (int)(b[2] * 1.6f + glow * 1.15f);
      const float hx = nx + 0.38f, hy = ny + 0.42f, h = hx * hx + hy * hy;
      if (d.r > 1.8f && h < 0.07f) { const int s = (int)(230 * (1 - h / 0.07f)) + 40; r += s; g += s; bl += s; }
      pixels[y * W + x] = pack(std::min(255, r), std::min(255, g), std::min(255, bl));
    }
  }
}

static void wipe(float x, float y, float r) {
  const int cx = (int)x / 2, cy = (int)y / 2, w = std::max(1, (int)(r * 0.42f));
  if (cy < 0 || cy >= HALF_H) return;
  for (int k = std::max(0, cx - w); k <= std::min(HALF_W - 1, cx + w); k++) {
    const uint8_t v = w > 1 && (k == cx - w || k == cx + w) ? 130 : 235;  // soft edges
    uint8_t& w0 = wetness[cy * HALF_W + k];
    if (w0 < v) w0 = v;
  }
}

static void rain(LGFX_Sprite& c, float dt) {
  static float clock = 0, dry = 0;
  static int next = 0;
  clock += dt;
  if (!back) startRain();
  uint16_t* pixels = (uint16_t*)c.getBuffer();
  if (!back || !pixels) return;

  for (int i = 0; i < LIGHTS; i++) {
    Light& l = lights[i];
    l.x += l.dx * dt;
    if (l.x < -l.r) l.x = HALF_W + l.r;
    if (l.x > HALF_W + l.r) l.x = -l.r;
  }
  dry += dt * 34;  // wiped tracks mist up again
  if (dry >= 1) {
    const int step = (int)dry;
    dry -= step;
    uint8_t* w = wetness;
    for (int i = 0; i < HALF_W * HALF_H; i++) w[i] = w[i] > step ? w[i] - step : 0;
  }

  // New rain hits the glass: small drops appear, existing ones grow
  const float hits = dt * (62 + 22 * sinf(clock * 0.4f)) * DROPS / 210;
  for (int n = (int)hits + (rnd(0, 1) < hits - (int)hits ? 1 : 0); n > 0; n--) {
    const float x = rnd(0, W), y = rnd(0, H), r = rnd(1.2f, 3.3f);
    bool joined = false;
    for (int i = 0; i < DROPS && !joined; i++) {
      Drop& d = drops[i];
      const float dx = d.x - x, dy = d.y - y;
      if (d.r > 0 && dx * dx + dy * dy < (d.r + r) * (d.r + r)) { d.r = cbrtf(d.r * d.r * d.r + r * r * r * 1.6f); joined = true; }
    }
    if (joined) continue;
    for (int tries = 0; tries < DROPS; tries++) {
      next = (next + 1) % DROPS;
      if (drops[next].r <= 0) { newDrop(drops[next], x, y, r); break; }
    }
  }

  for (int i = 0; i < DROPS; i++) {
    Drop& d = drops[i];
    if (d.r <= 0) continue;
    if (!d.runs && d.r > d.hold) { d.runs = true; d.vy = 8; }
    if (!d.runs) continue;
    const float goal = 20 + d.r * 15 * (0.55f + 0.45f * sinf(clock * 2.1f + d.wobble));  // runs in fits and starts
    d.vy += (goal - d.vy) * std::min(1.0f, dt * 4);
    const float from = d.y;
    d.y += d.vy * dt;
    d.x += sinf(d.y * 0.055f + d.wobble) * d.vy * dt * 0.16f;
    for (float y = from; y <= d.y; y += 1.5f) wipe(d.x, y, d.r);
    d.r -= d.vy * dt * 0.0062f;                       // it loses water on the way
    if (rnd(0, 1) < d.vy * dt * 0.075f)               // and leaves small beads behind
      for (int k = 0; k < DROPS; k++)
        if (drops[k].r <= 0) { newDrop(drops[k], d.x + rnd(-1.5f, 1.5f), d.y - d.r * 2.2f, rnd(0.9f, 2.2f)); break; }
    for (int k = 0; k < DROPS; k++) {                 // and collects others on its way
      Drop& o = drops[k];
      if (k == i || o.r <= 0 || o.y < d.y - d.r) continue;
      const float dx = o.x - d.x, dy = o.y - d.y;
      if (dx * dx + dy * dy < (o.r + d.r) * (o.r + d.r)) {
        d.r = std::min(10.5f, cbrtf(d.r * d.r * d.r + o.r * o.r * o.r));
        d.x += dx * 0.25f;
        o.r = 0;
      }
    }
    if (d.r < 3.0f) { d.runs = false; d.vy = 0; d.hold = rnd(5.2f, 8.0f); }
    if (d.y - d.r * 2 > H) d.r = 0;
  }

  paintPane(pixels);
  for (int i = 0; i < DROPS; i++) if (drops[i].r > 0 && !drops[i].runs) drawDrop(pixels, drops[i]);
  for (int i = 0; i < DROPS; i++) if (drops[i].r > 0 && drops[i].runs) drawDrop(pixels, drops[i]);
}

// ---------- Starflight ----------
struct Star { float x, y, z; uint8_t tint; };
static const int STARS = 190;
static Star stars[STARS];
static bool starsReady = false;

struct Point3 { float x, y, z; };
// A small glider of our own: slim body, forward-swept wings, one fin. Nose points to +z.
static const Point3 SHIP[] = {{0, 0, 2.6f}, {0.42f, 0, -0.6f}, {-0.42f, 0, -0.6f}, {0, 0.5f, -0.5f}, {0, -0.28f, -0.6f},
                              {2.1f, 0.12f, 0.7f}, {0.3f, 0, 0.5f}, {0.4f, 0, -1.0f}, {-2.1f, 0.12f, 0.7f}, {-0.3f, 0, 0.5f}, {-0.4f, 0, -1.0f},
                              {0, 0.35f, 0.1f}, {0, 1.15f, -1.3f}, {0, 0.3f, -1.0f}};
static const uint8_t FACES[][4] = {{0, 1, 3, 0}, {0, 3, 2, 0}, {0, 4, 1, 1}, {0, 2, 4, 1}, {1, 4, 3, 2}, {2, 3, 4, 2},
                                   {5, 6, 7, 3}, {8, 9, 10, 3}, {11, 12, 13, 4}};
static const uint8_t PAINT[][3] = {{205, 215, 235}, {120, 130, 155}, {255, 170, 80}, {90, 165, 255}, {255, 110, 90}};

static void drawShip(LGFX_Sprite& c, float px, float py, float pz, float yaw, float pitch, float roll, float flame) {
  const int count = sizeof(SHIP) / sizeof(SHIP[0]), faces = sizeof(FACES) / sizeof(FACES[0]);
  Point3 p[count];
  float sx[count], sy[count];
  const float cy = cosf(yaw), sy0 = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
  for (int i = 0; i < count; i++) {
    float x = SHIP[i].x * cr - SHIP[i].y * sr, y = SHIP[i].x * sr + SHIP[i].y * cr, z = SHIP[i].z;
    float y2 = y * cp - z * sp, z2 = y * sp + z * cp;
    p[i].x = x * cy + z2 * sy0 + px;
    p[i].y = y2 + py;
    p[i].z = -x * sy0 + z2 * cy + pz;
    if (p[i].z < 1) return;
    sx[i] = CX + p[i].x * 170 * S / p[i].z;
    sy[i] = CY - p[i].y * 170 * S / p[i].z;
  }
  // Engine glow at the tail
  const float tx = (sx[1] + sx[2]) / 2, ty = (sy[1] + sy[2] + sy[3] + sy[4]) / 4, size = 60 * S / p[4].z * flame;
  c.fillSmoothCircle((int)tx, (int)ty, std::max(1, (int)(size * 1.9f)), c.color888(30, 60, 130));
  c.fillSmoothCircle((int)tx, (int)ty, std::max(1, (int)(size * 1.2f)), c.color888(70, 140, 255));

  int order[faces];
  float depth[faces];
  for (int f = 0; f < faces; f++) { order[f] = f; depth[f] = p[FACES[f][0]].z + p[FACES[f][1]].z + p[FACES[f][2]].z; }
  std::sort(order, order + faces, [&](int a, int b) { return depth[a] > depth[b]; });
  for (int n = 0; n < faces; n++) {
    const uint8_t* f = FACES[order[n]];
    const Point3 &a = p[f[0]], &b = p[f[1]], &d = p[f[2]];
    const float ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z, vx = d.x - a.x, vy = d.y - a.y, vz = d.z - a.z;
    float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    const float len = sqrtf(nx * nx + ny * ny + nz * nz) + 1e-6f;
    const float light = 0.35f + 0.65f * fabsf((nx * -0.4f + ny * 0.8f + nz * -0.45f) / len);
    const uint8_t* k = PAINT[f[3]];
    c.fillTriangle((int)sx[f[0]], (int)sy[f[0]], (int)sx[f[1]], (int)sy[f[1]], (int)sx[f[2]], (int)sy[f[2]],
                   c.color888((int)(k[0] * light), (int)(k[1] * light), (int)(k[2] * light)));
  }
  if (p[4].z < p[0].z) c.fillSmoothCircle((int)tx, (int)ty, std::max(1, (int)(size * 0.7f)), c.color888(225, 240, 255));
}

static void starflight(LGFX_Sprite& c, float dt) {
  static float clock = 0, wait = 3, flight = -1;
  static float side = 1, height = 0, bank = 0;
  static int fleet = 3;
  clock += dt;
  if (!starsReady) {
    for (int i = 0; i < STARS; i++) { stars[i].x = rnd(-120, 120); stars[i].y = rnd(-120, 120); stars[i].z = rnd(6, 160); stars[i].tint = rnd() % 5; }
    starsReady = true;
  }
  c.fillScreen(0);
  const float far = std::max(W, H) / 2.0f;  // the stars also fill a long display
  const float speed = 34 + 14 * sinf(clock * 0.19f), turn = 0.12f * sinf(clock * 0.11f);
  const float ct = cosf(turn * dt), st = sinf(turn * dt);
  for (int i = 0; i < STARS; i++) {
    Star& s = stars[i];
    const float oldX = CX + s.x * far / s.z, oldY = CY + s.y * far / s.z;
    s.z -= speed * dt;
    const float x = s.x * ct - s.y * st;
    s.y = s.x * st + s.y * ct;
    s.x = x;
    const float nx = CX + s.x * far / std::max(1.0f, s.z), ny = CY + s.y * far / std::max(1.0f, s.z);
    if (s.z < 4 || nx < -10 || nx > W + 10 || ny < -10 || ny > H + 10) {
      s.x = rnd(-120, 120); s.y = rnd(-120, 120); s.z = rnd(120, 160); s.tint = rnd() % 5;
      continue;
    }
    const float near = clampf(1.1f - s.z / 150, 0.08f, 1);
    const int l = (int)(255 * near);
    const uint32_t color = s.tint == 0 ? c.color888(l * 3 / 5, l * 3 / 4, l) : s.tint == 1 ? c.color888(l, l * 4 / 5, l * 3 / 5) : c.color888(l, l, l);
    // Streak from where the star was a moment ago
    const float tail = 2.2f;
    c.drawLine((int)(nx - (nx - oldX) * tail), (int)(ny - (ny - oldY) * tail), (int)nx, (int)ny, color);
    if (s.z < 34) c.fillCircle((int)nx, (int)ny, s.z < 15 ? 2 : 1, color);
  }

  if (flight < 0) {
    wait -= dt;
    if (wait <= 0) { flight = 0; side = rnd() & 1 ? 1 : -1; height = rnd(-0.6f, 0.9f); bank = rnd(0.25f, 0.6f); fleet = 1 + rnd() % 4; if (fleet > 3) fleet = 3; }
    return;
  }
  flight += dt / 9;  // the fleet overtakes us and disappears in the distance
  if (flight >= 1) { flight = -1; wait = rnd(5, 11); return; }
  static const float PLACE[3][3] = {{0, 0, 0}, {-3.6f, -0.9f, -3.2f}, {3.6f, -0.7f, -3.8f}};
  for (int i = fleet; i-- > 0;) {  // the leader is farthest away
    static const uint8_t ORDER[3] = {0, 1, 2};
    const int k = ORDER[fleet - 1 - i];
    const float t = flight, ease = t * t;
    const float z = 7 + PLACE[k][2] * 0.6f + 4 + ease * 95 + t * 14;
    const float x = side * (9.5f * (1 - t) * (1 - t) - 1.5f * sinf(t * 5)) + PLACE[k][0];
    const float y = -4.2f * (1 - t) * (1 - t) + height * 3 * t + PLACE[k][1] + 0.25f * sinf(clock * 1.7f + k);
    const float yaw = -side * 0.55f * (1 - t) + side * 0.12f * cosf(t * 5), roll = side * bank * cosf(t * 4.4f) + 0.05f * sinf(clock * 2 + k);
    drawShip(c, x, y, z, yaw, 0.12f - 0.25f * t, roll, 0.85f + 0.15f * sinf(clock * 31 + k * 2));
  }
}

// ---------- Clock ----------
static void clockFace(LGFX_Sprite& c, float dt, const struct tm* now, bool german) {
  static float clock = 0, fraction = 0;
  static int lastSecond = -1;
  clock += dt;
  c.fillScreen(0);
  c.setTextDatum(lgfx::middle_center);
  if (!now) {
    c.setFont(&fonts::FreeSans12pt7b);
    c.setTextSize(S);
    c.setTextColor(c.color888(200, 210, 230));
    c.drawString(german ? "Uhrzeit wird geholt" : "Getting the time", (int)CX, (int)CY);
    c.setTextSize(1);
    return;
  }
  if (now->tm_sec != lastSecond) { lastSecond = now->tm_sec; fraction = 0; }
  else fraction = std::min(0.999f, fraction + dt);
  const float second = now->tm_sec + fraction;

  // 60 marks on a ring; a glowing tail follows the seconds
  for (int i = 0; i < 60; i++) {
    float behind = second - i;
    if (behind < 0) behind += 60;
    const float glow = behind < 22 ? powf(1 - behind / 22, 1.6f) : 0;
    const bool hour = i % 5 == 0;
    const float a = i * TAU / 60, dx = sinf(a), dy = -cosf(a);
    const float inner = hour ? 96 : 102, outer = 111 + 3 * glow, base = hour ? 0.34f : 0.13f;
    const int r = (int)(255 * (base * 0.55f + (1 - base) * glow * 0.45f)), g = (int)(255 * (base * 0.75f + (1 - base) * glow * 0.85f)),
              b = (int)(255 * (base + (1 - base) * glow));
    c.drawWideLine((int)lroundf(CX + inner * S * dx), (int)lroundf(CY + inner * S * dy), (int)lroundf(CX + outer * S * dx), (int)lroundf(CY + outer * S * dy),
                   (hour ? 2.2f : 1.3f) * S, c.color888(std::min(255, r), std::min(255, g), std::min(255, b)));
  }
  const float a = second * TAU / 60;
  c.fillSmoothCircle((int)lroundf(CX + 106 * S * sinf(a)), (int)lroundf(CY - 106 * S * cosf(a)), std::max(2, px(5)), c.color888(255, 255, 255));

  char text[8];
  c.setFont(&fonts::FreeSansBold24pt7b);
  c.setTextSize(1.2f * S);
  const int y = (int)CY - px(8);
  snprintf(text, sizeof(text), "%02d%02d", now->tm_hour, now->tm_min);
  c.setTextColor(c.color888(255, 255, 255));
  static const int PLACES[4] = {-60, -28, 28, 60};
  for (int i = 0; i < 4; i++) { char one[2] = {text[i], 0}; c.drawString(one, (int)CX + px(PLACES[i]), y); }
  const int beat = 90 + (int)(165 * (0.5f + 0.5f * cosf(fraction * TAU)));
  c.fillSmoothCircle((int)CX, y - px(10), std::max(1, px(4)), c.color888(beat / 3, beat * 3 / 4, beat));
  c.fillSmoothCircle((int)CX, y + px(9), std::max(1, px(4)), c.color888(beat / 3, beat * 3 / 4, beat));

  static const char* const DAYS_EN[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char* const DAYS_DE[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
  static const char* const MONTHS_EN[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  char date[24];
  const int day = clampInt(now->tm_wday, 0, 6), month = clampInt(now->tm_mon, 0, 11);
  if (german) snprintf(date, sizeof(date), "%s, %d.%d.", DAYS_DE[day], now->tm_mday, month + 1);
  else snprintf(date, sizeof(date), "%s %d %s", DAYS_EN[day], now->tm_mday, MONTHS_EN[month]);
  c.setFont(&fonts::FreeSans12pt7b);
  c.setTextSize(S);
  c.setTextColor(c.color888(120, 190, 255));
  c.drawString(date, (int)CX, (int)CY + px(38));
  c.setTextSize(1);
}

// ---------- Planets made of characters ----------
enum { MERCURY, VENUS, EARTH, MARS, JUPITER, SATURN, URANUS, NEPTUNE, MOON, PLANETS };
static const uint8_t TOUR[PLANETS] = {EARTH, MOON, MARS, JUPITER, SATURN, URANUS, NEPTUNE, MERCURY, VENUS};
struct PlanetInfo { const char* english; const char* german; float radius, tilt, turn; };  // pixels, radians, radians per second
static const PlanetInfo PLANET[PLANETS] = {
  {"MERCURY", "MERKUR", 74, 0.03f, 0.25f}, {"VENUS", "VENUS", 92, 0.05f, -0.22f}, {"EARTH", "ERDE", 96, 0.41f, 0.42f}, {"MARS", "MARS", 84, 0.44f, 0.40f},
  {"JUPITER", "JUPITER", 102, 0.05f, 0.62f}, {"SATURN", "SATURN", 56, 0.47f, 0.60f}, {"URANUS", "URANUS", 64, 1.35f, 0.45f}, {"NEPTUNE", "NEPTUN", 84, 0.49f, 0.48f},
  {"MOON", "MOND", 92, 0.12f, 0.30f}};
// The moon: longitude, latitude and radius in degrees
static const int16_t SEAS[][3] = {{-16, 33, 18}, {18, 28, 11}, {31, 9, 13}, {59, 17, 7}, {51, -8, 11}, {34, -15, 6}, {-17, -20, 12}, {-39, -24, 7}, {-55, 18, 19}, {-58, 42, 10}, {-25, -8, 10}, {5, 56, 9}, {-22, 57, 9}, {28, 55, 7}, {148, 27, 5}, {-95, -19, 5}};
static const float CRATERS[][3] = {{-11, -43, 9.0f}, {-20, 10, 5.0f}, {-38, 8, 3.5f}, {-47, 24, 4.0f}, {61, -9, 3.5f}, {100, 20, 5.0f}, {-130, 5, 4.0f}, {160, -40, 5.0f}, {-160, 35, 4.0f}, {135, -10, 4.0f}};
static const float SHOW_SECONDS = 60;
static const int CHAR_W = 6, CHAR_H = 8, MAP_W = 128, MAP_H = 64;
static const char RAMP[] = " .:-=+*coO#%@";            // from dark to bright
static const int RAMP_LAST = sizeof(RAMP) - 2;
static uint8_t glyphs[sizeof(RAMP) - 1][CHAR_H];       // one bit per pixel
typedef uint8_t Surface[MAP_H][MAP_W][3];
static Surface* surface = nullptr;

static float hash(int x, int y, int z) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}
static float noise(float x, float y, float z) {        // smooth, 0..1
  const int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
  float fx = x - ix, fy = y - iy, fz = z - iz;
  fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); fz = fz * fz * (3 - 2 * fz);
  float sum = 0;
  for (int k = 0; k < 8; k++)
    sum += hash(ix + (k & 1), iy + (k >> 1 & 1), iz + (k >> 2)) * (k & 1 ? fx : 1 - fx) * (k & 2 ? fy : 1 - fy) * (k & 4 ? fz : 1 - fz);
  return sum;
}
static float cloud(float x, float y, float z, float scale, int layers) {
  float sum = 0, weight = 0.5f, all = 0;
  for (int i = 0; i < layers; i++) { sum += weight * noise(x * scale + i * 17, y * scale, z * scale); all += weight; weight *= 0.5f; scale *= 2.1f; }
  return sum / all;
}
static void mix(float* c, float r, float g, float b, float k) {
  k = clampf(k, 0, 1);
  c[0] += (r - c[0]) * k; c[1] += (g - c[1]) * k; c[2] += (b - c[2]) * k;
}

// Color of a place. x, y, z = point on the unit sphere, y = north, u and v = position on the map (0..1)
static void paintPlace(int planet, float x, float y, float z, float u, float v, float* c) {
  const float n = cloud(x + planet * 9, y, z, 3.2f, 3), fine = cloud(x, y + planet * 5, z, 7.5f, 2);
  const float spot = (u - 0.3f) * (u - 0.3f) / 0.0042f + (v - 0.62f) * (v - 0.62f) / 0.0028f;
  c[0] = c[1] = c[2] = 0;
  if (planet == MERCURY) { const float l = 105 + 150 * (fine - 0.35f) - (n < 0.42f ? 45 : 0); mix(c, l * 1.05f, l, l * 0.92f, 1); }
  else if (planet == VENUS) { const float b = 0.5f + 0.5f * sinf(y * 11 + (n - 0.5f) * 9); mix(c, 190, 135, 60, 1); mix(c, 255, 232, 165, b); }
  else if (planet == EARTH) {
    const int mx = clampInt((int)(u * MAP_W), 0, MAP_W - 1), my = clampInt((int)(v * MAP_H), 0, MAP_H - 1);
    const float north = fabsf(y);
    mix(c, 18, 70, 185, 1);
    mix(c, 30, 110, 225, fine);
    if (EARTH_LAND[my][mx >> 5] >> (31 - (mx & 31)) & 1) {
      mix(c, 70, 190, 75, 1);
      mix(c, 225, 185, 95, (1 - fabsf(north - 0.38f) * 5) * 1.3f * (fine + 0.3f));  // deserts
      mix(c, 120, 150, 95, (north - 0.72f) * 4);
      mix(c, 240, 248, 255, (north - 0.88f) * 12);
    }
    if (north > 0.955f) mix(c, 240, 248, 255, 1);
  } else if (planet == MOON) {
    const float l = 170 + 110 * (fine - 0.5f);
    mix(c, l, l, l * 0.97f, 1);
    const float deg = TAU / 360;
    auto apart = [&](float lon, float lat) {  // angle between this place and another one, in degrees
      const float a = (lon + 180) * deg, b = lat * deg, k = x * cosf(b) * cosf(a) + y * sinf(b) + z * cosf(b) * sinf(a);
      return acosf(clampf(k, -1, 1)) / deg;
    };
    for (const auto& s : SEAS) mix(c, 62, 66, 80, (s[2] + (n - 0.5f) * 14 - apart(s[0], s[1])) * 0.35f);
    for (const auto& k : CRATERS) {  // bright craters with rays around them
      const float d = apart(k[0], k[1]);
      mix(c, 255, 255, 250, (k[2] - d) * 0.6f);
      if (d < k[2] * 4) mix(c, 240, 240, 236, (1 - d / (k[2] * 4)) * (fine > 0.52f ? 0.8f : 0.1f));
    }
  } else if (planet == MARS) { mix(c, 205, 88, 42, 1); mix(c, 105, 45, 32, (n - 0.5f) * 5); mix(c, 245, 160, 95, (fine - 0.55f) * 3); mix(c, 250, 245, 240, (fabsf(y) - 0.91f) * 22); }
  else if (planet == JUPITER) {
    const float b = sinf(y * 15 + (n - 0.5f) * 2.6f);
    mix(c, 232, 205, 165, 1);
    mix(c, 165, 92, 52, (b - 0.1f) * 1.7f);
    mix(c, 255, 246, 225, (-b - 0.45f) * 1.6f);
    mix(c, 215, 70, 40, (1.15f - spot) * 3);
  } else if (planet == SATURN) { mix(c, 235, 205, 140, 1); mix(c, 180, 135, 80, 0.5f + 0.5f * sinf(y * 17 + (n - 0.5f))); }
  else if (planet == URANUS) { mix(c, 125, 225, 230, 1); mix(c, 215, 255, 250, (y - 0.3f) * 1.1f); mix(c, 90, 190, 215, 0.35f + 0.35f * sinf(y * 12)); }
  else { mix(c, 50, 95, 240, 1); mix(c, 30, 55, 160, 0.5f + 0.5f * sinf(y * 9 + (n - 0.5f) * 4)); mix(c, 225, 240, 255, (fine - 0.66f) * 7); mix(c, 20, 32, 105, (1.1f - spot) * 3); }
}

static void preparePlanet(int planet) {
  for (int my = 0; my < MAP_H; my++) {
    const float v = (my + 0.5f) / MAP_H, lat = (0.5f - v) * TAU / 2, cl = cosf(lat), sl = sinf(lat);
    for (int mx = 0; mx < MAP_W; mx++) {
      const float u = (mx + 0.5f) / MAP_W, lon = u * TAU;
      float c[3];
      paintPlace(planet, cl * cosf(lon), sl, cl * sinf(lon), u, v, c);
      for (int k = 0; k < 3; k++) (*surface)[my][mx][k] = (uint8_t)clampf(c[k], 0, 255);
    }
  }
}

static inline void putChar(uint16_t* pixels, int column, int row, int step, int r, int g, int b) {
  const uint8_t* bits = glyphs[clampInt(step, 0, RAMP_LAST)];
  const uint16_t color = pack(clampInt(r, 0, 255), clampInt(g, 0, 255), clampInt(b, 0, 255));
  uint16_t* p = pixels + row * CHAR_H * W + column * CHAR_W;
  for (int y = 0; y < CHAR_H; y++, p += W)
    for (int x = 0; x < CHAR_W; x++) if (bits[y] >> x & 1) p[x] = color;
}

static void planets(LGFX_Sprite& c, float dt, bool german) {
  static int stop = 0, painted = -1;
  static float clock = 0, age = 0;
  const int COLUMNS = W / CHAR_W, ROWS = H / CHAR_H;
  uint16_t* pixels = (uint16_t*)c.getBuffer();
  if (!surface) {
    surface = (Surface*)malloc(sizeof(Surface));
    if (!surface || !pixels) return;
    c.setFont(&fonts::Font0);                          // take over the characters once, then draw them quickly
    c.setTextDatum(lgfx::top_left);
    for (int i = 0; i <= RAMP_LAST; i++) {
      c.fillRect(0, 0, 8, 10, 0);
      c.setTextColor(c.color888(255, 255, 255));
      const char one[2] = {RAMP[i], 0};
      c.drawString(one, 0, 0);
      for (int y = 0; y < CHAR_H; y++) for (int x = 0; x < CHAR_W; x++) if (pixels[y * W + x]) glyphs[i][y] |= 1 << x;
    }
  }
  clock += dt;
  age += dt;
  if (age > SHOW_SECONDS) { age = 0; stop = (stop + 1) % PLANETS; }
  const int planet = TOUR[stop];
  if (painted != planet) preparePlanet(painted = planet);
  c.fillScreen(0);

  for (int i = 0; i < 46; i++) {                       // stars made of characters
    const int col = (int)(hash(i, 1, 7) * COLUMNS), row = (int)(hash(i, 2, 7) * ROWS);
    const float fromX = col * CHAR_W + 3 - CX, fromY = row * CHAR_H + 4 - CY, hidden = PLANET[planet].radius * S + 4;
    if (fromX * fromX + fromY * fromY < hidden * hidden) continue;  // behind the planet
    const float glow = 0.45f + 0.55f * sinf(clock * (0.5f + hash(i, 3, 7) * 1.5f) + i);
    if (glow > 0.1f) putChar(pixels, std::min(col, COLUMNS - 1), std::min(row, ROWS - 1), hash(i, 4, 7) > 0.85f ? 5 : 1, (int)(150 * glow), (int)(165 * glow), (int)(200 * glow));
  }

  const PlanetInfo& info = PLANET[planet];
  const float grow = clampf(std::min(age, SHOW_SECONDS - age) / 1.1f, 0.02f, 1), size = info.radius * S * grow * (2 - grow);  // appears and disappears
  const float ct = cosf(info.tilt), st = sinf(info.tilt), lean = planet == SATURN ? 0.42f : 0.3f, cn = cosf(lean), sn = sinf(lean);
  const float turn = TAU / 2 + (age - 4) * info.turn;  // starts with the best known side
  const float ringIn = planet == SATURN ? 1.32f : 1.62f, ringOut = planet == SATURN ? 2.12f : 1.80f;
  const bool ring = planet == SATURN || planet == URANUS;

  for (int row = 0; row < ROWS; row++)
    for (int col = 0; col < COLUMNS; col++) {
      const float sx = ((col + 0.5f) * CHAR_W - CX) / size, sy = (CY - (row + 0.5f) * CHAR_H) / size;
      const float d = sx * sx + sy * sy;
      // Into the coordinates of the planet: undo the sideways tilt, then the lean towards us
      const float ax = sx * ct + sy * st, ay = -sx * st + sy * ct;
      const float front = d < 1 ? sqrtf(1 - d) : -1;
      if (ring) {                                      // where the view meets the ring plane
        const float depth = -ay * cn / sn, along = -ay * sn + depth * cn, r = sqrtf(ax * ax + along * along);
        if (r > ringIn && r < ringOut && (d >= 1 || depth > front)) {
          const float k = (r - ringIn) / (ringOut - ringIn);
          float bright = planet == URANUS ? 0.42f : k < 0.22f ? 0.34f : k < 0.60f ? 0.95f : k < 0.70f ? 0 : 0.62f;  // with the dark gap
          if (depth < 0 && ax * 0.55f - along * 0.3f > 0 && fabsf(ay) < 0.9f && ax < 1.0f && ax > 0) bright *= 0.35f;  // shadow of the planet
          const float red = planet == URANUS ? 150 : 250, green = planet == URANUS ? 190 : 238, blue = planet == URANUS ? 215 : 215;
          if (bright > 0.05f) putChar(pixels, col, row, 2 + (int)(bright * 9), (int)(red * (0.35f + 0.65f * bright)), (int)(green * (0.35f + 0.65f * bright)), (int)(blue * (0.35f + 0.65f * bright)));
          continue;
        }
      }
      if (front < 0) continue;
      const float y = ay * cn + front * sn, z = -ay * sn + front * cn;
      const float lon = atan2f(ax, z) - turn, lat = asinf(clampf(y, -1, 1));
      float u = lon / TAU;
      u -= floorf(u);
      const uint8_t* s = (*surface)[clampInt((int)((0.5f - lat * 2 / TAU) * MAP_H), 0, MAP_H - 1)][clampInt((int)(u * MAP_W), 0, MAP_W - 1)];
      float r = s[0], g = s[1], b = s[2];
      if (planet == EARTH) {                           // clouds move a little faster than the ground
        const float cl = lon + clock * 0.05f, cy = cosf(lat), white = cloud(cy * cosf(cl) * 1.0f, y * 1.7f, cy * sinf(cl), 2.7f, 3);
        const float k = clampf((white - 0.56f) * 5, 0, 0.9f);
        r += (245 - r) * k; g += (250 - g) * k; b += (255 - b) * k;
      }
      const float sun = sx * -0.55f + sy * 0.42f + front * 0.72f;
      const float light = clampf(sun * 1.25f + 0.1f, 0.0f, 1.0f), shade = 0.10f + 0.90f * light;
      const float luma = (0.35f * r + 0.5f * g + 0.25f * b) / 255;
      const float tone = clampf((0.25f + 0.85f * luma) * shade, 0, 1);
      const float boost = 0.42f + 0.75f * shade, rim = planet == EARTH || planet == NEPTUNE || planet == URANUS ? (1 - front) * (1 - front) * 90 * light : 0;
      putChar(pixels, col, row, 1 + (int)(tone * RAMP_LAST), (int)(r * boost + rim * 0.4f), (int)(g * boost + rim * 0.7f), (int)(b * boost + rim));
    }

  if (age > 1 && age < 5) {                            // the name, typed letter by letter
    const char* name = german ? info.german : info.english;
    char text[16];
    snprintf(text, sizeof(text), "%.*s%s", (int)((age - 1) * 9), name, fmodf(clock, 0.6f) < 0.3f ? "_" : " ");
    c.setFont(&fonts::Font0);
    c.setTextSize(2);
    c.setTextDatum(lgfx::top_left);
    c.setTextColor(c.color888(150, 255, 190), c.color888(0, 0, 0));
    c.drawString(text, (int)CX - (int)strlen(name) * 6, std::min(H - 20, (int)CY + px(100)));
    c.setTextSize(1);
  }
}

// ---------- Selection ----------
static void fitTo(LGFX_Sprite& c) {  // starts again when the size or the direction of the display changes
  if (W == c.width() && H == c.height()) return;
  W = std::min((int)c.width(), MAX_SIDE);
  H = c.height();
  S = std::min(W, H) / 240.0f;
  CX = W / 2;
  CY = H / 2;
  const float area = W * H / 57600.0f;
  FLAKES = clampInt((int)(190 * area), 60, MAX_FLAKES);
  DROPS = clampInt((int)(210 * area), 70, MAX_DROPS);
  free(back);
  back = nullptr;
  snowReady = starsReady = false;
}

void renderChannel(LGFX_Sprite& c, int channel, float seconds, const struct tm* now, bool german) {
  fitTo(c);
  const float dt = clampf(seconds, 0, 0.1f);  // no jumps after a pause
  if (channel == CHANNEL_SNOW) snow(c, dt);
  else if (channel == CHANNEL_RAIN) rain(c, dt);
  else if (channel == CHANNEL_STARS) starflight(c, dt);
  else if (channel == CHANNEL_CLOCK) clockFace(c, dt, now, german);
  else if (channel == CHANNEL_PLANETS) planets(c, dt, german);
  else c.fillScreen(0);
}

void renderChannelName(LGFX_Sprite& c, int channel) {
  fitTo(c);
  c.setFont(&fonts::FreeSansBold12pt7b);
  c.setTextSize(S);
  c.setTextDatum(lgfx::middle_center);
  const int w = c.textWidth(CHANNEL_NAMES[channel]) + px(28);
  c.fillSmoothRoundRect((int)CX - w / 2, px(14), w, px(34), px(17), c.color888(40, 48, 66));
  c.setTextColor(c.color888(255, 255, 255));
  c.drawString(CHANNEL_NAMES[channel], (int)CX, px(31));
  c.setTextSize(1);
}
