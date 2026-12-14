"""
Name:         gen_atan.py
Description:  Writes fix16_atan.inc, fix16_atan2's table (#735): the arctangent of each ratio i / 256 from 0 to 1, in
              quarters of an angle_t unit (65536 a turn), rounded to the nearest.
Version:      0.1.0
Created:      13-12-2026
Modified:     13-12-2026
Author:       Sebastian Toyos

fix16_atan2 turns the point into the first eighth of a turn, where the ratio q = min / max is in [0, 1], and reads
the arctangent there from this table, linearly between the two entries around q. The entries are in quarters of a
unit so that the table's own rounding (an eighth of a unit at most) stays well under the final rounding to a unit;
the last entry, an eighth of a turn, is 0x2000 units, 32768 quarters, the largest an unsigned 16-bit entry holds.

    py gen_atan.py            # writes fix16_atan.inc beside this file
    py gen_atan.py --check    # exit 1 if fix16_atan.inc is not what this script writes
"""

import math
import sys
from pathlib import Path

# The table's steps over the ratio's [0, 1]: the top 8 of the fix16 ratio's 16 fraction bits pick the entry.
STEPS_SHIFT = 8
STEPS = 1 << STEPS_SHIFT
# The entries' fraction: quarters of an angle_t unit.
FRACTION_SHIFT = 2
# angle_t: a turn is 65536 (gamemath/angle.h).
ANGLE_TURN = 1 << 16

OUT = Path(__file__).resolve().parent / "fix16_atan.inc"


def entries():
	scale = ANGLE_TURN * (1 << FRACTION_SHIFT) / (2 * math.pi)
	return [round(math.atan(i / STEPS) * scale) for i in range(STEPS + 1)]


def text():
	values = entries()
	lines = [
		"/* -*- mode: c -*- */",
		"",
		"/* Written by gen_atan.py (#735): do not edit. The arctangent of i / FIX16_ATAN_TABLE_STEPS for i from 0 to",
		" * FIX16_ATAN_TABLE_STEPS, in units of 2^-FIX16_ATAN_TABLE_FRACTION_SHIFT of an angle_t unit (65536 a turn),",
		" * rounded to the nearest. */",
		"",
		f"#define FIX16_ATAN_TABLE_STEPS_SHIFT ({STEPS_SHIFT})",
		f"#define FIX16_ATAN_TABLE_STEPS ({STEPS})",
		f"#define FIX16_ATAN_TABLE_FRACTION_SHIFT ({FRACTION_SHIFT})",
		"",
		"static const uint16_t _lut_atan[FIX16_ATAN_TABLE_STEPS + 1] __aligned(16) = {",
	]
	for i in range(0, len(values), 8):
		row = ", ".join(f"0x{v:04X}" for v in values[i:i + 8])
		lines.append(f"    /* {i:3d} */ {row},")
	lines.append("};")
	return "\n".join(lines) + "\n"


def main():
	if len(sys.argv) > 1 and sys.argv[1] == "--check":
		current = OUT.read_text(encoding="utf-8") if OUT.is_file() else ""
		if current != text():
			print(f"{OUT.name} is not what gen_atan.py writes")
			return 1
		print(f"{OUT.name}: ok")
		return 0
	OUT.write_text(text(), encoding="utf-8", newline="\n")
	print(f"wrote {OUT}")
	return 0


if __name__ == "__main__":
	sys.exit(main())
