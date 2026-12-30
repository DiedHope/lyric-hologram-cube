// Lyrics logic: parsing, cleaning, page layout and timing.
// Plain C++ without Arduino code, so it can be tested on a computer.
#pragma once
#include <stdint.h>
#include <functional>
#include <string>
#include <vector>

struct LyricOptions {
  int maxChars = 12;            // characters per row
  int maxRows = 3;              // rows per page
  int msPerChar = 130;          // long lines: smaller = turn the page earlier
  bool hideBackground = true;   // leave out backing vocals in brackets
  bool exactWords = true;       // highlight words if LRCLIB has word timings
  bool onlyWordTimes = false;   // without word timings show a note instead of lyrics
};

typedef std::u32string UText;   // one element per character

struct Mark { int pos; int32_t ms; };
struct Line {
  int32_t ms = 0;
  UText text;
  bool exact = false;           // marks tell when each word starts
  std::vector<Mark> marks;
};

// A finished song: pages of words, stored in a few large blocks.
struct PageWord { int32_t start; uint32_t offset; uint8_t length; uint8_t row; };  // start -1 = always bright
struct Page { int32_t ms; uint32_t firstWord; uint8_t wordCount; uint8_t rowCount; uint8_t notes; int8_t icon; };
struct Timeline {
  std::string chars;            // UTF-8 text of all words
  std::vector<PageWord> words;
  std::vector<Page> pages;
  std::string info;             // what was found, for the setup page
  int pageAt(int32_t ms) const; // index of the page to show, -1 = none yet
  std::string word(const PageWord& w) const { return chars.substr(w.offset, w.length); }
};

struct Track {
  std::string id, title, artist, album;
  int32_t durationMs = 0;
  bool episode = false;
};

struct Entry {                  // one LRCLIB result
  std::string trackName, artistName, synced, plain, lyricsfile;
  float duration = 0;
  bool wordSync = false, instrumental = false;
};

// Network access is handed in. Both return the HTTP status, or a value <= 0 without connection.
typedef std::function<int(const Track&, Entry&)> FetchExact;
typedef std::function<int(const std::string& artist, const std::string& title, std::vector<Entry>&)> FetchSearch;

UText fromUtf8(const std::string& s);
std::string toUtf8(const UText& s);
std::string lowerCase(const std::string& s);
std::string shortTitle(const std::string& title);
std::vector<Line> parseLrc(const std::string& text);
std::vector<Line> parseLyricsfile(const std::string& text);
void makeTimeline(const std::vector<Line>& lines, int32_t songEnd, const LyricOptions& opt, Timeline& out);

// Finds the lyrics and builds the pages. false = no connection, try again later.
bool prepareSong(const Track& track, const LyricOptions& opt, FetchExact exact, FetchSearch search, Timeline& out);
