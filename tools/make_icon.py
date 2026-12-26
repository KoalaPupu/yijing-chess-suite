from PIL import Image, ImageDraw, ImageFont, ImageFilter
import os

def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))

def render(size):
    scale = 4
    S = size * scale
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    # vertical gradient background
    grad = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    gp = grad.load()
    top = (31, 63, 51)
    bottom = (12, 29, 24)
    for y in range(S):
        c = lerp(top, bottom, y / max(1, S - 1))
        for x in range(S):
            gp[x, y] = (c[0], c[1], c[2], 255)
    mask = Image.new("L", (S, S), 0)
    md = ImageDraw.Draw(mask)
    m = int(S * 0.055)
    md.rounded_rectangle([m, m, S - m, S - m], radius=int(S * 0.21), fill=255)
    img.paste(grad, (0, 0), mask)

    d = ImageDraw.Draw(img)
    # soft glow ring
    ring = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    rd = ImageDraw.Draw(ring)
    r = int(S * 0.36)
    cx = cy = S // 2
    rd.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(216, 170, 86, 90), width=max(2, int(S * 0.012)))
    ring = ring.filter(ImageFilter.GaussianBlur(S * 0.008))
    img.alpha_composite(ring)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(216, 170, 86, 200), width=max(2, int(S * 0.012)))

    # gold character
    font_path = r"C:\Windows\Fonts\simkai.ttf"
    if not os.path.exists(font_path):
        font_path = r"C:\Windows\Fonts\msyhbd.ttc"
    font_size = int(S * 0.56)
    font = ImageFont.truetype(font_path, font_size)
    glyph = "弈"
    # draw with vertical gradient by masking a gradient fill
    text_mask = Image.new("L", (S, S), 0)
    td = ImageDraw.Draw(text_mask)
    bbox = td.textbbox((0, 0), glyph, font=font)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    tx = (S - tw) // 2 - bbox[0]
    ty = (S - th) // 2 - bbox[1] - int(S * 0.012)
    td.text((tx, ty), glyph, font=font, fill=255)
    text_mask = text_mask.filter(ImageFilter.GaussianBlur(max(1, S * 0.0018)))
    tgrad = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    tp = tgrad.load()
    gtop = (250, 228, 178)
    gbottom = (202, 152, 74)
    for y in range(S):
        c = lerp(gtop, gbottom, y / max(1, S - 1))
        for x in range(S):
            tp[x, y] = (c[0], c[1], c[2], 255)
    img.paste(tgrad, (0, 0), text_mask)

    # small highlight arc
    hl = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    hd = ImageDraw.Draw(hl)
    hd.arc([m + int(S * 0.03), m + int(S * 0.03), S - m - int(S * 0.03), S - m - int(S * 0.03)], 200, 255, fill=(255, 244, 214, 80), width=max(1, int(S * 0.012)))
    img.alpha_composite(hl)
    return img.resize((size, size), Image.LANCZOS)

sizes = [16, 24, 32, 48, 64, 128, 256]
imgs = [render(s) for s in sizes]
out = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "assets", "app.ico")
os.makedirs(os.path.dirname(out), exist_ok=True)
imgs[-1].save(out, format="ICO", sizes=[(s, s) for s in sizes])
print("wrote", out)
