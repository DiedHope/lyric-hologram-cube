// Lyric Hologram Cube
// Shows the lyrics of the song you are playing on Spotify inside a glass cube.
//
// Arduino IDE: board package "esp32" by Espressif, version 2.0.17
//   Board: ESP32S3 Dev Module     USB CDC On Boot: Disabled (important, see config.h)
//   Flash Size: 16MB              PSRAM: OPI PSRAM
//   Flash Mode: DIO 80MHz (QIO 80MHz should work too)
//   Partition Scheme: 16M Flash (3MB APP/9.9MB FATFS)
// Libraries: LovyanGFX 1.2.7, ArduinoJson 7.4.2

#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <time.h>
#include "channels.h"
#include "config.h"
#include "player.h"
#include "portal.h"
#include "render.h"
#include "settings.h"
#include "tap.h"
#include "update.h"

class CubeDisplay : public lgfx::LGFX_Device {
  LCD_PANEL panel;
  lgfx::Bus_SPI bus;
  lgfx::Light_PWM light;

 public:
  CubeDisplay() {
    {
      auto c = bus.config();
      c.spi_host = SPI2_HOST;
      c.freq_write = 40000000;
      c.pin_sclk = PIN_LCD_SCLK;
      c.pin_mosi = PIN_LCD_MOSI;
      c.pin_miso = -1;
      c.pin_dc = PIN_LCD_DC;
      c.dma_channel = SPI_DMA_CH_AUTO;
      bus.config(c);
      panel.setBus(&bus);
    }
    {
      auto c = panel.config();
      c.pin_cs = PIN_LCD_CS;
      c.pin_rst = PIN_LCD_RST;
      c.panel_width = LCD_WIDTH;
      c.panel_height = LCD_HEIGHT;
      c.memory_width = LCD_MEMORY_WIDTH;
      c.memory_height = LCD_MEMORY_HEIGHT;
      c.offset_x = LCD_OFFSET_X;
      c.offset_y = LCD_OFFSET_Y;
      c.invert = LCD_INVERT;
      c.readable = false;
      panel.config(c);
    }
    {
      auto c = light.config();
      c.pin_bl = PIN_LCD_BL;
      c.freq = 5000;
      c.pwm_channel = 7;
      light.config(c);
      panel.setLight(&light);
    }
    setPanel(&panel);
  }
};

SET_LOOP_TASK_STACK_SIZE(16 * 1024);  // the setup page needs more than the usual 8 KB

static CubeDisplay display;
static LGFX_Sprite canvas(&display);
static Settings settings;
static bool setupMode = false;
static uint32_t messageUntil = 0;
static char setupPassword[9] = "";

static uint32_t switchedAt = 0;       // for the channel name and the switch-off time
static uint32_t saveChannelAt = 0;    // saves a little later, so switching through does not wear out the memory
static bool nameVisible = false, chosenByHand = false, dark = false;

static void turnDisplay() {
  display.setRotation(settings.rotation);
  if (canvas.width() == display.width() && canvas.height() == display.height()) return;
  canvas.deleteSprite();
  canvas.createSprite(display.width(), display.height());
}

static void show() { canvas.pushSprite(0, 0); }

static void message(const char* title, const String& text) {
  renderMessage(canvas, title, text.c_str());
  show();
}

static bool connectWifi() {
  if (!settings.wifiName.length()) return false;
  WiFi.setHostname(HOST_NAME);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(settings.wifiName.c_str(), settings.wifiPassword.c_str());
  message("Connecting", "Wi-Fi: " + settings.wifiName);
  for (uint32_t start = millis(); millis() - start < 25000; delay(100))
    if (WiFi.status() == WL_CONNECTED) return true;
  return false;
}

static void openSetupWifi() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.scanNetworks();
  snprintf(setupPassword, sizeof(setupPassword), "%08u", (unsigned)(esp_random() % 100000000));
  WiFi.mode(WIFI_AP);
  WiFi.softAP(SETUP_WIFI_NAME, setupPassword);
  delay(200);
}

void setup() {
  Serial.begin(115200);
  heap_caps_malloc_extmem_enable(48);  // lyrics go to the large external memory
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(PIN_LCD_BL, OUTPUT);  // takes the pin away from USB
  WiFi.persistent(false);
  settings.load();

  display.init();
  display.setBrightness(settings.brightness);
  canvas.setColorDepth(16);
  canvas.setPsram(true);
  turnDisplay();
  renderBegin();
  tapSensitivity(settings.tapLevel);
  Serial.println(tapBegin() ? "Motion sensor found" : "No motion sensor, tapping is off");

  setupMode = !connectWifi();
  if (setupMode) {
    openSetupWifi();
    settings.channel = CHANNEL_LYRICS;  // this channel shows the setup screen now
  }
  else {
    configTzTime(TIME_ZONES[settings.timeZone].rule, "pool.ntp.org");
    MDNS.begin(HOST_NAME);
    MDNS.addService("http", "tcp", 80);
    player.begin(settings);
    updateBegin();
    message("Connected", "Settings:\nhttp://" HOST_NAME ".local\nhttp://" + WiFi.localIP().toString());
    messageUntil = millis() + 6000;
    Serial.println("Settings: http://" + WiFi.localIP().toString());
  }
  portalBegin(settings, setupMode);
}

// The router may just be slow after a power cut: try again if nobody uses the setup Wi-Fi
static void checkSetupMode() {
  static uint32_t lastUsed = 0;
  if (WiFi.softAPgetStationNum()) lastUsed = millis();
  if (settings.channel != CHANNEL_LYRICS) lastUsed = millis();  // somebody enjoys the other channels offline
  if (settings.wifiName.length() && millis() - lastUsed > 180000) ESP.restart();
}

// ---------- Switching channels ----------
static void switchTo(int channel) {
  settings.channel = (channel + CHANNEL_COUNT) % CHANNEL_COUNT;
  switchedAt = millis();
  nameVisible = true;
  chosenByHand = true;  // stays until the music has been off for a minute
  if (!setupMode) saveChannelAt = (millis() + 5000) | 1;
  messageUntil = 0;
}

// Tap or short press: the first one only wakes a dark display
static void nextChannel(int shown) {
  if (dark) { switchedAt = millis(); dark = false; return; }
  switchTo(shown + 1);
}

// BOOT button: short = next channel, 5 seconds = forget the Wi-Fi and open the setup Wi-Fi
static bool buttonPressed() {
  static uint32_t since = 0;
  if (digitalRead(PIN_BUTTON)) {
    const uint32_t held = since ? millis() - since : 0;
    since = 0;
    return held >= 40 && held < 1500;
  }
  if (!since) since = millis() | 1;
  if (millis() - since < 5000) return false;
  settings.wifiName = settings.wifiPassword = "";
  settings.save();
  ESP.restart();
  return false;
}

static void saveNewToken() {
  String token;
  uint32_t loginTime;
  bool fromLogin;
  if (!player.takeNewToken(token, loginTime, fromLogin)) return;
  settings.refreshToken = token;
  if (fromLogin) settings.loginTime = loginTime;
  settings.save();
}

static void setLight(int value) {  // only when something changes
  static int last = -1;
  if (value != last) display.setBrightness(last = value);
}

static void drawLyrics(const NowPlaying& n) {
  const String address = "http://" + WiFi.localIP().toString();
  if (setupMode) renderSetup(canvas, SETUP_WIFI_NAME, setupPassword);
  else if (WiFi.status() != WL_CONNECTED) renderMessage(canvas, "No Wi-Fi", "Trying to reconnect.\nTo change the Wi-Fi,\nhold BOOT for 5 seconds");
  else if (!settings.refreshToken.length()) renderMessage(canvas, "Almost done", ("Connect Spotify here:\nhttp://" HOST_NAME ".local\n" + address).c_str());
  else if (n.problem.length()) renderMessage(canvas, "Please check", (n.problem + "\n" + address).c_str());
  else {
    const int page = n.timeline ? n.timeline->pageAt(n.positionMs) : -1;
    Look look = {settings.grey, settings.showIcons};
    if (page >= 0) renderPage(canvas, *n.timeline, page, n.positionMs, millis(), look);
    else renderNotes(canvas, 1, millis());  // lyrics still loading, or before the first line
  }
}

// Draws one picture and returns the channel that is visible
static int draw(float seconds) {
  static int rotation = -1;
  static uint32_t idleSince = 0;
  if (rotation != settings.rotation) { rotation = settings.rotation; turnDisplay(); }

  const UpdateInfo update = updateInfo();
  if (update.state == UPDATE_LOADING || update.state == UPDATE_DONE) {
    static int percent = -1;
    dark = false;
    setLight(settings.brightness);
    if (percent != update.percent) message("Updating", "Version " + update.version + "\n" + String(percent = update.percent) + " %\nPlease do not unplug");
    idleSince = switchedAt = millis();
    return settings.channel;
  }

  NowPlaying n;
  if (!setupMode) n = player.now();
  const bool attention = setupMode || WiFi.status() != WL_CONNECTED || !settings.refreshToken.length() || n.problem.length();
  if (n.playing || attention) idleSince = millis();
  const uint32_t idle = millis() - idleSince, sinceSwitch = millis() - switchedAt;
  if (!n.playing && idle > 60000) chosenByHand = false;
  updateAutomatic(settings.autoUpdate && !n.playing && idle > 600000);  // ten quiet minutes
  const int channel = settings.autoLyrics && n.playing && !chosenByHand ? CHANNEL_LYRICS : settings.channel;
  if ((int32_t)(messageUntil - millis()) > 0) return channel;

  if (channel == CHANNEL_LYRICS) {  // nothing plays: dimmed after 10 seconds, off after 2 minutes
    const uint32_t calm = min(idle, sinceSwitch);
    dark = calm > 120000;
    setLight(dark ? 0 : calm > 10000 ? settings.brightness / 4 : settings.brightness);
  } else {
    dark = settings.offMinutes && sinceSwitch > settings.offMinutes * 60000UL;
    setLight(dark ? 0 : settings.brightness);
  }
  if (dark) return channel;

  if (channel == CHANNEL_LYRICS) drawLyrics(n);
  else {
    const time_t t = time(nullptr);
    struct tm local;
    localtime_r(&t, &local);
    renderChannel(canvas, channel, seconds, t > 1700000000 ? &local : nullptr, settings.germanDate);
  }
  if (nameVisible && sinceSwitch < 1500) renderChannelName(canvas, channel);
  else nameVisible = false;
  show();
  return channel;
}

void loop() {
  static uint32_t last = 0;
  static int shown = settings.channel;
  portalLoop();
  if (portalWantsRestart() || updateInfo().state == UPDATE_DONE) { updateConfirm(true); delay(500); ESP.restart(); }
  updateConfirm(false);
  if (setupMode) checkSetupMode();
  else saveNewToken();

  const int wanted = portalWantsChannel();
  if (wanted >= 0) switchTo(wanted);
  const bool pressed = buttonPressed(), tapped = tapHappened();
  if (pressed || tapped) nextChannel(shown);
  if (saveChannelAt && (int32_t)(millis() - saveChannelAt) >= 0) { saveChannelAt = 0; settings.saveChannel(); }
  if (portalSettingsChanged()) {
    tapSensitivity(settings.tapLevel);
    setenv("TZ", TIME_ZONES[settings.timeZone].rule, 1);
    tzset();
  }

  const uint32_t passed = millis() - last;
  if (passed >= 40) { last = millis(); shown = draw(passed / 1000.0f); }
  delay(2);
}
