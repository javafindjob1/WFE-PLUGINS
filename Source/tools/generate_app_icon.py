from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


SIZE = 1024
OUT_DIR = Path(__file__).resolve().parents[1] / "DesktopHost" / "Assets"
REFERENCE_PATH = OUT_DIR / "War3DeathSettlement-source.png"
ICO_PATH = OUT_DIR / "War3DeathSettlement.ico"
PNG_PATH = OUT_DIR / "War3DeathSettlement.png"
FONT_PATH = Path("C:/Windows/Fonts/georgiab.ttf")


def lerp(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


if not REFERENCE_PATH.exists():
    raise FileNotFoundError(REFERENCE_PATH)
if not FONT_PATH.exists():
    raise FileNotFoundError(FONT_PATH)

# Recreate the requested small icon at high resolution so every Windows icon
# size stays sharp instead of upscaling the 40x36 reference pixels.
image = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
draw = ImageDraw.Draw(image)
for y in range(48, 976):
    color = lerp((54, 50, 25, 255), (43, 40, 19, 255), (y - 48) / 927)
    draw.line((48, y, 976, y), fill=color)

mask = Image.new("L", (SIZE, SIZE), 0)
ImageDraw.Draw(mask).rounded_rectangle(
    (48, 48, 976, 976), radius=176, fill=255
)
image.putalpha(mask)

draw = ImageDraw.Draw(image)
draw.rounded_rectangle(
    (58, 58, 966, 966),
    radius=166,
    outline=(174, 151, 84, 255),
    width=18,
)

font = ImageFont.truetype(str(FONT_PATH), 650)
text = "D"
box = draw.textbbox((0, 0), text, font=font)
tw = box[2] - box[0]
th = box[3] - box[1]
x = (SIZE - tw) // 2 - box[0]
y = (SIZE - th) // 2 - box[1] - 10

# The reference has a slight cyan/red split around the cream letter.
draw.text((x - 12, y + 2), text, font=font, fill=(39, 166, 160, 230))
draw.text((x + 13, y + 4), text, font=font, fill=(169, 45, 29, 235))
draw.text((x, y), text, font=font, fill=(246, 218, 137, 255))

OUT_DIR.mkdir(parents=True, exist_ok=True)
image.save(PNG_PATH, "PNG", optimize=True)
image.save(
    ICO_PATH,
    format="ICO",
    sizes=[
        (16, 16),
        (20, 20),
        (24, 24),
        (32, 32),
        (40, 40),
        (48, 48),
        (64, 64),
        (128, 128),
        (256, 256),
    ],
)

print(ICO_PATH)
print(PNG_PATH)
