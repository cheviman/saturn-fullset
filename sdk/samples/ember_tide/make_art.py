"""
Name:         make_art.py
Description:  Draws EMBER TIDE's pictures (#664): the sprite sheets, the tile maps' pictures and the rotation
              screen's, all original and CC0, from code alone. Deterministic: the same files every run.
Version:      0.1.0
Created:      17-12-2026
Modified:     17-12-2026
Author:       Sebastian Toyos

Usage: py -3.14t make_art.py [<out folder>]    (default: this script's folder)

Integer arithmetic only (a parabola for the sine, an LCG for the noise), so the files are the same bytes on every
platform. Every dot is opaque or transparent, every channel a multiple of 8 (the console keeps 5 bits), and each
picture keeps to the colours its format holds: 15 and transparency for a 16-colour sheet or map.
"""

import os
import sys

from PIL import Image, ImageDraw

# ---------------------------------------------------------------------------------------------------------------------
# Shared
# ---------------------------------------------------------------------------------------------------------------------

TRANSPARENT = (0, 0, 0, 0)
OPAQUE = 255
# The integer sine: PHASE_TURN steps a turn, a parabola each half (the game's wave(), play.c).
PHASE_TURN = 256
PHASE_HALF = PHASE_TURN // 2
PHASE_QUARTER = PHASE_TURN // 4
# The LCG every generated asset of the repository uses.
LCG_MULTIPLIER = 1103515245
LCG_INCREMENT = 12345
LCG_MASK = 0x7FFFFFFF
LCG_SHIFT = 16

# The tile maps the line scroll and the stage use fill a page's side that divides 64 tiles (scroll_plane.c): 256 rows,
# the screen's 224 and 32 never shown.
MAP_ROWS = 256
SCREEN_ROWS = 224
# Where the sea begins: the horizon, the cliffs' base row under it.
HORIZON = 112


def lcg(seed):
	state = seed
	while True:
		state = (state * LCG_MULTIPLIER + LCG_INCREMENT) & LCG_MASK
		yield state >> LCG_SHIFT


def wave(phase, amplitude):
	"""amplitude * sin(phase / PHASE_TURN of a turn), by a parabola each half (4x(1 - x)): within 6% of the sine."""
	p = phase % PHASE_TURN
	q = p % PHASE_HALF
	value = amplitude * q * (PHASE_HALF - q) // (PHASE_QUARTER * PHASE_QUARTER)
	return value if p < PHASE_HALF else -value


def blank(width, height, colour=None):
	return Image.new("RGBA", (width, height), TRANSPARENT if colour is None else colour + (OPAQUE,))


def put(img, x, y, colour):
	if 0 <= x < img.width and 0 <= y < img.height:
		img.putpixel((x, y), colour + (OPAQUE,))


def ellipse(img, box, colour, wrap=0):
	"""A filled ellipse, and its copies a wrap's width to each side so a repeating picture has no seam."""
	draw = ImageDraw.Draw(img)
	for shift in ((-wrap, 0, wrap) if wrap else (0,)):
		draw.ellipse([box[0] + shift, box[1], box[2] + shift, box[3]], fill=colour + (OPAQUE,))


def polygon(img, points, colour):
	ImageDraw.Draw(img).polygon(points, fill=colour + (OPAQUE,))


def mask_of(width, height, shapes):
	"""A 1-bit mask of shapes: ("ellipse", box) or ("polygon", points)."""
	mask = Image.new("1", (width, height), 0)
	draw = ImageDraw.Draw(mask)
	for kind, geometry in shapes:
		if kind == "ellipse":
			draw.ellipse(geometry, fill=1)
		else:
			draw.polygon(geometry, fill=1)
	return mask


def fill_mask(img, mask, colour, phase=None, origin=(0, 0)):
	"""Paints the mask's dots, all of them or a checker of them (phase 0 or 1): a 50% dither."""
	ox, oy = origin
	for y in range(mask.height):
		for x in range(mask.width):
			if mask.getpixel((x, y)) and (phase is None or (x + y) % 2 == phase):
				put(img, ox + x, oy + y, colour)


def outline(img, colour, x0=0, x1=None):
	"""A dot of colour around every opaque shape between columns x0 and x1, on its transparent neighbours."""
	x1 = img.width if x1 is None else x1
	edge = []
	for y in range(img.height):
		for x in range(x0, x1):
			if img.getpixel((x, y))[3] != 0:
				continue
			for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
				nx, ny = x + dx, y + dy
				if x0 <= nx < x1 and 0 <= ny < img.height and img.getpixel((nx, ny))[3] != 0:
					edge.append((x, y))
					break
	for x, y in edge:
		put(img, x, y, colour)


def sheet(frames):
	"""One row of equal frames."""
	width, height = frames[0].size
	out = blank(width * len(frames), height)
	for i, frame in enumerate(frames):
		out.paste(frame, (i * width, 0))
	return out


def framed(width, height, count, draw):
	"""A sheet of count frames, each drawn by draw(img, frame) and outlined on its own."""
	frames = []
	for i in range(count):
		img = blank(width, height)
		draw(img, i)
		outline(img, OUTLINE)
		frames.append(img)
	return sheet(frames)


# The outline of every sprite: a near-black violet.
OUTLINE = (16, 8, 32)

# ---------------------------------------------------------------------------------------------------------------------
# 1. sky_far.png: the moon and three bands of storm clouds, repeating left to right.
# ---------------------------------------------------------------------------------------------------------------------

SKY_WIDTH = 512
MOON_X, MOON_Y, MOON_RADIUS = 400, 48, 28
MOON_HALO = 6
# The craters: (x, y, radius) from the moon's centre.
MOON_CRATERS = [(-9, -8, 6), (8, 4, 7), (-4, 13, 4)]
# The moon's dark side: the disc shifted by MOON_SHADE, so a crescent of shade stays on its lower right.
MOON_SHADE = 6
# Each band: (top, bottom, clouds, seed).
CLOUD_BANDS = [(20, 60, 9, 0x51A1), (70, 100, 11, 0x51A2), (96, 120, 13, 0x51A3)]
CLOUD_WIDTH_MIN, CLOUD_WIDTH_SPAN = 48, 72
# The lit top of a cloud: the same ellipse CLOUD_LIFT dots up and CLOUD_SHRINK narrower, in a lighter colour.
CLOUD_LIFT = 4
CLOUD_SHRINK = 10
PAL_SKY = {
	"halo": (56, 48, 96),
	"moon_light": (240, 232, 200),
	"moon": (216, 208, 176),
	"moon_shade": (176, 168, 152),
	"crater": (160, 152, 136),
	"cloud_dark": (32, 24, 64),
	"cloud": (56, 48, 96),
	"cloud_lit": (88, 80, 136),
	"cloud_rim": (136, 128, 176),
}


def draw_sky_far():
	img = blank(SKY_WIDTH, MAP_ROWS)
	halo = mask_of(SKY_WIDTH, MAP_ROWS, [("ellipse", [MOON_X - MOON_RADIUS - MOON_HALO, MOON_Y - MOON_RADIUS - MOON_HALO,
		MOON_X + MOON_RADIUS + MOON_HALO, MOON_Y + MOON_RADIUS + MOON_HALO])])
	fill_mask(img, halo, PAL_SKY["halo"], 0)
	ellipse(img, [MOON_X - MOON_RADIUS, MOON_Y - MOON_RADIUS, MOON_X + MOON_RADIUS, MOON_Y + MOON_RADIUS],
		PAL_SKY["moon_shade"])
	ellipse(img, [MOON_X - MOON_RADIUS, MOON_Y - MOON_RADIUS, MOON_X + MOON_RADIUS - MOON_SHADE,
		MOON_Y + MOON_RADIUS - MOON_SHADE], PAL_SKY["moon"])
	ellipse(img, [MOON_X - MOON_RADIUS + MOON_SHADE, MOON_Y - MOON_RADIUS + MOON_SHADE // 2,
		MOON_X - MOON_SHADE, MOON_Y - MOON_SHADE], PAL_SKY["moon_light"])
	for dx, dy, r in MOON_CRATERS:
		ellipse(img, [MOON_X + dx - r, MOON_Y + dy - r, MOON_X + dx + r, MOON_Y + dy + r], PAL_SKY["crater"])
		ellipse(img, [MOON_X + dx - r + 1, MOON_Y + dy - r + 1, MOON_X + dx + r - 2, MOON_Y + dy + r - 2],
			PAL_SKY["moon_shade"])
	for top, bottom, count, seed in CLOUD_BANDS:
		noise = lcg(seed)
		clouds = []
		for i in range(count):
			cx = i * SKY_WIDTH // count + next(noise) % (SKY_WIDTH // count)
			w = CLOUD_WIDTH_MIN + next(noise) % CLOUD_WIDTH_SPAN
			h = (bottom - top) // 2 + next(noise) % ((bottom - top) // 2)
			cy = bottom - h // 2 - next(noise) % 4
			clouds.append((cx, cy, w, h))
		# The underside dithered (thin cloud), then the body, the lit tops and their rims.
		for cx, cy, w, h in clouds:
			under = mask_of(SKY_WIDTH * 3, MAP_ROWS, [("ellipse", [cx + SKY_WIDTH - w // 2, cy - h // 2 + 3,
				cx + SKY_WIDTH + w // 2, cy + h // 2 + 3])])
			for x in range(SKY_WIDTH * 3):
				for y in range(top, min(bottom + 8, HORIZON + 8)):
					if under.getpixel((x, y)) and (x + y) % 2 == 0:
						put(img, x % SKY_WIDTH, y, PAL_SKY["cloud_dark"])
		for cx, cy, w, h in clouds:
			ellipse(img, [cx - w // 2, cy - h // 2, cx + w // 2, cy + h // 2], PAL_SKY["cloud"], SKY_WIDTH)
		for cx, cy, w, h in clouds:
			ellipse(img, [cx - w // 2 + CLOUD_SHRINK, cy - h // 2 - CLOUD_LIFT // 2, cx + w // 2 - CLOUD_SHRINK,
				cy + h // 4 - CLOUD_LIFT], PAL_SKY["cloud_lit"], SKY_WIDTH)
		for cx, cy, w, h in clouds:
			ellipse(img, [cx - w // 2 + 2 * CLOUD_SHRINK, cy - h // 2 - CLOUD_LIFT // 2, cx + w // 2 - 2 * CLOUD_SHRINK,
				cy - h // 2 + 1], PAL_SKY["cloud_rim"], SKY_WIDTH)
	# Nothing under the clouds' last band: the sea is there.
	for y in range(HORIZON + 8, MAP_ROWS):
		for x in range(SKY_WIDTH):
			img.putpixel((x, y), TRANSPARENT)
	return img


# ---------------------------------------------------------------------------------------------------------------------
# 2. sea.png: the sea under the horizon, bands taller towards the bottom (perspective), crests on their edges.
# ---------------------------------------------------------------------------------------------------------------------

SEA_WIDTH = 512
SEA_SEED = 0x5EA0
SEA_COLOURS = [(8, 16, 40), (8, 24, 48), (16, 32, 64), (16, 40, 72), (24, 48, 88), (24, 56, 104), (32, 72, 120),
	(40, 88, 136), (48, 96, 152)]
SEA_CREST = (96, 136, 184)
SEA_FOAM = (168, 200, 224)
SEA_GLINT = (216, 216, 176)
# The bands: 2 rows at the horizon growing by one every SEA_BAND_GROWTH bands to 12.
SEA_BAND_FIRST = 2
SEA_BAND_LAST = 12
SEA_BAND_GROWTH = 2
# Crest dashes: 4 to 24 dots, their number on an edge growing with depth; one in SEA_FOAM_EVERY is foam.
SEA_DASH_MIN, SEA_DASH_SPAN = 4, 21
SEA_DASHES_MIN = 6
SEA_DASHES_DEPTH = 5
SEA_FOAM_EVERY = 4
# The moon's glints under it, in the far half of the sea.
SEA_GLINT_X, SEA_GLINT_WIDTH, SEA_GLINT_ROWS = 400, 28, 40


def sea_bands():
	"""(first row, rows) of each band from the horizon down to the screen's bottom."""
	bands, y, size, i = [], HORIZON, SEA_BAND_FIRST, 0
	while y < SCREEN_ROWS:
		rows = min(size, SCREEN_ROWS - y)
		bands.append((y, rows))
		y += rows
		i += 1
		if i % SEA_BAND_GROWTH == 0 and size < SEA_BAND_LAST:
			size += 1
	return bands


def draw_sea():
	img = blank(SEA_WIDTH, MAP_ROWS)
	bands = sea_bands()
	noise = lcg(SEA_SEED)
	for n, (top, rows) in enumerate(bands):
		colour = SEA_COLOURS[n * len(SEA_COLOURS) // len(bands)]
		nxt = SEA_COLOURS[min(len(SEA_COLOURS) - 1, (n + 1) * len(SEA_COLOURS) // len(bands))]
		for y in range(top, top + rows):
			for x in range(SEA_WIDTH):
				# The band's last row dithers into the next one's colour.
				last = (y == top + rows - 1) and rows > SEA_BAND_FIRST
				put(img, x, y, nxt if last and (x + y) % 2 == 0 else colour)
	# The rows the screen never shows: the last band's colour.
	for y in range(SCREEN_ROWS, MAP_ROWS):
		for x in range(SEA_WIDTH):
			put(img, x, y, SEA_COLOURS[-1])
	for n, (top, rows) in enumerate(bands):
		for i in range(SEA_DASHES_MIN + n * SEA_DASHES_DEPTH // 2):
			x = next(noise) % SEA_WIDTH
			length = (SEA_DASH_MIN + next(noise) % SEA_DASH_SPAN) * (rows + SEA_BAND_LAST) // (2 * SEA_BAND_LAST)
			colour = SEA_FOAM if next(noise) % SEA_FOAM_EVERY == 0 else SEA_CREST
			for dx in range(max(2, length)):
				put(img, (x + dx) % SEA_WIDTH, top, colour)
	for y in range(HORIZON, HORIZON + SEA_GLINT_ROWS, 2):
		spread = SEA_GLINT_WIDTH * (y - HORIZON + SEA_GLINT_ROWS // 2) // SEA_GLINT_ROWS
		x = SEA_GLINT_X - spread // 2 + next(noise) % max(1, spread)
		for dx in range(1 + next(noise) % 6):
			put(img, (x + dx) % SEA_WIDTH, y, SEA_GLINT)
	return img


# ---------------------------------------------------------------------------------------------------------------------
# 3. cliffs.png: a far coastline of violet cliffs with a lighthouse, repeating left to right.
# ---------------------------------------------------------------------------------------------------------------------

CLIFFS_WIDTH = 1024
CLIFFS_HEIGHT = 224
# The top edge: CLIFF_TOP plus three waves of whole turns across the picture, so it wraps.
CLIFF_TOP = 88
CLIFF_WAVES = [(2, 9), (5, 5), (13, 3)]
CLIFF_PHASES = [0, 40, 90]
CLIFF_BASE = HORIZON - 1
PAL_CLIFFS = {
	"rock_dark": (24, 16, 40),
	"rock": (40, 24, 64),
	"rock_lit": (64, 48, 96),
	"rim": (104, 88, 144),
	"tower_dark": (88, 80, 104),
	"tower": (168, 160, 176),
	"tower_band": (144, 40, 56),
	"lamp": (248, 232, 112),
	"lamp_glow": (200, 160, 64),
}
# Strata: a dithered darker line every CLIFF_STRATA rows under the top.
CLIFF_STRATA = 7
# The lighthouse on its cliff: the tower's left and right at its foot and top, its top row, its bands.
TOWER_X0, TOWER_X1 = 820, 840
TOWER_TOP = 50
TOWER_NARROW = 4
TOWER_BAND_ROWS = 6
TOWER_LAMP_ROWS = 5


def cliff_top(x):
	return CLIFF_TOP + sum(wave(x * turns * PHASE_TURN // CLIFFS_WIDTH + phase, height)
		for (turns, height), phase in zip(CLIFF_WAVES, CLIFF_PHASES))


def draw_cliffs():
	img = blank(CLIFFS_WIDTH, CLIFFS_HEIGHT)
	for x in range(CLIFFS_WIDTH):
		top = cliff_top(x)
		# The cliff's face catches the moon where the edge rises to the right.
		lit = cliff_top((x + 1) % CLIFFS_WIDTH) < top
		for y in range(top, CLIFF_BASE + 1):
			depth = y - top
			if depth == 0:
				colour = PAL_CLIFFS["rim"]
			elif depth < 3 and lit:
				colour = PAL_CLIFFS["rock_lit"]
			elif depth % CLIFF_STRATA == 0 and (x + y) % 2 == 0:
				colour = PAL_CLIFFS["rock_dark"]
			elif y > CLIFF_BASE - 6 and (x + y) % 2 == 0:
				colour = PAL_CLIFFS["rock_dark"]
			else:
				colour = PAL_CLIFFS["rock"]
			put(img, x, y, colour)
	# The lighthouse: a tower narrowing upwards on the cliff, red bands, the lamp at its top.
	foot = min(cliff_top(x) for x in range(TOWER_X0, TOWER_X1 + 1))
	for y in range(TOWER_TOP, foot + 2):
		inset = TOWER_NARROW * (foot - y) // (foot - TOWER_TOP)
		band = ((y - TOWER_TOP) // TOWER_BAND_ROWS) % 2 == 1
		for x in range(TOWER_X0 + inset, TOWER_X1 - inset + 1):
			edge = x in (TOWER_X0 + inset, TOWER_X1 - inset)
			colour = PAL_CLIFFS["tower_dark"] if edge else (PAL_CLIFFS["tower_band"] if band else PAL_CLIFFS["tower"])
			put(img, x, y, colour)
	middle = (TOWER_X0 + TOWER_X1) // 2
	for y in range(TOWER_TOP - TOWER_LAMP_ROWS, TOWER_TOP):
		for x in range(middle - 4, middle + 5):
			put(img, x, y, PAL_CLIFFS["lamp"] if abs(x - middle) < 3 else PAL_CLIFFS["lamp_glow"])
	for x in range(middle - 5, middle + 6):
		put(img, x, TOWER_TOP - TOWER_LAMP_ROWS - 1, PAL_CLIFFS["tower_dark"])
	put(img, middle, TOWER_TOP - TOWER_LAMP_ROWS - 2, PAL_CLIFFS["tower_dark"])
	return img


# ---------------------------------------------------------------------------------------------------------------------
# 4. fog.png: long wisps of fog, a 50% checker so what is behind shows between the dots.
# ---------------------------------------------------------------------------------------------------------------------

FOG_WIDTH = 512
# (centre x, centre y, width, height) of each wisp; the phase of its checker alternates.
FOG_WISPS = [(60, 112, 220, 14), (250, 140, 260, 20), (450, 124, 180, 12), (120, 170, 240, 22), (340, 190, 200, 16),
	(470, 206, 150, 10), (20, 200, 120, 12)]
FOG_COLOURS = [(120, 136, 160), (136, 152, 176), (152, 168, 184), (168, 176, 192), (184, 192, 208), (200, 208, 216)]
# The core of a wisp, denser and lighter: its middle FOG_CORE share.
FOG_CORE = 3


def draw_fog():
	img = blank(FOG_WIDTH, MAP_ROWS)
	for i, (cx, cy, w, h) in enumerate(FOG_WISPS):
		for shift in (-FOG_WIDTH, 0, FOG_WIDTH):
			outer = mask_of(FOG_WIDTH, MAP_ROWS, [("ellipse", [cx + shift - w // 2, cy - h // 2, cx + shift + w // 2,
				cy + h // 2])])
			fill_mask(img, outer, FOG_COLOURS[i % 3], i % 2)
			inner = mask_of(FOG_WIDTH, MAP_ROWS, [("ellipse", [cx + shift - w // (2 * FOG_CORE),
				cy - h // (2 * FOG_CORE), cx + shift + w // (2 * FOG_CORE), cy + h // (2 * FOG_CORE)])])
			fill_mask(img, inner, FOG_COLOURS[3 + i % 3], i % 2)
	return img


# ---------------------------------------------------------------------------------------------------------------------
# 5. title.png: the emblem, a brass ring with rays around a moth seen from above, in the middle of a navy map.
# ---------------------------------------------------------------------------------------------------------------------

TITLE_MAP = 512
TITLE_CENTRE = TITLE_MAP // 2
RING_OUT, RING_IN = 120, 104
RING_RAYS = 24
RAY_OUT = 136
RAY_HALF = 3
PAL_TITLE = {
	"navy": (8, 8, 32),
	"navy_glow": (16, 16, 56),
	"navy_glow2": (24, 24, 72),
	"brass_dark": (112, 72, 24),
	"brass": (184, 128, 48),
	"brass_light": (240, 192, 96),
	"brass_shine": (248, 232, 168),
	"wing_dark": (56, 32, 104),
	"wing": (96, 56, 160),
	"wing_light": (136, 96, 200),
	"wing_edge": (176, 144, 224),
	"spot_ring": (200, 64, 24),
	"spot": (248, 136, 32),
	"spot_core": (248, 224, 96),
	"body_frame": (96, 56, 16),
	"body": (232, 136, 32),
	"body_light": (248, 192, 64),
	"body_core": (248, 248, 216),
	"antenna": (160, 120, 64),
}
# The glow behind the moth: rings of radius GLOW_STEP, dithered.
GLOW_RADIUS = 96
GLOW_STEP = 32
# The moth's wings: points from the centre, (x right, y down), for the right side; the left side mirrors them.
UPPER_WING = [(6, -6), (30, -44), (64, -62), (90, -50), (88, -24), (60, -4), (12, 6)]
UPPER_WING_INNER = [(10, -8), (34, -40), (62, -54), (80, -44), (78, -24), (56, -8), (14, 2)]
LOWER_WING = [(8, 6), (40, 14), (64, 36), (54, 62), (30, 58), (8, 26)]
LOWER_WING_INNER = [(10, 10), (38, 18), (56, 36), (48, 54), (30, 50), (12, 26)]
UPPER_SPOT = (58, -34, 11)
LOWER_SPOT = (38, 36, 7)
BODY_HALF_WIDTH = 9
BODY_TOP, BODY_BOTTOM = -40, 52
BODY_CAP = 8
ANTENNAE = [(4, -40), (16, -60), (30, -70)]


def mirror(points, cx, cy, side):
	return [(cx + side * x, cy + y) for x, y in points]


def ring(img, cx, cy, outer, inner, colour):
	mask = mask_of(img.width, img.height, [("ellipse", [cx - outer, cy - outer, cx + outer, cy + outer])])
	hole = mask_of(img.width, img.height, [("ellipse", [cx - inner, cy - inner, cx + inner, cy + inner])])
	for y in range(cy - outer, cy + outer + 1):
		for x in range(cx - outer, cx + outer + 1):
			if mask.getpixel((x, y)) and not hole.getpixel((x, y)):
				put(img, x, y, colour)


def draw_title():
	pal = PAL_TITLE
	c = TITLE_CENTRE
	img = blank(TITLE_MAP, TITLE_MAP, pal["navy"])
	for r, colour, phase in ((GLOW_RADIUS, pal["navy_glow"], 0), (GLOW_RADIUS - GLOW_STEP, pal["navy_glow"], None),
			(GLOW_RADIUS - 2 * GLOW_STEP, pal["navy_glow2"], 0)):
		glow = mask_of(TITLE_MAP, TITLE_MAP, [("ellipse", [c - r, c - r, c + r, c + r])])
		fill_mask(img, glow, colour, phase)
	# The rays, then the ring over their feet: three tones, lit from the top left.
	for i in range(RING_RAYS):
		phase = i * PHASE_TURN // RING_RAYS
		cos, sin = wave(phase + PHASE_QUARTER, 1024), wave(phase, 1024)
		tip = (c + cos * RAY_OUT // 1024, c + sin * RAY_OUT // 1024)
		side = (-sin * RAY_HALF // 1024, cos * RAY_HALF // 1024)
		foot = (c + cos * (RING_OUT - 2) // 1024, c + sin * (RING_OUT - 2) // 1024)
		polygon(img, [tip, (foot[0] + side[0], foot[1] + side[1]), (foot[0] - side[0], foot[1] - side[1])],
			pal["brass"] if i % 2 == 0 else pal["brass_dark"])
	ring(img, c, c, RING_OUT, RING_IN, pal["brass_dark"])
	ring(img, c - 1, c - 1, RING_OUT - 2, RING_IN + 2, pal["brass"])
	ring(img, c - 2, c - 2, RING_OUT - 5, RING_IN + 6, pal["brass_light"])
	ring(img, c - 3, c - 3, RING_OUT - 7, RING_IN + 9, pal["brass"])
	# The shine on the ring's top left.
	for i in range(PHASE_TURN // 12):
		phase = PHASE_HALF + PHASE_QUARTER // 2 + i
		r = (RING_OUT + RING_IN) // 2
		put(img, c + wave(phase + PHASE_QUARTER, r), c + wave(phase, r), pal["brass_shine"])
	# The moth: lower wings under the upper ones, each with its inner tone and eye spot.
	for side in (1, -1):
		polygon(img, mirror(LOWER_WING, c, c, side), pal["wing_dark"])
		polygon(img, mirror(LOWER_WING_INNER, c, c, side), pal["wing"])
		polygon(img, mirror(UPPER_WING, c, c, side), pal["wing_dark"])
		polygon(img, mirror(UPPER_WING_INNER, c, c, side), pal["wing_light"])
		polygon(img, mirror([(x * 3 // 4, y * 3 // 4) for x, y in UPPER_WING_INNER], c, c, side), pal["wing"])
		for sx, sy, r in (UPPER_SPOT, LOWER_SPOT):
			x, y = c + side * sx, c + sy
			ellipse(img, [x - r, y - r, x + r, y + r], pal["spot_ring"])
			ellipse(img, [x - r + 2, y - r + 2, x + r - 2, y + r - 2], pal["spot"])
			ellipse(img, [x - r // 3, y - r // 3, x + r // 3, y + r // 3], pal["spot_core"])
		# The wing's leading edge, lit.
		ImageDraw.Draw(img).line(mirror(UPPER_WING[:4], c, c, side), fill=pal["wing_edge"] + (OPAQUE,))
		ImageDraw.Draw(img).line(mirror(ANTENNAE, c, c, side), fill=pal["antenna"] + (OPAQUE,), width=2)
	# The lantern body: a brass frame, the glass, its light and its bright core.
	ellipse(img, [c - BODY_HALF_WIDTH - 2, c + BODY_TOP - 2, c + BODY_HALF_WIDTH + 2, c + BODY_BOTTOM + 2],
		pal["body_frame"])
	ellipse(img, [c - BODY_HALF_WIDTH, c + BODY_TOP, c + BODY_HALF_WIDTH, c + BODY_BOTTOM], pal["body"])
	ellipse(img, [c - BODY_HALF_WIDTH + 3, c + BODY_TOP + 8, c + BODY_HALF_WIDTH - 3, c + BODY_BOTTOM - 8],
		pal["body_light"])
	ellipse(img, [c - 3, c - 14, c + 3, c + 18], pal["body_core"])
	for y in (c + BODY_TOP + BODY_CAP, c + BODY_BOTTOM - BODY_CAP):
		ImageDraw.Draw(img).line([(c - BODY_HALF_WIDTH, y), (c + BODY_HALF_WIDTH, y)],
			fill=pal["body_frame"] + (OPAQUE,), width=2)
	return img


# ---------------------------------------------------------------------------------------------------------------------
# 6. water.png: water seen from above for the end's floor, tiling both ways. A rotation map's side is one, two or
# four pages (loadRotationMap): one page of 64 tiles, 512 dots.
# ---------------------------------------------------------------------------------------------------------------------

WATER_SIDE = 512
WATER_SEED = 0x3A7E
PAL_WATER = {
	"deep": (8, 24, 56),
	"deep_dither": (16, 32, 72),
	"ripple_dark": (24, 56, 104),
	"ripple": (48, 96, 152),
	"ripple_light": (96, 144, 192),
	"crest": (160, 192, 224),
	"foam": (216, 232, 240),
}
WATER_RIPPLES = 36
WATER_RIPPLE_MIN, WATER_RIPPLE_SPAN = 12, 36
WATER_STREAKS = 104
WATER_STREAK_MIN, WATER_STREAK_SPAN = 6, 18


def draw_water():
	pal = PAL_WATER
	img = blank(WATER_SIDE, WATER_SIDE, pal["deep"])
	for y in range(WATER_SIDE):
		for x in range(WATER_SIDE):
			if (x // 2 + y) % 4 == 0 and (x + y // 2) % 3 == 0:
				put(img, x, y, pal["deep_dither"])
	noise = lcg(WATER_SEED)
	draw = ImageDraw.Draw(img)
	shifts = [(sx, sy) for sx in (-WATER_SIDE, 0, WATER_SIDE) for sy in (-WATER_SIDE, 0, WATER_SIDE)]
	for i in range(WATER_RIPPLES):
		cx, cy = next(noise) % WATER_SIDE, next(noise) % WATER_SIDE
		r = WATER_RIPPLE_MIN + next(noise) % WATER_RIPPLE_SPAN
		for ring_r, colour in ((r, pal["ripple_dark"]), (r * 2 // 3, pal["ripple"]), (r // 3, pal["ripple_light"])):
			for sx, sy in shifts:
				draw.ellipse([cx + sx - ring_r, cy + sy - ring_r // 2, cx + sx + ring_r, cy + sy + ring_r // 2],
					outline=colour + (OPAQUE,))
	for i in range(WATER_STREAKS):
		x, y = next(noise) % WATER_SIDE, next(noise) % WATER_SIDE
		length = WATER_STREAK_MIN + next(noise) % WATER_STREAK_SPAN
		colour = pal["foam"] if i % 5 == 0 else pal["crest"]
		for sx, sy in shifts:
			draw.line([(x + sx, y + sy), (x + sx + length, y + sy - length // 2)], fill=colour + (OPAQUE,))
	return img


# ---------------------------------------------------------------------------------------------------------------------
# The sprites. Each frame is drawn on its own and outlined in OUTLINE.
# ---------------------------------------------------------------------------------------------------------------------

# 7. player.png: the mechanical moth facing right, 4 frames of 32x24: wings up, mid, down, mid.
PLAYER_W, PLAYER_H = 32, 24
PAL_PLAYER = {
	"wing_dark": (64, 40, 120),
	"wing": (104, 64, 176),
	"wing_light": (152, 112, 216),
	"spot": (240, 120, 32),
	"spot_core": (248, 216, 88),
	"frame": (120, 72, 24),
	"brass": (184, 128, 48),
	"glass": (248, 160, 40),
	"core": (248, 240, 176),
	"head": (48, 32, 64),
	"eye": (240, 64, 48),
}
# The wing tips' rows (upper and lower) in each frame: up, mid, down, mid.
PLAYER_TIPS = [(1, 22), (4, 19), (8, 15), (4, 19)]
PLAYER_BODY_Y = 12


def draw_player_frame(img, frame):
	pal = PAL_PLAYER
	top, bottom = PLAYER_TIPS[frame]
	y = PLAYER_BODY_Y
	# Wings: the upper one swept back from the body's front to its tip, the lower one smaller.
	polygon(img, [(20, y - 1), (14, top), (5, top + 1), (2, y - 3), (10, y)], pal["wing_dark"])
	polygon(img, [(19, y - 2), (13, top + 1), (6, top + 2), (4, y - 3), (10, y - 1)], pal["wing"])
	polygon(img, [(18, y + 1), (12, bottom), (6, bottom - 1), (3, y + 3), (10, y + 1)], pal["wing_dark"])
	polygon(img, [(17, y + 2), (12, bottom - 1), (7, bottom - 2), (5, y + 3), (10, y + 2)], pal["wing"])
	# The eye spots, where the wings are wide enough.
	spot_up = (top + y) // 2
	spot_down = (bottom + y) // 2
	for sy in (spot_up, spot_down):
		put(img, 10, sy, pal["spot"])
		put(img, 11, sy, pal["spot"])
		put(img, 10, sy - 1 if sy < y else sy + 1, pal["spot"])
		put(img, 11, sy, pal["spot_core"])
	ImageDraw.Draw(img).line([(14, top + 1), (6, top + 2)], fill=pal["wing_light"] + (OPAQUE,))
	# The lantern body: brass caps, the glass and its core.
	polygon(img, [(7, y - 3), (22, y - 3), (24, y), (22, y + 3), (7, y + 3), (5, y)], pal["frame"])
	polygon(img, [(9, y - 2), (21, y - 2), (22, y), (21, y + 2), (9, y + 2)], pal["glass"])
	ImageDraw.Draw(img).line([(11, y), (19, y)], fill=pal["core"] + (OPAQUE,))
	put(img, 13, y - 1, pal["core"])
	put(img, 16, y + 1, pal["core"])
	for x in (8, 22):
		ImageDraw.Draw(img).line([(x, y - 3), (x, y + 3)], fill=pal["brass"] + (OPAQUE,))
	# The head and its antennae, forwards.
	ellipse(img, [24, y - 3, 29, y + 2], pal["head"])
	put(img, 28, y - 1, pal["eye"])
	ImageDraw.Draw(img).line([(27, y - 3), (29, y - 6), (30, y - 7)], fill=pal["brass"] + (OPAQUE,))


def draw_player():
	return framed(PLAYER_W, PLAYER_H, len(PLAYER_TIPS), draw_player_frame)


# 8. shot.png: the ember bolt, 4 frames of 16x8, its core a dot longer in frames 1 and 3.
SHOT_W, SHOT_H = 16, 8
PAL_SHOT = {"tail_dark": (176, 48, 16), "tail": (232, 104, 24), "glow": (248, 168, 48), "core": (248, 240, 200),
	"white": (248, 248, 248)}


def draw_shot_frame(img, frame):
	pal = PAL_SHOT
	core = 5 + frame % 2
	ImageDraw.Draw(img).line([(1, 4), (6, 4)], fill=pal["tail_dark"] + (OPAQUE,))
	ImageDraw.Draw(img).line([(3, 3), (9, 3)], fill=pal["tail"] + (OPAQUE,))
	ImageDraw.Draw(img).line([(4, 4), (14, 4)], fill=pal["tail"] + (OPAQUE,))
	polygon(img, [(8, 2), (14 - core // 2, 2), (14, 3), (14, 4), (14 - core // 2, 5), (8, 5)], pal["glow"])
	ImageDraw.Draw(img).line([(14 - core, 3), (14, 3)], fill=pal["core"] + (OPAQUE,))
	ImageDraw.Draw(img).line([(14 - core + 1, 4), (13, 4)], fill=pal["white"] + (OPAQUE,))


def draw_shot():
	return framed(SHOT_W, SHOT_H, 4, draw_shot_frame)


# 9. charge.png: the charged orb, 4 frames of 32x32: radius 8 to 11, a ring around it growing.
CHARGE_SIDE = 32
PAL_CHARGE = {"ring_dark": (176, 64, 16), "ring": (240, 128, 32), "outer": (232, 96, 24), "orb": (248, 160, 40),
	"inner": (248, 208, 88), "core": (248, 248, 216), "white": (248, 248, 248)}


def draw_charge_frame(img, frame):
	pal = PAL_CHARGE
	c = CHARGE_SIDE // 2
	r = 8 + frame
	ring_r = 12 + frame
	draw = ImageDraw.Draw(img)
	draw.ellipse([c - ring_r, c - ring_r, c + ring_r - 1, c + ring_r - 1], outline=pal["ring_dark"] + (OPAQUE,))
	draw.ellipse([c - ring_r + 1, c - ring_r + 1, c + ring_r - 2, c + ring_r - 2], outline=pal["ring"] + (OPAQUE,))
	ellipse(img, [c - r, c - r, c + r - 1, c + r - 1], pal["outer"])
	ellipse(img, [c - r + 2, c - r + 2, c + r - 3, c + r - 3], pal["orb"])
	ellipse(img, [c - r // 2, c - r // 2, c + r // 2 - 1, c + r // 2 - 1], pal["inner"])
	ellipse(img, [c - 3, c - 3, c + 2, c + 2], pal["core"])
	ellipse(img, [c - 2, c - 2, c + 1, c + 1], pal["white"])


def draw_charge():
	frames = []
	for i in range(4):
		img = blank(CHARGE_SIDE, CHARGE_SIDE)
		draw_charge_frame(img, i)
		frames.append(img)
	# No outline: the ring is the orb's edge, and an outline round a ring would touch the frame's side.
	return sheet(frames)


# 10. bullet.png: the machines' bullet, 4 frames of 8x8, a magenta orb pulsing.
BULLET_SIDE = 8
BULLET_RADII = [2, 3, 3, 2]
PAL_BULLET = {"orb": (232, 40, 168), "light": (248, 128, 224), "white": (248, 240, 248)}


def draw_bullet_frame(img, frame):
	pal = PAL_BULLET
	r = BULLET_RADII[frame]
	c = BULLET_SIDE // 2
	ellipse(img, [c - r, c - r, c + r - 1, c + r - 1], pal["orb"])
	ellipse(img, [c - r + 1, c - r + 1, c + r - 2, c + r - 2], pal["light"])
	put(img, c - 1, c - 1, pal["white"])


def draw_bullet():
	return framed(BULLET_SIDE, BULLET_SIDE, 4, draw_bullet_frame)


# 11. gull.png: the gull drone facing left, 4 frames of 32x16: wings up, mid, down, mid.
GULL_W, GULL_H = 32, 16
GULL_TIPS = [1, 4, 13, 4]
PAL_GULL = {"steel_dark": (72, 80, 104), "steel": (136, 144, 168), "steel_light": (200, 208, 224),
	"beak": (208, 160, 64), "eye": (64, 232, 248), "rotor": (96, 104, 128)}


def draw_gull_frame(img, frame):
	pal = PAL_GULL
	tip = GULL_TIPS[frame]
	y = 8
	# The far wing behind, darker, then the body, then the near wing.
	polygon(img, [(14, y - 1), (20, tip + 1), (25, tip + 2), (20, y)], pal["steel_dark"])
	ellipse(img, [6, y - 3, 26, y + 3], pal["steel"])
	ImageDraw.Draw(img).line([(8, y - 2), (22, y - 2)], fill=pal["steel_light"] + (OPAQUE,))
	polygon(img, [(26, y - 1), (30, y - 3), (30, y + 2), (26, y + 1)], pal["steel_dark"])
	polygon(img, [(6, y - 1), (2, y), (6, y + 1)], pal["beak"])
	put(img, 8, y - 1, pal["eye"])
	put(img, 9, y - 1, pal["eye"])
	polygon(img, [(12, y), (16, tip), (22, tip), (18, y)], pal["steel_light"])
	polygon(img, [(13, y), (17, tip + 1), (20, tip + 1), (17, y)], pal["steel"])
	ImageDraw.Draw(img).line([(14, y + 2), (18, y + 2)], fill=pal["rotor"] + (OPAQUE,))


def draw_gull():
	return framed(GULL_W, GULL_H, len(GULL_TIPS), draw_gull_frame)


# 12. mine.png: a floating sea mine, 24x24, symmetric: the game turns it.
MINE_SIDE = 24
MINE_RADIUS = 8
MINE_SPIKES = 8
MINE_SPIKE = 11
PAL_MINE = {"dark": (40, 40, 56), "steel": (80, 80, 104), "light": (128, 128, 152), "shine": (184, 184, 200),
	"spike": (104, 96, 112), "red": (240, 40, 40), "red_light": (248, 160, 144)}


def draw_mine():
	pal = PAL_MINE
	img = blank(MINE_SIDE, MINE_SIDE)
	c = MINE_SIDE // 2
	for i in range(MINE_SPIKES):
		phase = i * PHASE_TURN // MINE_SPIKES
		cos, sin = wave(phase + PHASE_QUARTER, 1024), wave(phase, 1024)
		tip = (c + cos * MINE_SPIKE // 1024, c + sin * MINE_SPIKE // 1024)
		side = (-sin * 2 // 1024, cos * 2 // 1024)
		polygon(img, [tip, (c + side[0], c + side[1]), (c - side[0], c - side[1])], pal["spike"])
	ellipse(img, [c - MINE_RADIUS, c - MINE_RADIUS, c + MINE_RADIUS - 1, c + MINE_RADIUS - 1], pal["dark"])
	ellipse(img, [c - MINE_RADIUS + 1, c - MINE_RADIUS + 1, c + MINE_RADIUS - 3, c + MINE_RADIUS - 3], pal["steel"])
	ellipse(img, [c - 5, c - 5, c, c], pal["light"])
	put(img, c - 4, c - 4, pal["shine"])
	put(img, c - 3, c - 4, pal["shine"])
	ellipse(img, [c - 2, c - 2, c + 1, c + 1], pal["red"])
	put(img, c - 1, c - 1, pal["red_light"])
	outline(img, OUTLINE)
	return img


# 13. ray.png: the manta skimmer facing left, 4 frames of 32x24, its wing tips moving up and down.
RAY_W, RAY_H = 32, 24
RAY_TIPS = [-5, -1, 3, -1]
PAL_RAY = {"dark": (16, 48, 56), "teal": (32, 88, 96), "teal_light": (56, 128, 136), "light": (80, 240, 240),
	"engine": (248, 136, 48), "eye": (232, 248, 248)}


def draw_ray_frame(img, frame):
	pal = PAL_RAY
	lift = RAY_TIPS[frame]
	y = 12
	# The wing: a diamond, its tips at the top and the bottom moving together; the tail to the right.
	polygon(img, [(2, y), (12, y - 9 + lift), (22, y - 2), (29, y), (22, y + 2), (12, y + 9 + lift)], pal["dark"])
	polygon(img, [(4, y), (12, y - 7 + lift), (20, y - 1), (20, y + 1), (12, y + 7 + lift)], pal["teal"])
	polygon(img, [(6, y), (12, y - 3), (18, y), (12, y + 3)], pal["teal_light"])
	ImageDraw.Draw(img).line([(22, y), (30, y)], fill=pal["dark"] + (OPAQUE,))
	put(img, 12, y - 7 + lift, pal["light"])
	put(img, 12, y + 7 + lift, pal["light"])
	put(img, 8, y - 3 + lift // 2, pal["light"])
	put(img, 8, y + 3 + lift // 2, pal["light"])
	put(img, 5, y, pal["eye"])
	put(img, 21, y, pal["engine"])


def draw_ray():
	return framed(RAY_W, RAY_H, len(RAY_TIPS), draw_ray_frame)


# 14. explosion.png: 8 frames of 32x32: a flash, a fireball, then smoke with embers fading out.
EXPLOSION_SIDE = 32
EXPLOSION_SEED = 0xE7B0
PAL_EXPLOSION = {"white": (248, 248, 240), "yellow": (248, 224, 96), "orange": (248, 144, 32), "red": (208, 64, 24),
	"dark_red": (128, 32, 24), "smoke_light": (120, 104, 112), "smoke": (80, 64, 80), "smoke_dark": (48, 40, 56),
	"ember": (248, 176, 48)}
# (radius of the white, yellow, orange, red) for the fireball's frames 0 to 4.
EXPLOSION_FIRE = [(3, 0, 0, 0), (3, 6, 0, 0), (4, 7, 10, 0), (3, 8, 11, 13), (0, 6, 10, 14)]
# The smoke's frames 5 to 7: its ring, the share of its dots drawn in 4ths, the embers.
EXPLOSION_SMOKE = [(14, 4, 6), (15, 3, 4), (15, 2, 2)]


def draw_explosion():
	pal = PAL_EXPLOSION
	frames = []
	c = EXPLOSION_SIDE // 2
	noise = lcg(EXPLOSION_SEED)
	for white, yellow, orange, red in EXPLOSION_FIRE:
		img = blank(EXPLOSION_SIDE, EXPLOSION_SIDE)
		for r, colour in ((red, "red"), (orange, "orange"), (yellow, "yellow"), (white, "white")):
			if r:
				ellipse(img, [c - r, c - r, c + r - 1, c + r - 1], pal[colour])
		if red:
			for i in range(8):
				x, y = next(noise) % EXPLOSION_SIDE, next(noise) % EXPLOSION_SIDE
				if img.getpixel((x, y))[3] and (x - c) ** 2 + (y - c) ** 2 > (orange - 1) ** 2:
					put(img, x, y, pal["dark_red"])
		frames.append(img)
	for r, share, embers in EXPLOSION_SMOKE:
		img = blank(EXPLOSION_SIDE, EXPLOSION_SIDE)
		for y in range(EXPLOSION_SIDE):
			for x in range(EXPLOSION_SIDE):
				d = (x - c) ** 2 + (y - c) ** 2
				# A ring, thicker at the bottom, its dots kept share of 4 by a 2x2 pattern.
				if (r - 6) ** 2 <= d <= r * r and ((x % 2) + 2 * (y % 2)) < share:
					colour = "smoke_light" if y < c - r // 2 else ("smoke_dark" if y > c + r // 2 else "smoke")
					put(img, x, y, pal[colour])
		for i in range(embers):
			x = c + (next(noise) % (2 * r)) - r
			y = c + (next(noise) % (2 * r)) - r
			put(img, x, y, pal["ember"])
		frames.append(img)
	return sheet(frames)


# 15. item.png: the power-up ember, 4 frames of 16x16: a diamond turning (12, 8, 4, 8 wide) and its sparkle.
ITEM_SIDE = 16
ITEM_WIDTHS = [12, 8, 4, 8]
ITEM_HEIGHT = 12
PAL_ITEM = {"dark": (184, 64, 16), "orange": (240, 128, 32), "light": (248, 192, 64), "white": (248, 248, 232),
	"spark": (248, 248, 160)}


def draw_item_frame(img, frame):
	pal = PAL_ITEM
	c = ITEM_SIDE // 2
	half = ITEM_WIDTHS[frame] // 2
	top, bottom = c - ITEM_HEIGHT // 2, c + ITEM_HEIGHT // 2 - 1
	polygon(img, [(c, top), (c + half, c), (c, bottom), (c - half, c)], pal["dark"])
	polygon(img, [(c, top + 1), (c + half - 1, c), (c, bottom - 1), (c - half + 1, c)], pal["orange"])
	polygon(img, [(c, top + 2), (c, c), (c - max(1, half - 2), c)], pal["light"])
	put(img, c, c, pal["white"])
	sx, sy = (c - half + 1 + frame * 2, top + 2) if frame % 2 == 0 else (c + 2, c + 2)
	for dx, dy in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1)):
		put(img, sx + dx, sy + dy, pal["spark"] if (dx, dy) != (0, 0) else pal["white"])


def draw_item():
	return framed(ITEM_SIDE, ITEM_SIDE, len(ITEM_WIDTHS), draw_item_frame)


# 16. boss.png: the lighthouse-machine's head facing left, 2 frames of 96x96: the lamp eye shut half and dim, then
# open and bright. Its eye and shoulder are where play.c's BOSS_EYE_X/Y and BOSS_SHOULDER_X/Y say.
BOSS_SIDE = 96
BOSS_EYE_X, BOSS_EYE_Y, BOSS_EYE_RADIUS = 14, 44, 12
BOSS_SHOULDER_X, BOSS_SHOULDER_Y = 30, 78
PAL_BOSS = {
	"dark": (64, 40, 24),
	"brass_dark": (120, 80, 32),
	"brass": (176, 120, 48),
	"brass_light": (224, 176, 88),
	"rivet": (248, 224, 152),
	"glass_dim": (24, 72, 96),
	"glass": (88, 200, 224),
	"glass_bright": (200, 248, 248),
	"white": (248, 248, 248),
	"lid": (88, 64, 48),
	"rail": (152, 144, 136),
	"red": (240, 40, 32),
	"red_light": (248, 160, 128),
	"roof": (96, 40, 48),
}


def draw_boss_frame(img, frame):
	pal = PAL_BOSS
	# The tower: a body of plates, lit from the left, narrowing to a dome roof.
	polygon(img, [(22, 30), (86, 30), (90, 95), (18, 95)], pal["brass_dark"])
	polygon(img, [(24, 32), (60, 32), (60, 93), (21, 93)], pal["brass"])
	polygon(img, [(26, 34), (36, 34), (35, 91), (24, 91)], pal["brass_light"])
	for y in (46, 62, 80):
		ImageDraw.Draw(img).line([(20, y), (88, y)], fill=pal["dark"] + (OPAQUE,))
		for x in range(26, 86, 8):
			put(img, x, y + 2, pal["rivet"])
	# The roof, its spire and the warning light.
	polygon(img, [(20, 31), (54, 10), (88, 31)], pal["roof"])
	polygon(img, [(30, 28), (54, 14), (60, 18), (40, 29)], pal["brass_dark"])
	ImageDraw.Draw(img).line([(54, 10), (54, 5)], fill=pal["dark"] + (OPAQUE,), width=2)
	ellipse(img, [50, 0, 57, 6], pal["red"])
	put(img, 52, 2, pal["red_light"])
	# The gallery around it: a rail and its posts.
	ImageDraw.Draw(img).line([(10, 70), (92, 70)], fill=pal["rail"] + (OPAQUE,))
	ImageDraw.Draw(img).line([(10, 75), (92, 75)], fill=pal["dark"] + (OPAQUE,), width=2)
	for x in range(12, 92, 10):
		ImageDraw.Draw(img).line([(x, 70), (x, 75)], fill=pal["rail"] + (OPAQUE,))
	# The arm's shoulder.
	ellipse(img, [BOSS_SHOULDER_X - 5, BOSS_SHOULDER_Y - 5, BOSS_SHOULDER_X + 5, BOSS_SHOULDER_Y + 5], pal["dark"])
	ellipse(img, [BOSS_SHOULDER_X - 3, BOSS_SHOULDER_Y - 3, BOSS_SHOULDER_X + 2, BOSS_SHOULDER_Y + 2], pal["brass"])
	# The lamp eye on its left side: a brass bezel, the glass, and the shutter.
	ex, ey, er = BOSS_EYE_X, BOSS_EYE_Y, BOSS_EYE_RADIUS
	ellipse(img, [ex - er - 3, ey - er - 3, ex + er + 3, ey + er + 3], pal["brass_dark"])
	ellipse(img, [ex - er - 1, ey - er - 1, ex + er + 1, ey + er + 1], pal["brass_light"])
	if frame == 0:
		ellipse(img, [ex - er, ey - er, ex + er, ey + er], pal["glass_dim"])
		ellipse(img, [ex - er // 2, ey - er // 2, ex + er // 2, ey + er // 2], pal["glass"])
		# The shutter over its upper half.
		polygon(img, [(ex - er, ey - er), (ex + er, ey - er), (ex + er, ey), (ex - er, ey)], pal["lid"])
		ImageDraw.Draw(img).line([(ex - er, ey), (ex + er, ey)], fill=pal["dark"] + (OPAQUE,))
	else:
		ellipse(img, [ex - er, ey - er, ex + er, ey + er], pal["glass"])
		ellipse(img, [ex - er + 3, ey - er + 3, ex + er - 3, ey + er - 3], pal["glass_bright"])
		ellipse(img, [ex - er // 2, ey - er // 2, ex + er // 2, ey + er // 2], pal["white"])
	for i in range(8):
		phase = i * PHASE_TURN // 8
		put(img, ex + wave(phase + PHASE_QUARTER, er + 2), ey + wave(phase, er + 2), pal["rivet"])


def draw_boss():
	return framed(BOSS_SIDE, BOSS_SIDE, 2, draw_boss_frame)


# 17. boss_arm.png: a segmented brass arm, 48x16, its claw at the left end.
ARM_W, ARM_H = 48, 16
ARM_SEGMENTS = 4
PAL_ARM = {"dark": (64, 40, 24), "brass_dark": (120, 80, 32), "brass": (176, 120, 48), "light": (224, 176, 88),
	"claw": (152, 152, 168), "claw_light": (208, 208, 224), "joint": (96, 64, 40)}


def draw_boss_arm():
	pal = PAL_ARM
	img = blank(ARM_W, ARM_H)
	y = ARM_H // 2
	for i in range(ARM_SEGMENTS):
		x0 = 12 + i * 9
		polygon(img, [(x0, y - 4), (x0 + 9, y - 3), (x0 + 9, y + 3), (x0, y + 4)], pal["brass_dark"])
		ImageDraw.Draw(img).line([(x0 + 1, y - 3), (x0 + 8, y - 2)], fill=pal["light"] + (OPAQUE,))
		ImageDraw.Draw(img).line([(x0 + 1, y), (x0 + 8, y)], fill=pal["brass"] + (OPAQUE,))
		ellipse(img, [x0 - 2, y - 2, x0 + 2, y + 2], pal["joint"])
	# The claw: two prongs open to the left.
	polygon(img, [(12, y - 2), (4, y - 7), (1, y - 5), (6, y - 1)], pal["claw"])
	polygon(img, [(12, y + 2), (4, y + 7), (1, y + 5), (6, y + 1)], pal["claw"])
	put(img, 3, y - 6, pal["claw_light"])
	put(img, 3, y + 6, pal["claw_light"])
	ellipse(img, [9, y - 3, 14, y + 3], pal["dark"])
	outline(img, OUTLINE)
	return img


# 18. logo.png: "EMBER TIDE" in a 5x7 dot font, each dot a 4x5 block, filled with a yellow to orange gradient by
# rows, a dark red outline and a dark violet shadow 2 dots down and right.
LOGO_W, LOGO_H = 256, 48
FONT = {
	"E": ["#####", "#....", "#....", "####.", "#....", "#....", "#####"],
	"M": ["#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"],
	"B": ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
	"R": ["####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"],
	"T": ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
	"I": ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "#####"],
	"D": ["####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."],
	" ": ["....."] * 7,
}
LOGO_TEXT = "EMBER TIDE"
FONT_W, FONT_H = 5, 7
BLOCK_W, BLOCK_H = 4, 5
LETTER_GAP = 1
SHADOW = 2
LOGO_GRADIENT = [(248, 240, 120), (248, 224, 96), (248, 200, 72), (248, 176, 56), (240, 152, 40), (232, 128, 32),
	(216, 104, 24), (200, 80, 16)]
LOGO_OUTLINE = (120, 24, 16)
LOGO_SHADOW = (48, 16, 64)
# A row of light along the letters' top: the gradient's first colour paler.
LOGO_SHINE = (248, 248, 200)


def draw_logo():
	letters = len(LOGO_TEXT)
	text_w = (letters * (FONT_W + LETTER_GAP) - LETTER_GAP) * BLOCK_W
	text_h = FONT_H * BLOCK_H
	x0 = (LOGO_W - text_w - SHADOW) // 2
	y0 = (LOGO_H - text_h - SHADOW) // 2
	letters_img = blank(LOGO_W, LOGO_H)
	for i, ch in enumerate(LOGO_TEXT):
		for row, line in enumerate(FONT[ch]):
			for col, dot in enumerate(line):
				if dot != "#":
					continue
				lx = x0 + (i * (FONT_W + LETTER_GAP) + col) * BLOCK_W
				ly = y0 + row * BLOCK_H
				for y in range(ly, ly + BLOCK_H):
					shade = LOGO_GRADIENT[(y - y0) * len(LOGO_GRADIENT) // text_h]
					for x in range(lx, lx + BLOCK_W):
						put(letters_img, x, y, LOGO_SHINE if y == ly and row == 0 else shade)
	img = blank(LOGO_W, LOGO_H)
	# The shadow: the letters and their outline, moved and in one colour.
	lit = letters_img.copy()
	outline(lit, LOGO_OUTLINE)
	for y in range(LOGO_H):
		for x in range(LOGO_W):
			if lit.getpixel((x, y))[3] and x + SHADOW < LOGO_W and y + SHADOW < LOGO_H:
				put(img, x + SHADOW, y + SHADOW, LOGO_SHADOW)
	img.alpha_composite(lit)
	return img


PICTURES = [
	("sky_far.png", draw_sky_far), ("sea.png", draw_sea), ("cliffs.png", draw_cliffs), ("fog.png", draw_fog),
	("title.png", draw_title), ("water.png", draw_water), ("player.png", draw_player), ("shot.png", draw_shot),
	("charge.png", draw_charge), ("bullet.png", draw_bullet), ("gull.png", draw_gull), ("mine.png", draw_mine),
	("ray.png", draw_ray), ("explosion.png", draw_explosion), ("item.png", draw_item), ("boss.png", draw_boss),
	("boss_arm.png", draw_boss_arm), ("logo.png", draw_logo),
]


def colours(img):
	return len({p[:3] for p in img.get_flattened_data() if p[3] == OPAQUE})


def main(argv):
	out = argv[1] if len(argv) > 1 else os.path.dirname(os.path.abspath(__file__))
	os.makedirs(out, exist_ok=True)
	for name, draw in PICTURES:
		img = draw()
		img.save(os.path.join(out, name))
		print(f"{name} {img.width}x{img.height} {colours(img)}")


if __name__ == "__main__":
	main(sys.argv)
