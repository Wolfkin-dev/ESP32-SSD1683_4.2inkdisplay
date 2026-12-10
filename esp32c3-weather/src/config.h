#pragma once

#include <stddef.h>
#include <stdint.h>

// ESP32-C3 Super Mini + GDEY042Z98 (SSD1683, 400x300)

constexpr int8_t PIN_EPD_CS = 7;
constexpr int8_t PIN_EPD_DC = 3;
constexpr int8_t PIN_EPD_RST = 2;
constexpr int8_t PIN_EPD_BUSY = 10;
constexpr int8_t PIN_SPI_SCK = 4;
constexpr int8_t PIN_SPI_MOSI = 6;
constexpr uint8_t PIN_LED = 8;

constexpr uint32_t WEATHER_REFRESH_SEC = 3600;
constexpr uint32_t WIFI_RETRY_MS = 10000;

// 与 NAS 端 epdphoto 一致：1 = 黑，行跨度 width/8。
constexpr uint16_t PHOTO_PORT = 9100;
constexpr uint16_t PHOTO_W = 400;
constexpr uint16_t PHOTO_H = 300;
constexpr size_t PHOTO_BYTES = (PHOTO_W / 8) * PHOTO_H;

constexpr int16_t COL_DIV_X = 200;
constexpr int16_t LEFT_X = 8;
