#!/usr/bin/env python3
"""Build the bilingual README hero boards from the theme screens.

Run from the repository root:
    python3 assets/readme/source/build_hero.py
"""
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[3]
SOURCE = Path(__file__).resolve().parent
README_DIR = ROOT / "assets" / "readme"
SCREENS = README_DIR / "screens"

PALETTE = {
    "bg_top": "#06101d",
    "bg_mid": "#0a1c30",
    "bg_bot": "#06101d",
    "cream": "#fff8e8",
    "gold": "#ffd66b",
    "gold_soft": "#ffe9b3",
    "muted": "#b9c9da",
    "meta": "#8fa7bd",
    "panel_line": "#ffffff",
}

THEMES = [
    ("01", "SILENT NIGHT", "theme-silent-night.png"),
    ("02", "CANDY CANE", "theme-candy-cane.png"),
    ("03", "FIRESIDE", "theme-fireside.png"),
    ("04", "AURORA", "theme-aurora.png"),
]


def star_points(cx, cy, outer, inner, points=5):
    import math
    coords = []
    for i in range(points * 2):
        r = outer if i % 2 == 0 else inner
        angle = -math.pi / 2 + i * math.pi / points
        coords.append(f"{cx + r * math.cos(angle):.1f},{cy + r * math.sin(angle):.1f}")
    return " ".join(coords)


def build(lang: str) -> str:
    zh = lang == "zh"
    copy = {
        "eyebrow_right": "ESP32-C3",
        "title": "AI Passport 八音盒" if zh else "AI Passport Music Box",
        "title_size": 68 if zh else 58,
        "tagline": "把一场雪夜八音盒，握在手心。" if zh else "A pocket music box for snowy Christmas nights.",
        "tagline_size": 30 if zh else 27,
        "desc1": (
            "120×160 像素雪景球 · 4 套圣诞主题 · 6 首经典旋律"
            if zh
            else "120×160 snow globe · 4 themes · 6 classic melodies"
        ),
        "desc2": (
            "摇一摇上发条，曲终自动续播（最多连播 3 遍）"
            if zh
            else "Shake to wind; each wind queues up to three playthroughs"
        ),
        "chips": (
            [("4 套主题", 118), ("6 首旋律", 118), ("摇一摇上发条", 162), ("离线运行", 118)]
            if zh
            else [("4 themes", 118), ("6 songs", 108), ("Shake to wind", 164), ("Offline", 104)]
        ),
        "themes_label": "四套像素主题" if zh else "FOUR PIXEL THEMES",
    }

    # 1280×720 board. Left: identity + four theme screens. Right: device.
    pills = []
    px = 56
    for label, width in copy["chips"]:
        pills.append(
            f'<rect x="{px}" y="318" width="{width}" height="42" rx="21" '
            f'fill="#ffffff" fill-opacity="0.06" stroke="#ffd66b" stroke-opacity="0.32"/>'
            f'<text x="{px + width / 2:.0f}" y="346" text-anchor="middle" '
            f'font-family="Noto Sans CJK SC, PingFang SC, -apple-system, Segoe UI, sans-serif" '
            f'font-size="20" font-weight="500" fill="#ffe9b3">{label}</text>'
        )
        px += width + 12

    cards = []
    card_xs = [56, 234, 412, 590]
    for (idx, name, file), x in zip(THEMES, card_xs):
        href = f"screens/{file}"
        cards.append(
            f'<g id="card-{idx}">'
            f'<rect x="{x + 2}" y="430" width="160" height="213" rx="13" fill="#02070d" opacity="0.55"/>'
            f'<image href="{href}" x="{x}" y="426" width="160" height="213" '
            f'preserveAspectRatio="xMidYMid slice" clip-path="url(#shot-clip)"/>'
            f'<rect x="{x}" y="426" width="160" height="213" rx="13" '
            f'fill="none" stroke="#ffffff" stroke-opacity="0.16" stroke-width="1.5"/>'
            f'<text x="{x + 4}" y="669" font-family="Noto Sans Mono CJK SC, ui-monospace, Menlo, monospace" '
            f'font-size="17" font-weight="600" fill="#ffd66b">{idx}</text>'
            f'<text x="{x + 32}" y="669" font-family="Noto Sans Mono CJK SC, ui-monospace, Menlo, monospace" '
            f'font-size="17" font-weight="500" fill="#dce8f5" letter-spacing="0.2">{name}</text>'
            f'</g>'
        )

    defs_clips = (
        '<clipPath id="shot-clip" clipPathUnits="objectBoundingBox">'
        '<rect x="0" y="0" width="1" height="1" rx="0.08125" ry="0.061"/></clipPath>'
    )

    # Sparse pixel snow / star field, kept away from the text column.
    snow = []
    for x, y, s, op in [
        (71, 42, 4, 0.55), (190, 24, 3, 0.35), (338, 47, 4, 0.45),
        (452, 22, 3, 0.3), (671, 42, 4, 0.5), (768, 96, 3, 0.35),
        (804, 530, 4, 0.35), (1190, 160, 3, 0.4), (1224, 322, 4, 0.3),
        (1206, 520, 3, 0.45), (760, 664, 3, 0.3), (34, 560, 4, 0.3),
        (118, 700, 3, 0.3), (960, 28, 3, 0.4), (1110, 36, 4, 0.3),
        (880, 668, 3, 0.3), (1244, 54, 3, 0.25),
    ]:
        snow.append(f'<rect x="{x}" y="{y}" width="{s}" height="{s}" fill="#fff8e8" opacity="{op}"/>')

    snow = "".join(snow)
    pills_svg = "".join(pills)
    cards_svg = "".join(cards)
    star_main = star_points(676 if zh else 720, 138, 17, 7)
    star_device = star_points(806, 126, 24, 10)

    svg = f'''<svg xmlns="http://www.w3.org/2000/svg" width="1280" height="720" viewBox="0 0 1280 720" role="img" aria-labelledby="title desc">
  <title id="title">{copy["title"]}</title>
  <desc id="desc">README cover showing four pixel-art theme screens and the AI Passport device.</desc>
  <defs>
    <linearGradient id="bg" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="{PALETTE["bg_top"]}"/>
      <stop offset="0.55" stop-color="{PALETTE["bg_mid"]}"/>
      <stop offset="1" stop-color="{PALETTE["bg_bot"]}"/>
    </linearGradient>
    <radialGradient id="glow" cx="50%" cy="50%" r="50%">
      <stop offset="0" stop-color="#2ec8a0" stop-opacity="0.22"/>
      <stop offset="0.55" stop-color="#1a5f86" stop-opacity="0.16"/>
      <stop offset="1" stop-color="#06101d" stop-opacity="0"/>
    </radialGradient>
    <radialGradient id="warm" cx="50%" cy="50%" r="50%">
      <stop offset="0" stop-color="#ffd66b" stop-opacity="0.15"/>
      <stop offset="1" stop-color="#ffd66b" stop-opacity="0"/>
    </radialGradient>
    {defs_clips}
  </defs>

  <rect width="1280" height="720" fill="url(#bg)"/>
  <rect width="1280" height="720" fill="url(#warm)" opacity="0.55"/>
  {snow}
  <circle cx="1018" cy="358" r="310" fill="url(#glow)"/>
  <circle cx="1018" cy="358" r="286" fill="none" stroke="#ffd66b" stroke-opacity="0.13" stroke-width="1.5"/>
  <circle cx="1018" cy="358" r="238" fill="none" stroke="#7fd7c2" stroke-opacity="0.08" stroke-width="1"/>

  <g id="title-block" font-family="Noto Sans CJK SC, PingFang SC, -apple-system, Segoe UI, sans-serif">
    <text x="56" y="78" font-family="Noto Sans Mono CJK SC, ui-monospace, Menlo, monospace" font-size="20" font-weight="500" letter-spacing="2.6" fill="#ffd66b">FOLOTOY AI PASSPORT</text>
    <text x="366" y="78" font-family="Noto Sans Mono CJK SC, ui-monospace, Menlo, monospace" font-size="18" letter-spacing="1.4" fill="#7f9bb4">/ {copy["eyebrow_right"]}</text>
    <polygon points="{star_main}" fill="#ffd66b" opacity="0.95"/>
    <text x="56" y="158" font-size="{copy["title_size"]}" font-weight="800" letter-spacing="-0.5" fill="{PALETTE["cream"]}">{copy["title"]}</text>
    <text x="56" y="214" font-size="{copy["tagline_size"]}" font-weight="600" fill="{PALETTE["gold"]}">{copy["tagline"]}</text>
    <text x="56" y="258" font-size="21" font-weight="400" fill="{PALETTE["muted"]}">{copy["desc1"]}</text>
    <text x="56" y="290" font-size="21" font-weight="400" fill="{PALETTE["muted"]}">{copy["desc2"]}</text>
    {pills_svg}
    <text x="56" y="407" font-size="20" font-weight="700" fill="#ffd66b">{copy["themes_label"]}</text>
  </g>

  <g id="theme-captures">
    {cards_svg}
  </g>

  <g id="device">
    <polygon points="{star_device}" fill="#ffd66b" opacity="0.6"/>
    <image href="device-silent-night.png" x="830" y="62" width="377" height="580"/>
  </g>
</svg>
'''
    return svg


def main():
    # Keep the SVG-relative copies in sync with the public Markdown assets.
    (SOURCE / "screens").mkdir(exist_ok=True)
    for _, _, file in THEMES:
        shutil.copy2(SCREENS / file, SOURCE / "screens" / file)
    for lang in ("zh", "en"):
        svg_path = SOURCE / f"hero-{lang}.svg"
        svg_path.write_text(build(lang), encoding="utf-8")
        out = README_DIR / f"hero-{lang}.png"
        subprocess.run(
            ["rsvg-convert", "-w", "1280", "-h", "720", "-o", str(out), str(svg_path)],
            check=True,
        )
        print(f"wrote {out.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
