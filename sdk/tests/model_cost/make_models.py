#!/usr/bin/env python3
# Name:         make_models.py
# Description:  Makes the models satasset's estimate of an SH-2's time is taken from (#1050): a sheet of faces that share their
#               points and a set of faces that share none, FRAMES files of each, with fewer of their faces to the camera in
#               each one. The faces, the points and the commands of a frame then change apart from one another, which is what
#               tells what each takes. model_cost.py --fit checks the files in the repository are these.
# Version:      0.1.0
# Created:      27-12-2026
# Author:       Sebastian Toyos
#
#               Usage: python3 make_models.py [<folder>], this file's own when none is given.

import pathlib
import sys

FRAMES = 4
FACE = 8                # A face's side, in the view's units: some eight dots from 120 away
SHEET = (12, 8)         # Faces across and down
LOOSE = (8, 5)
LOOSE_STEP = 12
BEHIND = 1 / 4          # A turned strip is this much further back than the one before, so no two are in one plane

COLORS = (("one", (0.85, 0.45, 0.10)), ("two", (0.30, 0.55, 0.80)))


def sheet(frame):
	"""The sheet, folded back at a strip: the ones after it are behind the others and turned away."""
	across, down = SHEET
	fold = across - frame * across // FRAMES
	points = []
	for y in range(down + 1):
		for x in range(across + 1):
			back = max(0, x - fold)
			points.append(((x - 2 * back - fold / 2) * FACE, (y - down / 2) * FACE, -back * BEHIND))
	row = across + 1
	faces = [(y * row + x, y * row + x + 1, (y + 1) * row + x + 1, (y + 1) * row + x) for y in range(down) for x in range(across)]
	return points, faces


def loose(frame):
	"""Faces apart, the first ones turned."""
	across, down = LOOSE
	turned = frame * across * down // FRAMES
	points, faces = [], []
	for n in range(across * down):
		left = (n % across - (across - 1) / 2) * LOOSE_STEP - FACE / 2
		low = (n // across - (down - 1) / 2) * LOOSE_STEP - FACE / 2
		sides = (left + FACE, left) if n < turned else (left, left + FACE)
		faces.append(tuple(range(len(points), len(points) + 4)))
		points += [(sides[0], low, 0), (sides[1], low, 0), (sides[1], low + FACE, 0), (sides[0], low + FACE, 0)]
	return points, faces


MODELS = {"sheet": sheet, "loose": loose}


def text(name, frame):
	points, faces = MODELS[name](frame)
	lines = [f"# {name}, frame {frame}: made by make_models.py", "mtllib fit.mtl"]
	lines += ["v " + " ".join(f"{c:g}" for c in p) for p in points]
	for m, (material, _) in enumerate(COLORS):
		lines.append(f"usemtl {material}")
		lines += ["f " + " ".join(str(c + 1) for c in face) for n, face in enumerate(faces) if n % len(COLORS) == m]
	return "\n".join(lines) + "\n"


def files():
	"""Each file's name and text."""
	made = {f"{name}_{frame}.obj": text(name, frame) for name in MODELS for frame in range(FRAMES)}
	made["fit.mtl"] = "# Made by make_models.py\n" + "".join(
		f"newmtl {name}\nKd {' '.join(f'{c:g}' for c in color)}\n" for name, color in COLORS)
	return made


def main():
	folder = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).resolve().parent
	folder.mkdir(parents=True, exist_ok=True)
	for name, body in files().items():
		(folder / name).write_text(body, encoding="ascii", newline="\n")
	print(f"{len(files())} files in {folder}")


if __name__ == "__main__":
	main()
