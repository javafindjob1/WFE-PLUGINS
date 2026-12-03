from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter


SIZE = 1024
OUT_DIR = Path(__file__).resolve().parents[1] / "DesktopHost" / "Assets"
ICO_PATH = OUT_DIR / "War3DeathSettlement.ico"
PNG_PATH = OUT_DIR / "War3DeathSettlement.png"


def lerp(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


image = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
draw = ImageDraw.Draw(image)

# Dark rounded app tile.
for y in range(SIZE):
    color = lerp((24, 27, 25, 255), (7, 8, 8, 255), y / (SIZE - 1))
    draw.line((0, y, SIZE, y), fill=color)

tile_mask = Image.new("L", (SIZE, SIZE), 0)
ImageDraw.Draw(tile_mask).rounded_rectangle(
    (44, 44, 980, 980), radius=190, fill=255
)
image.putalpha(tile_mask)

# Subtle red glow behind the skull.
glow = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
gd = ImageDraw.Draw(glow)
gd.ellipse((180, 90, 844, 700), fill=(154, 28, 24, 95))
glow = glow.filter(ImageFilter.GaussianBlur(95))
image.alpha_composite(glow)

draw = ImageDraw.Draw(image)

# Gold frame.
draw.rounded_rectangle(
    (52, 52, 972, 972),
    radius=184,
    outline=(222, 178, 84, 255),
    width=26,
)
draw.rounded_rectangle(
    (86, 86, 938, 938),
    radius=154,
    outline=(91, 62, 24, 210),
    width=8,
)

# Sparse damage-chart grid.
for y in (682, 742, 802):
    draw.line((178, y, 846, y), fill=(171, 129, 53, 50), width=5)

# Rising damage bars.
bars = [
    (192, 706, 326, 844, (211, 56, 47, 255)),
    (356, 632, 490, 844, (244, 105, 45, 255)),
    (520, 546, 654, 844, (184, 70, 227, 255)),
    (684, 674, 818, 844, (54, 176, 213, 255)),
]
for x1, y1, x2, y2, color in bars:
    draw.rounded_rectangle((x1, y1, x2, y2), radius=30, fill=color)
    draw.rounded_rectangle(
        (x1 + 8, y1 + 8, x2 - 8, min(y1 + 52, y2 - 8)),
        radius=22,
        fill=(255, 255, 255, 42),
    )

# Skull.
bone = (242, 232, 205, 255)
shadow = (71, 58, 45, 255)
draw.ellipse((312, 180, 712, 570), fill=shadow)
draw.ellipse((292, 158, 732, 548), fill=bone)
draw.rounded_rectangle((378, 458, 646, 642), radius=72, fill=bone)
draw.rounded_rectangle((408, 588, 616, 660), radius=34, fill=bone)

# Eyes with red glow.
eye_layer = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
ed = ImageDraw.Draw(eye_layer)
ed.ellipse((365, 320, 465, 440), fill=(255, 49, 36, 235))
ed.ellipse((559, 320, 659, 440), fill=(255, 49, 36, 235))
eye_layer = eye_layer.filter(ImageFilter.GaussianBlur(18))
image.alpha_composite(eye_layer)
draw = ImageDraw.Draw(image)
draw.ellipse((378, 336, 452, 432), fill=(12, 12, 12, 255))
draw.ellipse((572, 336, 646, 432), fill=(12, 12, 12, 255))
draw.ellipse((405, 356, 426, 385), fill=(255, 94, 63, 255))
draw.ellipse((599, 356, 620, 385), fill=(255, 94, 63, 255))

# Nose and teeth.
draw.polygon(((512, 438), (472, 528), (552, 528)), fill=(18, 18, 17, 255))
for x in (438, 482, 526, 570):
    draw.rounded_rectangle(
        (x, 544, x + 26, 624), radius=8, fill=(25, 23, 20, 255)
    )
draw.line((422, 620, 602, 620), fill=(78, 61, 42, 255), width=8)

# Save a PNG preview and multi-size Windows icon.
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
