# -*- coding: utf-8 -*-
"""竖排鸡汤位图 → C 头文件（宋徽宗瘦金体粗版，双列）"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "src" / "soup_bitmaps.h"
FONT_PATH = (
    r"C:\Users\admin\Downloads\SongHuiZongShouJinJiaCuBan"
    r"\SongHuiZongShouJinJiaCuBan\SongHuiZongShouJinJiaCuBan-2.ttf"
)
W, H = 194, 300
FONT_SIZE = 50
COL_W = 56
CHAR_H = 58
MARGIN_TOP = 20
MARGIN_R = 12

# 右列 → 左列（传统竖排从右向左读）
COLUMNS = [
    "物理世界",
    "行业纵深",
]


def render_two_columns(columns: list[str]) -> Image.Image:
    img = Image.new("1", (W, H), 1)
    draw = ImageDraw.Draw(img)
    font = ImageFont.truetype(FONT_PATH, FONT_SIZE)
    for col_idx, text in enumerate(columns):
        x = W - MARGIN_R - (col_idx + 1) * COL_W
        chars = list(text)
        block_h = len(chars) * CHAR_H
        y0 = MARGIN_TOP + max(0, (H - MARGIN_TOP - 20 - block_h) // 2)
        for row, ch in enumerate(chars):
            y = y0 + row * CHAR_H
            draw.text((x, y), ch, font=font, fill=0)
    return img


def to_c_array(img: Image.Image, name: str) -> str:
    w, h = img.size
    row_bytes = (w + 7) // 8
    lines = [f"static const uint8_t {name}[] PROGMEM = {{"]
    pix = img.load()
    for y in range(h):
        row = []
        for bx in range(row_bytes):
            byte = 0
            for bit in range(8):
                x = bx * 8 + bit
                if x < w and pix[x, y] == 0:
                    byte |= 0x80 >> bit
            row.append(f"0x{byte:02x}")
        lines.append("  " + ", ".join(row) + ",")
    lines.append("};")
    lines.append(f"static const int16_t {name}_W = {w};")
    lines.append(f"static const int16_t {name}_H = {h};")
    return "\n".join(lines)


def main():
    parts = [
        "#pragma once",
        "#include <stdint.h>",
        "#include <Arduino.h>",
        "",
        f"// Auto-generated: {FONT_PATH}",
        f"// Columns (R→L): {COLUMNS}",
        "",
    ]
    img = render_two_columns(COLUMNS)
    parts.append(to_c_array(img, "soup_bmp_0"))
    parts.append("")
    parts.append("#define SOUP_BITMAP_COUNT 1")
    OUT.write_text("\n".join(parts), encoding="utf-8")
    print("Wrote", OUT)


if __name__ == "__main__":
    main()