"""Draws the frames patroltest --shots recorded, so the menu can be looked at without the game.
Usage: python render.py <folder with the .json files>   (writes a .png beside each)"""
import json
import pathlib
import sys

from PIL import Image, ImageDraw, ImageFont

W, H, SS = 2560, 1440, 2
FONTS = {0: ("seguisb.ttf", None), 2: ("bahnschrift.ttf", "Bold Condensed")}


def font(number, px):
    name, variation = FONTS.get(number, FONTS[0])
    f = ImageFont.truetype("C:/Windows/Fonts/" + name, px)
    if variation:
        f.set_variation_by_name(variation)
    return f


def background():
    im = Image.new("RGB", (W, H))
    d = ImageDraw.Draw(im)
    for y in range(H):  # a dusk sky over a road, light and dark areas to judge contrast on
        t = y / H
        d.line([(0, y), (W, y)], fill=(int(250 - 150 * t), int(150 - 70 * t), int(140 + 10 * t)))
    d.rectangle([0, int(H * 0.62), W, H], fill=(58, 60, 66))
    return im.convert("RGBA")


def rgba(c):
    return (c >> 24 & 255, c >> 16 & 255, c >> 8 & 255, c & 255)


for path in sorted(pathlib.Path(sys.argv[1]).glob("*.json")):
    im = background()
    for kind, v, c, text, align, fnt in json.loads(path.read_text(encoding="utf-8")):
        if kind == "t":
            layer = Image.new("RGBA", im.size)
            f = font(fnt, round(v[2] * H))
            ImageDraw.Draw(layer).text((v[0] * W, v[1] * H), text, font=f, fill=rgba(c), anchor=("la", "ma", "ra")[align])
            im = Image.alpha_composite(im, layer)
            continue
        if kind == "r":
            pts = [(v[0], v[1]), (v[0] + v[2], v[1]), (v[0] + v[2], v[1] + v[3]), (v[0], v[1] + v[3])]
        elif kind == "p":
            pts = list(zip(v[0::2], v[1::2]))
        px = [(x * W, y * H) for x, y in (pts if kind != "l" else [(v[0], v[1]), (v[2], v[3])])]
        x0, y0 = int(min(p[0] for p in px)) - 40, int(min(p[1] for p in px)) - 40
        x1, y1 = int(max(p[0] for p in px)) + 40, int(max(p[1] for p in px)) + 40
        tile = Image.new("RGBA", ((x1 - x0) * SS, (y1 - y0) * SS), rgba(c)[:3] + (0,))
        local = [((x - x0) * SS, (y - y0) * SS) for x, y in px]
        if kind == "l":
            ImageDraw.Draw(tile).line(local, fill=rgba(c), width=max(1, round(v[4] * H * SS)))
        else:
            ImageDraw.Draw(tile).polygon(local, fill=rgba(c))
        layer = Image.new("RGBA", im.size)
        layer.paste(tile.resize((x1 - x0, y1 - y0), Image.LANCZOS), (x0, y0))
        im = Image.alpha_composite(im, layer)
    im.convert("RGB").resize((1600, 900), Image.LANCZOS).save(path.with_suffix(".png"))
    print(path.with_suffix(".png").name)
