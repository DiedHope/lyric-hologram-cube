#include "update.h"
#include <HTTPClient.h>
#include <Preferences.h>
#include <Update.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_ota_ops.h>
#include "config.h"
#include "player.h"

#define ARDUINOJSON_STRING_LENGTH_SIZE 4  // same as in player.cpp
#include <ArduinoJson.h>

extern const uint8_t caBundle[] asm("_binary_x509_crt_bundle_start");

static const uint32_t DAY = 24UL * 3600 * 1000, HOUR = 3600UL * 1000;
static SemaphoreHandle_t infoLock;
static UpdateInfo info;
static String file, md5;
static uint32_t fileSize = 0;
static volatile bool wantCheck = false, wantInstall = false, quietNow = false;

// The start program goes back to the old version if the new one crashes before it is confirmed
extern "C" bool verifyRollbackLater() { return true; }

void updateConfirm(bool restarted) {
  static bool done = false;
  if (done || (millis() < 60000 && !restarted)) return;
  done = true;
  esp_ota_img_states_t state;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY)
    esp_ota_mark_app_valid_cancel_rollback();
}

bool newerVersion(const char* found, const char* installed) {
  int a[3] = {0, 0, 0}, b[3] = {0, 0, 0};
  if (sscanf(found, "%d.%d.%d", a, a + 1, a + 2) != 3) return false;
  sscanf(installed, "%d.%d.%d", b, b + 1, b + 2);
  for (int i = 0; i < 3; i++) if (a[i] != b[i]) return a[i] > b[i];
  return false;
}

static void set(UpdateState state, const String& problem = "") {
  xSemaphoreTake(infoLock, portMAX_DELAY);
  info.state = state;
  info.problem = problem;
  xSemaphoreGive(infoLock);
}

UpdateInfo updateInfo() {
  if (!infoLock) return UpdateInfo();
  xSemaphoreTake(infoLock, portMAX_DELAY);
  UpdateInfo copy = info;
  xSemaphoreGive(infoLock);
  return copy;
}

static String triedVersion() {  // installed before, but it did not run for a minute
  Preferences p;
  String v;
  if (p.begin("cube", true)) { v = p.getString("tried", ""); p.end(); }
  return v;
}

class TextSink : public Stream {
 public:
  String text;
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* data, size_t n) override {
    if (text.length() + n > 8000) return 0;
    for (size_t i = 0; i < n; i++) text += (char)data[i];
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};

class FlashSink : public Stream {
 public:
  uint32_t done = 0;
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* data, size_t n) override {
    if (done + n > fileSize || Update.write((uint8_t*)data, n) != n) return 0;
    done += n;
    const int percent = (uint64_t)done * 100 / fileSize;
    xSemaphoreTake(infoLock, portMAX_DELAY);
    info.percent = percent;
    xSemaphoreGive(infoLock);
    delay(1);
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};

static int download(const String& name, Stream& sink) {  // returns the HTTP status, 0 = no or incomplete answer
  WiFiClientSecure client;
  HTTPClient http;
  client.setCACertBundle(caBundle);
  client.setHandshakeTimeout(15);
  http.setReuse(false);
  http.setTimeout(15000);
  http.setUserAgent(USER_AGENT);
  if (!http.begin(client, String(UPDATE_FOLDER) + name)) return 0;
  int status = http.GET();
  if (status == 200 && http.writeToStream(&sink) < 0) status = 0;
  http.end();
  return status < 0 ? 0 : status;
}

static bool check() {
  set(UPDATE_CHECKING);
  TextSink sink;
  const int status = download("version.json", sink);
  JsonDocument doc;
  if (status != 200 || deserializeJson(doc, sink.text.c_str())) {
    set(UPDATE_FAILED, status == 404 ? "No version list found on GitHub." : "GitHub does not answer. Please try again later.");
    return false;
  }
  const String version = doc["version"] | "";
  JsonObjectConst board = doc["boards"][BOARD_ID];
  file = board["file"] | "";
  md5 = board["md5"] | "";
  fileSize = board["size"] | 0;
  const bool usable = file.length() && file.indexOf('/') < 0 && md5.length() == 32 && fileSize > 100000;
  xSemaphoreTake(infoLock, portMAX_DELAY);
  info.version = version;
  xSemaphoreGive(infoLock);
  if (!usable || !newerVersion(version.c_str(), FIRMWARE_VERSION)) { set(UPDATE_CURRENT); return true; }
  set(UPDATE_AVAILABLE, version == triedVersion() ? "This version was installed before, but it did not start properly." : "");
  return true;
}

static void install() {
  const UpdateInfo now = updateInfo();
  xSemaphoreTake(infoLock, portMAX_DELAY);
  info.percent = 0;
  xSemaphoreGive(infoLock);
  set(UPDATE_LOADING);
  player.pause(true);  // frees memory and leaves the Wi-Fi to the download
  delay(500);
  String problem;
  if (!Update.begin(fileSize, U_FLASH)) problem = "There is not enough space for the new version.";
  else {
    Update.setMD5(md5.c_str());
    FlashSink sink;
    const int status = download(file, sink);
    if (status != 200 || sink.done != fileSize) problem = "The download was interrupted. The old version keeps running.";
    else if (!Update.end()) problem = "The file was damaged. The old version keeps running. Please try again in 10 minutes.";
    if (problem.length()) Update.abort();
  }
  if (problem.length()) {
    player.pause(false);
    set(UPDATE_FAILED, problem);
    return;
  }
  Preferences p;
  if (p.begin("cube", false)) { p.putString("tried", now.version); p.end(); }
  set(UPDATE_DONE);  // the main loop restarts the cube
}

static void updateTask(void*) {
  uint32_t last = millis(), wait = 60000;
  for (;; delay(200)) {
    if (WiFi.status() != WL_CONNECTED) continue;
    if (wantCheck || millis() - last > wait) {
      wantCheck = false;
      wait = check() ? DAY : HOUR;
      last = millis();
    }
    const UpdateInfo now = updateInfo();
    if (now.state != UPDATE_AVAILABLE) { wantInstall = false; continue; }
    if (wantInstall || (quietNow && !now.problem.length())) {  // never by itself after a failed start
      wantInstall = false;
      install();
      last = millis();
      wait = HOUR;
    }
  }
}

void updateBegin() {
  infoLock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(updateTask, "update", 10240, nullptr, 1, nullptr, 0);
}
void updateCheck() { set(UPDATE_CHECKING); wantCheck = true; }
void updateInstall() { wantInstall = true; }
void updateAutomatic(bool quiet) { quietNow = quiet; }
