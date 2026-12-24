#!/usr/bin/env python3
"""Draws the letters of the screen into core/font.c, one bit for each dot. Needs Pillow and the DejaVu fonts.

    python tools/make_font.py /usr/share/fonts/truetype/dejavu > core/font.c
"""
import pathlib
import sys

from PIL import Image, ImageDraw, ImageFont

LETTERS = [chr(c) for c in range(32, 127)] + ["°", "µ", "³"]
DIGITS = list(" ,-.0123456789<>")
FONTS = (("small", "DejaVuSans.ttf", 16, LETTERS), ("bold", "DejaVuSans-Bold.ttf", 17, LETTERS),
         ("middle", "DejaVuSans-Bold.ttf", 26, LETTERS), ("big", "DejaVuSans-Bold.ttf", 60, DIGITS))

print("/* Made by tools/make_font.py from the DejaVu fonts, see THIRD_PARTY.md. */\n#include \"draw.h\"\n")
for name, file, size, letters in FONTS:
    font = ImageFont.truetype(str(pathlib.Path(sys.argv[1]) / file), size)
    font_top = min(font.getbbox(c)[1] for c in letters if c != " ")
    tall = max(font.getbbox(c)[3] for c in letters if c != " ") - font_top
    bits, first, wide = [], [], []
    for c in letters:
        w = round(font.getlength(c))
        image = Image.new("1", (w, tall))
        ImageDraw.Draw(image).text((0, -font_top), c, font=font, fill=1)
        first.append(len(bits))
        wide.append(w)
        for x in range(w):                                     # column by column, the top dot first
            column = [image.getpixel((x, y)) != 0 for y in range(tall)] + [0] * (-tall % 8)
            bits += [sum(column[i + k] << k for k in range(8)) for i in range(0, len(column), 8)]
    codes = [ord(c) for c in letters]
    print("static const uint8_t %s_bits[] = {" % name)
    for i in range(0, len(bits), 24):
        print("    " + ",".join(map(str, bits[i:i + 24])) + ",")
    print("};")
    for what, kind, data in (("code", "uint8_t", codes), ("wide", "uint8_t", wide), ("first", "uint16_t", first)):
        print("static const %s %s_%s[] = {" % (kind, name, what))
        for i in range(0, len(data), 24):
            print("    " + ",".join(map(str, data[i:i + 24])) + ",")
        print("};")
    print("const font_t font_%s = {%d, %d, %s_code, %s_wide, %s_first, %s_bits};\n" % ((name, tall, len(letters)) + (name,) * 4))
