#!/usr/bin/env python3
"""Build transparent RGBA logo.png and multi-platform icon assets for Nimbus.

Takes an isolated mark rendered on a flat solid white background, performs
border-seeded flood-fill background removal with smooth anti-aliased edge
feathering and white-fringe color decontamination, then generates:
  - assets/logo.png (1024x1024 RGBA, transparent)
  - assets/macos/Nimbus.icns (squircle macOS Tahoe dock icon via iconutil)
  - assets/windows/nimbus.ico (16/24/32/48/64/128/256 RGBA)
  - assets/linux/nimbus-256.png, assets/linux/nimbus-512.png
  - assets/android/mipmap-{mdpi,hdpi,xhdpi,xxhdpi,xxxhdpi}/ic_launcher.png
  - assets/android/ic_launcher_512.png
"""

from __future__ import annotations

import argparse
import collections
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter


def is_near_white(r: int, g: int, b: int, lum_thresh: int, sat_thresh: int) -> bool:
    mx = max(r, g, b)
    mn = min(r, g, b)
    lum = (r * 299 + g * 587 + b * 114) // 1000
    return lum >= lum_thresh and (mx - mn) <= sat_thresh


def remove_white_bg_floodfill(img: Image.Image, lum_low: int = 212, lum_high: int = 242, sat_thresh: int = 28) -> Image.Image:
    """Remove border-connected near-white background with feathered alpha & decontamination."""
    rgba = img.convert("RGBA")
    w, h = rgba.size
    px = rgba.load()

    # Step 1: Border-seeded BFS to find definitely-background pixels.
    visited = bytearray(w * h)
    bg_mask = bytearray(w * h)
    q: collections.deque[tuple[int, int]] = collections.deque()

    def try_seed(x: int, y: int) -> None:
        idx = y * w + x
        if visited[idx]:
            return
        r, g, b, _ = px[x, y]
        if is_near_white(r, g, b, lum_low, sat_thresh):
            visited[idx] = 1
            bg_mask[idx] = 1
            q.append((x, y))

    for x in range(w):
        try_seed(x, 0)
        try_seed(x, h - 1)
    for y in range(h):
        try_seed(0, y)
        try_seed(w - 1, y)

    while q:
        x, y = q.popleft()
        if x > 0:
            try_seed(x - 1, y)
        if x + 1 < w:
            try_seed(x + 1, y)
        if y > 0:
            try_seed(x, y - 1)
        if y + 1 < h:
            try_seed(x, y + 1)

    # Step 2: Expand 2px inward band for soft anti-aliased edge feather + decontamination.
    edge_band = bytearray(w * h)
    for y in range(h):
        row = y * w
        for x in range(w):
            idx = row + x
            if bg_mask[idx]:
                continue
            near_bg = False
            for dy in (-2, -1, 0, 1, 2):
                ny = y + dy
                if 0 <= ny < h:
                    nrow = ny * w
                    for dx in (-2, -1, 0, 1, 2):
                        nx = x + dx
                        if 0 <= nx < w and bg_mask[nrow + nx]:
                            near_bg = True
                            break
                if near_bg:
                    break
            if near_bg:
                edge_band[idx] = 1

    # Step 3: Build output RGBA with decontaminated colors on edge band.
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    opx = out.load()
    span = float(max(1, lum_high - lum_low))

    for y in range(h):
        row = y * w
        for x in range(w):
            idx = row + x
            r, g, b, _ = px[x, y]
            if bg_mask[idx]:
                opx[x, y] = (0, 0, 0, 0)
            elif edge_band[idx]:
                mx = max(r, g, b)
                mn = min(r, g, b)
                sat = mx - mn
                lum = (r * 299 + g * 587 + b * 114) / 1000.0
                if lum >= lum_high and sat <= sat_thresh:
                    opx[x, y] = (0, 0, 0, 0)
                elif lum > lum_low and sat <= sat_thresh + 24:
                    # Linearly ramp alpha down as luminance approaches white.
                    a = max(0.0, min(1.0, (lum_high - lum) / span))
                    # Decontaminate white mix: C_fg = (C - (1-a)*255) / a
                    if a > 0.08:
                        nr = int(max(0, min(255, round((r - (1.0 - a) * 255.0) / a))))
                        ng = int(max(0, min(255, round((g - (1.0 - a) * 255.0) / a))))
                        nb = int(max(0, min(255, round((b - (1.0 - a) * 255.0) / a))))
                        opx[x, y] = (nr, ng, nb, int(round(a * 255.0)))
                    else:
                        opx[x, y] = (0, 0, 0, 0)
                else:
                    opx[x, y] = (r, g, b, 255)
            else:
                opx[x, y] = (r, g, b, 255)

    return out


def trim_and_center(rgba: Image.Image, canvas_size: int = 1024, padding_ratio: float = 0.08) -> Image.Image:
    """Trim transparent margins and center inside a square RGBA canvas."""
    bbox = rgba.getbbox()
    if bbox is None:
        raise RuntimeError("Generated logo became completely transparent after keying!")
    cropped = rgba.crop(bbox)
    cw, ch = cropped.size
    inner = int(round(canvas_size * (1.0 - 2.0 * padding_ratio)))
    scale = min(inner / cw, inner / ch)
    nw = max(1, int(round(cw * scale)))
    nh = max(1, int(round(ch * scale)))
    resized = cropped.resize((nw, nh), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (canvas_size, canvas_size), (0, 0, 0, 0))
    canvas.paste(resized, ((canvas_size - nw) // 2, (canvas_size - nh) // 2), resized)
    return canvas


def build_macos_squircle_icon(logo_rgba: Image.Image, size: int = 1024) -> Image.Image:
    """Build a polished macOS Tahoe rounded-squircle icon with transparent outer corners."""
    # Standard macOS icon grid inset ~9.7% (824x824 body inside 1024x1024 canvas).
    pad = int(round(size * 0.097))
    body = size - 2 * pad
    radius = int(round(body * 0.2237))

    # Draw base Hogwarts Midnight mahogany-obsidian vertical gradient inside a rounded mask.
    grad = Image.new("RGBA", (body, body), (0, 0, 0, 0))
    gpx = grad.load()
    for y in range(body):
        t = y / float(max(1, body - 1))
        # Deep Hogwarts Midnight plum (#1D1426) -> obsidian (#0B0812)
        r = int(round(29 * (1.0 - t) + 11 * t))
        g = int(round(20 * (1.0 - t) + 8 * t))
        b = int(round(38 * (1.0 - t) + 18 * t))
        for x in range(body):
            gpx[x, y] = (r, g, b, 255)

    # Subtle warm antique-gold candlelight aura behind the emblem inside the squircle.
    glow = Image.new("RGBA", (body, body), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    cx, cy = body // 2, int(body * 0.48)
    gd.ellipse((cx - body * 0.34, cy - body * 0.28, cx + body * 0.34, cy + body * 0.28), fill=(229, 185, 92, 68))
    glow = glow.filter(ImageFilter.GaussianBlur(radius=int(body * 0.14)))
    grad = Image.alpha_composite(grad, glow)

    # Burnished antique Hogwarts gold rim around the squircle edge.
    rim = Image.new("RGBA", (body, body), (0, 0, 0, 0))
    rd = ImageDraw.Draw(rim)
    rd.rounded_rectangle((1, 1, body - 2, body - 2), radius=radius, outline=(212, 168, 83, 118), width=max(2, size // 220))
    grad = Image.alpha_composite(grad, rim)

    # Apply rounded mask so outer corners are cleanly transparent.
    mask = Image.new("L", (body, body), 0)
    md = ImageDraw.Draw(mask)
    md.rounded_rectangle((0, 0, body - 1, body - 1), radius=radius, fill=255)

    # Paste centered transparent logo inside the squircle.
    mark_size = int(round(body * 0.78))
    mark = logo_rgba.resize((mark_size, mark_size), Image.Resampling.LANCZOS)
    grad.paste(mark, ((body - mark_size) // 2, (body - mark_size) // 2), mark)

    # Soft drop shadow under the squircle inside the 1024x1024 canvas.
    canvas = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    shadow = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    sd = ImageDraw.Draw(shadow)
    dy = int(round(size * 0.015))
    sd.rounded_rectangle((pad, pad + dy, pad + body - 1, pad + body - 1 + dy), radius=radius, fill=(0, 0, 0, 95))
    shadow = shadow.filter(ImageFilter.GaussianBlur(radius=int(size * 0.02)))
    canvas = Image.alpha_composite(canvas, shadow)

    rounded = Image.new("RGBA", (body, body), (0, 0, 0, 0))
    rounded.paste(grad, (0, 0), mask)
    canvas.paste(rounded, (pad, pad), rounded)
    return canvas


def build_qa_sheet(logo_rgba: Image.Image, out_path: Path) -> None:
    """Create a 3-panel QA preview over checkerboard, dark obsidian, and light slate."""
    panel = 384
    sheet = Image.new("RGBA", (panel * 3, panel), (0, 0, 0, 255))

    # Panel 1: checkerboard
    chk = Image.new("RGBA", (panel, panel), (220, 224, 232, 255))
    cd = ImageDraw.Draw(chk)
    tile = 24
    for y in range(0, panel, tile):
        for x in range(0, panel, tile):
            if ((x // tile) + (y // tile)) % 2 == 1:
                cd.rectangle((x, y, x + tile - 1, y + tile - 1), fill=(180, 188, 200, 255))
    thumb = logo_rgba.resize((320, 320), Image.Resampling.LANCZOS)
    chk.paste(thumb, (32, 32), thumb)
    sheet.paste(chk, (0, 0))

    # Panel 2: dark obsidian (#0f1526)
    dark = Image.new("RGBA", (panel, panel), (0x0F, 0x15, 0x26, 255))
    dark.paste(thumb, (32, 32), thumb)
    sheet.paste(dark, (panel, 0))

    # Panel 3: light slate (#f1f5fb)
    light = Image.new("RGBA", (panel, panel), (0xF1, 0xF5, 0xFB, 255))
    light.paste(thumb, (32, 32), thumb)
    sheet.paste(light, (panel * 2, 0))

    sheet.save(out_path, "PNG")


def write_macos_icns(squircle_1024: Image.Image, out_icns: Path) -> bool:
    out_icns.parent.mkdir(parents=True, exist_ok=True)
    if shutil.which("iconutil") is None:
        print("note: iconutil not available on this OS; skipping .icns generation")
        return False
    with tempfile.TemporaryDirectory() as td:
        iconset = Path(td) / "Nimbus.iconset"
        iconset.mkdir()
        entries = [
            ("icon_16x16.png", 16),
            ("icon_16x16@2x.png", 32),
            ("icon_32x32.png", 32),
            ("icon_32x32@2x.png", 64),
            ("icon_128x128.png", 128),
            ("icon_128x128@2x.png", 256),
            ("icon_256x256.png", 256),
            ("icon_256x256@2x.png", 512),
            ("icon_512x512.png", 512),
            ("icon_512x512@2x.png", 1024),
        ]
        for fname, sz in entries:
            squircle_1024.resize((sz, sz), Image.Resampling.LANCZOS).save(iconset / fname, "PNG")
        subprocess.run(["iconutil", "-c", "icns", str(iconset), "-o", str(out_icns)], check=True)
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate transparent Nimbus logo and platform icon suite.")
    parser.add_argument("--source", help="Input image on solid flat white background (optional if --from-transparent is used)")
    parser.add_argument("--from-transparent", help="Existing transparent RGBA logo.png to derive platform icons from")
    parser.add_argument("--repo-root", default=str(Path(__file__).resolve().parent.parent), help="Nimbus repo root")
    parser.add_argument("--qa-sheet", help="Optional path to write a 3-panel visual QA sheet")
    parser.add_argument("--key-art", nargs=2, metavar=("SRC", "DST"), help="Key a single isolated illustration on white bg to transparent RGBA PNG")
    parser.add_argument("--size", type=int, default=512, help="Output square size for --key-art (default 512)")
    args = parser.parse_args()

    if args.key_art:
        src_p, dst_p = args.key_art
        raw = Image.open(src_p)
        keyed = remove_white_bg_floodfill(raw, lum_low=226, lum_high=248, sat_thresh=18)
        art = trim_and_center(keyed, canvas_size=args.size, padding_ratio=0.06)
        dst = Path(dst_p)
        dst.parent.mkdir(parents=True, exist_ok=True)
        art.save(dst, "PNG")
        c0 = art.getpixel((0, 0))[3]
        c1 = art.getpixel((args.size - 1, 0))[3]
        c2 = art.getpixel((0, args.size - 1))[3]
        c3 = art.getpixel((args.size - 1, args.size - 1))[3]
        center = art.getpixel((args.size // 2, args.size // 2))[3]
        print(f"wrote keyed art {dst} ({art.size}, corners=({c0},{c1},{c2},{c3}), center={center})")
        return 0

    root = Path(args.repo_root)
    assets = root / "assets"
    assets.mkdir(parents=True, exist_ok=True)

    if args.source:
        raw = Image.open(args.source)
        keyed = remove_white_bg_floodfill(raw)
        logo_1024 = trim_and_center(keyed, canvas_size=1024, padding_ratio=0.07)
        logo_1024.save(assets / "logo.png", "PNG")
        print(f"wrote transparent {assets / 'logo.png'} ({logo_1024.size}, mode={logo_1024.mode})")
    elif args.from_transparent:
        logo_1024 = Image.open(args.from_transparent).convert("RGBA")
        if logo_1024.size != (1024, 1024):
            logo_1024 = trim_and_center(logo_1024, canvas_size=1024, padding_ratio=0.07)
    else:
        default_logo = assets / "logo.png"
        if not default_logo.exists():
            print("error: provide --source or --from-transparent", file=sys.stderr)
            return 1
        logo_1024 = Image.open(default_logo).convert("RGBA")

    if args.qa_sheet:
        build_qa_sheet(logo_1024, Path(args.qa_sheet))
        print(f"wrote QA sheet {args.qa_sheet}")

    # macOS Tahoe squircle icon (.icns)
    squircle = build_macos_squircle_icon(logo_1024, size=1024)
    if write_macos_icns(squircle, assets / "macos" / "Nimbus.icns"):
        print(f"wrote {assets / 'macos' / 'Nimbus.icns'}")

    # Windows multi-resolution transparent .ico
    win_dir = assets / "windows"
    win_dir.mkdir(parents=True, exist_ok=True)
    ico_sizes = [(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)]
    logo_1024.save(win_dir / "nimbus.ico", format="ICO", sizes=ico_sizes)
    print(f"wrote {win_dir / 'nimbus.ico'}")

    # Linux PNG icons (transparent RGBA)
    linux_dir = assets / "linux"
    linux_dir.mkdir(parents=True, exist_ok=True)
    logo_1024.resize((512, 512), Image.Resampling.LANCZOS).save(linux_dir / "nimbus-512.png", "PNG")
    logo_1024.resize((256, 256), Image.Resampling.LANCZOS).save(linux_dir / "nimbus-256.png", "PNG")
    print(f"wrote {linux_dir / 'nimbus-512.png'} & nimbus-256.png")

    # Android launcher mipmaps (rounded squircle on transparent background)
    android_dir = assets / "android"
    android_dir.mkdir(parents=True, exist_ok=True)
    squircle.resize((512, 512), Image.Resampling.LANCZOS).save(android_dir / "ic_launcher_512.png", "PNG")
    densities = {
        "mipmap-mdpi": 48,
        "mipmap-hdpi": 72,
        "mipmap-xhdpi": 96,
        "mipmap-xxhdpi": 144,
        "mipmap-xxxhdpi": 192,
    }
    for folder, sz in densities.items():
        d = android_dir / folder
        d.mkdir(parents=True, exist_ok=True)
        squircle.resize((sz, sz), Image.Resampling.LANCZOS).save(d / "ic_launcher.png", "PNG")
    print(f"wrote Android mipmap icons under {android_dir}")

    # Verify transparency corners
    c0 = logo_1024.getpixel((0, 0))[3]
    c1 = logo_1024.getpixel((1023, 0))[3]
    c2 = logo_1024.getpixel((0, 1023))[3]
    c3 = logo_1024.getpixel((1023, 1023))[3]
    center = logo_1024.getpixel((512, 512))[3]
    print(f"alpha check: corners=({c0},{c1},{c2},{c3}) center={center}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
