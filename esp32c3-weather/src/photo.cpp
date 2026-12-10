#include "photo.h"

#include <WiFi.h>
#include <cstring>

#include "config.h"
#include "epd.h"

static uint8_t g_photo[PHOTO_BYTES];
static WiFiServer g_photoServer(PHOTO_PORT);
static bool g_photoServerOn = false;
static bool g_holdPhoto = false;

static bool readFull(WiFiClient& client, uint8_t* dst, size_t n, uint32_t timeoutMs) {
  size_t got = 0;
  uint32_t start = millis();
  while (got < n) {
    if (client.available() == 0) {
      if (!client.connected() || millis() - start > timeoutMs) return false;
      delay(5);
      continue;
    }
    int r = client.read(dst + got, n - got);
    if (r < 0) return false;
    if (r == 0) {
      if (millis() - start > timeoutMs) return false;
      delay(5);
      continue;
    }
    got += (size_t)r;
    start = millis();
  }
  return true;
}

static void reject(WiFiClient& client, const char* why) {
  client.print("ERR\n");
  client.stop();
  Serial.println(why);
}

bool photoHolding() { return g_holdPhoto; }

void photoPoll() {
  if (WiFi.status() != WL_CONNECTED) {
    g_photoServerOn = false;
    return;
  }
  if (!g_photoServerOn) {
    g_photoServer.begin();
    g_photoServerOn = true;
    Serial.printf("Photo: listen tcp://%s:%u\n", WiFi.localIP().toString().c_str(), PHOTO_PORT);
  }

  WiFiClient client = g_photoServer.accept();
  if (!client) return;
  client.setNoDelay(true);

  Serial.println("Photo: client connected");
  uint8_t hdr[12];
  if (!readFull(client, hdr, sizeof(hdr), 10000) || memcmp(hdr, "EPD1", 4) != 0) {
    reject(client, "Photo: bad header");
    return;
  }

  uint16_t w = (uint16_t)(hdr[4] | (hdr[5] << 8));
  uint16_t h = (uint16_t)(hdr[6] | (hdr[7] << 8));
  uint32_t len = (uint32_t)hdr[8] | ((uint32_t)hdr[9] << 8) | ((uint32_t)hdr[10] << 16) |
                 ((uint32_t)hdr[11] << 24);
  if (w != PHOTO_W || h != PHOTO_H || len != PHOTO_BYTES ||
      !readFull(client, g_photo, PHOTO_BYTES, 20000)) {
    client.print("ERR\n");
    client.stop();
    Serial.printf("Photo: reject %ux%u len=%lu\n", w, h, (unsigned long)len);
    return;
  }

  epdInit();
  Serial.println(">> EPD FULL refresh (photo)");
  uint32_t t0 = millis();
  epdDrawPhotoPage(g_photo);
  uint32_t elapsed = millis() - t0;
  Serial.printf("   EPD_FULL_DONE %lu ms (%.1f s)\n", (unsigned long)elapsed, elapsed / 1000.0);
  epdHibernate();

  client.print("OK\n");
  client.stop();
  g_holdPhoto = true;
  Serial.println("Photo: displayed, hourly weather paused");
}
