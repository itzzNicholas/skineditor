#!/usr/bin/env python3
"""Generates the SkinEditor logo, icon, banner and the embedded logo header (original pixel art)."""
import os, sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = os.path.join(ROOT, "assets")
os.makedirs(A, exist_ok=True)

# 16x16 pixel-art blocky head with a pencil. Letters map to colors.
ART = [
    "................",
    "...HHHHHHHHHH...",
    "..HHhHHHHhHHHH..",
    "..HHHHHHHHHHHH..",
    "..HHSSSSSSSSHH..",
    "..HSSSSSSSSSSH..",
    "..HSWWSSSSWWSH..",
    "..HSWEESSWEESH..",
    "..HSSSSSSSSSSH..",
    "..HSSSSNNSSSSH..",
    "..HSSSMMMMSSSH..",
    "..HHSSSSSSSSHH..",
    "...HH.SSSS.HH...",
    "................",
    "................",
    "................",
]
PAL = {
    "H": (96, 64, 200), "h": (126, 96, 235), "S": (240, 190, 150), "W": (255, 255, 255),
    "E": (40, 60, 120), "N": (214, 150, 118), "M": (190, 90, 90),
}

def make(size=512):
    S = size
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    # rounded gradient background
    bg = Image.new("RGBA", (S, S))
    px = bg.load()
    for y in range(S):
        for x in range(S):
            t = (x + y) / (2 * S)
            px[x, y] = (int(22 + 20 * t), int(52 + 110 * (1 - t)), int(64 + 70 * (1 - t)), 255)
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, S - 1, S - 1], radius=S // 5, fill=255)
    img.paste(bg, (0, 0), mask)
    d = ImageDraw.Draw(img)
    # faint pixel grid
    g = S // 16
    for i in range(1, 16):
        d.line([(i * g, 0), (i * g, S)], fill=(255, 255, 255, 14))
        d.line([(0, i * g), (S, i * g)], fill=(255, 255, 255, 14))
    # head, shifted a little up/left to leave room for the pencil
    off = (-g // 2, -g // 2)
    for y, row in enumerate(ART):
        for x, ch in enumerate(row):
            if ch in PAL:
                c = PAL[ch]
                x0, y0 = x * g + off[0], y * g + off[1] + g
                d.rectangle([x0 + 1, y0 + 1, x0 + g - 1, y0 + g - 1], fill=c + (255,))
    # pencil at bottom-right (45 degrees), drawn on its own layer
    L = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ld = ImageDraw.Draw(L)
    pw = int(S * 0.115); pl = int(S * 0.52)
    cx, cy = int(S * 0.70), int(S * 0.70)
    body = Image.new("RGBA", (pl, pw), (0, 0, 0, 0))
    bd = ImageDraw.Draw(body)
    bd.rectangle([0, 0, int(pl * 0.12), pw], fill=(236, 120, 150, 255))               # eraser
    bd.rectangle([int(pl * 0.12), 0, int(pl * 0.18), pw], fill=(190, 200, 210, 255))   # ferrule
    bd.rectangle([int(pl * 0.18), 0, int(pl * 0.78), pw], fill=(255, 205, 70, 255))    # body
    bd.rectangle([int(pl * 0.18), 0, int(pl * 0.78), pw // 4], fill=(255, 225, 120, 255))
    bd.polygon([(int(pl * 0.78), 0), (pl, pw // 2), (int(pl * 0.78), pw)], fill=(245, 215, 170, 255))
    bd.polygon([(int(pl * 0.92), int(pw * 0.36)), (pl, pw // 2), (int(pl * 0.92), int(pw * 0.64))], fill=(50, 50, 60, 255))
    body = body.rotate(-45 + 180, expand=True, resample=Image.BICUBIC)
    sh = body.copy()
    sh = Image.new("RGBA", body.size, (0, 0, 0, 0))
    sh.paste((0, 0, 0, 90), mask=body.split()[3])
    sh = sh.filter(ImageFilter.GaussianBlur(S * 0.012))
    px0, py0 = int(S * 0.34), int(S * 0.34)
    img.alpha_composite(sh, (px0 + int(S * 0.012), py0 + int(S * 0.015)))
    img.alpha_composite(body, (px0, py0))
    # clip to rounded square again
    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    out.paste(img, (0, 0), mask)
    return out

def font(sz):
    for f in ["/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf"]:
        if os.path.exists(f):
            return ImageFont.truetype(f, sz)
    return ImageFont.load_default()

def banner(logo):
    W, H = 1280, 320
    b = Image.new("RGBA", (W, H))
    px = b.load()
    for y in range(H):
        for x in range(W):
            t = x / W
            px[x, y] = (int(18 + 14 * t), int(30 + 40 * (1 - t)), int(44 + 40 * (1 - t)), 255)
    d = ImageDraw.Draw(b)
    for i in range(0, W, 32):
        d.line([(i, 0), (i, H)], fill=(255, 255, 255, 10))
    for j in range(0, H, 32):
        d.line([(0, j), (W, j)], fill=(255, 255, 255, 10))
    lg = logo.resize((232, 232), Image.LANCZOS)
    b.alpha_composite(lg, (70, 44))
    d.text((340, 70), "SkinEditor", font=font(104), fill=(235, 250, 244, 255))
    d.text((346, 195), "Free HD skin editor with 3D view, parts and a history that never forgets", font=font(28), fill=(120, 235, 180, 255))
    return b.convert("RGB")

def c_array(data, name):
    lines = []
    for i in range(0, len(data), 24):
        lines.append("    " + ",".join(str(b) for b in data[i:i + 24]) + ",")
    return "static const unsigned char %s[] = {\n%s\n};\nstatic const unsigned long %sSize = %d;\n" % (name, "\n".join(lines), name, len(data))

if __name__ == "__main__":
    logo = make(512)
    logo.save(os.path.join(A, "logo.png"))
    logo.resize((256, 256), Image.LANCZOS).save(os.path.join(A, "icon.ico"), sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    banner(logo).save(os.path.join(A, "banner.png"))
    small = logo.resize((128, 128), Image.LANCZOS)
    import io
    buf = io.BytesIO(); small.save(buf, "PNG", optimize=True)
    with open(os.path.join(ROOT, "src", "ui", "logo_data.h"), "w") as f:
        f.write("// Generated by tools/make_assets.py - embedded 128px logo (PNG).\n#pragma once\n")
        f.write(c_array(buf.getvalue(), "kLogoPng").replace("static const unsigned long kLogoPngSize", "static const unsigned long kLogoPngSize"))
    open(os.path.join(A, "app.rc"), "w").write('1 ICON "icon.ico"\nGLFW_ICON ICON "icon.ico"\n')
    print("ok")
