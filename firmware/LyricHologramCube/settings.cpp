#include "settings.h"
#include <Preferences.h>
#include "channels.h"

// A secrets.h from the preview script saves typing during development.
// Never publish a firmware file that was built with it: it contains your login data.
#if __has_include("secrets.h")
#include "secrets.h"
#warning "secrets.h is built in. Do not share the finished firmware file!"
#define HAS_SECRETS 1
#endif

static const char* SPACE = "cube";

void Settings::load() {
#ifdef HAS_SECRETS
  wifiName = WIFI_SSID;
  wifiPassword = WIFI_PASSWORD;
  if (wifiName == "YOUR_WIFI_NAME" || wifiName == "DEIN_WLAN_NAME") wifiName = wifiPassword = "";
  clientId = SPOTIFY_CLIENT_ID;
  clientSecret = SPOTIFY_CLIENT_SECRET;
  refreshToken = SPOTIFY_REFRESH_TOKEN;
#endif
  Preferences p;
  if (!p.begin(SPACE, true)) return;  // nothing saved yet
  wifiName = p.getString("ssid", wifiName);
  wifiPassword = p.getString("pass", wifiPassword);
  clientId = p.getString("id", clientId);
  clientSecret = p.getString("secret", clientSecret);
  refreshToken = p.getString("token", refreshToken);
  loginTime = p.getUInt("login", loginTime);
  offsetMs = p.getInt("offset", offsetMs);
  rotation = p.getInt("rotation", rotation) & 7;
  brightness = constrain(p.getInt("bright", brightness), 10, 255);
  grey = constrain(p.getInt("grey", grey), 0, 255);
  showIcons = p.getBool("icons", showIcons);
  lyrics.msPerChar = constrain(p.getInt("perchar", lyrics.msPerChar), 50, 400);
  lyrics.exactWords = p.getBool("exact", lyrics.exactWords);
  lyrics.onlyWordTimes = p.getBool("onlyexact", lyrics.onlyWordTimes);
  lyrics.hideBackground = p.getBool("hidebg", lyrics.hideBackground);
  channel = constrain(p.getInt("channel", channel), 0, CHANNEL_COUNT - 1);
  autoLyrics = p.getBool("autolyr", autoLyrics);
  offMinutes = constrain(p.getInt("off", offMinutes), 0, 1440);
  tapLevel = constrain(p.getInt("tap", tapLevel), 0, 5);
  timeZone = constrain(p.getInt("zone", timeZone), 0, TIME_ZONE_COUNT - 1);
  germanDate = p.getBool("german", germanDate);
  autoUpdate = p.getBool("autoupd", autoUpdate);
  p.end();
}

void Settings::save() const {
  Preferences p;
  if (!p.begin(SPACE, false)) return;
  p.putString("ssid", wifiName);
  p.putString("pass", wifiPassword);
  p.putString("id", clientId);
  p.putString("secret", clientSecret);
  p.putString("token", refreshToken);
  p.putUInt("login", loginTime);
  p.putInt("offset", offsetMs);
  p.putInt("rotation", rotation);
  p.putInt("bright", brightness);
  p.putInt("grey", grey);
  p.putBool("icons", showIcons);
  p.putInt("perchar", lyrics.msPerChar);
  p.putBool("exact", lyrics.exactWords);
  p.putBool("onlyexact", lyrics.onlyWordTimes);
  p.putBool("hidebg", lyrics.hideBackground);
  p.putInt("channel", channel);
  p.putBool("autolyr", autoLyrics);
  p.putInt("off", offMinutes);
  p.putInt("tap", tapLevel);
  p.putInt("zone", timeZone);
  p.putBool("german", germanDate);
  p.putBool("autoupd", autoUpdate);
  p.end();
}

void Settings::saveChannel() const {
  Preferences p;
  if (!p.begin(SPACE, false)) return;
  p.putInt("channel", channel);
  p.end();
}

void Settings::erase() {
  Preferences p;
  if (p.begin(SPACE, false)) { p.clear(); p.end(); }
}
