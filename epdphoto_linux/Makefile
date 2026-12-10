# epdphoto — RTD1619B 上把照片转成 400x300 黑白图，推到 ESP32 墨水屏
#
# 在编译机上（/home/nas/workspace/rtd1619b_0717）:
#   make -C epdphoto
# 产物: epdphoto/epdphoto
# 用法: ./epdphoto <ESP32的IP> <图片路径>

ROOT := $(abspath ..)
HOST := $(ROOT)/output/rtd1619b/host
CC := $(HOST)/bin/aarch64-buildroot-linux-gnu-gcc
SYSROOT := $(HOST)/aarch64-buildroot-linux-gnu/sysroot

CFLAGS := --sysroot=$(SYSROOT) -O2 -Wall -Wextra -std=c11
LDFLAGS := --sysroot=$(SYSROOT)
LIBS := -ljpeg -lpng -lm -lz

.PHONY: all clean

all: epdphoto

epdphoto: epdphoto.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS) $(LIBS)

clean:
	rm -f epdphoto
