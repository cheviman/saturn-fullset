#!/usr/bin/env python3
"""
Name:         assets_cc0.py
Description:  Checks that every asset file tracked under sdk/samples/, sdk/tests/ and sdk/art/ is listed in the asset list
              with the licence CC0-1.0, that every listed file exists, and that the CC0 legal text is in the
              repository (issue #42): the examples' assets are free (CC0), so anyone can copy an example into
              their game.
Version:      0.2.0
Created:      25-11-2026
Modified:     25-11-2026, 13-12-2026 (0.1.1: compare_builds.txt, a disc list, is not an asset, #743),
              14-12-2026 (0.1.2: font files are assets too: .bdf, .ttf, .otf, #751), 22-12-2026 (0.1.3: math_sh2.txt),
              24-12-2026 (0.1.4: the files of Tiled, LDtk and Aseprite, #691; trackers' modules, #707),
              26-12-2026 (0.1.5: COLLADA models, #1047), 27-12-2026 (0.1.6: player_files.txt, #1099),
              29-12-2026 (0.2.0: sdk/art, .svg, and a row for a whole folder, #1191)
Author:       Sebastian Toyos

Why it is built this way (issue #42): the list is the record of where each asset came from and under which
licence, so an example can be copied into a game; the control proves the check sees a file nobody listed.

    py sdk/tests/assets_cc0.py [--root DIR] [--list FILE] [--control]
"""

import argparse
import os
import subprocess
import sys
from pathlib import Path

# The extensions that make a tracked file an asset, and the names among them that are build files or test inputs
# (compare_builds.py's disc list, #743; host.py's record of the SH-2's lines, #27; a disc maker's list, #1099), not assets.
ASSET_EXTENSIONS = (".png", ".wav", ".obj", ".dae", ".mtl", ".po", ".txt", ".tga", ".bmp", ".svg", ".pcm", ".raw", ".mid", ".sf2",
	".bdf", ".ttf", ".otf", ".tmj", ".tsj", ".tmx", ".tsx", ".ldtk",
	".ldtkl", ".ase", ".aseprite", ".mod", ".xm", ".s3m", ".it")
NOT_ASSETS = ("CMakeLists.txt", "compare_builds.txt", "math_sh2.txt", "player_files.txt")


def parse_args():
	parser = argparse.ArgumentParser(description="Check that tracked assets are listed as CC0-1.0.")
	parser.add_argument("--root", help="the repository's root")
	parser.add_argument("--list", help="the asset list file")
	parser.add_argument("--control", action="store_true", help="run the control")
	return parser.parse_args()


def get_tracked_assets(root):
	# git prints paths with / on every platform; -z splits on NUL to handle any name.
	result = subprocess.run(
		["git", "-C", str(root), "ls-files", "-z", "--", "sdk/samples", "sdk/tests", "sdk/art"],
		capture_output=True,
		check=True
	)
	tracked = []
	for name in result.stdout.split(b"\0"):
		if not name:
			continue
		path = name.decode("utf-8")
		if os.path.splitext(path)[1].lower() in ASSET_EXTENSIONS and os.path.basename(path) not in NOT_ASSETS:
			tracked.append(path)
	return tracked


def parse_list(list_path):
	# Only rows whose first cell is a path in backticks are entries.
	entries = {}
	order = []
	with open(list_path, "r", encoding="utf-8") as f:
		for line in f:
			line = line.strip()
			if not line:
				continue
			# A row starts and ends with |, which leaves an empty cell at each end.
			cells = [c.strip() for c in line.split("|")]
			while cells and not cells[0]:
				cells.pop(0)
			while cells and not cells[-1]:
				cells.pop()

			if not cells:
				continue

			first = cells[0]
			# The first cell must start and end with a backtick to be an entry.
			if len(first) < 2 or not first.startswith("`") or not first.endswith("`"):
				continue

			path = first[1:-1]
			# The licence is the last non-empty cell.
			licence = None
			for cell in reversed(cells):
				if cell:
					licence = cell
					break

			if path in entries:
				entries[path].append(licence)
			else:
				entries[path] = [licence]
				order.append(path)

	return entries, order


def main():
	args = parse_args()

	if args.root:
		root = Path(args.root).resolve()
	else:
		root = Path(__file__).resolve().parent.parent.parent

	if args.list:
		list_path = Path(args.list)
	else:
		list_path = root / "sdk" / "ASSETS.md"

	if not list_path.is_file():
		print(f"cannot read {list_path}", file=sys.stderr)
		return 2

	try:
		with open(list_path, "r", encoding="utf-8") as f:
			f.read()
	except (OSError, UnicodeDecodeError):
		print(f"cannot read {list_path}", file=sys.stderr)
		return 2

	tracked_assets = get_tracked_assets(root)

	# The control: a file nobody listed, in memory only, which must come out as unlisted and as nothing else.
	if args.control:
		tracked_assets.append("sdk/samples/control/unlisted.png")

	entries, order = parse_list(list_path)

	tracked_set = set(tracked_assets)
	listed_set = set(entries.keys())

	problems = []

	# A row whose path ends in / is every asset in that folder, and it is missing when there is none.
	folders = {p for p in listed_set if p.endswith("/")}
	unlisted = sorted(p for p in tracked_set - listed_set if not any(p.startswith(f) for f in folders))
	for p in unlisted:
		problems.append(f"unlisted: {p}")

	missing = sorted(p for p in listed_set - tracked_set if p not in folders or not any(t.startswith(p) for t in tracked_set))
	for p in missing:
		problems.append(f"missing: {p}")

	# A path listed twice with a licence other than CC0-1.0 is reported under both kinds: each row is an entry.
	licence_problems = []
	for path in order:
		licences = entries[path]
		for lic in licences:
			if lic != "CC0-1.0":
				licence_problems.append(f"licence: {path} {lic}")
	licence_problems.sort(key=lambda x: x.split("licence: ")[1].split(" ")[0])
	problems.extend(licence_problems)

	twice = sorted([p for p in entries if len(entries[p]) > 1])
	for p in twice:
		problems.append(f"twice: {p}")

	licence_file = root / "LICENSES" / "CC0-1.0.txt"
	if not licence_file.is_file():
		problems.append("no licence text: LICENSES/CC0-1.0.txt")
	else:
		with open(licence_file, "r", encoding="utf-8") as f:
			content = f.read()
		if "CC0 1.0 Universal" not in content:
			problems.append("no licence text: LICENSES/CC0-1.0.txt")

	for p in problems:
		print(p)

	A = len(tracked_assets)
	# L counts rows, so a path listed twice counts twice, as the twice line says.
	L = sum(len(v) for v in entries.values())
	P = len(problems)

	print(f"assets: {A} tracked, {L} listed, {P} problems")

	if args.control:
		expected_problem = "unlisted: sdk/samples/control/unlisted.png"
		if P == 1 and problems[0] == expected_problem:
			print("control: caught")
			return 0
		else:
			print("control: not caught")
			return 1
	else:
		if P == 0:
			return 0
		else:
			return 1


if __name__ == "__main__":
	sys.exit(main())
