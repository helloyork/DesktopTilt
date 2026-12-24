"""Icons from their SVG sources: <name>.ico for each proposal and proposals.png, which shows them all.

    python -I render.py        needs Pillow and Edge, nothing else

16, 20 and 24 have drawings of their own (<name>-16.svg ...); 32 and up come from <name>.svg.
Which one the programs carry is one line in icon.rc.
"""
import io, os, struct, subprocess, sys, tempfile
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
EDGE = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
SIZES = [16, 20, 24, 32, 48, 64, 128, 256]
NAMES = [("a-turned", "A  侧身"), ("b-stage", "B  舞台"), ("c-letter", "C  字母 D"), ("d-folding", "D  屏风")]

def source(name, size):
    own = os.path.join(HERE, f"{name}-{size}.svg")
    return own if os.path.exists(own) else os.path.join(HERE, name + ".svg")

def draw():
    """Every icon at every size, in one picture without a background, cut up afterwards."""
    at, html, y = {}, [], 0
    for name, _ in NAMES:
        x = 0
        for s in SIZES:
            html.append(f'<img src="file:///{source(name, s).replace(os.sep, "/")}" style="position:absolute;left:{x}px;top:{y}px;width:{s}px;height:{s}px">')
            at[name, s] = (x, y, x + s, y + s); x += s + 8
        y += 264
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        page, shot = os.path.join(d, "p.html"), os.path.join(d, "p.png")
        open(page, "w", encoding="utf-8").write("<body style='margin:0'>" + "".join(html))
        subprocess.run([EDGE, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--force-device-scale-factor=1", "--allow-file-access-from-files", "--default-background-color=00000000",
                        f"--user-data-dir={d}\\u", f"--window-size=700,{y}", f"--screenshot={shot}", "file:///" + page.replace(os.sep, "/")], check=True, capture_output=True, timeout=90)
        sheet = Image.open(shot).convert("RGBA"); sheet.load()
    return {k: sheet.crop(box) for k, box in at.items()}

def ico(images, path):
    """32-bit bitmaps up to 128, PNG for 256, as Windows' own icons have it."""
    blobs = []
    for im in images:
        n = im.width
        if n >= 256:
            b = io.BytesIO(); im.save(b, "PNG", optimize=True); blobs.append(b.getvalue()); continue
        px = im.transpose(Image.Transpose.FLIP_TOP_BOTTOM).tobytes("raw", "BGRA"); row = (n + 31) // 32 * 4; mask = bytearray()
        for y in range(n):
            bits = bytearray(row)
            for x in range(n):
                if px[(y * n + x) * 4 + 3] == 0: bits[x // 8] |= 0x80 >> (x % 8)
            mask += bits
        blobs.append(struct.pack("<IiiHHIIiiII", 40, n, n * 2, 1, 32, 0, len(px) + len(mask), 0, 0, 0, 0) + px + bytes(mask))
    head, at = struct.pack("<HHH", 0, 1, len(images)), 6 + 16 * len(images)
    for im, b in zip(images, blobs): head += struct.pack("<BBBBHHII", im.width % 256, im.width % 256, 0, 0, 1, 32, len(b), at); at += len(b)
    open(path, "wb").write(head + b"".join(blobs))

def font(size, bold=False): return ImageFont.truetype(r"C:\Windows\Fonts\msyh%s.ttc" % ("bd" if bold else ""), size)

def sheet(im):
    W, block = 1500, 420; out = Image.new("RGB", (W, 90 + block * len(NAMES)), "#FFFFFF"); d = ImageDraw.Draw(out)
    d.text((32, 24), "DesktopTilt 图标方案", font=font(28, True), fill="#111")
    for i, (name, title) in enumerate(NAMES):
        top = 90 + i * block; d.text((32, top), title, font=font(22, True), fill="#111"); d.text((170, top + 6), name + ".svg", font=font(14), fill="#777")
        for k, (bg, ink) in enumerate((("#F3F3F3", "#666"), ("#202020", "#AAA"))):
            x0 = 32 + k * 720; y0 = top + 38; d.rounded_rectangle((x0, y0, x0 + 700, y0 + 284), 12, fill=bg); x = x0 + 14
            for s in SIZES:
                out.paste(im[name, s], (x, y0 + 262 - s), im[name, s]); d.text((x + s / 2, y0 + 273), str(s), font=font(11), fill=ink, anchor="mm"); x += s + 14
            # a taskbar with the tray: 24 for the running program, 16 beside the clock; then both twice as large
            ty = y0 + 294; bar = Image.new("RGB", (340, 24 + 16), "#EEF3FA" if k == 0 else "#1C1C1C"); b = ImageDraw.Draw(bar); ink2 = "#1A1A1A" if k == 0 else "#F5F5F5"; grey = "#B8C2D0" if k == 0 else "#4A4A4A"
            for j in range(3): b.rounded_rectangle((12 + j * 40, 8, 36 + j * 40, 32), 5, fill=grey)
            bar.paste(im[name, 24], (132, 8), im[name, 24]); b.rounded_rectangle((138, 36, 150, 38), 1, fill="#3B82F6")
            b.line((196, 22, 201, 17, 206, 22), fill=ink2, width=1); b.ellipse((218, 13, 230, 25), outline=ink2); bar.paste(im[name, 16], (240, 12), im[name, 16]); b.rounded_rectangle((264, 14, 278, 25), 2, outline=ink2)
            b.text((288, 5), "21:46", font=font(11), fill=ink2); b.text((288, 20), "12/23", font=font(11), fill=ink2)
            out.paste(bar, (x0, ty)); zoom = bar.crop((120, 0, 290, 40)).resize((340, 80), Image.Resampling.NEAREST); out.paste(zoom, (x0 + 356, ty))
    out.save(os.path.join(HERE, "proposals.png"), optimize=True)

if __name__ == "__main__":
    im = draw()
    for name, _ in NAMES: ico([im[name, s] for s in SIZES], os.path.join(HERE, name + ".ico"))
    sheet(im)
