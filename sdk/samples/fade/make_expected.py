#!/usr/bin/env python3
"""
Name:         make_expected.py
Description:  Writes the fade sample's expected.json (#69) from fade.h and the manual's rule: NBG0's colour
              wherever no quad is, and in quad k the quad's colour blended with NBG0's at ratio register k's
              value. ST-058-R2 p. 234 gives the ratio 32 steps of 5 bits, top image : second image = 31 : 1 to
              0 : 32, and doesn't say which end a value of 0 is: read as 31 - ratio : ratio + 1 it never shows
              the top image whole, read as 32 - ratio : ratio it does at 0. Nor does it say how the VDP2 widens a
              5-bit colour RAM channel to its 8-bit output, or rounds the blend: the console's answer is #169's.
              So a quad's channel may be anything from the lowest to the highest of what those readings give
              (each widening, each reading, truncated and rounded), seen as the frame check sees a dot, its
              8-bit channel's top 5 bits. A step is about 4/32 of the channel's span, and the range a step
              allows is narrower than that, so a quad at the wrong ratio still fails.
Version:      0.1.0
Created:      27-11-2026
Modified:     27-11-2026
Author:       Sebastian Toyos

    py sdk/samples/fade/make_expected.py
"""

import itertools
import json
import re
from pathlib import Path

HERE = Path(__file__).resolve().parent
# The blend's weights are in 32nds (5 bits, p. 234).
STEPS_OF_RATIO = 32


def defines(header):
	"""fade.h's #define NAME <integer> lines as a dict."""
	values = {}
	for line in header.read_text(encoding="utf-8").splitlines():
		m = re.match(r"#define\s+(FADE_\w+)\s+(-?\d+)\s*$", line)
		if m:
			values[m.group(1)] = int(m.group(2))
	return values


def widenings(c5):
	"""A 5-bit channel as 8 bits: shifted alone, or with its top bits repeated below."""
	return {c5 << 3, (c5 << 3) | (c5 >> 2)}


def channel(top5, second5, ratio):
	"""The top 5 bits of the blended 8-bit channel, every reading: the range between the lowest and the highest."""
	seen = set()
	for top8 in widenings(top5):
		for second8 in widenings(second5):
			for weight in (STEPS_OF_RATIO - 1 - ratio, STEPS_OF_RATIO - ratio):
				exact = (top8 * weight + second8 * (STEPS_OF_RATIO - weight)) / STEPS_OF_RATIO
				for v in (int(exact), int(exact + 0.5)):
					seen.add(min(v, 255) >> 3)
	return range(min(seen), max(seen) + 1)


def main():
	d = defines(HERE / "fade.h")
	nbg = [d["FADE_NBG_R"], d["FADE_NBG_G"], d["FADE_NBG_B"]]
	quad = [d["FADE_QUAD_R"], d["FADE_QUAD_G"], d["FADE_QUAD_B"]]
	w, h = d["FADE_WIDTH"], d["FADE_HEIGHT"]
	left, top = d["FADE_QUAD_LEFT"], d["FADE_QUAD_TOP"]
	qw, qh, gap = d["FADE_QUAD_W"], d["FADE_QUAD_H"], d["FADE_QUAD_GAP"]
	steps = d["FADE_STEPS"]
	pitch = qw + gap
	end = left + steps * pitch - gap

	regions = [
		{"name": "nbg-above", "x": 0, "y": 0, "w": w, "h": top, "rgb555": nbg},
		{"name": "nbg-below", "x": 0, "y": top + qh, "w": w, "h": h - top - qh, "rgb555": nbg},
		{"name": "nbg-left", "x": 0, "y": top, "w": left, "h": qh, "rgb555": nbg},
		{"name": "nbg-right", "x": end, "y": top, "w": w - end, "h": qh, "rgb555": nbg},
	]
	for k in range(steps):
		x = left + k * pitch
		ratio = d["FADE_RATIO_FIRST"] - d["FADE_RATIO_STEP"] * k
		ranges = [channel(quad[c], nbg[c], ratio) for c in range(3)]
		allowed = [list(rgb) for rgb in itertools.product(*ranges)]
		regions.append({"name": f"quad-{k}-ratio-{ratio}", "x": x, "y": top, "w": qw, "h": qh, "allowed": allowed})
		if k < steps - 1:
			regions.append({"name": f"nbg-gap-{k}", "x": x + qw, "y": top, "w": gap, "h": qh, "rgb555": nbg})

	lines = ["{", f"\t\"frames\": {d['FADE_FRAMES']},", "\t\"regions\": ["]
	lines += ["\t\t" + json.dumps(r) + ("," if i < len(regions) - 1 else "") for i, r in enumerate(regions)]
	lines += ["\t]", "}", ""]
	(HERE / "expected.json").write_text("\n".join(lines), encoding="utf-8", newline="\n")
	print(f"expected.json: {len(regions)} regions")


if __name__ == "__main__":
	main()
