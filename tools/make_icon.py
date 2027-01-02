# Draws Surreal's icon (gradient tile with a four-point spark, the app's logo on the title bar) as a multi-size .ico.
# Usage: python3 make_icon.py out.ico
import sys
from PIL import Image, ImageDraw

def tile(size):
    S = size * 4
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    grad = Image.new("RGBA", (S, S))
    a, b = (0x9E, 0xA5, 0xFF), (0x5E, 0xE1, 0xD3)
    px = grad.load()
    for y in range(S):
        for x in range(S):
            t = (x + y) / (2 * S)
            px[x, y] = tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3)) + (255,)
    mask = Image.new("L", (S, S), 0)
    m = int(S * 0.06)
    ImageDraw.Draw(mask).rounded_rectangle([m, m, S - m, S - m], radius=int(S * 0.24), fill=255)
    img.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(img)
    c = S / 2
    r, k = S * 0.30, S * 0.075
    pts = [(c, c - r), (c + k, c - k), (c + r, c), (c + k, c + k), (c, c + r), (c - k, c + k), (c - r, c), (c - k, c - k)]
    d.polygon(pts, fill=(13, 15, 19, 225))
    return img.resize((size, size), Image.LANCZOS)

sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
imgs = [tile(s) for s in sizes]
imgs[-1].save(sys.argv[1], sizes=[(s, s) for s in sizes], append_images=imgs[:-1])
