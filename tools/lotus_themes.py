"""Generate LotusGram's portable themes from the bundled Night palette."""
import colorsys
import math
import re
import struct
import zipfile
import zlib
from pathlib import Path

RES = Path(__file__).resolve().parents[1] / "Telegram" / "Resources"
# Name, base hue, accent hue, saturation, wallpaper phase.
THEMES = [
    ("Mint", 218, 176, 126, 0.6),
    ("Lotus", 270, 322, 138, 1.8),
    ("Indigo", 231, 245, 152, 2.7),
    ("Peach", 341, 24, 152, 4.2),
    ("Graphite", 217, 202, 44, 5.3),
]


def rgb(hue, light, saturation):
    return bytes(round(255 * v) for v in colorsys.hls_to_rgb(
        (hue % 360) / 360, light / 255, saturation / 255))


def palette(source, base, accent, saturation):
    def tint(match):
        h, light, _ = colorsys.rgb_to_hls(*(v / 255 for v in bytes.fromhex(match[1])))
        if not 188 <= round(h * 360) <= 235:
            return match[0]
        tone = round(light * 255)
        dark = tone < 90
        color = rgb(base if dark else accent,
                    max(0, min(255, tone + (-5 if dark else 6))),
                    saturation // 3 if dark else saturation)
        return "#" + color.hex()

    scheme = re.sub(r"#([a-fA-F0-9]{6})", tint, source)
    colors = {
        "msgInBg": rgb(base, 35, saturation // 3).hex() + "ea",
        "msgOutBg": rgb(accent, 62, saturation // 2).hex() + "ed",
        "msgInDateFg": rgb(base, 172, 60).hex(),
        "msgOutDateFg": rgb(accent, 201, 88).hex(),
        "windowSubTextFg": rgb(base, 165, 52).hex(),
        "dialogsBgActive": rgb(accent, 77, saturation // 2).hex(),
    }
    for key, value in colors.items():
        scheme = re.sub(rf"^{key}: [^;]+;", f"{key}: #{value};", scheme, flags=re.M)
    return scheme.encode()


def chunk(kind, data):
    return (struct.pack(">I", len(data)) + kind + data
            + struct.pack(">I", zlib.crc32(kind + data)))


def wallpaper(base, accent, saturation, phase):
    # A quiet, low-contrast mesh of translucent curved bands behind messages.
    width, height = 1280, 800
    tones = [rgb(base + ((accent - base + 180) % 360 - 180) * i / 135,
                 14 + i * .47, saturation * (.36 + i / 380)) for i in range(128)]
    columns = []
    for x in range(width):
        t = x / width
        columns.append((.43 + .19 * math.sin(4.8 * t + phase),
                        .70 + .14 * math.cos(5.2 * t - phase),
                        8 * math.cos(4 * t + phase)))
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        t = y / height
        for a, b, glow in columns:
            u, v = t - a, t - b
            light = 18 + glow + 37 / (1 + u*u*26) + 32 / (1 + v*v*65)
            if u > 0:
                light += 10 + 16 / (1 + 480*u)
            if v > 0:
                light -= 12 / (1 + 15*v)
            raw.extend(tones[max(0, min(127, int(light)))])
    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(raw, 8)) + chunk(b"IEND", b""))


if __name__ == "__main__":
    with zipfile.ZipFile(RES / "night.tdesktop-theme") as archive:
        source = archive.read("colors.tdesktop-theme").decode()
    target = RES / "lotus"
    target.mkdir(exist_ok=True)
    for name, base, accent, sat, phase in THEMES:
        path = target / f"{name}.tdesktop-theme"
        with zipfile.ZipFile(path, "w") as archive:
            for key, data in [
                ("colors.tdesktop-theme", palette(source, base, accent, sat)),
                ("background.png", wallpaper(base, accent, sat, phase)),
            ]:
                archive.writestr(zipfile.ZipInfo(key), data, zipfile.ZIP_DEFLATED)
        with zipfile.ZipFile(path) as archive:
            assert archive.testzip() is None
            assert set(archive.namelist()) == {"colors.tdesktop-theme", "background.png"}
        print(name, path.stat().st_size)
