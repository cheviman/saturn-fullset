# Name:         reference.py
# Description:  What libgame2d's calls must leave on the screen (#46), dot by dot, worked out apart from the library:
#               from game2d.h's words, the VDP1 User's Manual (ST-013-R3), dbgio's font table and the sheets' PNGs.
#               primitives.py, features.py and pong.py draw what their programs draw with it, and features.py
#               counts the commands of the text (#373). It never looks at any emulator output.
# Version:      0.2.0
# Created:      30-11-2026
# Modified:     30-11-2026
# Author:       Sebastian Toyos

import os
import re
import sys

_HERE = os.path.dirname(os.path.abspath(__file__))
TESTS = os.path.dirname(_HERE)
SDK = os.path.dirname(TESTS)
sys.path.insert(0, TESTS)
import framecheck

# game2d.h's GAME_WIDTH and GAME_HEIGHT.
WIDTH = 320
HEIGHT = 224
# Janus's dbgio font, the built-in one: 256 glyphs of 8 rows, a byte a row, its bit 0 the row's left dot
# (kernel/dbgio/font/font.c, _1bpp_4bpp_convert: bits 0 and 1 are the first byte's two dots).
FONT = os.path.join(SDK, "janus", "libjanus", "kernel", "dbgio", "font", "default_font.c")
GLYPH_SIDE = 8
GLYPHS = 256
FIRST_CHAR, LAST_CHAR, MISSING = 0x20, 0x7E, ord("?")
# A picture's dot is drawn from this alpha up (tools/asset/satasset.c's transparent index 0 below it), as its 5 bits
# a channel.
ALPHA_OPAQUE = 128
CHANNEL_SHIFT = 3
# The VDP1's character width step: satasset pads a frame to it with transparent dots.
WIDTH_STEP = 8

NONE, HORIZONTAL, VERTICAL, BOTH = 0, 1, 2, 3


def rgb(red, green, blue):
	return (red, green, blue)


# game2d.h's COLOR_*.
COLORS = {
	"COLOR_BLACK": rgb(0, 0, 0), "COLOR_GRAY": rgb(16, 16, 16), "COLOR_WHITE": rgb(31, 31, 31),
	"COLOR_RED": rgb(31, 0, 0), "COLOR_ORANGE": rgb(31, 16, 0), "COLOR_YELLOW": rgb(31, 31, 0),
	"COLOR_GREEN": rgb(0, 31, 0), "COLOR_CYAN": rgb(0, 31, 31), "COLOR_BLUE": rgb(0, 0, 31),
	"COLOR_MAGENTA": rgb(31, 0, 31),
}


def read_font():
	"""The font's rows, FONT_GLYPHS x GLYPH_SIDE bytes, from the table in its source."""
	with open(FONT, "r", encoding="utf-8") as f:
		text = f.read()
	m = re.search(r"_default_font_cg\[[^\]]*\][^=]*=\s*\{([^}]*)\}", text)
	rows = [int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]+", m.group(1))]
	if len(rows) != GLYPHS * GLYPH_SIDE:
		raise ValueError("%s: %d rows, expected %d" % (FONT, len(rows), GLYPHS * GLYPH_SIDE))
	return rows


def read_sheet(path, width, height):
	"""A sheet's frames, left to right and top to bottom: rows of 5-bit colours, None where nothing is drawn, each
	row padded on the right to the VDP1's width step."""
	w, h, rgba = framecheck.read_rgba(path)
	padded = -(-width // WIDTH_STEP) * WIDTH_STEP
	frames = []
	for top in range(0, h, height):
		for left in range(0, w, width):
			frame = []
			for y in range(top, top + height):
				row = []
				for x in range(left, left + width):
					r, g, b, a = rgba[(y * w + x) * 4:(y * w + x) * 4 + 4]
					row.append(None if a < ALPHA_OPAQUE else tuple(v >> CHANNEL_SHIFT for v in (r, g, b)))
				frame.append(row + [None] * (padded - width))
			frames.append(frame)
	return frames


def read_letters(path, chars, width, height, spacing):
	"""A font of satasset's: each character's rows of dots and how far the pen goes after it, the glyph's last column
	with a dot, plus 1 and the spacing (tools/asset/satasset.c, WIDTHS; a glyph with no dots is as wide as all)."""
	with open(chars, "r", encoding="utf-8-sig") as f:
		names = [c for c in f.read() if c != "\n"]
	letters = {}
	for name, rows in zip(names, read_sheet(path, width, height)):
		columns = [x for row in rows for x, dot in enumerate(row) if dot is not None]
		letters[name] = (rows, (max(columns) + 1 if columns else width) + spacing)
	return letters


def read_picture(path):
	"""A picture as a tile map shows it: rows of 5-bit colours, None where what is under shows."""
	w, h, rgba = framecheck.read_rgba(path)
	return read_sheet(path, w, h)[0]


class Screen:
	"""The screen the calls draw on. The VDP1's dots are in sprites, 5-bit colours, None where nothing is drawn; the
	tile maps, under or over them, in maps, as (map, x, y) with each map's order in over or under. A line on a slope
	has a dot on one of two places for each step of its longer side (game2d.h's drawLine): both are in either, as
	(place, place, colour), and what is under them stays in sprites."""

	def __init__(self, font, under=(), over=()):
		self.font = font
		self.back = COLORS["COLOR_BLACK"]
		self.sprites = [[None] * WIDTH for _ in range(HEIGHT)]
		self.under = under
		self.over = over
		self.maps = []
		self.either = []
		self.camera = None
		# The text's commands: one for each glyph with a dot of its box on the screen, a space's too (game2d.h's
		# drawText), and those counted at each countCommands. Only the text's are counted.
		self.commands = 0
		self.counts = []
		self._counted = 0

	def rows(self):
		"""Each dot's colour: the background, the maps under the sprites in their order, the sprites and the maps
		over them."""
		rows = [[self.back] * WIDTH for _ in range(HEIGHT)]

		def paint(order):
			for picture in order:
				for drawn, x0, y0 in self.maps:
					if drawn is not picture:
						continue
					for y in range(HEIGHT):
						line = picture[(y - y0) % len(picture)]
						for x in range(WIDTH):
							dot = line[(x - x0) % len(line)]
							if dot is not None:
								rows[y][x] = dot

		paint(self.under)
		for y in range(HEIGHT):
			for x in range(WIDTH):
				if self.sprites[y][x] is not None:
					rows[y][x] = self.sprites[y][x]
		paint(self.over)
		return rows

	def slanted(self):
		"""The steps of slanted lines with both places on the screen, which compare judges."""
		return sum(1 for low, high, _ in self.either
			if all(0 <= x < WIDTH and 0 <= y < HEIGHT for x, y in (low, high)))

	def _at(self, x, y):
		if self.camera is None:
			return x, y
		return x - self.camera[0], y - self.camera[1]

	def _glyph_seen(self, x, y, width, height):
		"""A glyph's box at (x, y) has a dot on the screen: it takes a command."""
		seen = x < WIDTH and y < HEIGHT and x + width > 0 and y + height > 0
		self.commands += seen
		return seen

	def countCommands(self):
		self.counts.append(self.commands - self._counted)
		self._counted = self.commands

	def _dot(self, x, y, color):
		if 0 <= x < WIDTH and 0 <= y < HEIGHT:
			self.sprites[y][x] = color

	def clearBackground(self, color):
		self.back = color

	def drawTileMap(self, picture, x, y):
		if any(drawn is picture for drawn, _, _ in self.maps):
			raise ValueError("drawTileMap twice")
		if not any(p is picture for p in tuple(self.under) + tuple(self.over)):
			raise ValueError("a map in no order")
		self.maps.append((picture,) + self._at(x, y))

	def beginCamera(self, camera):
		if self.camera is not None:
			raise ValueError("beginCamera twice")
		self.camera = camera

	def endCamera(self):
		if self.camera is None:
			raise ValueError("endCamera without beginCamera")
		self.camera = None

	def drawRectangle(self, x, y, width, height, color):
		x, y = self._at(x, y)
		for row in range(max(y, 0), min(y + height, HEIGHT)):
			for column in range(max(x, 0), min(x + width, WIDTH)):
				self.sprites[row][column] = color

	def drawLine(self, x0, y0, x1, y1, color):
		x0, y0 = self._at(x0, y0)
		x1, y1 = self._at(x1, y1)
		dx, dy = x1 - x0, y1 - y0
		steps = max(abs(dx), abs(dy))
		if steps == 0:
			self._dot(x0, y0, color)
			return
		for i in range(steps + 1):
			# Where the straight line is at this step: exact on one axis, between two dots on the other.
			xn, yn = x0 * steps + i * dx, y0 * steps + i * dy
			low = (xn // steps, yn // steps)
			high = (-(-xn // steps), -(-yn // steps))
			if low == high:
				self._dot(low[0], low[1], color)
			else:
				self.either.append((low, high, color))

	def drawCircle(self, x, y, radius, color):
		x, y = self._at(x, y)
		for dy in range(-radius, radius + 1):
			for dx in range(-radius, radius + 1):
				if dx * dx + dy * dy <= radius * radius + radius:
					self._dot(x + dx, y + dy, color)

	def drawText(self, text, x, y, color):
		x, y = self._at(x, y)
		pen = x
		for char in text:
			if char == "\n":
				pen = x
				y += GLYPH_SIDE
				continue
			code = ord(char) if FIRST_CHAR <= ord(char) <= LAST_CHAR else MISSING
			if not self._glyph_seen(pen, y, GLYPH_SIDE, GLYPH_SIDE):
				pen += GLYPH_SIDE
				continue
			for row in range(GLYPH_SIDE):
				bits = self.font[code * GLYPH_SIDE + row]
				for column in range(GLYPH_SIDE):
					if (bits >> column) & 1:
						self._dot(pen + column, y + row, color)
			pen += GLYPH_SIDE

	def drawTextFont(self, letters, text, x, y):
		x, y = self._at(x, y)
		left = x
		for char in text:
			if char == "\n":
				x = left
				y += len(next(iter(letters.values()))[0])
				continue
			rows, advance = letters.get(char, letters["?"])
			if not self._glyph_seen(x, y, len(rows[0]), len(rows)):
				x += advance
				continue
			for j, row in enumerate(rows):
				for i, dot in enumerate(row):
					if dot is not None:
						self._dot(x + i, y + j, dot)
			x += advance

	def drawSprite(self, sprite, x, y):
		self.drawSpriteFrame(sprite, 0, x, y, NONE)

	def drawSpriteFrame(self, sprite, frame, x, y, flip):
		rows = sprite[frame]
		self.drawSpriteScaled(sprite, frame, x, y, len(rows[0]), len(rows), flip)

	def drawSpriteScaled(self, sprite, frame, x, y, width, height, flip):
		"""At its size, or a whole number of times larger: then each dot of the frame is that many each way, the only
		even way to show them. Another size is the VDP1's own stepping, so it isn't drawn here."""
		x, y = self._at(x, y)
		rows = sprite[frame]
		if width % len(rows[0]) or height % len(rows):
			raise ValueError("a sprite of %dx%d at %dx%d: not a whole number of times" %
				(len(rows[0]), len(rows), width, height))
		for j in range(height):
			v = j * len(rows) // height
			if flip & VERTICAL:
				v = len(rows) - 1 - v
			for i in range(width):
				u = i * len(rows[0]) // width
				if flip & HORIZONTAL:
					u = len(rows[0]) - 1 - u
				if rows[v][u] is not None:
					self._dot(x + i, y + j, rows[v][u])


def read_program(path, function):
	"""(constants, statements) of a program: its #defines with a value, as their text, and the function's lines
	between its braces, comments and blank lines left out, each as (line number, text)."""
	with open(path, "r", encoding="utf-8") as f:
		lines = f.read().splitlines()
	constants, statements = {}, []
	inside = None
	for number, line in enumerate(lines, 1):
		m = re.match(r"#define\s+(\w+)\s+(.+?)\s*$", line)
		if m:
			constants.setdefault(m.group(1), m.group(2))
		if inside is None:
			if re.match(r"%s\(void\)$" % function, line):
				inside = False
		elif not inside:
			inside = line == "{"
		elif line == "}":
			return constants, statements
		else:
			text = line.strip()
			if text and not text.startswith("//"):
				statements.append((number, text))
	raise ValueError("%s: no %s(void)" % (path, function))


_CAMERA = re.compile(r"\(Camera\)\{([^}]*)\}")


def run(path, screen, names, buttons=(), function="drawScene"):
	"""Draws the program's function, drawScene unless another is named, on the screen. names: the values of what
	isn't a number, a colour or one of the file's #defines (its sprites and maps). buttons: the ones held down. A
	line that is neither a call of the screen's nor the if of a button stops the test: nothing is left out."""
	# eval reads this repository's own sample, the numbers and names of its calls, with no builtins.
	constants, statements = read_program(path, function)
	scope = dict(COLORS)
	scope.update({"COLOR_RGB": rgb, "GAME_WIDTH": WIDTH, "GAME_HEIGHT": HEIGHT, "FLIP_NONE": NONE,
		"FLIP_HORIZONTAL": HORIZONTAL, "FLIP_VERTICAL": VERTICAL, "FLIP_BOTH": BOTH,
		"camera_": lambda x, y: (x, y)})
	scope.update(names)
	for name, text in constants.items():
		scope[name] = eval(text, {"__builtins__": {}}, scope)
	on = []
	for number, text in statements:
		m = re.match(r"if \(isButtonDown\((\w+)\)\) \{$", text)
		if m:
			on.append(m.group(1) in buttons)
			continue
		if text == "} else {":
			on[-1] = not on[-1]
			continue
		if text == "}":
			on.pop()
			continue
		m = re.match(r"(\w+)\((.*)\);$", text)
		call = getattr(screen, m.group(1), None) if m else None
		if call is None or m.group(1).startswith("_"):
			raise ValueError("%s:%d: not a call this test knows: %s" % (path, number, text))
		if all(on):
			args = _CAMERA.sub(r"camera_(\1)", m.group(2))
			args = eval("(%s,)" % args if args else "()", {"__builtins__": {}}, scope)
			call(*args)
	if on:
		raise ValueError("%s: an if without its end" % path)


# The FNV-1a hash of saturn_headless's --frame-hashes (emu/src/headless/headless.cpp, fnv1a), over the frame's RGBA
# bytes, each channel its 5 bits with three zeros under them and the alpha 255.
FNV_OFFSET = 0x811C9DC5
FNV_PRIME = 0x01000193


def frame_hash(screen):
	"""What --frame-hashes gives for the screen, which must have no slanted line: those have no one picture."""
	if screen.either:
		raise ValueError("a frame with slanted lines has no one hash")
	value = FNV_OFFSET
	for row in screen.rows():
		for dot in row:
			for byte in (dot[0] << CHANNEL_SHIFT, dot[1] << CHANNEL_SHIFT, dot[2] << CHANNEL_SHIFT, 255):
				value = ((value ^ byte) * FNV_PRIME) & 0xFFFFFFFF
	return "%08x" % value


def read_hashes(path):
	"""(frame, hash) for each line of a --frame-hashes file."""
	with open(path, "r", encoding="utf-8") as f:
		return [(int(line.split()[0]), line.split()[1]) for line in f]


def compare(screen, width, height, rgba):
	"""The frame's dots against the screen's, all of them. Returns the FAIL lines."""
	if (width, height) != (WIDTH, HEIGHT):
		return ["FAIL frame: %dx%d, expected %dx%d" % (width, height, WIDTH, HEIGHT)]

	def got(x, y):
		i = (y * width + x) * 4
		return tuple(v >> CHANNEL_SHIFT for v in rgba[i:i + 3])

	rows, lines, loose = screen.rows(), [], set()
	for low, high, color in screen.either:
		seen = [p for p in (low, high) if 0 <= p[0] < WIDTH and 0 <= p[1] < HEIGHT]
		loose.update(seen)
		drawn = [p for p in seen if got(*p) == color]
		rest = [p for p in seen if p not in drawn]
		if len(seen) == 2 and (len(drawn) != 1 or got(*rest[0]) != rows[rest[0][1]][rest[0][0]]):
			lines.append("FAIL line: not one dot of %s at %s or %s, which are %s and %s" %
				(color, low, high, got(*low), got(*high)))
	wrong = [(x, y) for y in range(HEIGHT) for x in range(WIDTH)
		if (x, y) not in loose and got(x, y) != rows[y][x]]
	if wrong:
		x, y = wrong[0]
		box = (min(p[0] for p in wrong), min(p[1] for p in wrong),
			max(p[0] for p in wrong), max(p[1] for p in wrong))
		lines.append("FAIL frame: %d dots differ, from (%d, %d) to (%d, %d); the first, (%d, %d), is %s, expected %s" %
			((len(wrong),) + box + (x, y, got(x, y), rows[y][x])))
	return lines
