// Talks to Spotify and LRCLIB in the background and keeps the shared state.
#pragma once
#include <Arduino.h>
#include <memory>
#include "settings.h"

struct NowPlaying {             // a snapshot for drawing
  bool active = false;          // a song is known
  bool playing = false;
  int32_t positionMs = 0;       // including the offset from the settings
  std::shared_ptr<const Timeline> timeline;  // empty = lyrics still loading
  String title, artist;
  String problem;               // something the user has to know
};

enum LoginState { LOGIN_IDLE, LOGIN_BUSY, LOGIN_OK, LOGIN_FAILED };

class Player {
 public:
  void begin(const Settings& settings);         // starts the background tasks
  void update(const Settings& settings);        // after a change on the setup page
  NowPlaying now();
  void pause(bool on);                          // during an update
  void login(const String& code);               // code from Spotify's redirect address
  LoginState loginState(String& message);
  bool takeNewToken(String& token, uint32_t& loginTime, bool& changed);  // true = save it

 private:
  static void spotifyTask(void* self);
  static void lyricsTask(void* self);
  void spotifyLoop();
  void lyricsLoop();
};

extern Player player;
String urlEncode(const String& s);
