import os
from PIL import Image, ImageDraw, ImageFont

SRC = r"C:\Shoby deathless laptop folder\Red-Enclosure .png"
DST = os.path.join(os.path.dirname(os.path.abspath(__file__)), "splash.png")

W, H = 640, 360
BG = (15, 17, 21)
RED = (231, 76, 60)
TXT = (242, 243, 245)
SUB = (154, 160, 173)


def font(size, bold=False):
    names = ["segoeuib.ttf", "arialbd.ttf"] if bold else ["segoeui.ttf", "arial.ttf"]
    for n in names:
        try:
            return ImageFont.truetype(n, size)
        except Exception:
            continue
    return ImageFont.load_default()


src = Image.open(SRC).convert("RGBA")
w, h = src.size
cx = w // 2
side = int(h * 0.80)
cy = int(h * 0.503)
logo = src.crop((cx - side // 2, cy - side // 2, cx + side // 2, cy + side // 2))
logo = logo.resize((200, 200), Image.LANCZOS)
mask = Image.new("L", (200, 200), 0)
ImageDraw.Draw(mask).rounded_rectangle((0, 0, 199, 199), radius=42, fill=255)
logo.putalpha(mask)

img = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(img)
d.rectangle((0, 0, W, 5), fill=RED)
img.paste(logo, (28, (H - 200) // 2 - 10), logo)

tx = 28 + 200 + 30
d.text((tx, 105), "Red Enclosure", font=font(34, True), fill=TXT)
d.text((tx, 155), "Design and Mechanical Development", font=font(14), fill=SUB)
d.text((tx, 215), "Starting, please wait...", font=font(16, True), fill=RED)
d.text((tx, 245), "First start unpacks the app files.", font=font(12), fill=SUB)
d.text((tx, 264), "This can take a few minutes.", font=font(12), fill=SUB)

img.save(DST)
print("saved", DST)
