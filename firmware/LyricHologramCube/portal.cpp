#include "portal.h"
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
#include <time.h>
#include "channels.h"
#include "config.h"
#include "player.h"
#include "update.h"

static WebServer server(80);
static DNSServer dns;
static Settings* cfg;
static bool ownWifi = false, restart = false;
static uint32_t restartAt = 0;
static int wantedChannel = -1;
static bool changed = false;
static String formKey, loginKey, networks;  // keys protect against forged requests

static String randomKey() {
  char s[33];
  for (int i = 0; i < 4; i++) snprintf(s + i * 8, 9, "%08x", (unsigned)esp_random());
  return s;
}

static String escapeHtml(const String& s) {
  String out;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '"') out += "&quot;";
    else if (c == '\'') out += "&#39;";
    else out += c;
  }
  return out;
}

static const char HEAD[] PROGMEM = R"(<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Lyric Hologram Cube</title><style>
body{font:16px/1.5 system-ui,sans-serif;background:#12141a;color:#e9ecf1;max-width:34rem;margin:0 auto;padding:1rem}
h1{font-size:1.4rem}h2{font-size:1.1rem;margin:0 0 .5rem}section{background:#1d2029;border-radius:12px;padding:1rem;margin:1rem 0}
label{display:block;margin:.6rem 0 .2rem}input,select{width:100%;box-sizing:border-box;padding:.6rem;border-radius:8px;border:1px solid #4a5060;background:#12141a;color:inherit;font:inherit}
input[type=checkbox]{width:auto;margin-right:.5rem}button,.b{display:inline-block;margin-top:.8rem;padding:.6rem 1rem;border:0;border-radius:8px;background:#ffd732;color:#111;font:inherit;font-weight:600;text-decoration:none}
.r{display:flex;flex-wrap:wrap;gap:.6rem}.r button{margin:0;flex:1 1 40%;padding:.9rem}.q{background:#3a4050;color:#fff}code{background:#12141a;padding:.1rem .3rem;border-radius:4px;overflow-wrap:anywhere}.ok{color:#7fdc9a}.no{color:#ff9c8a}small{color:#aab2c0}
</style></head><body><h1>Lyric Hologram Cube</h1>)";

static String keyField() { return "<input type='hidden' name='key' value='" + formKey + "'>"; }

static bool allowed() {
  if (server.arg("key") == formKey) return true;
  server.send(403, "text/plain", "This page is out of date. Go back, reload it and try again.");
  return false;
}

static void showResult(const String& message, bool good) {
  server.send(200, "text/html", String(FPSTR(HEAD)) + "<section><p class='" + (good ? "ok" : "no") + "'>" + message +
                                    "</p><a class='b' href='/'>Back</a></section></body></html>");
}

static String field(const char* label, const char* name, const String& value, const char* more = "") {
  return String("<label for='") + name + "'>" + label + "</label><input id='" + name + "' name='" + name + "' value='" + escapeHtml(value) + "' " + more + ">";
}
static String number(const char* label, const char* name, int value, int low, int high) {
  return field(label, name, String(value), ("type='number' min='" + String(low) + "' max='" + String(high) + "'").c_str());
}
static String check(const char* label, const char* name, bool on) {
  return String("<label><input type='checkbox' name='") + name + "' value='1'" + (on ? " checked" : "") + ">" + label + "</label>";
}

static String choice(const char* label, const char* name, int value, const char* const* options, int count) {
  String s = String("<label for='") + name + "'>" + label + "</label><select id='" + name + "' name='" + name + "'>";
  for (int i = 0; i < count; i++) s += "<option value='" + String(i) + "'" + (i == value ? " selected>" : ">") + options[i] + "</option>";
  return s + "</select>";
}
static const char* const VIEWS[] = {"Hologram in the glass cube", "Normal display"};
static const char* const TURNS[] = {"0 degrees", "90 degrees", "180 degrees", "270 degrees"};
static String viewChoice() { return choice("How do you look at the display?", "view", cfg->rotation < 4, VIEWS, 2); }

static void wifiForm(String& p) {
  p += F("<section><h2>Wi-Fi</h2><form method='post' action='/wifi'>");
  p += keyField();
  p += field("Network name", "ssid", cfg->wifiName, "list='nets' required maxlength='32' autocapitalize='none'");
  p += "<datalist id='nets'>" + networks + "</datalist>";
  p += F("<label for='pass'>Password</label><input id='pass' name='pass' type='password' maxlength='63'>"
         "<small>The cube only supports 2.4 GHz networks.</small>");
  if (ownWifi) p += viewChoice();
  p += F("<br><button>Save and restart</button></form></section>");
}

static void updateSection(String& p) {
  const UpdateInfo u = updateInfo();
  const bool busy = u.state == UPDATE_LOADING || u.state == UPDATE_DONE;
  p += F("<section id='update'><h2>Update</h2>");
  if (u.state == UPDATE_AVAILABLE) p += "<p class='ok'>Version " + escapeHtml(u.version) + " is available. You have " FIRMWARE_VERSION ".</p>";
  else if (busy) p += "<p>Installing version " + escapeHtml(u.version) + ": " + String(u.percent) + " %. Please do not unplug the cube.</p>";
  else p += String("<p>Installed: " FIRMWARE_VERSION) + (u.state == UPDATE_CURRENT ? ". This is the newest version.</p>" : u.state == UPDATE_CHECKING ? ". Looking for a new version...</p>" : "</p>");
  if (u.problem.length()) p += "<p class='no'>" + escapeHtml(u.problem) + "</p>";
  p += F("<form method='post' action='/update'>");
  p += keyField();
  p += check("Install new versions automatically after 10 minutes without music", "autoupd", cfg->autoUpdate);
  p += F("<button class='q' name='do' value='save'>Save</button> ");
  if (u.state == UPDATE_AVAILABLE) p += F("<button name='do' value='install'>Install now</button>");
  else if (!busy) p += F("<button class='q' name='do' value='check'>Check now</button>");
  p += F("</form></section>");
}

static void handleRoot() {
  String p = FPSTR(HEAD);
  if (ownWifi) {
    wifiForm(p);
    p += F("</body></html>");
    server.send(200, "text/html", p);
    return;
  }
  NowPlaying n = player.now();
  const UpdateState update = updateInfo().state;
  const bool updateFirst = update == UPDATE_AVAILABLE || update == UPDATE_LOADING;
  if (update == UPDATE_CHECKING) server.sendHeader("Refresh", "3");
  if (updateFirst) updateSection(p);
  p += F("<section><h2>Channel</h2><form class='r' method='post' action='/channel'>");
  p += keyField();
  for (int i = 0; i < CHANNEL_COUNT; i++)
    p += "<button name='channel' value='" + String(i) + "'" + (i == cfg->channel ? "" : " class='q'") + ">" + CHANNEL_NAMES[i] + "</button>";
  p += F("</form><p><small>You can also tap the cube or press the BOOT button once.</small></p></section>");
  p += F("<section><h2>Status</h2>");
  if (n.problem.length()) p += "<p class='no'>" + escapeHtml(n.problem) + "</p>";
  if (n.active) {
    p += "<p>" + String(n.playing ? "Playing: " : "Paused: ") + escapeHtml(n.artist) + " - " + escapeHtml(n.title) + "<br><small>" +
         (n.timeline ? escapeHtml(n.timeline->info.c_str()) : String("loading lyrics")) + "</small></p>";
  } else p += cfg->refreshToken.length() ? F("<p>Nothing is playing.</p>") : F("<p>Not connected to Spotify yet. Follow steps 1 and 2.</p>");
  p += F("</section><section><h2>1. Your Spotify app</h2><p>Create an app in the <a class='ok' target='_blank' rel='noopener' href='https://developer.spotify.com/dashboard'>Spotify Developer Dashboard</a>, "
         "choose Web API and add exactly this redirect URI:<br><code>" REDIRECT_URI "</code></p><form method='post' action='/app'>");
  p += keyField();
  p += field("Client ID", "id", cfg->clientId, "required maxlength='64' autocapitalize='none'");
  p += String("<label for='secret'>Client Secret</label><input id='secret' name='secret' type='password' maxlength='64' placeholder='") +
       (cfg->clientSecret.length() ? "saved, leave empty to keep it" : "") + "'><button>Save</button></form></section>";

  p += F("<section><h2>2. Log in with Spotify</h2>");
  if (cfg->refreshToken.length()) {
    p += F("<p class='ok'>Logged in");
    if (cfg->loginTime) {
      time_t until = cfg->loginTime + 180UL * 86400;
      char date[16];
      strftime(date, sizeof(date), "%Y-%m-%d", gmtime(&until));
      p += String(", valid until about ") + date;
    }
    p += F(".</p>");
  }
  if (cfg->clientId.length() && cfg->clientSecret.length()) {
    p += F("<ol><li>Tap the button and confirm.</li><li>Your browser then shows a page that cannot be loaded. <b>This is expected.</b></li>"
           "<li>Copy the full address of that page, come back here and paste it.</li></ol>"
           "<a class='b' target='_blank' rel='noopener' href='/login'>Log in with Spotify</a><form method='post' action='/code'>");
    p += keyField();
    p += field("Address of the page that could not be loaded", "url", "", "required autocapitalize='none' placeholder='http://127.0.0.1:8000/callback?code=...'");
    p += F("<button>Finish login</button></form></section>");
  } else p += F("<p>Finish step 1 first.</p></section>");

  p += F("<section><h2>Display and lyrics</h2><form method='post' action='/settings'>");
  p += keyField();
  p += check("Switch to the lyrics while music is playing", "autolyr", cfg->autoLyrics);
  p += number("Other channels: display off after minutes (0 = never)", "off", cfg->offMinutes, 0, 1440);
  p += number("Tap sensitivity (0 = off, 1 = firm tap, 5 = light tap)", "tap", cfg->tapLevel, 0, 5);
  p += F("<label for='zone'>Time zone of the clock</label><select id='zone' name='zone'>");
  for (int i = 0; i < TIME_ZONE_COUNT; i++) p += "<option value='" + String(i) + "'" + (i == cfg->timeZone ? " selected>" : ">") + TIME_ZONES[i].name + "</option>";
  p += F("</select>");
  p += check("German date", "german", cfg->germanDate);
  p += number("Timing offset in ms (lyrics too late: 400, too early: -400)", "offset", cfg->offsetMs, -5000, 5000);
  p += number("Page turn of long lines, ms per character (smaller = earlier)", "perchar", cfg->lyrics.msPerChar, 50, 400);
  p += number("Brightness", "bright", cfg->brightness, 10, 255);
  p += number("Brightness of words before they are sung", "grey", cfg->grey, 0, 255);
  p += viewChoice();
  p += choice("Turn the picture", "turn", cfg->rotation & 3, TURNS, 4);
  p += check("Show pictures", "icons", cfg->showIcons);
  p += check("Highlight words as they are sung", "exact", cfg->lyrics.exactWords);
  p += check("Only show lyrics with word timings", "onlyexact", cfg->lyrics.onlyWordTimes);
  p += check("Leave out backing vocals in brackets", "hidebg", cfg->lyrics.hideBackground);
  p += F("<button>Save</button></form></section>");
  wifiForm(p);
  if (!updateFirst) updateSection(p);
  p += F("<section><h2>Reset</h2><form method='post' action='/reset' onsubmit=\"return confirm('Delete all settings and login data?')\">");
  p += keyField();
  p += F("<button class='q'>Delete everything</button></form><small>Version " FIRMWARE_VERSION " for " BOARD_NAME
         ". Not affiliated with Spotify or LRCLIB. Anyone in your home network can open this page.</small></section></body></html>");
  server.send(200, "text/html", p);
}

static int numberArg(const char* name, int low, int high, int old) {
  String s = server.arg(name);
  return s.length() ? constrain((int)s.toInt(), low, high) : old;
}
static void readView() {
  cfg->rotation = (numberArg("view", 0, 1, cfg->rotation < 4) ? 0 : 4) + numberArg("turn", 0, 3, cfg->rotation & 3);
}

static void restartSoon() { restart = true; restartAt = millis() + 1500; }

static void handleWifi() {
  if (!allowed()) return;
  String name = server.arg("ssid"), pass = server.arg("pass");
  if (!name.length() || (pass.length() && pass.length() < 8)) { showResult("Please check the name and password. A Wi-Fi password has at least 8 characters.", false); return; }
  if (pass.length() || name != cfg->wifiName) cfg->wifiPassword = pass;
  cfg->wifiName = name;
  readView();
  cfg->save();
  showResult("Saved. The cube restarts and then shows its address. Connect your phone to your home Wi-Fi again.", true);
  restartSoon();
}

static void handleApp() {
  if (!allowed()) return;
  String id = server.arg("id"), secret = server.arg("secret");
  id.trim();
  secret.trim();
  if (id != cfg->clientId || secret.length()) cfg->refreshToken = "";  // the old login belongs to the old app
  cfg->clientId = id;
  if (secret.length()) cfg->clientSecret = secret;
  cfg->save();
  player.update(*cfg);
  server.sendHeader("Location", "/");
  server.send(303);
}

static void handleLogin() {
  loginKey = randomKey();
  server.sendHeader("Location", "https://accounts.spotify.com/authorize?response_type=code&client_id=" + urlEncode(cfg->clientId) +
                                    "&redirect_uri=" + urlEncode(REDIRECT_URI) + "&scope=" + urlEncode(SPOTIFY_SCOPE) + "&state=" + loginKey);
  server.send(302);
}

static String fromUrl(const String& url, const char* name) {  // value of a parameter in an address
  int at = url.indexOf(String("?") + name + "=");
  if (at < 0) at = url.indexOf(String("&") + name + "=");
  if (at < 0) return "";
  at = url.indexOf('=', at) + 1;
  int end = at;
  while (end < (int)url.length() && url[end] != '&' && url[end] != '#') end++;
  return WebServer::urlDecode(url.substring(at, end));
}

static void handleCode() {
  if (!allowed()) return;
  String url = server.arg("url");
  url.trim();
  String code = fromUrl(url, "code");
  if (!code.length()) { showResult("This address contains no login code. Copy the full address, starting with http://127.0.0.1:8000/callback", false); return; }
  if (!loginKey.length() || fromUrl(url, "state") != loginKey) { showResult("This address belongs to an older login. Please tap the login button again.", false); return; }
  loginKey = "";
  player.login(code);
  String message;
  LoginState state = LOGIN_BUSY;
  for (uint32_t start = millis(); state == LOGIN_BUSY && millis() - start < 30000; delay(100)) state = player.loginState(message);
  if (state == LOGIN_OK) showResult("Login successful. Play a song!", true);
  else showResult(state == LOGIN_BUSY ? "Spotify does not answer. Please try again." : escapeHtml(message), false);
}

static void handleSettings() {
  if (!allowed()) return;
  cfg->offsetMs = numberArg("offset", -5000, 5000, cfg->offsetMs);
  cfg->lyrics.msPerChar = numberArg("perchar", 50, 400, cfg->lyrics.msPerChar);
  cfg->brightness = numberArg("bright", 10, 255, cfg->brightness);
  cfg->grey = numberArg("grey", 0, 255, cfg->grey);
  readView();
  cfg->showIcons = server.hasArg("icons");
  cfg->lyrics.exactWords = server.hasArg("exact");
  cfg->lyrics.onlyWordTimes = server.hasArg("onlyexact");
  cfg->lyrics.hideBackground = server.hasArg("hidebg");
  cfg->autoLyrics = server.hasArg("autolyr");
  cfg->offMinutes = numberArg("off", 0, 1440, cfg->offMinutes);
  cfg->tapLevel = numberArg("tap", 0, 5, cfg->tapLevel);
  cfg->timeZone = numberArg("zone", 0, TIME_ZONE_COUNT - 1, cfg->timeZone);
  cfg->germanDate = server.hasArg("german");
  cfg->save();
  changed = true;
  player.update(*cfg);
  server.sendHeader("Location", "/");
  server.send(303);
}

static void handleChannel() {
  if (!allowed()) return;
  wantedChannel = numberArg("channel", 0, CHANNEL_COUNT - 1, cfg->channel);
  cfg->channel = wantedChannel;  // so the page shows it at once
  server.sendHeader("Location", "/");
  server.send(303);
}

static void handleUpdate() {
  if (!allowed()) return;
  const String what = server.arg("do");
  if (what == "install" && updateInfo().state == UPDATE_AVAILABLE) {
    updateInstall();
    showResult("The cube now shows the progress. It restarts by itself after one to two minutes. Please do not unplug it.", true);
    return;
  }
  if (what == "check" && updateInfo().state != UPDATE_LOADING) updateCheck();
  if (what == "save") { cfg->autoUpdate = server.hasArg("autoupd"); cfg->save(); }
  server.sendHeader("Location", "/#update");
  server.send(303);
}

static void handleReset() {
  if (!allowed()) return;
  Settings::erase();
  showResult("Everything is deleted. The cube restarts and opens its setup Wi-Fi.", true);
  restartSoon();
}

void portalBegin(Settings& settings, bool setupWifi) {
  cfg = &settings;
  ownWifi = setupWifi;
  formKey = randomKey();
  if (ownWifi) {
    int count = WiFi.scanComplete();
    for (int i = 0; i < count && i < 20; i++) networks += "<option value='" + escapeHtml(WiFi.SSID(i)) + "'>";
    WiFi.scanDelete();
    dns.start(53, "*", WiFi.softAPIP());  // opens the page by itself on most phones
  }
  server.on("/", HTTP_GET, handleRoot);
  server.on("/wifi", HTTP_POST, handleWifi);
  if (!ownWifi) {
    server.on("/app", HTTP_POST, handleApp);
    server.on("/login", HTTP_GET, handleLogin);
    server.on("/code", HTTP_POST, handleCode);
    server.on("/settings", HTTP_POST, handleSettings);
    server.on("/channel", HTTP_POST, handleChannel);
    server.on("/update", HTTP_POST, handleUpdate);
    server.on("/reset", HTTP_POST, handleReset);
  }
  server.onNotFound([]() {
    if (!ownWifi) { server.send(404, "text/plain", "Not found"); return; }
    server.sendHeader("Location", "http://192.168.4.1/");
    server.send(302);
  });
  server.begin();
}

void portalLoop() {
  if (ownWifi) dns.processNextRequest();
  server.handleClient();
}

int portalWantsChannel() {
  const int c = wantedChannel;
  wantedChannel = -1;
  return c;
}

bool portalSettingsChanged() {
  const bool c = changed;
  changed = false;
  return c;
}

bool portalWantsRestart() { return restart && (int32_t)(millis() - restartAt) >= 0; }
