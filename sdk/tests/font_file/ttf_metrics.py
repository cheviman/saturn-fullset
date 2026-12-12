# Name:         ttf_metrics.py
# Description:  The font file's own metrics, read by this script alone (#695): unitsPerEm from 'head', the advance
#               widths from 'hhea' and 'hmtx', and the character map from 'cmap' (format 4, and format 12 when the
#               font has one), as the OpenType specification lays those tables out. font_file.py takes each glyph's
#               advance from here, never from satasset or stb_truetype, so the frame is judged against the file.
# Version:      0.1.0
# Created:      12-12-2026
# Modified:     12-12-2026
# Author:       Sebastian Toyos

import struct

# OpenType 1.9, 'cmap': the platform and encoding of a Unicode map (0 any, or 3 with 1 BMP and 10 full).
PLATFORM_UNICODE = 0
PLATFORM_WINDOWS = 3
ENCODING_WINDOWS_BMP = 1
ENCODING_WINDOWS_FULL = 10
# The subtable formats read: segment mapping to delta values (4) and segmented coverage (12).
CMAP_FORMAT_4 = 4
CMAP_FORMAT_12 = 12
# 'head': unitsPerEm is the uint16 at offset 18. 'hhea': numberOfHMetrics is the uint16 at offset 34.
HEAD_UNITS_PER_EM = 18
HHEA_NUMBER_OF_HMETRICS = 34
# 'hmtx': a longHorMetric is advanceWidth (uint16) and lsb (int16).
LONG_HOR_METRIC = 4
# The offset table: sfntVersion, numTables, then 16-byte records (tag, checksum, offset, length) from byte 12.
TABLE_RECORDS = 12
TABLE_RECORD = 16


class Font:
	"""A TrueType or OpenType font's units per em, advance widths and character map."""

	def __init__(self, path):
		with open(path, "rb") as f:
			self.data = f.read()
		self.tables = {}
		count = struct.unpack_from(">H", self.data, 4)[0]
		for i in range(count):
			tag, _, offset, length = struct.unpack_from(">4sIII", self.data, TABLE_RECORDS + i * TABLE_RECORD)
			self.tables[tag.decode("latin-1")] = (offset, length)
		self.units_per_em = struct.unpack_from(">H", self.data, self.tables["head"][0] + HEAD_UNITS_PER_EM)[0]
		self.hmetrics = struct.unpack_from(">H", self.data, self.tables["hhea"][0] + HHEA_NUMBER_OF_HMETRICS)[0]
		self.cmap = self._read_cmap()

	def _read_cmap(self):
		base = self.tables["cmap"][0]
		_, count = struct.unpack_from(">HH", self.data, base)
		best = None
		for i in range(count):
			platform, encoding, offset = struct.unpack_from(">HHI", self.data, base + 4 + i * 8)
			unicode = platform == PLATFORM_UNICODE or (
				platform == PLATFORM_WINDOWS and encoding in (ENCODING_WINDOWS_BMP, ENCODING_WINDOWS_FULL))
			if not unicode:
				continue
			fmt = struct.unpack_from(">H", self.data, base + offset)[0]
			# Format 12 covers the whole of Unicode, so it wins over format 4 when the font has both.
			if fmt == CMAP_FORMAT_12 or (fmt == CMAP_FORMAT_4 and best is None):
				best = (fmt, base + offset)
		if best is None:
			raise ValueError("no Unicode cmap of format 4 or 12")
		fmt, at = best
		return self._cmap_12(at) if fmt == CMAP_FORMAT_12 else self._cmap_4(at)

	def _cmap_4(self, at):
		segs = struct.unpack_from(">H", self.data, at + 6)[0] // 2
		ends = struct.unpack_from(">%dH" % segs, self.data, at + 14)
		starts = struct.unpack_from(">%dH" % segs, self.data, at + 16 + segs * 2)
		deltas = struct.unpack_from(">%dh" % segs, self.data, at + 16 + segs * 4)
		range_at = at + 16 + segs * 6
		ranges = struct.unpack_from(">%dH" % segs, self.data, range_at)
		out = {}
		for s in range(segs):
			for c in range(starts[s], ends[s] + 1):
				if c == 0xFFFF:
					continue
				if ranges[s] == 0:
					g = (c + deltas[s]) & 0xFFFF
				else:
					# idRangeOffset counts from its own place in the array.
					where = range_at + s * 2 + ranges[s] + (c - starts[s]) * 2
					g = struct.unpack_from(">H", self.data, where)[0]
					if g:
						g = (g + deltas[s]) & 0xFFFF
				if g:
					out[c] = g
		return out

	def _cmap_12(self, at):
		groups = struct.unpack_from(">I", self.data, at + 12)[0]
		out = {}
		for i in range(groups):
			start, end, glyph = struct.unpack_from(">III", self.data, at + 16 + i * 12)
			for c in range(start, end + 1):
				out[c] = glyph + (c - start)
		return out

	def glyph(self, point):
		"""The character's glyph index, 0 (.notdef) when the font lacks it."""
		return self.cmap.get(point, 0)

	def advance_units(self, glyph):
		"""The glyph's advance width in font units: glyphs past numberOfHMetrics take the last one's."""
		i = min(glyph, self.hmetrics - 1)
		return struct.unpack_from(">H", self.data, self.tables["hmtx"][0] + i * LONG_HOR_METRIC)[0]

	def advance(self, point, size):
		"""The character's advance in whole dots at size dots to the em, rounded half up, as satasset rounds it."""
		units = self.advance_units(self.glyph(point))
		return (units * size * 2 + self.units_per_em) // (self.units_per_em * 2)
