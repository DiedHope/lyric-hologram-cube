#include "lyrics_core.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include "compose.h"
#include "keywords.h"

// ---------- Characters ----------
UText fromUtf8(const std::string& s) {
  UText out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size();) {
    uint8_t c = s[i];
    int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (!n || i + n > s.size()) { i++; continue; }  // broken byte
    char32_t cp = n == 1 ? c : c & (0x7F >> n);
    bool ok = true;
    for (int k = 1; k < n; k++) {
      uint8_t d = s[i + k];
      if ((d & 0xC0) != 0x80) { ok = false; break; }
      cp = (cp << 6) | (d & 0x3F);
    }
    if (!ok) { i++; continue; }
    i += n;
    if (cp >= 0x300 && cp <= 0x36F && !out.empty()) {  // letter + accent as two characters
      char32_t joined = 0;
      for (size_t k = 0; k < sizeof(COMPOSE) / sizeof(COMPOSE[0]); k++)
        if (COMPOSE[k].base == out.back() && COMPOSE[k].accent == cp) joined = COMPOSE[k].result;
      if (joined) { out.back() = joined; continue; }
    }
    out.push_back(cp);
  }
  return out;
}

static void appendUtf8(std::string& out, char32_t c) {
  if (c < 0x80) out += (char)c;
  else if (c < 0x800) { out += (char)(0xC0 | c >> 6); out += (char)(0x80 | (c & 0x3F)); }
  else if (c < 0x10000) { out += (char)(0xE0 | c >> 12); out += (char)(0x80 | (c >> 6 & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
  else { out += (char)(0xF0 | c >> 18); out += (char)(0x80 | (c >> 12 & 0x3F)); out += (char)(0x80 | (c >> 6 & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
}

std::string toUtf8(const UText& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); i++) appendUtf8(out, s[i]);
  return out;
}

static bool isSpace(char32_t c) {
  return (c >= 9 && c <= 13) || (c >= 0x1C && c <= 0x20) || c == 0x85 || c == 0xA0 || c == 0x1680 ||
         (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

static bool isLetter(char32_t c) {  // letters and digits
  if (c < 0x80) return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
  if (c < 0xC0) return c == 0xAA || c == 0xB5 || c == 0xBA;
  return c != 0xD7 && c != 0xF7 && !(c >= 0x2000 && c < 0x2C00) && !(c >= 0x3000 && c < 0x3005) && !(c >= 0xFE00 && c < 0xFE10) && c < 0x1F000;
}

static char32_t lower(char32_t c) {
  if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7)) return c + 32;
  if (c == 0x178) return 0xFF;
  if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c & 1) ? c + 1 : c;
  if (c >= 0x100 && c <= 0x177 && c != 0x130 && c != 0x131 && c != 0x138) return c | 1;
  if (c >= 0x410 && c <= 0x42F) return c + 32;  // Cyrillic
  if (c >= 0x391 && c <= 0x3A9) return c + 32;  // Greek
  return c;
}

static UText lowerText(UText s) {
  for (size_t i = 0; i < s.size(); i++) s[i] = lower(s[i]);
  return s;
}
std::string lowerCase(const std::string& s) { return toUtf8(lowerText(fromUtf8(s))); }

static bool byteSpace(char c) { return c == ' ' || (c >= 9 && c <= 13); }
static std::string strip(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && byteSpace(s[a])) a++;
  while (b > a && byteSpace(s[b - 1])) b--;
  return s.substr(a, b - a);
}
static bool blank(const UText& s) {
  for (size_t i = 0; i < s.size(); i++) if (!isSpace(s[i])) return false;
  return true;
}
static bool digits(const std::string& s) {
  if (s.empty() || s.size() > 9) return false;
  for (size_t i = 0; i < s.size(); i++) if (s[i] < '0' || s[i] > '9') return false;
  return true;
}
static bool nextLine(const std::string& s, size_t& at, std::string& line) {
  if (at >= s.size()) return false;
  size_t e = s.find_first_of("\r\n", at);
  if (e == std::string::npos) e = s.size();
  line = s.substr(at, e - at);
  at = e + 1;
  if (e + 1 < s.size() && s[e] == '\r' && s[e + 1] == '\n') at++;
  return true;
}

// ---------- LRC format ----------
struct Chunk { std::string text; int32_t ms; };

// Joins [(word, ms), ...]. Returns false if the timings are unusable.
static bool joinChunks(const std::vector<Chunk>& chunks, UText& text, std::vector<Mark>& marks) {
  bool sorted = true;
  text.clear();
  marks.clear();
  for (size_t i = 0; i < chunks.size(); i++) {
    Mark m = {(int)text.size(), chunks[i].ms};
    if (!marks.empty() && marks.back().ms > m.ms) sorted = false;
    marks.push_back(m);
    text += fromUtf8(chunks[i].text);
  }
  if (!sorted) marks.clear();
  return sorted;
}

// Reads a time like [01:02.34] or <01:02.34> at position i and moves i behind it.
static bool readStamp(const std::string& s, size_t& i, char open, char close, int32_t& ms) {
  size_t p = i;
  if (p >= s.size() || s[p] != open) return false;
  p++;
  int32_t minutes = 0, seconds = 0, fraction = 0, scale = 100;
  size_t start = p;
  while (p < s.size() && s[p] >= '0' && s[p] <= '9') minutes = minutes * 10 + (s[p++] - '0');
  if (p == start || p - start > 4 || p >= s.size() || s[p] != ':') return false;
  start = ++p;
  while (p < s.size() && s[p] >= '0' && s[p] <= '9') seconds = seconds * 10 + (s[p++] - '0');
  if (p == start || p - start > 4) return false;
  if (p < s.size() && s[p] == '.') {
    start = ++p;
    while (p < s.size() && s[p] >= '0' && s[p] <= '9') {
      if (scale) fraction += (s[p] - '0') * scale;
      else if (p - start == 3 && s[p] >= '5') fraction++;
      scale /= 10;
      p++;
    }
    if (p == start) return false;
  }
  if (p >= s.size() || s[p] != close) return false;
  ms = minutes * 60000 + seconds * 1000 + fraction;
  i = p + 1;
  return true;
}

static bool byTime(const Line& a, const Line& b) { return a.ms < b.ms; }

std::vector<Line> parseLrc(const std::string& text) {
  std::vector<Line> lines;
  std::string raw;
  for (size_t at = 0; nextLine(text, at, raw);) {
    raw = strip(raw);
    std::vector<int32_t> stamps;
    size_t i = 0;
    int32_t ms;
    while (readStamp(raw, i, '[', ']', ms)) {
      stamps.push_back(ms);
      while (i < raw.size() && byteSpace(raw[i])) i++;
    }
    if (stamps.empty()) continue;
    std::vector<Chunk> chunks;
    Chunk part = {"", stamps[0]};
    bool timed = false;
    while (i <= raw.size()) {
      size_t j = i;
      if (i < raw.size() && readStamp(raw, j, '<', '>', ms)) {
        if (timed || !strip(part.text).empty()) chunks.push_back(part);
        part.text.clear();
        part.ms = ms;
        timed = true;
        i = j;
      } else {
        if (i < raw.size()) part.text += raw[i];
        i++;
      }
    }
    if (timed || !strip(part.text).empty()) chunks.push_back(part);
    Line line;
    bool ok = joinChunks(chunks, line.text, line.marks);
    line.exact = timed && ok && stamps.size() == 1;
    if (!line.exact) line.marks.clear();
    for (size_t k = 0; k < stamps.size(); k++) {
      line.ms = stamps[k];
      lines.push_back(line);
    }
  }
  std::stable_sort(lines.begin(), lines.end(), byTime);
  return lines;
}

// ---------- Lyricsfile format (a small part of YAML) ----------
static int hexValue(const std::string& s, size_t at, int count) {
  int v = 0;
  if (at + count > s.size()) return -1;
  for (int k = 0; k < count; k++) {
    char c = s[at + k];
    int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (d < 0) return -1;
    v = v * 16 + d;
  }
  return v;
}

static std::string yamlValue(const std::string& input) {
  std::string raw = strip(input), out;
  if (raw.size() >= 2 && raw[0] == '"' && raw[raw.size() - 1] == '"') {
    int high = 0;
    for (size_t i = 1; i + 1 < raw.size(); i++) {
      if (raw[i] != '\\') { out += raw[i]; continue; }
      char c = raw[++i];
      if (c == 'n' || c == 't' || c == 'r' || c == ' ') out += ' ';
      else if (c == 'u' || c == 'x') {
        int count = c == 'u' ? 4 : 2, v = hexValue(raw, i + 1, count);
        if (v < 0) continue;
        i += count;
        if (v >= 0xD800 && v < 0xDC00) { high = v; continue; }
        if (v >= 0xDC00 && v < 0xE000) { if (high) appendUtf8(out, 0x10000 + ((high - 0xD800) << 10) + (v - 0xDC00)); high = 0; }
        else appendUtf8(out, v);
      } else out += c;
    }
    return out;
  }
  if (raw.size() >= 2 && raw[0] == '\'') {
    for (size_t i = 1; i + 1 < raw.size(); i++) {
      out += raw[i];
      if (raw[i] == '\'' && i + 2 < raw.size() && raw[i + 1] == '\'') i++;
    }
    return out;
  }
  if (!raw.empty() && (raw[0] == '|' || raw[0] == '>')) {
    size_t i = 1;
    if (i < raw.size() && (raw[i] == '+' || raw[i] == '-')) i++;
    if (i < raw.size() && byteSpace(raw[i])) return strip(raw.substr(i));
  }
  return raw;
}

struct YamlItem {
  std::string value[3];  // text, start_ms, end_ms
  std::vector<YamlItem> words;
};

std::vector<Line> parseLyricsfile(const std::string& text) {
  static const char* KEYS[] = {"text", "start_ms", "end_ms", "words"};
  std::vector<YamlItem> items;
  bool inside = false, onWord = false, hasTarget = false;
  int lineCol = -1, lastKey = -1, lastCol = 0;
  std::string raw;
  for (size_t at = 0; nextLine(text, at, raw);) {
    if (strip(raw).empty()) continue;
    char c0 = raw[0];
    if ((c0 >= 'a' && c0 <= 'z') || (c0 >= 'A' && c0 <= 'Z') || c0 == '_') {  // new top-level section
      inside = raw.compare(0, 6, "lines:") == 0;
      lastKey = -1;
      continue;
    }
    if (!inside) continue;

    size_t i = 0;
    bool dash = false;
    while (i < raw.size() && byteSpace(raw[i])) i++;
    if (i + 1 < raw.size() && raw[i] == '-' && byteSpace(raw[i + 1])) {
      dash = true;
      i++;
      while (i < raw.size() && byteSpace(raw[i])) i++;
    }
    int key = -1, col = (int)i;
    std::string value;
    for (int k = 0; k < 4 && key < 0; k++) {
      size_t n = strlen(KEYS[k]);
      if (raw.compare(i, n, KEYS[k]) == 0 && i + n < raw.size() && raw[i + n] == ':' &&
          (i + n + 1 == raw.size() || byteSpace(raw[i + n + 1]))) {
        key = k;
        value = raw.substr(i + n + 1);
      }
    }
    if (key >= 0 && lineCol < 0) lineCol = col;

    if (key >= 0 && dash) {  // new line or new word
      hasTarget = true;
      if (col == lineCol) { items.push_back(YamlItem()); onWord = false; }
      else if (!items.empty()) { items.back().words.push_back(YamlItem()); onWord = true; }
      else hasTarget = false;
    } else if (key >= 0 && col == lineCol && !items.empty()) {
      onWord = false;
      hasTarget = true;
    } else if (key < 0 || !hasTarget || (lastKey >= 0 && col > lastCol)) {
      if (lastKey >= 0 && hasTarget) {  // continuation of a long text
        YamlItem& t = onWord ? items.back().words.back() : items.back();
        t.value[lastKey] += " " + strip(raw);
      }
      continue;
    }
    lastKey = -1;
    if (key < 3 && hasTarget) {
      YamlItem& t = onWord ? items.back().words.back() : items.back();
      t.value[key] = value;
      lastKey = key;
      lastCol = col;
    }
  }

  std::vector<Line> lines;
  std::vector<int32_t> ends;
  std::vector<std::pair<int32_t, size_t> > order;
  for (size_t n = 0; n < items.size(); n++) {
    YamlItem& item = items[n];
    std::string start = strip(item.value[1]), end = strip(item.value[2]);
    if (!digits(start)) continue;
    Line line;
    line.ms = atoi(start.c_str());
    std::string body = yamlValue(item.value[0]);
    line.text = fromUtf8(body);
    bool usable = !item.words.empty();
    for (size_t k = 0; k < item.words.size(); k++) usable = usable && digits(strip(item.words[k].value[1]));
    if (usable) {
      std::vector<Chunk> chunks;
      bool spaces = false;
      for (size_t k = 0; k < item.words.size(); k++) {
        Chunk c = {yamlValue(item.words[k].value[0]), atoi(strip(item.words[k].value[1]).c_str())};
        for (size_t j = 0; j < c.text.size(); j++) spaces = spaces || byteSpace(c.text[j]);
        chunks.push_back(c);
      }
      if (!spaces && strip(body).find(' ') != std::string::npos)
        for (size_t k = 0; k < chunks.size(); k++) chunks[k].text += " ";
      UText joined;
      line.exact = joinChunks(chunks, joined, line.marks);
      if (line.exact || line.text.empty()) line.text = joined;
    }
    order.push_back(std::make_pair(line.ms, lines.size()));
    lines.push_back(line);
    ends.push_back(digits(end) ? atoi(end.c_str()) : 0);
  }
  std::sort(order.begin(), order.end());

  std::vector<Line> result;
  for (size_t i = 0; i < order.size(); i++) {
    result.push_back(lines[order[i].second]);
    int32_t end = ends[order[i].second];
    if (end && i + 1 < order.size() && order[i + 1].first - end > 4000) {
      Line pause;  // longer break: show a note
      pause.ms = end;
      result.push_back(pause);
    }
  }
  return result;
}

// ---------- Cleaning and layout ----------
struct Word { UText text; int pos; };
struct TimedWord { UText text; int32_t ms; };

// Removes backing vocals in brackets.
static std::vector<Word> cleanWords(UText text, const LyricOptions& opt) {
  if (opt.hideBackground) {
    for (bool changed = true; changed;) {  // nested brackets too
      changed = false;
      for (size_t i = 0; i < text.size(); i++) {
        char32_t open = text[i], close = open == U'(' ? U')' : open == U'[' ? U']' : 0;
        if (!close) continue;
        size_t j = i + 1;
        while (j < text.size() && text[j] != open && text[j] != close) j++;
        if (j < text.size() && text[j] == close) {
          for (size_t k = i; k <= j; k++) text[k] = U' ';  // positions stay the same
          changed = true;
          i = j;
        }
      }
    }
    size_t open = text.find_first_of(U"([");  // bracket without an end
    if (open != UText::npos) for (size_t k = open; k < text.size(); k++) text[k] = U' ';
    size_t close = text.find_last_of(U")]");  // bracket without a start
    if (close != UText::npos) for (size_t k = 0; k <= close; k++) text[k] = U' ';
  }
  std::vector<Word> words;
  for (size_t i = 0; i < text.size();) {
    if (isSpace(text[i])) { i++; continue; }
    size_t j = i;
    while (j < text.size() && !isSpace(text[j])) j++;
    Word w = {text.substr(i, j - i), (int)i};
    if (!words.empty() && w.text.find_first_not_of(U",.!?;:") == UText::npos) words.back().text += w.text;
    else words.push_back(w);
    i = j;
  }
  while (!words.empty()) {
    UText& last = words.back().text;
    size_t end = last.find_last_not_of(U",;");
    if (end != UText::npos) { last.resize(end + 1); break; }
    words.pop_back();
  }
  return words;
}

// Splits a word that is too long for one row.
static std::vector<UText> splitWord(UText word, int maxChars) {
  std::vector<UText> parts;
  while ((int)word.size() > maxChars) {
    int cut = 0;
    for (int k = maxChars - 1; k >= 1 && !cut; k--) if (word[k] == U'-') cut = k + 1;  // existing hyphen
    if (cut) parts.push_back(word.substr(0, cut));
    else {
      cut = std::min(maxChars - 1, (int)word.size() - 3);  // no leftover of 1-2 characters
      parts.push_back(word.substr(0, cut) + U"-");
    }
    word = word.substr(cut);
  }
  parts.push_back(word);
  return parts;
}

// Gives every word a start time.
static std::vector<TimedWord> timeWords(const std::vector<Word>& words, int32_t start, int32_t end, const Line* exact, const LyricOptions& opt) {
  std::vector<int64_t> times;
  const int64_t perChar = opt.msPerChar;
  if (exact) {  // several words within one mark are spread evenly
    const std::vector<Mark>& marks = exact->marks;
    for (size_t n = 0; n < words.size(); n++) {
      int pos = words[n].pos;
      size_t i = 0;
      for (size_t k = 0; k < marks.size(); k++) if (marks[k].pos <= pos) i = k;
      int64_t p0 = marks[i].pos, t0 = marks[i].ms, p1, t1;
      if (pos == p0) { times.push_back(t0); continue; }
      if (i + 1 < marks.size()) { p1 = marks[i + 1].pos; t1 = marks[i + 1].ms; }
      else { p1 = words.back().pos + (int)words.back().text.size(); t1 = end; }
      int64_t limit = t0 + (pos - p0) * perChar;
      times.push_back(std::min(limit, t0 + std::max<int64_t>(0, t1 - t0) * (pos - p0) / std::max<int64_t>(1, p1 - p0)));
    }
  } else {  // estimated from word length
    int64_t total = 0, done = 0;
    for (size_t n = 0; n < words.size(); n++) total += words[n].text.size() + 1;
    int64_t length = std::min<int64_t>(end - start, total * perChar);
    for (size_t n = 0; n < words.size(); n++) {
      times.push_back(start + length * done / total);
      done += words[n].text.size() + 1;
    }
  }
  std::vector<TimedWord> timed;
  for (size_t n = 0; n < words.size(); n++) {
    int64_t following = n + 1 < words.size() ? times[n + 1] : end;
    int64_t length = std::max<int64_t>(0, std::min<int64_t>(following - times[n], words[n].text.size() * perChar));
    std::vector<UText> parts = splitWord(words[n].text, opt.maxChars);
    for (size_t k = 0; k < parts.size(); k++) {
      TimedWord t = {parts[k], (int32_t)(times[n] + length * (int64_t)k / (int64_t)parts.size())};
      timed.push_back(t);
    }
  }
  return timed;
}

// Row number of each word from start to end; returns the number of rows.
static int wrapRows(const std::vector<TimedWord>& w, size_t start, size_t end, int maxChars, std::vector<uint8_t>* rows) {
  int count = 0, length = 0;
  for (size_t i = start; i < end; i++) {
    int n = (int)w[i].text.size();
    if (count && length + 1 + n <= maxChars) length += 1 + n;
    else { count++; length = n; }
    if (rows) rows->push_back(count - 1);
  }
  return count;
}

// Splits a lyric line into as few, evenly filled pages as possible. Returns the first word of each page.
static std::vector<size_t> pageStarts(const std::vector<TimedWord>& w, const LyricOptions& opt) {
  struct Best { int count; int64_t cost; size_t from; };
  std::vector<Best> best(1, Best{0, 0, 0});
  for (size_t end = 1; end <= w.size(); end++) {
    Best choice = {1 << 30, 0, 0};
    int64_t size = 0;
    char32_t last = w[end - 1].text[w[end - 1].text.size() - 1];
    int bonus = UText(U",;.!?").find(last) != UText::npos ? 150 : 0;  // prefer breaks at punctuation
    for (size_t start = end; start-- > 0;) {
      if (wrapRows(w, start, end, opt.maxChars, nullptr) > opt.maxRows) break;
      size += w[start].text.size() + 1;
      Best b = {best[start].count + 1, best[start].cost + size * size - bonus, start};
      if (b.count < choice.count || (b.count == choice.count && b.cost < choice.cost)) choice = b;
    }
    best.push_back(choice);
  }
  std::vector<size_t> starts;
  for (size_t at = w.size(); at > 0; at = best[at].from) starts.insert(starts.begin(), best[at].from);
  return starts;
}

static void addNotes(Timeline& out, int32_t ms, int count) {
  Page p = {ms, (uint32_t)out.words.size(), 0, 0, (uint8_t)count, -1};
  out.pages.push_back(p);
}

// ---------- Pictures ----------
static bool matches(const std::string& word, const char* list) {
  while (*list) {
    const char* end = strchr(list, ' ');
    size_t n = end ? end - list : strlen(list);
    bool open = n && list[n - 1] == '*';
    size_t m = open ? n - 1 : n;
    if (word.size() >= m && word.compare(0, m, list, m) == 0 && (open || word.size() == m)) return true;
    if (!end) return false;
    list = end + 1;
  }
  return false;
}

static int findIcon(const std::vector<Word>& words) {
  const int count = sizeof(KEYWORDS) / sizeof(KEYWORDS[0]);
  int found = -1;
  for (size_t n = 0; n < words.size(); n++) {
    UText plain = lowerText(words[n].text);
    size_t i = 0;
    while (i < plain.size()) {  // "fire-dance" counts as two words, "sun's" as sun
      while (i < plain.size() && !isLetter(plain[i])) i++;
      size_t j = i;
      while (j < plain.size() && isLetter(plain[j])) j++;
      std::string w = toUtf8(plain.substr(i, j - i));
      for (int k = 0; k < count && !w.empty(); k++) {
        if (!matches(w, KEYWORDS[k].words)) continue;
        if (k == 0) return KEYWORDS[0].icon;                    // broken heart always wins
        if (found < 0 || found == count - 1) found = k;         // the plain heart gives way
        break;
      }
      i = j;
    }
  }
  return found < 0 ? -1 : KEYWORDS[found].icon;
}

// ---------- Timeline ----------
int Timeline::pageAt(int32_t ms) const {
  int low = 0, high = (int)pages.size();
  while (low < high) {
    int mid = (low + high) / 2;
    if (pages[mid].ms <= ms) low = mid + 1; else high = mid;
  }
  return low - 1;
}

void makeTimeline(const std::vector<Line>& lines, int32_t songEnd, const LyricOptions& opt, Timeline& out) {
  struct Clean { const Line* line; std::vector<Word> words; };
  std::vector<Clean> cleaned;
  for (size_t i = 0; i < lines.size(); i++) {
    Clean c = {&lines[i], cleanWords(lines[i].text, opt)};
    if (c.words.empty() && !blank(lines[i].text)) continue;  // backing vocals only: the previous page stays
    cleaned.push_back(c);
  }
  if (!cleaned.empty() && cleaned[0].line->ms > 1500) addNotes(out, 0, 1);  // intro

  for (size_t i = 0; i < cleaned.size(); i++) {
    const std::vector<Word>& words = cleaned[i].words;
    const int32_t ms = cleaned[i].line->ms;
    const int32_t end = i + 1 < cleaned.size() ? cleaned[i + 1].line->ms : std::max(ms, songEnd);
    const Line* exact = opt.exactWords && cleaned[i].line->exact && !cleaned[i].line->marks.empty() ? cleaned[i].line : nullptr;
    bool sung = false;
    for (size_t n = 0; n < words.size(); n++)
      for (size_t k = 0; k < words[n].text.size(); k++) sung = sung || isLetter(words[n].text[k]);
    if (!sung) { addNotes(out, ms, 1); continue; }

    std::vector<TimedWord> timed = timeWords(words, ms, end, exact, opt);
    std::vector<size_t> starts = pageStarts(timed, opt);
    const int icon = findIcon(words);
    for (size_t p = 0; p < starts.size(); p++) {
      size_t a = starts[p], b = p + 1 < starts.size() ? starts[p + 1] : timed.size();
      std::vector<uint8_t> rows;
      Page page = {p == 0 ? ms : std::min(timed[a].ms, end), (uint32_t)out.words.size(), (uint8_t)(b - a), 0, 0, (int8_t)icon};
      page.rowCount = (uint8_t)wrapRows(timed, a, b, opt.maxChars, &rows);
      for (size_t n = a; n < b; n++) {
        std::string s = toUtf8(timed[n].text);
        PageWord w = {exact ? timed[n].ms : -1, (uint32_t)out.chars.size(), (uint8_t)s.size(), rows[n - a]};
        out.chars += s;
        out.words.push_back(w);
      }
      out.pages.push_back(page);
    }
    // Long break before the next line: show the note after ample reading time
    int32_t length = 0;
    for (size_t n = 0; n < words.size(); n++) length += words[n].text.size() + 1;
    int32_t quiet = std::max(timed.back().ms + 3000, ms + std::max<int32_t>(5000, length * 250));
    if (end - quiet > 4000) addNotes(out, quiet, 1);
  }
}

// ---------- Choosing the best LRCLIB entry ----------
std::string shortTitle(const std::string& title) {  // drops "- Remastered 2011" or "(feat. ...)"
  std::string low = lowerCase(title);
  if (low.size() != title.size()) low = title;
  size_t cut = title.size();
  for (size_t i = 0; i < title.size() && cut == title.size(); i++) {
    size_t j = i;
    while (j < title.size() && byteSpace(title[j])) j++;
    if (j > i && j + 1 < title.size() && title[j] == '-' && byteSpace(title[j + 1])) cut = i;
    if (j < title.size() && (title[j] == '(' || title[j] == '[') &&
        (low.compare(j + 1, 4, "feat") == 0 || low.compare(j + 1, 4, "with") == 0 || low.compare(j + 1, 8, "remaster") == 0)) cut = i;
  }
  return cut ? title.substr(0, cut) : title;
}

static std::string lineKey(const UText& text) {
  UText low = lowerText(text), out;
  for (size_t i = 0; i < low.size(); i++) {
    if (isLetter(low[i])) out += low[i];
    else if (!out.empty() && out.back() != U' ') out += U' ';
  }
  if (!out.empty() && out.back() == U' ') out.resize(out.size() - 1);
  return toUtf8(out);
}

typedef std::vector<std::pair<std::string, int32_t> > Starts;
static Starts lineStarts(const std::vector<Line>& lines) {
  Starts s;
  for (size_t i = 0; i < lines.size(); i++) {
    std::string k = lineKey(lines[i].text);
    if (!k.empty()) s.push_back(std::make_pair(k, lines[i].ms));
  }
  return s;
}

// Do both belong to the same recording? Then their lines start alike.
static bool sameTiming(const Starts& lines, const Starts& reference) {
  std::vector<int32_t> gaps;
  for (size_t i = 0; i < lines.size(); i++) {
    int32_t gap = -1;
    for (size_t k = 0; k < reference.size(); k++)
      if (reference[k].first == lines[i].first) {
        int32_t d = std::abs(reference[k].second - lines[i].second);
        if (gap < 0 || d < gap) gap = d;
      }
    if (gap >= 0) gaps.push_back(gap);
  }
  if (gaps.size() < std::max<size_t>(1, std::min<size_t>(3, reference.size()))) return false;
  std::sort(gaps.begin(), gaps.end());
  return gaps[gaps.size() / 2] <= 300;
}

// Picks the entry whose timing is confirmed by most other entries.
static int mostCommonTiming(const std::vector<Entry>& entries, std::vector<Line>& best) {
  std::vector<Starts> starts;
  std::vector<size_t> source;
  best.clear();
  for (size_t i = 0; i < entries.size(); i++) {
    bool copy = entries[i].synced.empty();
    for (size_t k = 0; k < source.size(); k++) copy = copy || entries[source[k]].synced == entries[i].synced;
    if (copy) continue;
    std::vector<Line> lines = parseLrc(entries[i].synced);
    if (lines.empty()) continue;
    starts.push_back(lineStarts(lines));
    source.push_back(i);
  }
  int winner = -1, most = -1;
  for (size_t i = 0; i < starts.size(); i++) {
    int votes = 0;
    for (size_t k = 0; k < starts.size(); k++) votes += sameTiming(starts[k], starts[i]);
    if (votes > most) { most = votes; winner = (int)i; }  // the first one wins a tie
  }
  if (winner >= 0) best = parseLrc(entries[source[winner]].synced);
  return (int)starts.size();
}

static bool anyExact(const std::vector<Line>& lines) {
  for (size_t i = 0; i < lines.size(); i++) if (lines[i].exact) return true;
  return false;
}

static std::string describe(const std::vector<Line>& lines, const LyricOptions& opt) {
  int total = 0, exact = 0;
  for (size_t i = 0; i < lines.size(); i++) {
    if (!blank(lines[i].text)) total++;
    if (opt.exactWords && lines[i].exact) exact++;
  }
  std::string s = std::to_string(total) + " lines, ";
  return exact ? s + std::to_string(exact) + " with exact word timings" : s + "no word timings";
}

static bool near(const Entry& e, int seconds, int limit) {
  float d = e.duration - seconds;
  return d <= limit && d >= -limit;
}

bool prepareSong(const Track& track, const LyricOptions& opt, FetchExact exact, FetchSearch search, Timeline& out) {
  out = Timeline();
  if (track.episode) { out.info = "podcast, no lyrics"; return true; }
  const int seconds = (track.durationMs + 500) / 1000;
  const std::string title = shortTitle(track.title);
  std::vector<Entry> hits;
  std::vector<Entry> found;
  Entry first;
  int status = exact(track, first);
  if (status <= 0) return false;
  if (status == 200) hits.push_back(first);

  if (hits.empty() || (hits[0].synced.empty() && !hits[0].instrumental)) {
    status = search(track.artist, title, found);
    if (status <= 0) return false;
    if (status == 200) {
      for (size_t i = 0; i < found.size(); i++) if (near(found[i], seconds, 3)) hits.push_back(found[i]);
    } else if (status != 404 && hits.empty()) return false;
  }

  std::vector<Line> reference;
  int compared = mostCommonTiming(hits, reference);
  if (!reference.empty() && !(opt.exactWords && hits[0].wordSync)) {
    // More entries for the same song: maybe with word timings or better timing
    found.clear();
    if (search(track.artist, title, found) == 200) {
      const std::string wantTitle = lowerCase(title), wantArtist = lowerCase(track.artist);
      for (size_t i = 0; i < found.size(); i++)
        if (near(found[i], seconds, 2) && lowerCase(shortTitle(found[i].trackName)) == wantTitle &&
            lowerCase(found[i].artistName) == wantArtist) hits.push_back(found[i]);
      compared = mostCommonTiming(hits, reference);
    }
  }

  std::vector<Line> lines;
  if (opt.exactWords) {
    const Starts wanted = lineStarts(reference);
    for (size_t i = 0; i < hits.size() && lines.empty(); i++) {
      if (!hits[i].wordSync) continue;
      std::vector<Line> candidate = parseLyricsfile(hits[i].lyricsfile);
      if (anyExact(candidate) && (i == 0 || reference.empty() || sameTiming(lineStarts(candidate), wanted))) lines.swap(candidate);
    }
  }
  if (!lines.empty()) out.info = describe(lines, opt);
  else if (!reference.empty()) {
    lines.swap(reference);
    out.info = describe(lines, opt) + (compared > 1 ? ", " + std::to_string(compared) + " entries compared" : "");
  } else {
    bool instrumental = false, plain = false;
    for (size_t i = 0; i < hits.size(); i++) {
      instrumental = instrumental || hits[i].instrumental;
      plain = plain || !hits[i].plain.empty();
    }
    addNotes(out, 0, instrumental || !plain ? 3 : 1);
    out.info = instrumental ? "instrumental, no lyrics" : plain ? "lyrics exist, but without timing" : "no lyrics found";
    return true;
  }
  if (opt.exactWords && opt.onlyWordTimes && !anyExact(lines)) addNotes(out, 0, 1);
  else makeTimeline(lines, track.durationMs, opt, out);
  return true;
}
