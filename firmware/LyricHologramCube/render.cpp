#include "render.h"
#include <math.h>
#include "icons.h"
#include "lyric_fonts.h"

static const int FADE_MS = 200;       // duration of the fade from grey to white

// The drawing is made for 240 x 240 pixels and sits in the middle of every other size.
struct Fit {
  float s;
  int left, top, width;
  explicit Fit(LovyanGFX& c) {
    const int w = c.width(), h = c.height(), side = w < h ? w : h;
    s = side / 240.0f;
    left = (w - side) / 2;
    top = (h - side) / 2;
    width = w;
  }
  int size(float v) const { return (int)lroundf(v * s); }
  int x(float v) const { return left + size(v); }
  int y(float v) const { return top + size(v); }
  int pixel(int v) const { const int n = (int)(v * s + 0.01f); return n < 1 ? 1 : n; }  // pictures need whole pixels
};

static lgfx::PointerWrapper fontData[LYRIC_FONT_COUNT];
static lgfx::VLWfont lyricFont[LYRIC_FONT_COUNT];

void renderBegin() {
  for (int i = 0; i < LYRIC_FONT_COUNT; i++) {
    fontData[i].set(LYRIC_FONTS[i].data, LYRIC_FONTS[i].size);
    lyricFont[i].loadFont(&fontData[i]);
  }
}

// Drops characters the font does not have, for example emoji or Cyrillic letters
static std::string drawable(const std::string& word) {
  UText out;
  for (char32_t ch : fromUtf8(word)) {
    uint16_t index;
    if (ch < 0x10000 && lyricFont[0].getUnicodeIndex((uint16_t)ch, &index)) out += ch;
  }
  return toUtf8(out);
}

static void drawIcon(LovyanGFX& c, int icon, int x, int y, int scale, uint32_t clockMs) {
  const uint8_t* p = ICON_DATA[icon][clockMs / 250 % ICON_FRAMES];
  for (int row = 0; row < ICON_SIZE; row++)
    for (int col = 0; col < ICON_SIZE;) {
      int color = p[(row * ICON_SIZE + col) / 2] >> (col & 1 ? 0 : 4) & 15, start = col;
      while (col < ICON_SIZE && (p[(row * ICON_SIZE + col) / 2] >> (col & 1 ? 0 : 4) & 15) == color) col++;
      if (color) c.fillRect(x + start * scale, y + row * scale, (col - start) * scale, scale,
                            c.color888(ICON_COLORS[color][0], ICON_COLORS[color][1], ICON_COLORS[color][2]));
    }
}

void renderNotes(LovyanGFX& c, int count, uint32_t clockMs) {
  c.fillScreen(0);
  const Fit fit(c);
  const int scale = fit.pixel(count >= 3 ? 2 : 4), half = ICON_SIZE * scale / 2;
  if (count >= 3) for (int i = 0; i < 3; i++) drawIcon(c, ICON_NOTE, fit.x(56 + i * 64) - half, fit.y(120) - half, scale, clockMs + i * 250);
  else drawIcon(c, ICON_NOTE, fit.x(120) - half, fit.y(120) - half, scale, clockMs);
}

void renderPage(LovyanGFX& c, const Timeline& t, int index, int32_t positionMs, uint32_t clockMs, const Look& look) {
  const Page& page = t.pages[index];
  if (page.notes) { renderNotes(c, page.notes, clockMs); return; }
  c.fillScreen(0);
  const Fit fit(c);
  const bool icon = look.showIcons && page.icon >= 0;

  // Words that belong to a row, and the largest font in which every row fits
  std::string words[64];
  const int count = page.wordCount < 64 ? page.wordCount : 64;
  for (int i = 0; i < count; i++) words[i] = drawable(t.word(t.words[page.firstWord + i]));
  bool empty = true;
  for (int i = 0; i < count; i++) empty = empty && words[i].empty();
  if (empty) { renderNotes(c, 1, clockMs); return; }
  int size = 0, width[3] = {0, 0, 0}, space = 0;
  c.setTextSize(fit.s);
  for (;; size++) {
    c.setFont(&lyricFont[size]);
    space = fit.size(LYRIC_FONTS[size].capHeight * 2 / 5);
    int widest = 0;
    width[0] = width[1] = width[2] = 0;
    for (int i = 0; i < count; i++) {
      int row = t.words[page.firstWord + i].row;
      width[row] += (width[row] ? space : 0) + c.textWidth(words[i].c_str());
      if (width[row] > widest) widest = width[row];
    }
    if (widest <= fit.width - fit.size(6) || size == LYRIC_FONT_COUNT - 1) break;
  }

  // A single row goes in the middle, two rows use the upper two
  const int pitch = icon ? 41 : 56, middle = icon ? 66 : 120;
  const int firstRow = page.rowCount == 1 ? 1 : 0;
  int x[3];
  for (int r = 0; r < 3; r++) x[r] = (fit.width - width[r]) / 2;
  c.setTextDatum(lgfx::baseline_left);
  for (int i = 0; i < count; i++) {
    const PageWord& w = t.words[page.firstWord + i];
    int level = 255;
    if (w.start >= 0) {
      int32_t since = positionMs - w.start;
      if (since < 0) since = 0;
      if (since > FADE_MS) since = FADE_MS;
      level = look.grey + (255 - look.grey) * since / FADE_MS;
    }
    c.setTextColor(c.color888(level, level, level));
    int y = fit.y(middle + (firstRow + w.row - 1) * pitch + LYRIC_FONTS[size].capHeight / 2);
    c.drawString(words[i].c_str(), x[w.row], y);
    x[w.row] += c.textWidth(words[i].c_str()) + space;
  }
  c.setTextSize(1);
  if (icon) {
    const int scale = fit.pixel(3), half = ICON_SIZE * scale / 2;
    drawIcon(c, page.icon, fit.x(120) - half, fit.y(188) - half, scale, clockMs);
  }
}

static void smallText(LovyanGFX& c, const char* text, int y, uint32_t color) {
  const Fit fit(c);
  c.setFont(&fonts::FreeSans9pt7b);
  c.setTextSize(fit.s);
  c.setTextDatum(lgfx::top_center);
  c.setTextColor(color);
  std::string s(text);
  for (size_t at = 0; at <= s.size();) {
    size_t e = s.find('\n', at);
    if (e == std::string::npos) e = s.size();
    c.drawString(s.substr(at, e - at).c_str(), fit.x(120), fit.y(y));
    y += 22;
    at = e + 1;
  }
  c.setTextSize(1);
}

void renderMessage(LovyanGFX& c, const char* title, const char* text) {
  c.fillScreen(0);
  const Fit fit(c);
  c.setFont(&fonts::FreeSansBold12pt7b);
  c.setTextSize(fit.s);
  c.setTextDatum(lgfx::top_center);
  c.setTextColor(c.color888(255, 215, 50));
  c.drawString(title, fit.x(120), fit.y(50));
  smallText(c, text, 92, c.color888(255, 255, 255));
}

void renderSetup(LovyanGFX& c, const char* wifiName, const char* wifiPassword) {
  c.fillScreen(0);
  std::string code = std::string("WIFI:T:WPA;S:") + wifiName + ";P:" + wifiPassword + ";;";
  const Fit fit(c);
  c.fillRect(fit.x(58), fit.y(4), fit.size(124), fit.size(124), c.color888(255, 255, 255));
  c.qrcode(code.c_str(), fit.x(64), fit.y(10), fit.size(112), 4);
  std::string text = std::string("Join Wi-Fi:\n") + wifiName + "\nPassword: " + wifiPassword + "\nthen open 192.168.4.1";
  smallText(c, text.c_str(), 140, c.color888(255, 255, 255));
}
