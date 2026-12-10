#pragma once

#include <stddef.h>

struct WeatherData {
  bool ok = false;
  float temp_c = 0.0f;
  char condition[80] = "未知";
  char date_str[32] = "----/--/--";
};

void weatherSyncTime(WeatherData& weather);
bool weatherFetch(WeatherData& weather);
