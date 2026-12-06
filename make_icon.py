import os
from PIL import Image, ImageDraw, ImageFilter

SRC = r"C:\Shoby deathless laptop folder\Red-Enclosure .png"
DST = os.path.join(os.path.dirname(os.path.abspath(__file__)), "app_icon.ico")

im = Image.open(SRC).convert("RGBA")
w, h = im.size
cx = w // 2


def rounded(img, big=1024, radius=0.21):
    img = img.resize((big, big), Image.LANCZOS)
    mask = Image.new("L", (big, big), 0)
    ImageDraw.Draw(mask).rounded_rectangle(
        (0, 0, big - 1, big - 1), radius=int(big * radius), fill=255
    )
    img.putalpha(mask)
    return img


# BIG frames (128, 256): full logo with "RED ENCLOSURE" text
side = int(h * 0.80)
cy = int(h * 0.503)
full = rounded(im.crop((cx - side // 2, cy - side // 2, cx + side // 2, cy + side // 2)))

# SMALL frames (<= 64): emblem only (castle + shield + RE), no wordmark
x0, x1 = cx - 500, cx + 500
y0, y1 = int(h * 0.135), int(h * 0.685)
emblem = im.crop((x0, y0, x1, y1))
panel = im.getpixel((cx - 380, int(h * 0.30)))
sq = Image.new("RGBA", (1000, 1000), panel)
sq.paste(emblem, (0, (1000 - emblem.height) // 2))
emb = rounded(sq, radius=0.18)


def make_frame(src, size, sharpen):
    f = src.resize((size, size), Image.LANCZOS)
    if sharpen:
        f = f.filter(ImageFilter.UnsharpMask(radius=0.6, percent=90, threshold=0))
    return f


sizes = [256, 128, 64, 48, 32, 16]
frames = [
    make_frame(full, s, False) if s >= 128 else make_frame(emb, s, True)
    for s in sizes
]

TMP = DST + ".tmp.ico"
frames[0].save(TMP, format="ICO", sizes=[(s, s) for s in sizes], append_images=frames[1:])
try:
    os.replace(TMP, DST)
    print("saved", DST)
except Exception as e:
    print("could not replace (file locked?), new icon at:", TMP)
    print(e)

# preview sheet to check result
sheet = Image.new("RGBA", (700, 270), (40, 40, 40, 255))
x = 10
for f in frames:
    sheet.paste(f, (x, 0), f)
    x += f.width + 12
sheet.save(os.path.join(os.path.dirname(DST), "icon_preview.png"))
print("preview: icon_preview.png")