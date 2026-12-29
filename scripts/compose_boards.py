#!/usr/bin/env python3
"""Compose all PCB SVGs in docs/*.svg into docs/assets/supported-boards.svg.

Compact, transparent-background "hand of cards" layout: all five companion
boards fan out slightly overlapping behind the primary target (docs/pcb.svg)
centered in front. No per-board labels — only a single bottom label listing
the supported variants. Each source SVG's internal ids/#refs are namespaced.
"""
import re
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DOCS = ROOT / "docs"
OUT = DOCS / "assets" / "supported-boards.svg"

WIDTH = 640
HEIGHT = 256

# Draw order: outermost back cards first, center target last (on top)
CARDS = [
    {"prefix": "c3sm", "file": "esp32-c3-supermini-pcb.svg", "cx": 134, "cy": 124, "rot": -22, "h": 140},
    {"prefix": "xiao", "file": "esp32-xiao-s3-plus-pcb.svg", "cx": 506, "cy": 124, "rot": 22, "h": 140},
    {"prefix": "c6sm", "file": "esp32-c6-supermini-pcb.svg", "cx": 202, "cy": 108, "rot": -14, "h": 150},
    {"prefix": "s3sm", "file": "esp32-s3-supermini-pcb.svg", "cx": 438, "cy": 108, "rot": 14, "h": 150},
    {"prefix": "c6dev", "file": "esp32-c6-dev-pcb.svg", "cx": 270, "cy": 99, "rot": -6, "h": 160},
    {"prefix": "c3oled", "file": "pcb.svg", "cx": 334, "cy": 102, "rot": 2, "h": 174},
]


def load_namespaced_svg(path: Path, prefix: str) -> tuple[float, float, str]:
    raw = path.read_text(encoding="utf-8")
    m_vb = re.search(r'viewBox="([^"]+)"', raw)
    assert m_vb, f"Missing viewBox in {path}"
    vx, vy, vw, vh = [float(v) for v in m_vb.group(1).split()]
    assert vx == 0 and vy == 0, f"Expected zero viewBox origin in {path}"

    inner = re.sub(r"^.*?<svg[^>]*>|</svg>\s*$", "", raw, flags=re.S).strip()

    ids = set(re.findall(r'\bid="([^"]+)"', inner))
    for old_id in sorted(ids, key=len, reverse=True):
        new_id = f"{prefix}-{old_id}"
        inner = re.sub(rf'\bid="{re.escape(old_id)}"', f'id="{new_id}"', inner)
        inner = re.sub(rf'href="#{re.escape(old_id)}"', f'href="#{new_id}"', inner)
        inner = re.sub(rf'url\(#{re.escape(old_id)}\)', f'url(#{new_id})', inner)

    return vw, vh, inner


def build_svg() -> str:
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{HEIGHT}" '
        f'viewBox="0 0 {WIDTH} {HEIGHT}" role="img" aria-labelledby="boards-title">',
        '  <title id="boards-title">Supported ESP32 variants: ESP32-C3, ESP32-C6, ESP32-S3</title>',
        '  <defs>',
        '    <filter id="cardShadow" x="-20%" y="-20%" width="140%" height="140%">',
        '      <feDropShadow dx="0" dy="3" stdDeviation="4" flood-color="#000000" flood-opacity="0.38"/>',
        '    </filter>',
        '  </defs>',
        '',
    ]

    for c in CARDS:
        vw, vh, inner = load_namespaced_svg(DOCS / c["file"], c["prefix"])
        scale = c["h"] / vh
        draw_w = vw * scale
        draw_h = vh * scale
        parts.append(
            f'  <g filter="url(#cardShadow)" '
            f'transform="translate({c["cx"]} {c["cy"]}) rotate({c["rot"]}) '
            f'translate({-draw_w / 2:.1f} {-draw_h / 2:.1f}) scale({scale:.4f})">'
        )
        parts.append(f'    <!-- {c["file"]} -->')
        parts.append(inner)
        parts.append('  </g>')

    parts.extend([
        '',
        '  <g transform="translate(320 226)" '
        'font-family="-apple-system, \'Segoe UI\', Roboto, Helvetica, Arial, sans-serif">',
        '    <rect x="-132" y="-17" width="264" height="34" rx="17" '
        'fill="#0d1117" fill-opacity="0.88" stroke="#30363d" stroke-width="1"/>',
        '    <text y="0" text-anchor="middle" dominant-baseline="central" '
        'font-size="16" font-weight="700" letter-spacing="1.6">',
        '      <tspan fill="#f0f6fc">ESP32</tspan>',
        '      <tspan fill="#6e7681"> · </tspan>',
        '      <tspan fill="#58a6ff">C3</tspan>',
        '      <tspan fill="#6e7681"> · </tspan>',
        '      <tspan fill="#3fb950">C6</tspan>',
        '      <tspan fill="#6e7681"> · </tspan>',
        '      <tspan fill="#d2a8ff">S3</tspan>',
        '    </text>',
        '  </g>',
        '</svg>',
        '',
    ])
    return "\n".join(parts)


def main() -> None:
    svg = build_svg()
    ET.fromstring(svg)
    ids = re.findall(r'\bid="([^"]+)"', svg)
    dups = {i for i in ids if ids.count(i) > 1}
    assert not dups, f"Duplicate SVG IDs found: {dups}"

    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(svg, encoding="utf-8")
    print(f"wrote {OUT} ({len(svg)} bytes, {len(ids)} unique ids, 0 duplicates)")


if __name__ == "__main__":
    main()
