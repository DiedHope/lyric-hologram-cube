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
#include "config.h"
#include "player.h"
#include "portal.h"
#include "render.h"
#include "settings.h"

class CubeDisplay : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 panel;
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
      c.panel_width = 240;
      c.panel_height = 240;
      c.memory_width = 240;
      c.memory_height = 320;
      c.invert = true;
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
  char password[9];
  snprintf(password, sizeof(password), "%08u", (unsigned)(esp_random() % 100000000));
  WiFi.mode(WIFI_AP);
  WiFi.softAP(SETUP_WIFI_NAME, password);
  delay(200);
  renderSetup(canvas, SETUP_WIFI_NAME, password);
  show();
}

void setup() {
  Serial.begin(115200);
  heap_caps_malloc_extmem_enable(48);  // lyrics go to the large external memory
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(PIN_LCD_BL, OUTPUT);  // takes the pin away from USB
  WiFi.persistent(false);
  settings.load();

  display.init();
  display.setRotation(settings.rotation);
  display.setBrightness(settings.brightness);
  canvas.setColorDepth(16);
  canvas.setPsram(true);
  canvas.createSprite(240, 240);
  renderBegin();

  setupMode = !connectWifi();
  if (setupMode) openSetupWifi();
  else {
    configTime(0, 0, "pool.ntp.org");
    MDNS.begin(HOST_NAME);
    MDNS.addService("http", "tcp", 80);
    player.begin(settings);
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
  if (settings.wifiName.length() && millis() - lastUsed > 180000) ESP.restart();
}

// Hold the BOOT button for 5 seconds: forget the Wi-Fi and open the setup Wi-Fi
static void checkButton() {
  static uint32_t since = 0;
  if (digitalRead(PIN_BUTTON)) { since = 0; return; }
  if (!since) since = millis() | 1;
  if (millis() - since < 5000) return;
  settings.wifiName = settings.wifiPassword = "";
  settings.save();
  ESP.restart();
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

static void draw() {
  static int rotation = -1;
  static uint32_t idleSince = 0;
  if (rotation != settings.rotation) display.setRotation(rotation = settings.rotation);
  if ((int32_t)(messageUntil - millis()) > 0) return;

  const String address = "http://" + WiFi.localIP().toString();
  NowPlaying n = player.now();
  const bool attention = WiFi.status() != WL_CONNECTED || !settings.refreshToken.length() || n.problem.length();
  if (n.playing || attention) idleSince = millis();
  const uint32_t idle = millis() - idleSince;
  if (idle > 120000) { setLight(0); return; }                     // nothing plays for 2 minutes: light off
  setLight(idle > 10000 ? settings.brightness / 4 : settings.brightness);

  if (WiFi.status() != WL_CONNECTED) renderMessage(canvas, "No Wi-Fi", "Trying to reconnect.\nTo change the Wi-Fi,\nhold BOOT for 5 seconds");
  else if (!settings.refreshToken.length()) renderMessage(canvas, "Almost done", ("Connect Spotify here:\nhttp://" HOST_NAME ".local\n" + address).c_str());
  else if (n.problem.length()) renderMessage(canvas, "Please check", (n.problem + "\n" + address).c_str());
  else {
    const int page = n.timeline ? n.timeline->pageAt(n.positionMs) : -1;
    Look look = {settings.grey, settings.showIcons};
    if (page >= 0) renderPage(canvas, *n.timeline, page, n.positionMs, millis(), look);
    else renderNotes(canvas, 1, millis());                        // lyrics still loading, or before the first line
  }
  show();
}

void loop() {
  checkButton();
  portalLoop();
  if (portalWantsRestart()) ESP.restart();
  if (setupMode) checkSetupMode();
  else {
    saveNewToken();
    static uint32_t last = 0;
    if (millis() - last >= 40) { last = millis(); draw(); }
  }
  delay(2);
}
