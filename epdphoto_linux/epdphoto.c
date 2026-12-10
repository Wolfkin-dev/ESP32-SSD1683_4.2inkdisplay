/* epdphoto — 在 RTD1619B 上把照片转成墨水屏黑白图并推送到 ESP32
 *
 *   epdphoto <ESP32的IP> <图片路径>
 *
 * 屏幕 GDEY042Z98：400x300，只要黑白。裁切铺满、拉对比、Floyd-Steinberg
 * 抖动都在本机做完。TCP 9100 发送：
 *   magic "EPD1" | uint16 le width | uint16 le height | uint32 le nbytes | bitmap
 * 位图每行 (width+7)/8 字节，高位在前，1 = 黑。
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <arpa/inet.h>
#include <errno.h>
#include <jpeglib.h>
#include <math.h>
#include <netinet/in.h>
#include <png.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define EPD_W 400
#define EPD_H 300
#define EPD_PORT 9100
#define EPD_STRIDE ((EPD_W + 7) / 8)
#define EPD_BYTES (EPD_STRIDE * EPD_H)
#define MAX_PIXELS (20u * 1000u * 1000u)

struct jpeg_err {
  struct jpeg_error_mgr pub;
  jmp_buf jmp;
};

static void jpeg_fail(j_common_ptr cinfo) {
  struct jpeg_err *err = (struct jpeg_err *)cinfo->err;
  (*cinfo->err->output_message)(cinfo);
  longjmp(err->jmp, 1);
}

static void die(const char *msg) {
  fprintf(stderr, "epdphoto: %s\n", msg);
  exit(1);
}

static void die_errno(const char *msg) {
  fprintf(stderr, "epdphoto: %s: %s\n", msg, strerror(errno));
  exit(1);
}

static uint8_t *load_jpeg(FILE *fp, int *out_w, int *out_h) {
  struct jpeg_decompress_struct cinfo;
  struct jpeg_err jerr;

  cinfo.err = jpeg_std_error(&jerr.pub);
  jerr.pub.error_exit = jpeg_fail;
  if (setjmp(jerr.jmp)) {
    jpeg_destroy_decompress(&cinfo);
    return NULL;
  }

  jpeg_create_decompress(&cinfo);
  jpeg_stdio_src(&cinfo, fp);
  jpeg_read_header(&cinfo, TRUE);

  int denom = 1;
  while (denom < 8 && (cinfo.image_width / (unsigned)denom > 1600 ||
                       cinfo.image_height / (unsigned)denom > 1600)) {
    denom *= 2;
  }
  cinfo.scale_num = 1;
  cinfo.scale_denom = denom;
  cinfo.out_color_space = JCS_RGB;
  jpeg_start_decompress(&cinfo);

  int w = (int)cinfo.output_width;
  int h = (int)cinfo.output_height;
  if (w <= 0 || h <= 0 || (unsigned)w * (unsigned)h > MAX_PIXELS ||
      cinfo.output_components != 3) {
    jpeg_destroy_decompress(&cinfo);
    return NULL;
  }

  uint8_t *rgb = (uint8_t *)malloc((size_t)w * (size_t)h * 3);
  if (!rgb) {
    jpeg_destroy_decompress(&cinfo);
    return NULL;
  }

  while (cinfo.output_scanline < cinfo.output_height) {
    uint8_t *row = rgb + (size_t)cinfo.output_scanline * (size_t)w * 3;
    jpeg_read_scanlines(&cinfo, &row, 1);
  }
  jpeg_finish_decompress(&cinfo);
  jpeg_destroy_decompress(&cinfo);
  *out_w = w;
  *out_h = h;
  return rgb;
}

static uint8_t *load_png(FILE *fp, int *out_w, int *out_h) {
  png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
  if (!png) return NULL;
  png_infop info = png_create_info_struct(png);
  if (!info) {
    png_destroy_read_struct(&png, NULL, NULL);
    return NULL;
  }
  if (setjmp(png_jmpbuf(png))) {
    png_destroy_read_struct(&png, &info, NULL);
    return NULL;
  }

  png_init_io(png, fp);
  png_read_info(png, info);

  png_byte color = png_get_color_type(png, info);
  png_byte depth = png_get_bit_depth(png, info);
  if (depth == 16) png_set_strip_16(png);
  if (color == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
  if (color == PNG_COLOR_TYPE_GRAY && depth < 8) png_set_expand_gray_1_2_4_to_8(png);
  if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
  if (color == PNG_COLOR_TYPE_GRAY || color == PNG_COLOR_TYPE_GRAY_ALPHA)
    png_set_gray_to_rgb(png);
  if (color & PNG_COLOR_MASK_ALPHA || png_get_valid(png, info, PNG_INFO_tRNS))
    png_set_strip_alpha(png);

  png_set_interlace_handling(png);
  png_read_update_info(png, info);

  int w = (int)png_get_image_width(png, info);
  int h = (int)png_get_image_height(png, info);
  int channels = png_get_channels(png, info);
  if (w <= 0 || h <= 0 || (unsigned)w * (unsigned)h > MAX_PIXELS || channels != 3) {
    png_destroy_read_struct(&png, &info, NULL);
    return NULL;
  }

  uint8_t *rgb = (uint8_t *)malloc((size_t)w * (size_t)h * 3);
  png_bytep *rows = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
  if (!rgb || !rows) {
    free(rgb);
    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    return NULL;
  }
  for (int y = 0; y < h; y++) rows[y] = rgb + (size_t)y * (size_t)w * 3;
  png_read_image(png, rows);
  png_read_end(png, NULL);
  png_destroy_read_struct(&png, &info, NULL);
  free(rows);
  *out_w = w;
  *out_h = h;
  return rgb;
}

static uint8_t *load_image(const char *path, int *w, int *h) {
  FILE *fp = fopen(path, "rb");
  if (!fp) die_errno(path);

  unsigned char mag[8];
  size_t n = fread(mag, 1, 8, fp);
  if (n < 8) {
    fclose(fp);
    die("图片太短，无法识别");
  }
  rewind(fp);

  uint8_t *rgb = NULL;
  if (mag[0] == 0xFF && mag[1] == 0xD8) {
    rgb = load_jpeg(fp, w, h);
  } else if (memcmp(mag, "\x89PNG\r\n\x1a\n", 8) == 0) {
    rgb = load_png(fp, w, h);
  } else {
    fclose(fp);
    die("只支持 JPEG 和 PNG");
  }
  fclose(fp);
  if (!rgb) die("解码失败，或图片超过 2000 万像素");
  return rgb;
}

static void sample_rgb(const uint8_t *src, int sw, int sh, float sx, float sy,
                       float *rgb) {
  if (sx < 0) sx = 0;
  if (sy < 0) sy = 0;
  if (sx > (float)(sw - 1)) sx = (float)(sw - 1);
  if (sy > (float)(sh - 1)) sy = (float)(sh - 1);
  int x0 = (int)sx;
  int y0 = (int)sy;
  int x1 = (x0 + 1 < sw) ? x0 + 1 : x0;
  int y1 = (y0 + 1 < sh) ? y0 + 1 : y0;
  float fx = sx - (float)x0;
  float fy = sy - (float)y0;
  for (int c = 0; c < 3; c++) {
    float v00 = src[((size_t)y0 * sw + x0) * 3 + c];
    float v10 = src[((size_t)y0 * sw + x1) * 3 + c];
    float v01 = src[((size_t)y1 * sw + x0) * 3 + c];
    float v11 = src[((size_t)y1 * sw + x1) * 3 + c];
    rgb[c] = v00 * (1 - fx) * (1 - fy) + v10 * fx * (1 - fy) +
             v01 * (1 - fx) * fy + v11 * fx * fy;
  }
}

/* 居中铺满 400x300，灰度，0.5% 对比拉伸，蛇形 Floyd-Steinberg。1 = 黑。 */
static void to_epd(const uint8_t *src, int sw, int sh, uint8_t *bits) {
  float *gray = (float *)malloc((size_t)EPD_W * EPD_H * sizeof(float));
  if (!gray) die("内存不足");

  float scale = fmaxf((float)EPD_W / (float)sw, (float)EPD_H / (float)sh);
  float crop_w = (float)EPD_W / scale;
  float crop_h = (float)EPD_H / scale;
  float ox = ((float)sw - crop_w) * 0.5f;
  float oy = ((float)sh - crop_h) * 0.5f;

  int hist[256];
  memset(hist, 0, sizeof(hist));
  for (int y = 0; y < EPD_H; y++) {
    for (int x = 0; x < EPD_W; x++) {
      float sx = ox + ((float)x + 0.5f) * crop_w / (float)EPD_W - 0.5f;
      float sy = oy + ((float)y + 0.5f) * crop_h / (float)EPD_H - 0.5f;
      float rgb[3];
      sample_rgb(src, sw, sh, sx, sy, rgb);
      float g = 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2];
      if (g < 0) g = 0;
      if (g > 255) g = 255;
      gray[(size_t)y * EPD_W + x] = g;
      hist[(int)(g + 0.5f)]++;
    }
  }

  int cut = (EPD_W * EPD_H) / 200;
  if (cut < 1) cut = 1;
  int lo = 0;
  int hi = 255;
  int acc = 0;
  for (int i = 0; i < 256; i++) {
    acc += hist[i];
    if (acc > cut) {
      lo = i;
      break;
    }
  }
  acc = 0;
  for (int i = 255; i >= 0; i--) {
    acc += hist[i];
    if (acc > cut) {
      hi = i;
      break;
    }
  }
  if (hi <= lo) hi = lo + 1;
  float span = (float)(hi - lo);
  for (int i = 0; i < EPD_W * EPD_H; i++) {
    float g = (gray[i] - (float)lo) * 255.f / span;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    gray[i] = g;
  }

  memset(bits, 0, EPD_BYTES);
  for (int y = 0; y < EPD_H; y++) {
    int step = (y & 1) ? -1 : 1;
    int x = (step > 0) ? 0 : EPD_W - 1;
    int xend = (step > 0) ? EPD_W : -1;
    for (; x != xend; x += step) {
      float old = gray[(size_t)y * EPD_W + x];
      if (old < 0) old = 0;
      if (old > 255) old = 255;
      float neu = (old < 128.f) ? 0.f : 255.f;
      gray[(size_t)y * EPD_W + x] = neu;
      float err = old - neu;
      int xn = x + step;
      if (xn >= 0 && xn < EPD_W)
        gray[(size_t)y * EPD_W + xn] += err * (7.f / 16.f);
      if (y + 1 < EPD_H) {
        gray[(size_t)(y + 1) * EPD_W + x] += err * (5.f / 16.f);
        int xa = x - step;
        if (xa >= 0 && xa < EPD_W)
          gray[(size_t)(y + 1) * EPD_W + xa] += err * (3.f / 16.f);
        if (xn >= 0 && xn < EPD_W)
          gray[(size_t)(y + 1) * EPD_W + xn] += err * (1.f / 16.f);
      }
      if (neu == 0.f)
        bits[(size_t)y * EPD_STRIDE + (x >> 3)] |= (uint8_t)(0x80u >> (x & 7));
    }
  }
  free(gray);
}

static int tcp_connect(const char *ip) {
  struct in_addr addr;
  if (inet_pton(AF_INET, ip, &addr) != 1) die("IP 地址无效");

  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) die_errno("socket");

  struct timeval tv;
  tv.tv_sec = 8;
  tv.tv_usec = 0;
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

  struct sockaddr_in sa;
  memset(&sa, 0, sizeof(sa));
  sa.sin_family = AF_INET;
  sa.sin_port = htons(EPD_PORT);
  sa.sin_addr = addr;
  if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
    close(fd);
    die_errno("连接 ESP32 失败");
  }

  tv.tv_sec = 60;
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
  return fd;
}

static void send_all(int fd, const void *buf, size_t n) {
  const uint8_t *p = (const uint8_t *)buf;
  size_t off = 0;
  while (off < n) {
    ssize_t w = send(fd, p + off, n - off, MSG_NOSIGNAL);
    if (w < 0) {
      if (errno == EINTR) continue;
      die_errno("发送失败");
    }
    if (w == 0) die("发送中断");
    off += (size_t)w;
  }
}

static void recv_reply(int fd) {
  char buf[64];
  size_t n = 0;
  while (n + 1 < sizeof(buf)) {
    ssize_t r = recv(fd, buf + n, 1, 0);
    if (r < 0) {
      if (errno == EINTR) continue;
      die_errno("等待 ESP32 应答失败");
    }
    if (r == 0) break;
    if (buf[n] == '\n') {
      buf[n] = 0;
      break;
    }
    n++;
  }
  buf[n] = 0;
  if (strcmp(buf, "OK") != 0) {
    fprintf(stderr, "epdphoto: ESP32 拒绝了这张图 (%s)\n", buf[0] ? buf : "无应答");
    exit(1);
  }
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "用法: epdphoto <ESP32的IP> <图片路径>\n");
    fprintf(stderr, "例:   epdphoto 192.168.31.80 /mnt/photo.jpg\n");
    fprintf(stderr, "支持 JPEG / PNG。在本机转成 400x300 黑白后，发到 TCP %d。\n",
            EPD_PORT);
    return 2;
  }

  int sw = 0;
  int sh = 0;
  uint8_t *rgb = load_image(argv[2], &sw, &sh);
  fprintf(stderr, "解码 %dx%d\n", sw, sh);

  uint8_t *bits = (uint8_t *)malloc(EPD_BYTES);
  if (!bits) die("内存不足");
  to_epd(rgb, sw, sh, bits);
  free(rgb);
  fprintf(stderr, "已转成 %dx%d 黑白，%d 字节\n", EPD_W, EPD_H, EPD_BYTES);

  int fd = tcp_connect(argv[1]);
  uint8_t hdr[12];
  memcpy(hdr, "EPD1", 4);
  hdr[4] = (uint8_t)(EPD_W & 0xFF);
  hdr[5] = (uint8_t)((EPD_W >> 8) & 0xFF);
  hdr[6] = (uint8_t)(EPD_H & 0xFF);
  hdr[7] = (uint8_t)((EPD_H >> 8) & 0xFF);
  uint32_t nbytes = EPD_BYTES;
  hdr[8] = (uint8_t)(nbytes & 0xFF);
  hdr[9] = (uint8_t)((nbytes >> 8) & 0xFF);
  hdr[10] = (uint8_t)((nbytes >> 16) & 0xFF);
  hdr[11] = (uint8_t)((nbytes >> 24) & 0xFF);

  send_all(fd, hdr, sizeof(hdr));
  send_all(fd, bits, EPD_BYTES);
  free(bits);
  fprintf(stderr, "已发给 %s:%d，等待墨水屏刷新...\n", argv[1], EPD_PORT);
  recv_reply(fd);
  close(fd);
  fprintf(stderr, "ESP32 已显示\n");
  return 0;
}
