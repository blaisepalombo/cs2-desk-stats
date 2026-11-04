"""Generate the tray/executable icon used by the deskpec Windows companion."""
from pathlib import Path
from PIL import Image, ImageDraw

root = Path(__file__).resolve().parents[1]
out = root / "companion" / "DeskStatsCompanion" / "deskpec.ico"
img = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
sage = (134, 184, 154, 255)
d.ellipse((23, 23, 233, 233), outline=sage, width=22)
d.polygon([(103, 76), (103, 180), (186, 128)], fill=sage)
img.save(out, format="ICO", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
print(out)
