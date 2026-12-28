# Name:         make_poses.py
# Description:  Writes poses.h, the camera poses of the #1108 disc: headings off the 1,024 steps a turn of Janus's
#               sine table, pitches up and down, the eye moving. camera.py reads the same header.
# Version:      0.1.0
# Created:      28-12-2026
# Author:       Sebastian Toyos

import math
import pathlib

POSES = 24
# Degrees, up positive: the port's 2.2 and others both ways.
PITCHES = (2.2, -8.0, 0.0, 7.0, -3.0, -12.0)
# The screen's focal distance in dots (90 degrees at 320) and its centre line, as main.c has them.
FOCAL = 160
CENTRE_Y = 112


def fix(v):
	return int(math.floor(v * 65536 + 0.5))


def main():
	rows = []
	for k in range(POSES):
		h = math.radians(k * 360.0 / POSES + 0.2)
		p = math.radians(PITCHES[k % len(PITCHES)])
		x = 5 * math.sin(2 * math.pi * k / POSES)
		z = 5 * math.cos(2 * math.pi * k / POSES)
		y = 6 + math.sin(k)
		t = (x + 32 * math.sin(h) * math.cos(p), y + 32 * math.sin(p), z + 32 * math.cos(h) * math.cos(p))
		# The floor's heading for rotation_floor_set, in angle_t (65,536 a turn), and its horizon line: the control.
		yaw = int(math.floor((math.degrees(h) + 180.0) * 65536 / 360 + 0.5)) & 0xFFFF
		horizon = int(math.floor(CENTRE_Y + FOCAL * math.tan(p) + 0.5))
		rows.append((fix(x), fix(y), fix(z), fix(t[0]), fix(t[1]), fix(t[2]), yaw, horizon))
	out = ["// Written by make_poses.py: a pose a row, the eye and the point it looks at (16.16), the control floor's",
		"// yaw (angle_t) and horizon line.", "#define POSE_COUNT %d" % POSES,
		"static const int32_t poses[POSE_COUNT][8] = {"]
	out += ["\t{ %s }," % ", ".join(str(v) for v in r) for r in rows]
	out += ["};", ""]
	(pathlib.Path(__file__).resolve().parent / "poses.h").write_text("\n".join(out), newline="\n")


if __name__ == "__main__":
	main()
