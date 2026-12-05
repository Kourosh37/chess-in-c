"""Render the original Studio and Medallion piece artwork (PyGObject and the GdkPixbuf SVG loader)."""

from pathlib import Path

import gi

gi.require_version("GdkPixbuf", "2.0")
from gi.repository import GdkPixbuf

STUDIO = {
    "p": "M48 13a14 14 0 1 1 0 28 14 14 0 0 1 0-28ZM39 48h18l7 19H32ZM27 72h42l5 11H22Z",
    "n": "M23 70c0-15 8-24 24-36l-9-2-9 13-12-5 5-15 22-12 5-8 9 10c17 4 25 15 23 32L76 70ZM21 75h56l5 8H16Z",
    "b": "M48 8c9 9 23 21 23 35 0 9-5 15-12 19H37c-7-4-12-10-12-19 0-14 14-26 23-35ZM33 68h30l8 15H25Z",
    "r": "M19 15h15v12h8V15h12v12h8V15h15v23L65 50l4 20H27l4-20-12-12ZM23 75h50l6 8H17Z",
    "q": "M16 28l17 11 15-27 15 27 17-11-10 34H26ZM25 68h46l7 15H18Z",
    "k": "M42 9h12v10h11v10H54v10h-12V29H31V19h11ZM23 44l13-8 12 9 12-9 13 8-8 20H31ZM29 70h38l9 13H20Z",
}
EMBLEMS = {
    "p": "M48 26a11 11 0 1 1 0 22 11 11 0 0 1 0-22ZM40 52h16l8 16H32Z",
    "n": "M29 66c2-13 9-22 20-30l-11 6-8-4 5-11 17-7 6 6c13 4 17 20 9 40Z",
    "b": "M48 22l17 18-17 19-17-19ZM34 64h28v5H34Z",
    "r": "M28 27h11v10h5V27h8v10h5V27h11v17l-8 8v14H36V52l-8-8Z",
    "q": "M23 34l14 7 11-18 11 18 14-7-8 25H31ZM32 64h32v5H32Z",
    "k": "M43 23h10v10h12v10H53v16H43V43H31V33h12ZM32 64h32v5H32Z",
}


def save(folder, filename, art):
    markup = f'<svg xmlns="http://www.w3.org/2000/svg" width="384" height="384" viewBox="0 0 96 96">{art}</svg>'
    loader = GdkPixbuf.PixbufLoader.new_with_type("svg")
    loader.write(markup.encode())
    loader.close()
    loader.get_pixbuf().savev(str(folder / filename), "png", [], [])


def render():
    artwork = Path(__file__).resolve().parents[1] / "assets/pieces"
    for style in ("studio", "medallion"):
        folder = artwork / style
        folder.mkdir(exist_ok=True)
        for side, light in (("w", True), ("b", False)):
            face, shade, border = ("#fff7de", "#d0ad76", "#51412d") if light else ("#34465b", "#182031", "#101827")
            ink = "#694f34" if light else "#c3d6e8"
            for piece, silhouette in (STUDIO if style == "studio" else EMBLEMS).items():
                gradient = f'<defs><linearGradient id="face" x2="0%" y2="100%"><stop stop-color="{face}"/><stop offset="1" stop-color="{shade}"/></linearGradient></defs>'
                if style == "studio":
                    accents = {
                        "n": '<circle cx="49" cy="24" r="2.5" fill="currentColor"/>',
                        "b": '<path d="M56 23 43 40" stroke="currentColor" stroke-width="4" stroke-linecap="round"/>',
                        "r": '<path d="M30 43h36" stroke="currentColor" stroke-width="2.5"/>',
                    }
                    art = (f'<path d="{silhouette}" fill="url(#face)" stroke="{border}" stroke-width="3" stroke-linejoin="round"/>'
                           f'<g color="{ink}">{accents.get(piece, "")}</g>')
                else:
                    rim = "#ae793d" if light else "#83a9bf"
                    art = (f'<circle cx="48" cy="48" r="42" fill="url(#face)" stroke="{border}" stroke-width="3"/>'
                           f'<circle cx="48" cy="48" r="35.5" fill="none" stroke="{rim}" stroke-width="2"/>'
                           f'<path d="{silhouette}" fill="{ink}" stroke="{ink}" stroke-width="1" stroke-linejoin="round"/>')
                save(folder, f"{side}{piece}.png", gradient + art)


if __name__ == "__main__":
    render()
