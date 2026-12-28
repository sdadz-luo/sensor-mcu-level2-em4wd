# -*- coding: utf-8 -*-
"""生成 remote-controller/code/oled_font.c（ASCII 7x12 + 汉字 12x12 点阵）。

点阵格式：每字符 HEIGHT 行，每行一个 uint16_t，bit (WIDTH-1-x) 对应第 x 列（左为高位）。
依赖：Pillow；字体取 Windows 自带 SimSun（汉字）与 Consolas（ASCII）。
用法：python remote-controller/tools/gen_font.py
预览图写到仓库根 .tmp/fontgen/font_preview.png（不入库），用于改字后目视核对布局。
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

PROJECT_ROOT = Path(__file__).resolve().parent.parent
REPO_ROOT = PROJECT_ROOT.parent
OUT_C = PROJECT_ROOT / "code" / "oled_font.c"
PREVIEW = REPO_ROOT / ".tmp" / "fontgen" / "font_preview.png"

CJK_FONT = "C:/Windows/Fonts/simsun.ttc"
ASCII_FONT = "C:/Windows/Fonts/consola.ttf"
CJK_SIZE = 12
ASCII_SIZE = 12
CJK_W, CJK_H = 12, 12
ASCII_W, ASCII_H = 7, 12
# 与 app.c 显示串保持一致：驾驶界面状态/模式名/菜单/切换提示（不重复列已收录的字）
CJK_TEXT = "正常急停失联摇杆回中上限目标实际主菜单模式选择速度返驾驶遥控定距跟随切换败退出"
# 预览图用菜单布局，覆盖新增汉字与光标前缀宽度检查
LINES = ["模式选择", "> 遥控模式", "  定距跟随", "  退出回菜单", "  返回"]


def render_rows(font, ch, w, h, yoff):
    img = Image.new("1", (w, h), 0)
    ImageDraw.Draw(img).text((0, yoff), ch, font=font, fill=1)
    px = img.load()
    assert px is not None
    rows = []
    for y in range(h):
        bits = 0
        for x in range(w):
            if px[x, y]:
                bits |= 1 << (w - 1 - x)
        rows.append(bits)
    return rows


def main():
    cjk_font = ImageFont.truetype(CJK_FONT, CJK_SIZE)
    ascii_font = ImageFont.truetype(ASCII_FONT, ASCII_SIZE)

    # 汉字：渲染在 12x12 画布，垂直偏移 -1（SimSun 12px 字形占行 1..12）
    cjk_map = {}
    for ch in CJK_TEXT:
        rows = render_rows(cjk_font, ch, CJK_W, CJK_H, -1)
        assert any(rows), "empty cjk glyph: %s" % ch
        cjk_map[ch] = rows

    # ASCII 0x20..0x7E：渲染在 7x12 画布，垂直偏移 +1 使字形居中
    ascii_rows = []
    for code in range(0x20, 0x7F):
        rows = render_rows(ascii_font, chr(code), ASCII_W, ASCII_H, 1)
        if code != 0x20:
            assert any(rows), "empty ascii glyph: %r" % chr(code)
        ascii_rows.append(rows)

    # 预览图：用生成的点阵按实际布局 128x64 渲染，4 倍放大（resize 默认最近邻，点阵不糊）
    fb = Image.new("1", (128, 64), 0)
    for text, y in zip(LINES, [0, 13, 26, 39, 52]):
        x = 0
        for ch in text:
            if ord(ch) < 0x80:
                rows = ascii_rows[ord(ch) - 0x20]
                w = ASCII_W
            else:
                rows = cjk_map[ch]
                w = CJK_W
            for r in range(12):
                for c in range(w):
                    if rows[r] & (1 << (w - 1 - c)):
                        fb.putpixel((x + c, y + r), 1)
            x += w
        assert x <= 128, "line too wide: %s (%d)" % (text, x)
    PREVIEW.parent.mkdir(parents=True, exist_ok=True)
    fb.convert("L").resize((128 * 4, 64 * 4)).save(PREVIEW)

    # 生成 C 文件（UTF-8 无 BOM、LF）
    out = []
    out.append("/**")
    out.append("  * @file    oled_font.c")
    out.append("  * @brief   OLED 点阵字库（由 remote-controller/tools/gen_font.py 生成，勿手改）")
    out.append("  *          ASCII 0x20-0x7E：%dx%d；汉字 %d 个：%dx%d" % (
        ASCII_W, ASCII_H, len(CJK_TEXT), CJK_W, CJK_H))
    out.append("  *          每字符 HEIGHT 行、每行 1 个 uint16_t，bit (WIDTH-1-x) 为第 x 列")
    out.append("  * @author  sdadz-luo")
    out.append("  */")
    out.append("")
    out.append('#include "headline.h"')
    out.append("")
    out.append("static const uint16_t s_ascii_rows[OLED_FONT_ASCII_COUNT][OLED_FONT_HEIGHT] = {")
    for idx, rows in enumerate(ascii_rows):
        ch = chr(0x20 + idx)
        label = ch if ch != "\\" else "\\\\"
        vals = ", ".join("0x%03XU" % v for v in rows)
        out.append("    {%s}, /* '%s' */" % (vals, label))
    out.append("};")
    out.append("")
    out.append("static const OledFontCjk s_cjk_table[] = {")
    for ch in CJK_TEXT:
        vals = ", ".join("0x%03XU" % v for v in cjk_map[ch])
        out.append("    {0x%04XU, {%s}}, /* %s */" % (ord(ch), vals, ch))
    out.append("};")
    out.append("")
    out.append("const uint16_t *oled_font_ascii(uint8_t ch)")
    out.append("{")
    out.append("    if (ch < OLED_FONT_ASCII_FIRST || ch > OLED_FONT_ASCII_LAST) return NULL;")
    out.append("    return s_ascii_rows[ch - OLED_FONT_ASCII_FIRST];")
    out.append("}")
    out.append("")
    out.append("const uint16_t *oled_font_cjk(uint32_t codepoint)")
    out.append("{")
    out.append("    uint16_t i;")
    out.append("")
    out.append("    for (i = 0U; i < OLED_FONT_CJK_COUNT; i++)")
    out.append("    {")
    out.append("        if (s_cjk_table[i].codepoint == codepoint) return s_cjk_table[i].rows;")
    out.append("    }")
    out.append("    return NULL;")
    out.append("}")
    out.append("")
    OUT_C.write_text("\n".join(out), encoding="utf-8", newline="\n")
    print("wrote %s (cjk=%d, ascii=%d)" % (OUT_C, len(CJK_TEXT), len(ascii_rows)))
    print("preview %s" % PREVIEW)


if __name__ == "__main__":
    main()
