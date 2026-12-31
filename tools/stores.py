"""Writes src/stores.inc: the shops the robbery callout can happen at, out of the EMS mod's place list
("GTA VI Landmarks Data" by gtadb.org and contributors, CC BY 4.0)."""
import pathlib
import re
import unicodedata

here = pathlib.Path(__file__).resolve().parent.parent
text = (here.parent / "ems/src/places.inc").read_text(encoding="utf-8")
rows = re.findall(r'\{([-\d.]+)f, ([-\d.]+)f, "([^"]*)", "([^"]*)"\}', text)
shop = re.compile(r"store|market|liquor|24/?7|mart\b|gas station|pawn|jewel|pharm|deli\b|smoke|vape|supermarket|lotto|bait shop|souvenir|gift shop", re.I)
no = re.compile(r"derelict|abandoned|farmer|plaza|restaurant|prawn|smokey|cafe|spray", re.I)


def plain(s):  # the overlay's labels and the log stay plain text
    return "".join(c for c in unicodedata.normalize("NFKD", s) if ord(c) < 128).replace("?", "").strip()


def short(name):  # some places are two shops in one: the one that is a store
    parts = [p.strip() for p in re.split(r"(?<=[a-z.])-(?=[A-Z])", name)]
    good = [p for p in parts if shop.search(p) and not no.search(p)]
    return min(good, key=len) if len(parts) > 1 and good and " " in min(good, key=len) else name


def spoken(area):
    return "none" if area == "Other" else re.sub(r"[^a-z]", "", area.lower())


stores = [(x, y, short(plain(n)), "" if a == "Other" else a, spoken(a)) for x, y, n, a in rows if shop.search(n) and not no.search(n)]
areas = sorted({s[4]: s[3] for s in stores}.items())
if __name__ == "__main__":
    out = ['// Shops, from "GTA VI Landmarks Data" by gtadb.org and contributors (https://map.gtadb.org), CC BY 4.0. Made by',
           "// tools/stores.py. {x, y, name, area, the area's voice line}"]
    out += [f'{{{x}f, {y}f, "{n}", "{a}", "{v}"}},' for x, y, n, a, v in stores]
    (here / "src/stores.inc").write_text("\n".join(out) + "\n", encoding="ascii")
    print(len(stores), "shops,", len(areas), "areas:", [a for a, _ in areas])
