#!/usr/bin/env python3
"""Inline the animated OLED/PCB (docs/assets/airtrap-oled-animated.svg) into the
hero graphic (docs/assets/airtrap-hero.svg) between PCB_ANIMATION_BEGIN/END
markers. SVG-as-image cannot load external files, so the animation is embedded
as a nested <svg> with its SMIL intact. Re-run after changing either asset.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HERO = ROOT / "docs" / "assets" / "airtrap-hero.svg"
ANIM = ROOT / "docs" / "assets" / "airtrap-oled-animated.svg"

hero = HERO.read_text()
anim = ANIM.read_text()
inner = re.sub(r"^.*?<svg[^>]*>|</svg>\s*$", "", anim, flags=re.S).strip()
# Strip nested <title>/<desc> so the outer hero keeps unique id="title" / id="desc"
inner = re.sub(r"\s*<(?:title|desc)\b[^>]*>.*?</(?:title|desc)>\s*", "\n", inner, flags=re.S).strip()

nested = (
    '<svg x="445" y="100" width="300" height="385" viewBox="0 0 390 500">\n'
    + inner
    + "\n    </svg>"
)
out, n = re.subn(
    r"<!-- PCB_ANIMATION_BEGIN -->.*?<!-- PCB_ANIMATION_END -->",
    "<!-- PCB_ANIMATION_BEGIN -->\n    " + nested + "\n    <!-- PCB_ANIMATION_END -->",
    hero,
    flags=re.S,
)
assert n == 1, "PCB animation markers not found"
HERO.write_text(out)
print(f"wrote {HERO} ({len(out)} bytes, animated PCB inlined)")
