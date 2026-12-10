#include "epd.h"

#include <SPI.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <GxEPD2_3C.h>
#include <U8g2_for_Adafruit_GFX.h>

#include "config.h"
#include "soup_bitmaps.h"

static GxEPD2_3C<GxEPD2_420c_GDEY042Z98, 32> display(
    GxEPD2_420c_GDEY042Z98(PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST, PIN_EPD_BUSY));
static U8G2_FOR_ADAFRUIT_GFX u8g2Fonts;

static const uint8_t* FONT_CN_LG = u8g2_font_wqy16_t_gb2312;
static const uint8_t* FONT_CN_MD = u8g2_font_wqy12_t_gb2312;

static void printUtf8(int16_t x, int16_t y, uint16_t fg, const uint8_t* font, const char* text) {
  u8g2Fonts.setFontMode(1);
  u8g2Fonts.setFontDirection(0);
  u8g2Fonts.setForegroundColor(fg);
  u8g2Fonts.setBackgroundColor(GxEPD_WHITE);
  u8g2Fonts.setFont(font);
  u8g2Fonts.setCursor(x, y);
  u8g2Fonts.print(text);
}

static void printUtf8Bold(int16_t x, int16_t y, uint16_t fg, const uint8_t* font, const char* text) {
  printUtf8(x, y, fg, font, text);
  printUtf8(x + 1, y, fg, font, text);
}

static void drawTemperatureC(int16_t x, int16_t y, bool hasTemp, float tempC) {
  char numBuf[16];
  if (hasTemp)
    snprintf(numBuf, sizeof(numBuf), "%.0f", tempC);
  else
    snprintf(numBuf, sizeof(numBuf), "--");

  display.setFont(&FreeSansBold24pt7b);
  display.setTextColor(GxEPD_BLACK, GxEPD_WHITE);
  display.setCursor(x, y);
  display.print(numBuf);
  display.setCursor(x + 1, y);
  display.print(numBuf);
  display.setCursor(x + 2, y);
  display.print(numBuf);

  int16_t bx = x;
  int16_t by = y;
  uint16_t tw = 0;
  uint16_t th = 0;
  display.getTextBounds(numBuf, x, y, &bx, &by, &tw, &th);

  const int16_t degCx = (int16_t)(x + tw + 8);
  const int16_t degCy = (int16_t)(y - th + 12);
  display.drawCircle(degCx, degCy, 4, GxEPD_BLACK);
  display.drawCircle(degCx + 1, degCy, 4, GxEPD_BLACK);

  display.setFont(&FreeSansBold18pt7b);
  display.setTextColor(GxEPD_BLACK, GxEPD_WHITE);
  display.setCursor(degCx + 7, y);
  display.print("C");
}

static void drawSoupVerticalBitmap() {
  const int16_t bw = soup_bmp_0_W;
  const int16_t bh = soup_bmp_0_H;
  int16_t x = COL_DIV_X + (int16_t)((display.width() - COL_DIV_X - bw) / 2);
  int16_t y = (int16_t)((display.height() - bh) / 2);
  if (x < COL_DIV_X + 2) x = COL_DIV_X + 2;
  display.drawBitmap(x, y, soup_bmp_0, bw, bh, GxEPD_BLACK);
}

void epdInit() {
  pinMode(PIN_EPD_BUSY, INPUT);
  SPI.end();
  SPI.begin(PIN_SPI_SCK, -1, PIN_SPI_MOSI, PIN_EPD_CS);
  display.init(115200);
  // 完整刷新 0xF7。快刷会牺牲发色，这块三色屏不用。
  display.epd2.selectFastFullUpdate(false);
  u8g2Fonts.begin(display);
}

void epdHibernate() { display.hibernate(); }

void epdDrawWeatherPage(const WeatherData& weather, bool wifiOk) {
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.drawFastVLine(COL_DIV_X, 0, display.height(), GxEPD_BLACK);
    display.fillRect(COL_DIV_X + 1, 0, display.width() - COL_DIV_X - 1, display.height(),
                     GxEPD_WHITE);

    printUtf8Bold(LEFT_X, 40, GxEPD_BLACK, FONT_CN_LG, "深圳市南山区");
    drawTemperatureC(LEFT_X, 108, weather.ok, weather.temp_c);
    printUtf8Bold(LEFT_X, 158, GxEPD_BLACK, FONT_CN_LG, weather.condition);
    printUtf8Bold(LEFT_X, 202, GxEPD_BLACK, FONT_CN_LG, weather.date_str);
    printUtf8(LEFT_X, 284, GxEPD_BLACK, FONT_CN_MD, wifiOk ? "已联网" : "未联网");
    drawSoupVerticalBitmap();
  } while (display.nextPage());
  yield();
}

void epdDrawPhotoPage(const uint8_t* bitmap) {
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.drawBitmap(0, 0, bitmap, PHOTO_W, PHOTO_H, GxEPD_BLACK);
  } while (display.nextPage());
}
