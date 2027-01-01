#include "player.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <base64.h>
#include <esp_timer.h>
#include <time.h>
#include "config.h"

#define ARDUINOJSON_STRING_LENGTH_SIZE 4  // lyrics can be longer than 64 KB
#include <ArduinoJson.h>

Player player;

// ---------- Helpers ----------
struct PsramAllocator : ArduinoJson::Allocator {
  void* allocate(size_t n) override { return ps_malloc(n); }
  void deallocate(void* p) override { free(p); }
  void* reallocate(void* p, size_t n) override { return ps_realloc(p, n); }
};
static PsramAllocator psram;

struct Lock {
  SemaphoreHandle_t handle;
  explicit Lock(SemaphoreHandle_t h) : handle(h) { xSemaphoreTake(handle, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(handle); }
};

static int64_t nowMs() { return esp_timer_get_time() / 1000; }

String urlEncode(const String& s) {
  static const char* HEX_DIGITS = "0123456789ABCDEF";
  String out;
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out += (char)c;
    else { out += '%'; out += HEX_DIGITS[c >> 4]; out += HEX_DIGITS[c & 15]; }
  }
  return out;
}

// ---------- HTTPS ----------
extern const uint8_t caBundle[] asm("_binary_x509_crt_bundle_start");  // root certificates from the ESP32 core
static SemaphoreHandle_t connectLock;  // one TLS handshake at a time saves memory

class BodySink : public Stream {
 public:
  std::string body;
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* data, size_t n) override {
    if (body.size() + n > 1500000) return 0;
    if (body.capacity() < body.size() + n) body.reserve((body.size() + n) * 2);
    body.append((const char*)data, n);
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};

struct Reply {
  int status = 0;        // <= 0 = no connection
  int retryAfter = 0;
  int64_t middleMs = 0;  // moment in the middle of the request
  std::string body;
};

// Keeps the connection open between requests, so asking Spotify stays quick.
class Connection {
 public:
  void begin() {
    client.setCACertBundle(caBundle);
    client.setHandshakeTimeout(15);
  }
  Reply send(const String& url, const String& authorization, const String* form = nullptr) {
    Reply reply;
    int from = url.indexOf("//") + 2;
    String host = url.substring(from, url.indexOf('/', from));
    for (int attempt = 0; attempt < 2; attempt++) {
      http.setReuse(true);
      http.setTimeout(15000);
      http.setUserAgent(USER_AGENT);
      if (!http.begin(client, url)) return reply;
      const bool reused = client.connected();
      if (!reused) {
        Lock lock(connectLock);
        if (!client.connect(host.c_str(), 443, 8000)) { http.end(); client.stop(); return reply; }
      }
      if (authorization.length()) http.addHeader("Authorization", authorization);
      const char* wanted[] = {"Retry-After"};
      http.collectHeaders(wanted, 1);
      const int64_t started = nowMs();
      int status;
      if (form) {
        http.addHeader("Content-Type", "application/x-www-form-urlencoded");
        status = http.POST(*form);
      } else status = http.GET();
      reply.middleMs = (started + nowMs()) / 2;
      if (status <= 0) {               // the server closed the old connection: try once more
        http.end();
        client.stop();
        if (reused) continue;
        return reply;
      }
      reply.retryAfter = http.header("Retry-After").toInt();
      if (status != 204) {
        BodySink sink;
        int length = http.writeToStream(&sink);
        if (length < 0) { http.end(); client.stop(); return reply; }  // incomplete answer
        reply.body.swap(sink.body);
      }
      http.end();
      reply.status = status;
      return reply;
    }
    return reply;
  }
  void close() { client.stop(); }

 private:
  WiFiClientSecure client;
  HTTPClient http;
};

static Connection spotifyApi, spotifyLogin, lrclib;

// ---------- Shared state ----------
struct Song {
  Track track;
  std::shared_ptr<const Timeline> timeline;
  int64_t retryAt = 0;
};

static SemaphoreHandle_t stateLock;
static Settings cfg;                                // copy for the background tasks
static uint32_t generation = 0;                     // counts changes of the settings
static std::vector<std::shared_ptr<Song> > songs;   // current, next and recent songs
static std::shared_ptr<Song> current;
static volatile bool paused = false;
static bool playing = false;
static double progressMs = 0;
static int64_t polledAt = 0;
static String problem;
static String loginCode, loginMessage;
static LoginState loginResult = LOGIN_IDLE;
static bool tokenChanged = false, tokenFromLogin = false;

// Call with the lock held. Returns the entry for a song and orders its lyrics if needed.
static std::shared_ptr<Song> want(const Track& track) {
  for (size_t i = 0; i < songs.size(); i++)
    if (songs[i]->track.id == track.id) {
      std::shared_ptr<Song> song = songs[i];
      songs.erase(songs.begin() + i);
      songs.push_back(song);
      return song;
    }
  std::shared_ptr<Song> song = std::make_shared<Song>();
  song->track = track;
  songs.push_back(song);
  for (size_t i = 0; songs.size() > 4 && i < songs.size();) {
    if (songs[i] == current || songs[i] == song) i++;
    else songs.erase(songs.begin() + i);
  }
  return song;
}

static Track readTrack(JsonObjectConst item) {
  Track t;
  t.title = item["name"] | "";
  t.id = item["id"] | "";
  if (t.id.empty()) t.id = item["uri"] | t.title.c_str();
  t.episode = item["type"] == "episode";
  t.durationMs = item["duration_ms"] | 0;
  t.artist = item["artists"][0]["name"] | "";
  t.album = item["album"]["name"] | "";
  return t;
}

static void trackFilter(JsonObject f) {
  f["name"] = f["id"] = f["uri"] = f["type"] = f["duration_ms"] = true;
  f["artists"][0]["name"] = true;
  f["album"]["name"] = true;
}

// ---------- Spotify ----------
enum TokenResult { TOKEN_OK, TOKEN_LATER, TOKEN_REJECTED };

static TokenResult requestToken(const String& form, String& access) {
  String id, secret;
  { Lock l(stateLock); id = cfg.clientId; secret = cfg.clientSecret; }
  Reply r = spotifyLogin.send("https://accounts.spotify.com/api/token", "Basic " + base64::encode(id + ":" + secret), &form);
  spotifyLogin.close();
  if (r.status <= 0) return TOKEN_LATER;
  JsonDocument doc(&psram);
  deserializeJson(doc, r.body);
  if (r.status == 200) {
    access = doc["access_token"] | "";
    String refresh = doc["refresh_token"] | "";
    Lock l(stateLock);
    if (refresh.length() && refresh != cfg.refreshToken) { cfg.refreshToken = refresh; tokenChanged = true; }
    return access.length() ? TOKEN_OK : TOKEN_LATER;
  }
  String error = doc["error"] | "";
  Lock l(stateLock);
  if (error == "invalid_client") { problem = "Client ID or\nClient Secret is wrong"; return TOKEN_REJECTED; }
  if (error == "invalid_grant") { problem = "Spotify login expired.\nPlease log in again"; return TOKEN_REJECTED; }
  return TOKEN_LATER;
}

void Player::pause(bool on) { paused = on; }

void Player::spotifyTask(void* self) { ((Player*)self)->spotifyLoop(); }

void Player::spotifyLoop() {
  String access;
  int64_t nextPoll = 0, nextQueue = 0;
  uint32_t seen = 0;
  int queueChecks = 0;
  bool queueAllowed = true, rejected = false;

  for (;; delay(30)) {
    if (paused) { spotifyApi.close(); continue; }
    if (WiFi.status() != WL_CONNECTED) continue;
    String code, refresh;
    bool ready;
    {
      Lock l(stateLock);
      if (seen != generation) {  // new settings: start again
        seen = generation;
        access = "";
        nextPoll = 0;
        queueAllowed = true;
        rejected = false;
      }
      code = loginCode;
      loginCode = "";
      refresh = cfg.refreshToken;
      ready = cfg.clientId.length() && cfg.clientSecret.length();
    }

    if (code.length()) {  // login from the setup page
      TokenResult result = requestToken("grant_type=authorization_code&code=" + urlEncode(code) +
                                        "&redirect_uri=" + urlEncode(REDIRECT_URI), access);
      Lock l(stateLock);
      loginResult = result == TOKEN_OK ? LOGIN_OK : LOGIN_FAILED;
      if (result == TOKEN_OK) {
        tokenChanged = tokenFromLogin = true;
        problem = "";
        loginMessage = "";
        rejected = false;
        queueAllowed = true;
        nextPoll = 0;
      } else loginMessage = result == TOKEN_LATER ? "No connection to Spotify. Please try again."
                                                  : "Spotify did not accept the address. Please log in again.";
      continue;
    }
    if (!ready || !refresh.length() || rejected) continue;

    const int64_t now = nowMs();
    if (!access.length()) {
      if (now < nextPoll) continue;
      TokenResult result = requestToken("grant_type=refresh_token&refresh_token=" + urlEncode(refresh), access);
      if (result == TOKEN_LATER) nextPoll = nowMs() + 10000;
      rejected = result == TOKEN_REJECTED;
      continue;
    }

    // 1. What is playing?
    if (now >= nextPoll) {
      Reply r = spotifyApi.send("https://api.spotify.com/v1/me/player/currently-playing", "Bearer " + access);
      nextPoll = nowMs() + POLL_MS;
      if (r.status <= 0) { nextPoll = nowMs() + 5000; continue; }
      if (r.status == 401) { access = ""; nextPoll = 0; continue; }
      if (r.status == 429) { nextPoll = nowMs() + 1000LL * (r.retryAfter > 0 ? r.retryAfter : 30); continue; }
      if (r.status == 403) {
        Lock l(stateLock);
        problem = "Spotify denies access.\nDoes the app owner\nhave Premium?";
        playing = false;
        nextPoll = nowMs() + 60000;
        continue;
      }
      if (r.status != 200 && r.status != 204) continue;

      JsonDocument filter, doc(&psram);
      filter["is_playing"] = filter["progress_ms"] = true;
      trackFilter(filter["item"].to<JsonObject>());
      if (r.status == 200) deserializeJson(doc, r.body, DeserializationOption::Filter(filter));
      Lock l(stateLock);
      problem = "";
      if (!doc["item"].is<JsonObject>()) { playing = false; continue; }  // nothing is playing
      Track track = readTrack(doc["item"]);
      const bool changed = !current || current->track.id != track.id;
      double reported = doc["progress_ms"] | 0;
      const double expected = progressMs + (r.middleMs - polledAt);
      if (playing && !changed && fabs(reported - expected) < 400) reported = expected + (reported - expected) / 4;  // smooth small jumps
      progressMs = reported;
      polledAt = r.middleMs;
      playing = doc["is_playing"] | false;
      if (changed) { current = want(track); queueChecks = 0; nextQueue = 0; }
      if (playing) {  // ask more often towards the end, so the next song is noticed at once
        const int32_t remaining = track.durationMs - progressMs - (nowMs() - polledAt);
        int32_t wait = remaining <= 0 ? 1000 : remaining < 14000 ? 2000 : POLL_MS;
        if (remaining > 0 && remaining + 200 < wait) wait = remaining + 200;
        nextPoll = nowMs() + wait;
      }
      continue;
    }

    // 2. Preload the next song: right at the start and again shortly before the end
    bool ask = false;
    {
      Lock l(stateLock);
      if (playing && current && current->timeline && queueAllowed && now >= nextQueue && queueChecks < 2) {
        const int32_t remaining = current->track.durationMs - progressMs - (now - polledAt);
        ask = queueChecks == 0 || remaining < 25000;
      }
    }
    if (ask) {
      queueChecks++;
      Reply r = spotifyApi.send("https://api.spotify.com/v1/me/player/queue", "Bearer " + access);
      nextQueue = nowMs() + 3000;
      if (r.status == 403 || (r.status == 401 && lowerCase(r.body).find("permission") != std::string::npos)) queueAllowed = false;
      if (r.status == 401) access = "";
      if (r.status == 200) {
        JsonDocument filter, doc(&psram);
        trackFilter(filter["queue"].add<JsonObject>());
        deserializeJson(doc, r.body, DeserializationOption::Filter(filter));
        if (doc["queue"][0].is<JsonObject>()) {
          Track next = readTrack(doc["queue"][0]);
          Lock l(stateLock);
          want(next);
        }
      }
    }
  }
}

// ---------- LRCLIB ----------
static void readEntry(JsonObjectConst o, Entry& e) {
  e.trackName = o["trackName"] | "";
  e.artistName = o["artistName"] | "";
  e.synced = o["syncedLyrics"] | "";
  e.plain = o["plainLyrics"].is<const char*>() && *o["plainLyrics"].as<const char*>() ? "x" : "";  // only whether it exists
  e.lyricsfile = o["hasWordSync"] | false ? o["lyricsfile"] | "" : "";
  e.duration = o["duration"] | 0.0f;
  e.wordSync = o["hasWordSync"] | false;
  e.instrumental = o["instrumental"] | false;
}

static void entryFilter(JsonObject f) {
  f["trackName"] = f["artistName"] = f["syncedLyrics"] = f["plainLyrics"] = f["lyricsfile"] = true;
  f["duration"] = f["hasWordSync"] = f["instrumental"] = true;
}

static String text(const std::string& s) { return urlEncode(String(s.c_str())); }

static int fetchExact(const Track& t, Entry& e) {
  Reply r = lrclib.send("https://lrclib.net/api/get?artist_name=" + text(t.artist) + "&track_name=" + text(t.title) +
                        "&album_name=" + text(t.album) + "&duration=" + String((t.durationMs + 500) / 1000), "");
  if (r.status == 200) {
    JsonDocument filter, doc(&psram);
    entryFilter(filter.to<JsonObject>());
    if (deserializeJson(doc, r.body, DeserializationOption::Filter(filter))) return 0;
    readEntry(doc.as<JsonObjectConst>(), e);
  }
  return r.status;
}

static int fetchSearch(const std::string& artist, const std::string& title, std::vector<Entry>& out) {
  Reply r = lrclib.send("https://lrclib.net/api/search?artist_name=" + text(artist) + "&track_name=" + text(title), "");
  if (r.status == 200) {
    JsonDocument filter, doc(&psram);
    entryFilter(filter.add<JsonObject>());
    if (deserializeJson(doc, r.body, DeserializationOption::Filter(filter))) return 0;
    r.body = std::string();
    for (JsonObjectConst o : doc.as<JsonArrayConst>()) {
      out.push_back(Entry());
      readEntry(o, out.back());
    }
  }
  return r.status;
}

void Player::lyricsTask(void* self) { ((Player*)self)->lyricsLoop(); }

void Player::lyricsLoop() {
  bool open = false;
  for (;; delay(50)) {
    std::shared_ptr<Song> job;
    LyricOptions options;
    uint32_t started;
    {
      Lock l(stateLock);
      const int64_t now = nowMs();
      if (current && !current->timeline && now >= current->retryAt) job = current;  // the current song first
      for (size_t i = 0; i < songs.size() && !job; i++)
        if (!songs[i]->timeline && now >= songs[i]->retryAt) job = songs[i];
      options = cfg.lyrics;
      started = generation;
    }
    if (!job || WiFi.status() != WL_CONNECTED) {
      if (open) { lrclib.close(); open = false; }  // free the memory between songs
      continue;
    }
    open = true;
    std::shared_ptr<Timeline> timeline = std::make_shared<Timeline>();
    const bool ok = prepareSong(job->track, options, fetchExact, fetchSearch, *timeline);
    Lock l(stateLock);
    if (ok && started == generation) job->timeline = timeline;
    else job->retryAt = nowMs() + (ok ? 0 : 10000);
    Serial.printf("[lyrics] %s - %s: %s\n", job->track.artist.c_str(), job->track.title.c_str(),
                  ok ? timeline->info.c_str() : "not loaded, will try again");
  }
}

// ---------- For the main program ----------
void Player::begin(const Settings& settings) {
  stateLock = xSemaphoreCreateMutex();
  connectLock = xSemaphoreCreateMutex();
  cfg = settings;
  spotifyApi.begin();
  spotifyLogin.begin();
  lrclib.begin();
  xTaskCreatePinnedToCore(spotifyTask, "spotify", 12288, this, 2, nullptr, 0);
  xTaskCreatePinnedToCore(lyricsTask, "lyrics", 16384, this, 1, nullptr, 0);
}

void Player::update(const Settings& settings) {
  Lock l(stateLock);
  cfg = settings;
  generation++;
  problem = "";
  for (size_t i = 0; i < songs.size(); i++) { songs[i]->timeline.reset(); songs[i]->retryAt = 0; }
}

NowPlaying Player::now() {
  NowPlaying n;
  Lock l(stateLock);
  n.problem = problem;
  if (!current) return n;
  n.active = true;
  n.playing = playing;
  n.positionMs = (int32_t)progressMs + (playing ? (int32_t)(nowMs() - polledAt) : 0) + cfg.offsetMs;
  n.timeline = current->timeline;
  n.title = current->track.title.c_str();
  n.artist = current->track.artist.c_str();
  return n;
}

void Player::login(const String& code) {
  Lock l(stateLock);
  loginCode = code;
  loginResult = LOGIN_BUSY;
}

LoginState Player::loginState(String& message) {
  Lock l(stateLock);
  message = loginMessage;
  return loginResult;
}

bool Player::takeNewToken(String& token, uint32_t& loginTime, bool& fromLogin) {
  Lock l(stateLock);
  if (!tokenChanged) return false;
  token = cfg.refreshToken;
  fromLogin = tokenFromLogin;
  time_t t = time(nullptr);
  loginTime = t > 1700000000 ? (uint32_t)t : 0;
  tokenChanged = tokenFromLogin = false;
  return true;
}
