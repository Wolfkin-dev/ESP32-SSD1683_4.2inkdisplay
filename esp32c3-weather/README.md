# ESP32-C3 南山天气墨水屏

4.2" 三色 GDEY042Z98 (SSD1683 400×300)，PlatformIO + GxEPD2。

## 参考仓库

- [Skripok/esp32-epaper-weather-gadget](https://github.com/Skripok/esp32-epaper-weather-gadget) — ESP32-C3 + GxEPD2 4.2" + **wttr.in**（免 API key）
- [m0wmt/Waveshare-Weather-Monitor](https://github.com/m0wmt/Waveshare-Weather-Monitor) — GxEPD2 4.2" 天气排版思路

本工程在以上基础上改为 **GDEY042Z98** 驱动类与用户脚位，地点固定为深圳南山。

## 硬件

| 信号 | GPIO |
|------|------|
| RST  | 2    |
| DC   | 3    |
| SCK  | 4    |
| MOSI | 6    |
| CS   | 7    |
| BUSY | 10   |

`SPI.begin(4, -1, 6, 7)`

## 编译上传

```bash
pio run -t upload
pio device monitor
```

WiFi 与地点在 `src/main.cpp` 顶部配置。