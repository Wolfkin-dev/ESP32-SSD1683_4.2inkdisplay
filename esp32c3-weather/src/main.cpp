#include <Arduino.h>
#include <WiFi.h>
#include <time.h>

#include "config.h"
#include "epd.h"
#include "photo.h"
#include "weather.h"

static const char* WIFI_SSID = "Xiaomi_wj";
static const char* WIFI_PASS = "12345678";

static WeatherData g_weather;
static bool g_wifi_ok = false;
static time_t g_lastWeatherCycle = 0;

static bool connectWiFi() {
  Serial.printf("WiFi: connecting to \"%s\" ...\n", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.disconnect(true);
  delay(100);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 25000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi: CONNECTED IP=%s RSSI=%d dBm\n", WiFi.localIP().toString().c_str(),
                  WiFi.RSSI());
    return true;
  }
  Serial.println("WiFi: connect failed");
  return false;
}

static void runWeatherCycle(const char* reason) {
  Serial.printf(">> EPD FULL refresh (%s)\n", reason);
  if (WiFi.status() != WL_CONNECTED) {
    g_wifi_ok = connectWiFi();
    if (g_wifi_ok) weatherSyncTime(g_weather);
  } else {
    g_wifi_ok = true;
  }
  if (g_wifi_ok && !weatherFetch(g_weather)) Serial.println("Weather: fetch failed");

  uint32_t t0 = millis();
  epdDrawWeatherPage(g_weather, g_wifi_ok);
  uint32_t elapsed = millis() - t0;
  Serial.printf("   EPD_FULL_DONE %lu ms (%.1f s)\n", (unsigned long)elapsed, elapsed / 1000.0);
  epdHibernate();
}

void setup() {
  pinMode(PIN_LED, OUTPUT);
  Serial.begin(115200);
  delay(2000);
  Serial.println();
  Serial.println("=== GDEY042Z98 南山天气 + 照片 ===");
  Serial.println("EPD: full refresh only (boot+hourly+photo), no partial");
  Serial.printf("Photo: TCP %u, frame %ux%u (%u bytes)\n", PHOTO_PORT, PHOTO_W, PHOTO_H,
                (unsigned)PHOTO_BYTES);

  epdInit();
  g_wifi_ok = connectWiFi();
  if (g_wifi_ok) weatherSyncTime(g_weather);
  runWeatherCycle("boot");

  time_t now0 = time(nullptr);
  g_lastWeatherCycle = (now0 > 100000) ? now0 : 0;
  Serial.println("== setup complete ==");
}

void loop() {
  digitalWrite(PIN_LED, !digitalRead(PIN_LED));

  if (WiFi.status() != WL_CONNECTED) {
    static uint32_t wifiRetryAt = 0;
    uint32_t ms = millis();
    if ((int32_t)(ms - wifiRetryAt) >= 0) {
      wifiRetryAt = ms + WIFI_RETRY_MS;
      g_wifi_ok = connectWiFi();
    }
  }

  photoPoll();

  time_t now = time(nullptr);
  if (!photoHolding() && now > 100000 && g_lastWeatherCycle > 0 &&
      (now - g_lastWeatherCycle) >= (time_t)WEATHER_REFRESH_SEC) {
    g_lastWeatherCycle = now;
    epdInit();
    runWeatherCycle("hourly");
  }

  delay(200);
}
