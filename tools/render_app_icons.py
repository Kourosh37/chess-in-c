"""Generate the Chess37 icon artwork for desktop and mobile."""

from io import BytesIO
from pathlib import Path

import gi
from PIL import Image

gi.require_version("GdkPixbuf", "2.0")
from gi.repository import GdkPixbuf

ROOT = Path(__file__).resolve().parents[1]
ICONS = ROOT / "assets/icons"
ANDROID = ROOT / "packaging/android/res"
MARK = """
<path d="M37 92c-1-12 5-23 14-30l11-9-15 3-10 10-13-7 6-16 20-12 5-13 12 11
         c22 0 37 15 37 35 0 12-6 21-10 28Z" fill="url(#ivory)" stroke="#091d1b"
      stroke-width="2.5" stroke-linejoin="round"/>
<path d="M64 31c18 3 28 15 30 29 1 11-2 23-8 32H68c9-10 16-19 16-31
         0-13-8-24-20-30Z" fill="#b9cbb0" opacity=".85"/>
<path d="m44 45 11-5-4 9Z" fill="#1d463b"/>
<path d="M37 97h57l7 10a3 3 0 0 1-3 4H33a3 3 0 0 1-3-4Z" fill="#bced91"/>
<path d="M109 40h8v8h-8zm-8-8h8v8h-8zm8-8h8v8h-8z" fill="#a5d782"/>
"""
DEFS = """
<linearGradient id="background" x1="0%" y1="0%" x2="95%" y2="100%">
  <stop stop-color="#28574e"/><stop offset="1" stop-color="#0d2121"/>
</linearGradient>
<linearGradient id="ivory" x1="15%" y1="0%" x2="90%" y2="98%">
  <stop stop-color="#fcf5dc"/><stop offset="1" stop-color="#d4e5bc"/>
</linearGradient>
"""


def raster(size, elements):
    markup = f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 128 128"><defs>{DEFS}</defs>{elements}</svg>'
    loader = GdkPixbuf.PixbufLoader.new_with_type("svg")
    loader.write(markup.encode())
    loader.close()
    _, data = loader.get_pixbuf().save_to_bufferv("png", [], [])
    with Image.open(BytesIO(data)) as image:
        return image.convert("RGBA")


def main():
    plate = ('<rect x="3" y="3" width="122" height="122" rx="29" fill="url(#background)" '
             'stroke="#79a990" stroke-width="1.5"/>')
    field = '<rect width="128" height="128" fill="url(#background)"/>'
    mark = f'<g transform="translate(-5 0)">{MARK}</g>'
    desktop = raster(1024, plate + mark)
    desktop.resize((512, 512), Image.Resampling.LANCZOS).save(ICONS / "app_icon.png", optimize=True)
    desktop.save(ICONS / "chess37.ico", sizes=[(n, n) for n in (16, 20, 24, 32, 40, 48, 64, 128, 256)])
    desktop.save(ICONS / "chess37.icns")
    raster(1024, field + mark).convert("RGB").save(
        ROOT / "packaging/ios/Assets.xcassets/AppIcon.appiconset/chess37.png", optimize=True)
    foreground = f'<g transform="translate(24.5 27) scale(.57)">{MARK}</g>'
    raster(432, foreground).save(ANDROID / "drawable-nodpi/chess37_foreground.png", optimize=True)


if __name__ == "__main__":
    main()
