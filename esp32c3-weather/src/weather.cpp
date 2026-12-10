#include "weather.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <time.h>

static const char* WTTR_LOCATION = "Shenzhen+Nanshan";

static void formatDateCn(char* out, size_t outLen) {
  struct tm ti;
  if (!getLocalTime(&ti, 200)) {
    snprintf(out, outLen, "--月--日");
    return;
  }
  static const char* wk[] = {"日", "一", "二", "三", "四", "五", "六"};
  snprintf(out, outLen, "%d月%02d日 周%s", ti.tm_mon + 1, ti.tm_mday, wk[ti.tm_wday]);
}

static void localizeCondition(const char* in, char* out, size_t outLen) {
  String s(in);
  s.toLowerCase();
  const char* zh = in;
  if (s.indexOf("clear") >= 0 || s.indexOf("sunny") >= 0)
    zh = "晴";
  else if (s.indexOf("partly") >= 0)
    zh = "多云";
  else if (s.indexOf("cloud") >= 0 || s.indexOf("overcast") >= 0)
    zh = "阴";
  else if (s.indexOf("thunder") >= 0)
    zh = "雷阵雨";
  else if (s.indexOf("drizzle") >= 0)
    zh = "毛毛雨";
  else if (s.indexOf("shower") >= 0)
    zh = "阵雨";
  else if (s.indexOf("rain") >= 0)
    zh = "雨";
  else if (s.indexOf("fog") >= 0 || s.indexOf("mist") >= 0)
    zh = "雾";
  else if (s.indexOf("snow") >= 0)
    zh = "雪";
  else {
    bool hasHan = false;
    for (size_t i = 0; in[i]; i++) {
      if ((uint8_t)in[i] >= 0xE4) {
        hasHan = true;
        break;
      }
    }
    zh = hasHan ? in : "天气多变";
  }
  snprintf(out, outLen, "%s", zh);
}

void weatherSyncTime(WeatherData& weather) {
  configTime(8 * 3600, 0, "ntp.aliyun.com", "pool.ntp.org");
  struct tm ti;
  for (int i = 0; i < 15; i++) {
    if (getLocalTime(&ti, 1000)) {
      Serial.printf("NTP: %04d-%02d-%02d %02d:%02d:%02d\n", ti.tm_year + 1900, ti.tm_mon + 1,
                    ti.tm_mday, ti.tm_hour, ti.tm_min, ti.tm_sec);
      formatDateCn(weather.date_str, sizeof(weather.date_str));
      return;
    }
    Serial.println("NTP: waiting...");
  }
  Serial.println("NTP: sync timeout");
}

bool weatherFetch(WeatherData& weather) {
  char url[160];
  snprintf(url, sizeof(url), "http://wttr.in/%s?format=j1&lang=zh", WTTR_LOCATION);
  Serial.printf("Weather: GET %s\n", url);

  HTTPClient http;
  http.setUserAgent("curl/7.81.0");
  http.setTimeout(20000);
  if (!http.begin(url)) {
    Serial.println("Weather: http.begin failed");
    return false;
  }

  int httpCode = http.GET();
  String payload = http.getString();
  http.end();
  Serial.printf("Weather: HTTP %d, body len=%u\n", httpCode, (unsigned)payload.length());

  if (httpCode != HTTP_CODE_OK || payload.length() < 50) return false;

  int curIdx = payload.indexOf("\"current_condition\"");
  if (curIdx < 0) return false;
  int curEnd = payload.indexOf("\"nearest_area\"", curIdx);
  if (curEnd < 0) curEnd = payload.length();
  String currentBlock = payload.substring(curIdx, curEnd);

  int tempIdx = currentBlock.indexOf("\"temp_C\":");
  if (tempIdx < 0) return false;
  int tempColon = currentBlock.indexOf(':', tempIdx);
  int tStart = tempColon + 1;
  while (tStart < (int)currentBlock.length() &&
         (currentBlock[tStart] == ' ' || currentBlock[tStart] == '"'))
    tStart++;
  int tEnd = tStart;
  while (tEnd < (int)currentBlock.length() && currentBlock[tEnd] >= '0' &&
         currentBlock[tEnd] <= '9')
    tEnd++;
  if (tEnd <= tStart) return false;
  weather.temp_c = currentBlock.substring(tStart, tEnd).toFloat();

  char rawCond[80] = "---";
  int descIdx = currentBlock.indexOf("\"weatherDesc\"");
  if (descIdx >= 0) {
    int valueIdx = currentBlock.indexOf("\"value\":\"", descIdx);
    if (valueIdx >= 0) {
      valueIdx += 9;
      int valueEnd = currentBlock.indexOf('"', valueIdx);
      if (valueEnd > valueIdx) {
        currentBlock.substring(valueIdx, valueEnd).toCharArray(rawCond, sizeof(rawCond));
      }
    }
  }
  localizeCondition(rawCond, weather.condition, sizeof(weather.condition));
  formatDateCn(weather.date_str, sizeof(weather.date_str));

  weather.ok = true;
  Serial.printf("Weather: OK temp=%.1f cond=\"%s\"\n", weather.temp_c, weather.condition);
  return true;
}
