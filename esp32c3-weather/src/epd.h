#pragma once

#include <stdint.h>

#include "weather.h"

void epdInit();
void epdDrawWeatherPage(const WeatherData& weather, bool wifiOk);
void epdDrawPhotoPage(const uint8_t* bitmap);
void epdHibernate();
