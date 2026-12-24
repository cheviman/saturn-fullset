/**
 *    Name:         module.c
 *    Description:  satasset's reader of tracker modules (#707): a ProTracker MOD, a FastTracker 2 XM, a Scream
 *                  Tracker 3 S3M or an Impulse Tracker IT file into one shape (module.h), its samples as 16-bit points
 *                  and its effects under one set of names. What the song format doesn't carry is read as FX_REFUSED,
 *                  and module_song.c stops the build at the row that plays it.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Written from the formats' descriptions: ProTracker's MOD layout, Scream Tracker 3's TECH.DOC, FastTracker 2's
 *    "The XM module format" (version 1.04) and Impulse Tracker's ITTECH.TXT, whose offsets are the ones here. No
 *    player's code was read. What they leave open was measured on libopenmpt's render (sdk/tests/tracker).
 */

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "module.h"

// The rate note 60 plays a sample at in an XM with no tuning, and in an IT or S3M that names none.
#define MIDDLE_RATE		8363.0
// The most points a compressed sample may say it has: it bounds what a broken file allocates. A slot plays 65,536.
#define PACKED_POINTS_MAX	(1u << 24)

typedef struct {
	const char *path;
	const uint8_t *data;
	size_t size;
	int cut;		// something was read past the end
} File;

static int
fail(const char *path, const char *fmt, ...)
{
	va_list ap;
	fprintf(stderr, "satasset: %s: ", path);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fprintf(stderr, "\n");
	return 1;
}

static uint8_t
u8(File *f, size_t at)
{
	if (at >= f->size) {
		f->cut = 1;
		return 0;
	}
	return f->data[at];
}

static uint16_t
u16le(File *f, size_t at)
{
	return (uint16_t)(u8(f, at) | u8(f, at + 1) << 8);
}

static uint16_t
u16be(File *f, size_t at)
{
	return (uint16_t)(u8(f, at) << 8 | u8(f, at + 1));
}

static uint32_t
u32le(File *f, size_t at)
{
	return (uint32_t)u16le(f, at) | (uint32_t)u16le(f, at + 2) << 16;
}

static void
name_read(File *f, size_t at, size_t length, char *name)
{
	size_t n = 0;
	for (size_t i = 0; i < length && n < MODULE_NAME_MAX - 1; i++) {
		const uint8_t c = u8(f, at + i);
		if (c == 0) {
			break;
		}
		name[n++] = (c >= 32 && c < 127) ? (char)c : '?';
	}
	while (n > 0 && name[n - 1] == ' ') {
		n--;
	}
	name[n] = 0;
}

static void *
alloc(size_t count, size_t size)
{
	void *p = calloc(count ? count : 1, size);
	if (!p) {
		fprintf(stderr, "satasset: out of memory\n");
	}
	return p;
}

const char *
module_kind_name(ModuleKind kind)
{
	static const char *const names[] = { "MOD", "XM", "S3M", "IT" };
	return names[kind];
}

// The channels a MOD's tag at 1080 says, or 0 when it is no tag of a MOD this reads.
static unsigned
mod_channels(const uint8_t *tag)
{
	static const struct {
		char tag[5];
		unsigned channels;
	} tags[] = {
		{ "M.K.", 4 }, { "M!K!", 4 }, { "M&K!", 4 }, { "N.T.", 4 }, { "FLT4", 4 }, { "4CHN", 4 },
		{ "CD81", 8 }, { "OKTA", 8 }, { "OCTA", 8 }
	};
	for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); i++) {
		if (memcmp(tag, tags[i].tag, 4) == 0) {
			return tags[i].channels;
		}
	}
	const int tens = tag[0] >= '0' && tag[0] <= '9', ones = tag[1] >= '0' && tag[1] <= '9';
	if (tens && memcmp(tag + 1, "CHN", 3) == 0) {
		return (unsigned)(tag[0] - '0');
	}
	if (tens && ones && tag[2] == 'C' && (tag[3] == 'H' || tag[3] == 'N')) {
		return (unsigned)((tag[0] - '0') * 10 + tag[1] - '0');
	}
	return 0;
}

#define MOD_TAG		1080
#define S3M_TAG		0x2C

int
module_is(const uint8_t *buf, size_t size)
{
	return (size >= 17 && memcmp(buf, "Extended Module: ", 17) == 0) || (size >= 4 && memcmp(buf, "IMPM", 4) == 0) ||
		(size >= S3M_TAG + 4 && memcmp(buf + S3M_TAG, "SCRM", 4) == 0) ||
		(size >= MOD_TAG + 4 && mod_channels(buf + MOD_TAG) != 0);
}

// A place given as a byte: FFh is the right end.
static uint16_t
pan_byte(unsigned v)
{
	return (uint16_t)(v >= 255 ? MODULE_PAN_FULL : v);
}

static ModuleCell *
pattern_new(ModulePattern *p, unsigned rows, unsigned channels)
{
	p->rows = (uint16_t)rows;
	p->cells = alloc((size_t)rows * channels, sizeof(ModuleCell));
	return p->cells;
}

static void
cell_fx(ModuleCell *c, ModuleEffect fx, unsigned param)
{
	c->effect = (uint8_t)fx;
	c->param = (uint16_t)param;
}

// The MOD's and the XM's E commands.
static void
extended_mod(ModuleCell *c, unsigned x)
{
	static const uint8_t commands[16] = {
		FX_REFUSED, FX_FINE_PORTA_UP, FX_FINE_PORTA_DOWN, FX_REFUSED, FX_VIBRATO_WAVE, FX_REFUSED, FX_PATTERN_LOOP,
		FX_TREMOLO_WAVE, FX_PAN, FX_RETRIG_PLAIN, FX_FINE_VOL_UP, FX_FINE_VOL_DOWN, FX_NOTE_CUT, FX_NOTE_DELAY,
		FX_PATTERN_DELAY, FX_REFUSED
	};
	const unsigned command = x >> 4, value = x & 15;

	cell_fx(c, (ModuleEffect)commands[command], value);
	if (command == 0x8) {
		c->param = (uint16_t)(value * 17);
	} else if ((command == 0x0 && value == 1) || ((command == 0x3 || command == 0xF) && value == 0)) {
		// The Amiga's filter off, glissando off and the loop's inversion off: what a slot does anyway.
		cell_fx(c, FX_NONE, 0);
	}
}

// The MOD's effects, and the XM's first sixteen, which are them.
static void
effect_mod(ModuleCell *c, unsigned fx, unsigned x, ModuleKind kind)
{
	static const uint8_t effects[16] = {
		FX_ARPEGGIO, FX_PORTA_UP, FX_PORTA_DOWN, FX_TONE_PORTA, FX_VIBRATO, FX_TONE_PORTA_VOL, FX_VIBRATO_VOL,
		FX_TREMOLO, FX_PAN, FX_OFFSET, FX_VOL_SLIDE, FX_JUMP, FX_VOLUME, FX_BREAK, FX_NONE, FX_SPEED
	};

	c->raw_effect = (uint8_t)(fx < 10 ? '0' + fx : 'A' + fx - 10);
	c->raw_param = (uint8_t)x;
	if (fx == 0xE) {
		extended_mod(c, x);
		return;
	}
	cell_fx(c, (ModuleEffect)effects[fx], x);
	if (fx == 0x8) {
		c->param = (uint16_t)x;
	} else if (fx == 0xD) {
		c->param = (uint16_t)((x >> 4) * 10 + (x & 15));
	} else if (fx == 0xF) {
		c->effect = (uint8_t)(x == 0 ? FX_REFUSED : (x < 0x20 ? FX_SPEED : FX_TEMPO));
	} else if (x == 0 && (fx == 0x0 || (kind == MODULE_MOD && (fx == 0x1 || fx == 0x2 || fx == 0xA)))) {
		// No arpeggio; and a MOD's slides don't remember theirs.
		c->effect = FX_NONE;
	}
}

// ProTracker's periods of its second octave, C-1 to B-1: notes 48 to 59. The others are them halved and doubled.
static const uint16_t mod_periods[12] = { 856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453 };

static uint8_t
mod_note(unsigned period)
{
	uint8_t best = NOTE_NONE;
	double distance = HUGE_VAL;

	if (period == 0) {
		return NOTE_NONE;
	}
	for (int n = 0; n < MODULE_NOTES; n++) {
		const double d = fabs(log2(ldexp(mod_periods[n % 12], 4 - n / 12) / period));
		if (d < distance) {
			distance = d;
			best = (uint8_t)(n + 1);
		}
	}
	return best;
}

static int
points_alloc(ModuleSample *s)
{
	s->points = alloc(s->count, sizeof(int16_t));
	return s->points == NULL;
}

// A loop as the slot takes it: inside the sample and of two points at least, or none.
static void
loop_check(ModuleSample *s)
{
	if (s->loop_end > s->count) {
		s->loop_end = s->count;
	}
	if (s->loop != LOOP_NONE && (s->loop_start >= s->loop_end || s->loop_end - s->loop_start < 2)) {
		s->loop = LOOP_NONE;
	}
}

static int
module_alloc(Module *m)
{
	m->order = alloc(m->orders, sizeof(uint16_t));
	m->pattern = alloc(m->patterns, sizeof(ModulePattern));
	m->sample = alloc(m->samples, sizeof(ModuleSample));
	m->instrument = alloc(m->instruments, sizeof(ModuleInstrument));
	return !m->order || !m->pattern || !m->sample || !m->instrument;
}

#define MOD_SAMPLES	31
#define MOD_ORDERS	128
#define MOD_ROWS	64

static int
mod_read(File *f, Module *m)
{
	uint16_t patterns = 0;

	m->kind = MODULE_MOD;
	m->channels = (uint16_t)mod_channels(f->data + MOD_TAG);
	if (m->channels > MODULE_CHANNELS_MAX) {
		return fail(f->path, "a MOD of %u channels", (unsigned)m->channels);
	}
	for (unsigned i = 0; i < MOD_ORDERS; i++) {
		const uint16_t p = u8(f, 952 + i);
		if (p >= patterns) {
			patterns = (uint16_t)(p + 1);
		}
	}
	m->orders = u8(f, 950);
	if (m->orders > MOD_ORDERS) {
		m->orders = MOD_ORDERS;
	}
	m->restart = u8(f, 951);
	if (m->restart >= m->orders) {
		m->restart = 0;		// 127 in ProTracker's own files: none
	}
	m->patterns = patterns;
	m->samples = MOD_SAMPLES;
	m->speed = 6;
	m->tempo = 125;
	m->global_volume = 128;
	if (module_alloc(m)) {
		return 1;
	}
	for (unsigned c = 0; c < m->channels; c++) {
		// The Amiga's channels: the first and the last of each four on the left. Half way in, as the trackers of a
		// PC play them.
		m->pan[c] = ((c & 3) == 1 || (c & 3) == 2) ? 192 : 64;
		m->volume[c] = 64;
	}
	for (unsigned i = 0; i < m->orders; i++) {
		m->order[i] = u8(f, 952 + i);
	}
	size_t at = MOD_TAG + 4;
	for (unsigned p = 0; p < patterns; p++) {
		ModuleCell *c = pattern_new(&m->pattern[p], MOD_ROWS, m->channels);
		if (!c) {
			return 1;
		}
		for (unsigned i = 0; i < MOD_ROWS * (unsigned)m->channels; i++, c++, at += 4) {
			const unsigned a = u16be(f, at), b = u16be(f, at + 2);
			c->note = mod_note(a & 0xFFF);
			c->instrument = (uint8_t)((a >> 8 & 0xF0) | b >> 12);
			effect_mod(c, b >> 8 & 15, b & 0xFF, MODULE_MOD);
		}
	}
	for (unsigned i = 0; i < MOD_SAMPLES; i++) {
		ModuleSample *s = &m->sample[i];
		const size_t h = 20 + i * 30;
		name_read(f, h, 22, s->name);
		s->count = (uint32_t)u16be(f, h + 22) * 2;
		s->finetune = (int8_t)(((u8(f, h + 24) & 15) ^ 8) - 8);
		s->volume = u8(f, h + 25) > 64 ? 64 : u8(f, h + 25);
		s->global_volume = 64;
		s->bits = 8;
		s->pan = MODULE_PAN_NONE;
		s->rate = MIDDLE_RATE;
		s->loop_start = (uint32_t)u16be(f, h + 26) * 2;
		s->loop_end = s->loop_start + (uint32_t)u16be(f, h + 28) * 2;
		// A loop of one word is ProTracker's way to say none.
		s->loop = (u16be(f, h + 28) > 1) ? LOOP_FORWARD : LOOP_NONE;
		if (points_alloc(s)) {
			return 1;
		}
		for (uint32_t k = 0; k < s->count; k++) {
			s->points[k] = (int16_t)((int8_t)u8(f, at + k) * 256);
		}
		at += s->count;
		loop_check(s);
	}
	return 0;
}

// The XM's effects from G on.
static void
effect_xm(ModuleCell *c, unsigned fx, unsigned x)
{
	if (fx < 16) {
		effect_mod(c, fx, x, MODULE_XM);
		return;
	}
	c->raw_effect = (uint8_t)(fx < 36 ? 'A' + fx - 10 : '\\');
	c->raw_param = (uint8_t)x;
	switch (c->raw_effect) {
	case 'G':
		cell_fx(c, FX_GLOBAL_VOLUME, (x > 64 ? 64 : x) * 2);
		break;
	case 'H':
		cell_fx(c, FX_GLOBAL_SLIDE, x);
		break;
	case 'K':
		cell_fx(c, FX_KEY_OFF, x);
		break;
	case 'L':
		cell_fx(c, FX_ENV_POSITION, x);
		break;
	case 'P':
		cell_fx(c, FX_PAN_SLIDE, x);
		break;
	case 'R':
		cell_fx(c, FX_RETRIG, x);
		break;
	case 'T':
		cell_fx(c, FX_TREMOR, x);
		break;
	case 'X':
		cell_fx(c, x >> 4 == 1 ? FX_X_FINE_PORTA_UP : (x >> 4 == 2 ? FX_X_FINE_PORTA_DOWN : FX_REFUSED), x & 15);
		break;
	default:
		cell_fx(c, FX_REFUSED, x);
		break;
	}
}

static void
volume_xm(ModuleCell *c, unsigned v)
{
	static const uint8_t columns[16] = {
		VOL_NONE, VOL_SET, VOL_SET, VOL_SET, VOL_SET, VOL_SET, VOL_SLIDE_DOWN, VOL_SLIDE_UP, VOL_FINE_DOWN, VOL_FINE_UP,
		VOL_VIBRATO_SPEED, VOL_VIBRATO, VOL_PAN, VOL_PAN_LEFT, VOL_PAN_RIGHT, VOL_TONE_PORTA
	};
	c->volume = columns[v >> 4];
	c->volume_value = (uint16_t)(v & 15);
	if (c->volume == VOL_SET) {
		c->volume_value = (uint16_t)(v - 0x10);
		if (c->volume_value > 64) {
			c->volume = VOL_NONE;
		}
	} else if (c->volume == VOL_PAN) {
		c->volume_value = (uint16_t)((v & 15) * 16);
	} else if (c->volume == VOL_TONE_PORTA) {
		c->volume_value = (uint16_t)((v & 15) * 16);
	}
}

#define XM_ENV_POINTS	12
#define XM_SAMPLE_SIZE	40

static void
xm_envelope(File *f, size_t points, size_t count, size_t marks, size_t type, ModuleEnvelope *e)
{
	const unsigned flags = u8(f, type);

	e->count = u8(f, count);
	if (e->count > XM_ENV_POINTS) {
		e->count = XM_ENV_POINTS;
	}
	e->on = (flags & 1) && e->count != 0;
	e->sustain = (flags & 2) != 0;
	e->loop = (flags & 4) != 0;
	e->sustain_start = e->sustain_end = u8(f, marks);
	e->loop_start = u8(f, marks + 1);
	e->loop_end = u8(f, marks + 2);
	for (unsigned i = 0; i < XM_ENV_POINTS; i++) {
		const unsigned value = u16le(f, points + i * 4 + 2);
		e->points[i].tick = u16le(f, points + i * 4);
		e->points[i].value = (int8_t)(value > 64 ? 64 : value);
	}
}

// An envelope's marks inside its points, or off.
static void
envelope_check(ModuleEnvelope *e)
{
	if (e->loop_start > e->loop_end || e->loop_end >= e->count) {
		e->loop = 0;
	}
	if (e->sustain_start > e->sustain_end || e->sustain_end >= e->count) {
		e->sustain = 0;
	}
}

static int
xm_read(File *f, Module *m)
{
	const unsigned version = u16le(f, 58);
	size_t at = 60 + (size_t)u32le(f, 60);

	if (version != 0x0104) {
		return fail(f->path, "an XM of version %X.%02X: 1.04 is read", version >> 8, version & 0xFF);
	}
	m->kind = MODULE_XM;
	m->orders = u16le(f, 64);
	m->restart = u16le(f, 66);
	m->channels = u16le(f, 68);
	m->patterns = u16le(f, 70);
	m->instruments = u16le(f, 72);
	m->linear = u16le(f, 74) & 1;
	m->speed = (uint8_t)u16le(f, 76);
	m->tempo = (uint8_t)u16le(f, 78);
	m->global_volume = 128;
	m->has_instruments = 1;
	if (m->orders > 256 || m->channels == 0 || m->channels > MODULE_CHANNELS_MAX || m->patterns > 256 ||
	    m->instruments > 255) {
		return fail(f->path, "an XM of %u orders, %u channels, %u patterns and %u instruments", (unsigned)m->orders,
			(unsigned)m->channels, (unsigned)m->patterns, (unsigned)m->instruments);
	}
	if (m->restart >= m->orders) {
		m->restart = 0;
	}
	for (unsigned c = 0; c < m->channels; c++) {
		m->pan[c] = 128;
		m->volume[c] = 64;
	}
	// The samples come instrument by instrument: count them first.
	const size_t patterns_at = at;
	for (unsigned p = 0; p < m->patterns && !f->cut; p++) {
		at += (size_t)u32le(f, at) + u16le(f, at + 7);
	}
	const size_t instruments_at = at;
	unsigned samples = 0;
	for (unsigned i = 0; i < m->instruments && !f->cut; i++) {
		const unsigned n = u16le(f, at + 27);
		size_t next = at + u32le(f, at);
		size_t data = 0;
		for (unsigned k = 0; k < n && !f->cut; k++) {
			data += u32le(f, next + k * XM_SAMPLE_SIZE);
		}
		at = next + n * XM_SAMPLE_SIZE + data;
		samples += n;
	}
	if (f->cut || samples > UINT16_MAX) {
		return 1;		// module_read says why
	}
	m->samples = (uint16_t)samples;
	if (module_alloc(m)) {
		return 1;
	}
	for (unsigned i = 0; i < m->orders; i++) {
		m->order[i] = u8(f, 80 + i);
	}
	at = patterns_at;
	for (unsigned p = 0; p < m->patterns; p++) {
		const unsigned rows = u16le(f, at + 5), packed = u16le(f, at + 7);
		size_t q = at + u32le(f, at);
		const size_t end = q + packed;
		ModuleCell *c;
		if (rows == 0 || rows > 1024) {
			return fail(f->path, "pattern %u has %u rows", p, rows);
		}
		c = pattern_new(&m->pattern[p], rows, m->channels);
		if (!c) {
			return 1;
		}
		for (unsigned i = 0; i < rows * m->channels && q < end; i++, c++) {
			// The first byte, with bit 7: which of the five follow. Without it, it is the note and all follow.
			unsigned has = u8(f, q), v[5] = { 0 };
			if (has & 0x80) {
				q++;
			} else {
				has = 0x1F;
			}
			for (unsigned k = 0; k < 5; k++) {
				if (has & 1u << k) {
					v[k] = u8(f, q++);
				}
			}
			// Note 1 is C-0, an octave under the IT's of that number; 97 is the key off.
			c->note = (uint8_t)(v[0] == 97 ? NOTE_OFF : (v[0] >= 1 && v[0] <= 96 ? v[0] + 12 : NOTE_NONE));
			c->instrument = (uint8_t)v[1];
			volume_xm(c, v[2]);
			effect_xm(c, v[3], v[4]);
		}
		at = end;
	}
	at = instruments_at;
	unsigned first = 0;
	for (unsigned i = 0; i < m->instruments; i++) {
		ModuleInstrument *in = &m->instrument[i];
		const unsigned n = u16le(f, at + 27);
		const size_t headers = at + u32le(f, at);
		size_t data = headers + n * XM_SAMPLE_SIZE;
		name_read(f, at + 4, 22, in->name);
		in->global_volume = 128;
		in->pan = MODULE_PAN_NONE;
		if (n != 0) {
			xm_envelope(f, at + 129, at + 225, at + 227, at + 233, &in->env[ENV_VOLUME]);
			xm_envelope(f, at + 177, at + 226, at + 230, at + 234, &in->env[ENV_PAN]);
			for (unsigned k = 0; k < XM_ENV_POINTS; k++) {
				in->env[ENV_PAN].points[k].value -= 32;
			}
			envelope_check(&in->env[ENV_VOLUME]);
			envelope_check(&in->env[ENV_PAN]);
			in->vibrato_type = u8(f, at + 235);
			in->vibrato_sweep = u8(f, at + 236);
			in->vibrato_depth = u8(f, at + 237);
			in->vibrato_speed = u8(f, at + 238);
			in->fadeout = (uint32_t)u16le(f, at + 239) * 2;
		}
		for (unsigned k = 0; k < MODULE_NOTES; k++) {
			in->note[k] = (uint8_t)k;
			if (n != 0 && k >= 12 && k < 108) {
				const unsigned s = u8(f, at + 33 + k - 12);
				in->sample[k] = (uint16_t)(s < n ? first + s + 1 : 0);
			}
		}
		for (unsigned k = 0; k < n; k++) {
			ModuleSample *s = &m->sample[first + k];
			const size_t h = headers + k * XM_SAMPLE_SIZE;
			const uint32_t bytes = u32le(f, h);
			const unsigned type = u8(f, h + 14);
			const unsigned width = (type & 0x10) ? 2 : 1;
			name_read(f, h + 18, 22, s->name);
			if (s->name[0] == 0) {
				memcpy(s->name, in->name, sizeof(s->name));
			}
			s->bits = (uint8_t)(8 * width);
			s->count = bytes / width;
			s->loop_start = u32le(f, h + 4) / width;
			s->loop_end = s->loop_start + u32le(f, h + 8) / width;
			s->loop = (uint8_t)((type & 3) == 0 ? LOOP_NONE : ((type & 3) == 1 ? LOOP_FORWARD : LOOP_PINGPONG));
			s->stereo = (type & 0x20) != 0;
			s->volume = u8(f, h + 12) > 64 ? 64 : u8(f, h + 12);
			s->global_volume = 64;
			s->finetune = (int8_t)u8(f, h + 13);
			s->pan = (int16_t)u8(f, h + 15);
			s->relative_note = (int8_t)u8(f, h + 16);
			s->rate = MIDDLE_RATE;
			if (bytes > f->size || data > f->size - bytes) {
				f->cut = 1;
				return 1;
			}
			if (points_alloc(s)) {
				return 1;
			}
			// Each point is the difference from the one before.
			int16_t value = 0;
			for (uint32_t j = 0; j < s->count; j++) {
				if (width == 2) {
					value = (int16_t)(uint16_t)(value + u16le(f, data + 2 * (size_t)j));
				} else {
					value = (int16_t)(uint16_t)(value + (u8(f, data + j) << 8));
				}
				s->points[j] = value;
			}
			data += bytes;
			loop_check(s);
		}
		first += n;
		at = data;
	}
	return 0;
}

// The S commands of the S3M and the IT.
static void
extended_s(ModuleCell *c, unsigned x, ModuleKind kind)
{
	const unsigned command = x >> 4, value = x & 15;
	const int it = (kind == MODULE_IT);

	if (x == 0) {
		cell_fx(c, FX_MEMORY, 0);
		return;
	}
	cell_fx(c, FX_REFUSED, value);
	switch (command) {
	case 0x1:
		// Glissando: off is what a slot does anyway.
		if (value == 0) {
			c->effect = FX_NONE;
		}
		break;
	case 0x3:
		c->effect = FX_VIBRATO_WAVE;
		break;
	case 0x4:
		c->effect = FX_TREMOLO_WAVE;
		break;
	case 0x5:
		c->effect = it ? FX_PANBRELLO_WAVE : FX_REFUSED;
		break;
	case 0x6:
		c->effect = it ? FX_TICK_DELAY : FX_REFUSED;
		break;
	case 0x7:
		c->effect = (it && value <= 0xC) ? FX_NOTE_ACTION : FX_REFUSED;
		break;
	case 0x8:
		cell_fx(c, FX_PAN, pan_byte(value * 17));
		break;
	case 0x9:
		// Surround off: no channel is in it, since going in is refused.
		c->effect = (it && value == 0) ? FX_NONE : FX_REFUSED;
		break;
	case 0xA:
		c->effect = it ? FX_HIGH_OFFSET : FX_REFUSED;
		break;
	case 0xB:
		c->effect = FX_PATTERN_LOOP;
		break;
	case 0xC:
		c->effect = FX_NOTE_CUT;
		break;
	case 0xD:
		c->effect = FX_NOTE_DELAY;
		break;
	case 0xE:
		c->effect = FX_PATTERN_DELAY;
		break;
	case 0xF:
		// IT: which macro Z runs, and Z is refused: alone it does nothing.
		c->effect = (it || value == 0) ? FX_NONE : FX_REFUSED;
		break;
	default:
		break;
	}
}

// The S3M's and the IT's effects: A is 1.
static void
effect_s3m(ModuleCell *c, unsigned fx, unsigned x, ModuleKind kind)
{
	static const uint8_t effects[27] = {
		FX_NONE, FX_SPEED, FX_JUMP, FX_BREAK, FX_VOL_SLIDE, FX_PORTA_DOWN, FX_PORTA_UP, FX_TONE_PORTA, FX_VIBRATO, FX_TREMOR,
		FX_ARPEGGIO, FX_VIBRATO_VOL, FX_TONE_PORTA_VOL, FX_CHANNEL_VOLUME, FX_CHANNEL_SLIDE, FX_OFFSET, FX_PAN_SLIDE,
		FX_RETRIG, FX_TREMOLO, FX_NONE, FX_TEMPO, FX_FINE_VIBRATO, FX_GLOBAL_VOLUME, FX_GLOBAL_SLIDE, FX_PAN, FX_PANBRELLO,
		FX_REFUSED
	};
	const int it = (kind == MODULE_IT);

	if (fx == 0) {
		return;
	}
	c->raw_effect = (uint8_t)(fx <= 26 ? '@' + fx : '?');
	c->raw_param = (uint8_t)x;
	if (fx == 'S' - '@') {
		extended_s(c, x, kind);
		return;
	}
	cell_fx(c, fx <= 26 ? (ModuleEffect)effects[fx] : FX_REFUSED, x);
	switch (c->raw_effect) {
	case 'A':
		if (x == 0) {
			c->effect = FX_NONE;
		}
		break;
	case 'C':
		if (!it) {
			c->param = (uint16_t)((x >> 4) * 10 + (x & 15));
		}
		break;
	case 'M':
		if (x > 64) {
			c->effect = FX_NONE;
		}
		break;
	case 'T':
		if (!it && x < 0x20) {
			c->effect = FX_NONE;
		}
		break;
	case 'V':
		if (x > (it ? 128u : 64u)) {
			c->effect = FX_NONE;
		} else if (!it) {
			c->param = (uint16_t)(x * 2);
		}
		break;
	case 'X':
		if (it) {
			c->param = pan_byte(x);
		} else if (x == 0xA4) {
			c->effect = FX_REFUSED;		// surround
		} else if (x > 0x80) {
			c->effect = FX_NONE;
		} else {
			c->param = (uint16_t)(x * 2);
		}
		break;
	default:
		break;
	}
}

#define S3M_ROWS	64
#define S3M_CHANNELS	32

static int
s3m_read(File *f, Module *m)
{
	const unsigned flags = u16le(f, 0x26), tracker = u16le(f, 0x28), master = u8(f, 0x33);
	const int unsigned_points = (u16le(f, 0x2A) != 1);

	m->kind = MODULE_S3M;
	m->channels = S3M_CHANNELS;
	m->orders = u16le(f, 0x20);
	m->samples = u16le(f, 0x22);
	m->patterns = u16le(f, 0x24);
	m->global_volume = (uint8_t)(u8(f, 0x30) >= 64 ? 128 : u8(f, 0x30) * 2);
	m->speed = u8(f, 0x31);
	m->tempo = u8(f, 0x32);
	// Scream Tracker 3.00 slid the volume on every tick; later files ask for it with bit 6.
	m->fast_slides = (tracker == 0x1300 || (flags & 0x40)) ? 1 : 0;
	if (m->orders > 256 || m->samples > 255 || m->patterns > 256) {
		return fail(f->path, "an S3M of %u orders, %u samples and %u patterns", (unsigned)m->orders,
			(unsigned)m->samples, (unsigned)m->patterns);
	}
	if (module_alloc(m)) {
		return 1;
	}
	for (unsigned i = 0; i < m->orders; i++) {
		const unsigned o = u8(f, 0x60 + i);
		m->order[i] = (uint16_t)(o == 255 ? ORDER_END : (o == 254 ? ORDER_SKIP : o));
	}
	const size_t samples_at = 0x60 + m->orders;
	const size_t patterns_at = samples_at + 2 * (size_t)m->samples;
	const size_t pans_at = patterns_at + 2 * (size_t)m->patterns;
	const int stereo = (master & 0x80) != 0, pans = (u8(f, 0x35) == 252);
	for (unsigned c = 0; c < S3M_CHANNELS; c++) {
		const unsigned set = u8(f, 0x40 + c);
		const unsigned given = pans ? u8(f, pans_at + c) : 0;
		m->volume[c] = 64;
		m->muted[c] = (set & 0x80) != 0 || (set & 0x7F) >= 16;	// off, or an AdLib voice
		m->pan[c] = 128;
		if (given & 0x20) {
			m->pan[c] = (int16_t)(((given & 15) * MODULE_PAN_FULL + 8) / 15);
		} else if (stereo) {
			// 3h of 0 to Fh on the left, Ch on the right.
			m->pan[c] = (int16_t)((((set & 8) ? 0xC : 0x3) * MODULE_PAN_FULL + 8) / 15);
		}
	}
	for (unsigned i = 0; i < m->samples; i++) {
		ModuleSample *s = &m->sample[i];
		const size_t h = (size_t)u16le(f, samples_at + 2 * i) * 16;
		const unsigned type = u8(f, h), sample_flags = u8(f, h + 0x1F);
		name_read(f, h + 0x30, 28, s->name);
		s->global_volume = 64;
		s->bits = 8;
		s->pan = MODULE_PAN_NONE;
		s->rate = MIDDLE_RATE;
		if (type != 1) {
			if (type != 0) {
				return fail(f->path, "instrument %u (%s) is an AdLib voice, which has no sample", i + 1, s->name);
			}
			continue;
		}
		if (u8(f, h + 0x1E) != 0) {
			return fail(f->path, "sample %u (%s) is packed: it isn't read", i + 1, s->name);
		}
		const size_t data = (((size_t)u8(f, h + 0x0D) << 16) | u16le(f, h + 0x0E)) * 16;
		const unsigned width = (sample_flags & 4) ? 2 : 1;
		s->bits = (uint8_t)(8 * width);
		s->count = u32le(f, h + 0x10);
		s->loop_start = u32le(f, h + 0x14);
		s->loop_end = u32le(f, h + 0x18);
		s->volume = u8(f, h + 0x1C) > 64 ? 64 : u8(f, h + 0x1C);
		s->loop = (sample_flags & 1) ? LOOP_FORWARD : LOOP_NONE;
		s->stereo = (sample_flags & 2) != 0;
		if (u32le(f, h + 0x20) != 0) {
			s->rate = u32le(f, h + 0x20);
		}
		if (data > f->size || s->count > (f->size - data) / width) {
			f->cut = 1;
			return 1;
		}
		if (points_alloc(s)) {
			return 1;
		}
		for (uint32_t k = 0; k < s->count; k++) {
			const unsigned v = (width == 2) ? u16le(f, data + 2 * (size_t)k) : (unsigned)u8(f, data + k) << 8;
			s->points[k] = (int16_t)(uint16_t)(unsigned_points ? v ^ 0x8000 : v);
		}
		loop_check(s);
	}
	for (unsigned p = 0; p < m->patterns; p++) {
		size_t q = (size_t)u16le(f, patterns_at + 2 * p) * 16;
		ModuleCell *cells = pattern_new(&m->pattern[p], S3M_ROWS, S3M_CHANNELS);
		if (!cells) {
			return 1;
		}
		if (q == 0) {
			continue;
		}
		q += 2;
		for (unsigned row = 0; row < S3M_ROWS && !f->cut;) {
			const unsigned what = u8(f, q++);
			if (what == 0) {
				row++;
				continue;
			}
			ModuleCell *c = &cells[row * S3M_CHANNELS + (what & 31)];
			if (what & 0x20) {
				const unsigned n = u8(f, q++);
				c->instrument = u8(f, q++);
				// An octave in the high four bits: 4 is the one a sample plays at its own rate in.
				if (n == 254) {
					c->note = NOTE_CUT;
				} else if (n < 254 && (n & 15) < 12 && (n >> 4) < 9) {
					c->note = (uint8_t)(((n >> 4) + 1) * 12 + (n & 15) + 1);
				}
			}
			if (what & 0x40) {
				const unsigned v = u8(f, q++);
				if (v <= 64) {
					c->volume = VOL_SET;
					c->volume_value = (uint16_t)v;
				} else if (v >= 128 && v <= 192) {
					c->volume = VOL_PAN;
					c->volume_value = (uint16_t)((v - 128) * 4);
				}
			}
			if (what & 0x80) {
				const unsigned fx = u8(f, q++);
				effect_s3m(c, fx == 255 ? 0 : fx, u8(f, q++), MODULE_S3M);
			}
		}
	}
	return 0;
}

static void
volume_it(ModuleCell *c, unsigned v)
{
	// The volume column's G, by its digit, as the effect's parameter (ITTECH.TXT).
	static const uint8_t tone_porta[10] = { 0, 1, 4, 8, 16, 32, 64, 96, 128, 255 };
	static const uint8_t tens[6] = {
		VOL_FINE_UP, VOL_FINE_DOWN, VOL_SLIDE_UP, VOL_SLIDE_DOWN, VOL_PORTA_DOWN, VOL_PORTA_UP
	};

	if (v <= 64) {
		c->volume = VOL_SET;
		c->volume_value = (uint16_t)v;
	} else if (v < 125) {
		c->volume = tens[(v - 65) / 10];
		c->volume_value = (uint16_t)((v - 65) % 10);
		if (c->volume == VOL_PORTA_DOWN || c->volume == VOL_PORTA_UP) {
			c->volume_value = (uint16_t)(c->volume_value * 4);
		}
	} else if (v >= 128 && v <= 192) {
		c->volume = VOL_PAN;
		c->volume_value = (uint16_t)((v - 128) * 4);
	} else if (v >= 193 && v <= 202) {
		c->volume = VOL_TONE_PORTA;
		c->volume_value = tone_porta[v - 193];
	} else if (v >= 203 && v <= 212) {
		c->volume = VOL_VIBRATO;
		c->volume_value = (uint16_t)(v - 203);
	}
}

// A compressed sample's bits, the lowest of each byte first.
typedef struct {
	const uint8_t *data;
	size_t size, at;	// at: in bits
} Bits;

static uint32_t
bits_read(Bits *b, unsigned count)
{
	uint32_t v = 0;
	for (unsigned i = 0; i < count; i++, b->at++) {
		if (b->at >> 3 < b->size) {
			v |= (uint32_t)(b->data[b->at >> 3] >> (b->at & 7) & 1) << i;
		}
	}
	return v;
}

// Impulse Tracker's compression (2.14, and 2.15's second difference): blocks of 32 KB of points, each a length and its
// bits. A value is the difference from the point before, in as many bits as the last width said; some values of each
// width are a change of width instead.
static int
it_unpack(File *f, size_t at, ModuleSample *s, int twice)
{
	const unsigned full = s->bits + 1u;		// the widest: a value or, with its top bit, a width
	const uint32_t block = (s->bits == 16) ? 0x4000 : 0x8000;
	const unsigned codes = (s->bits == 16) ? 16 : 8;	// how many values change the width in the middle widths

	for (uint32_t done = 0; done < s->count;) {
		const size_t length = u16le(f, at);
		uint32_t left = s->count - done < block ? s->count - done : block;
		unsigned width = full;
		int32_t d1 = 0, d2 = 0;
		if (f->cut || at + 2 + length > f->size) {
			f->cut = 1;
			return 1;
		}
		Bits b = { f->data + at + 2, length, 0 };
		at += 2 + length;
		while (left != 0) {
			if (b.at >= 8 * length) {
				return fail(f->path, "sample %s: its compressed points end early", s->name);
			}
			const uint32_t v = bits_read(&b, width);
			if (width < 7) {
				if (v == 1u << (width - 1)) {
					const unsigned w = bits_read(&b, codes == 16 ? 4 : 3) + 1;
					width = w < width ? w : w + 1;
					continue;
				}
			} else if (width < full) {
				const uint32_t border = (((1u << s->bits) - 1) >> (full - width)) - codes / 2;
				if (v > border && v <= border + codes) {
					const unsigned w = v - border;
					width = w < width ? w : w + 1;
					continue;
				}
			} else if (v & 1u << s->bits) {
				width = (v + 1) & 0xFF;
				if (width == 0 || width > full) {
					return fail(f->path, "sample %s: its compressed points are broken", s->name);
				}
				continue;
			}
			// The value's sign is its top bit; at the widest, the point's.
			const unsigned bits = width < s->bits ? width : s->bits;
			const int32_t d = (int32_t)((v & ((1u << bits) - 1)) ^ 1u << (bits - 1)) - (int32_t)(1u << (bits - 1));
			d1 += d;
			d2 += d1;
			const int32_t point = twice ? d2 : d1;
			s->points[done++] = (int16_t)(uint16_t)(s->bits == 16 ? (uint32_t)point : (uint32_t)point << 8);
			left--;
		}
	}
	return 0;
}

static void
it_envelope(File *f, size_t at, ModuleEnvelope *e)
{
	const unsigned flags = u8(f, at);

	e->count = u8(f, at + 1);
	if (e->count > MODULE_ENV_POINTS_MAX) {
		e->count = MODULE_ENV_POINTS_MAX;
	}
	e->on = (flags & 1) && e->count != 0;
	e->loop = (flags & 2) != 0;
	e->sustain = (flags & 4) != 0;
	e->carry = (flags & 8) != 0;
	e->filter = (flags & 0x80) != 0;
	e->loop_start = u8(f, at + 2);
	e->loop_end = u8(f, at + 3);
	e->sustain_start = u8(f, at + 4);
	e->sustain_end = u8(f, at + 5);
	for (unsigned i = 0; i < MODULE_ENV_POINTS_MAX; i++) {
		e->points[i].value = (int8_t)u8(f, at + 6 + i * 3);
		e->points[i].tick = u16le(f, at + 7 + i * 3);
	}
	envelope_check(e);
}

#define IT_INSTRUMENT_VERSION	0x200	// the first whose instruments have the layout read here
#define IT_ROWS_EMPTY		64
#define IT_ENV_SIZE		82

static int
it_read(File *f, Module *m)
{
	const unsigned compatible = u16le(f, 0x2A), flags = u16le(f, 0x2C);

	m->kind = MODULE_IT;
	m->channels = MODULE_CHANNELS_MAX;
	m->orders = u16le(f, 0x20);
	m->instruments = u16le(f, 0x22);
	m->samples = u16le(f, 0x24);
	m->patterns = u16le(f, 0x26);
	m->has_instruments = (flags & 4) != 0;
	m->linear = (flags & 8) != 0;
	m->old_effects = (flags & 16) != 0;
	m->compatible_porta = (flags & 32) != 0;
	m->global_volume = u8(f, 0x30) > 128 ? 128 : u8(f, 0x30);
	m->speed = u8(f, 0x32);
	m->tempo = u8(f, 0x33);
	if (m->orders > 256 || m->instruments > 255 || m->samples > 4000 || m->patterns > 4000) {
		return fail(f->path, "an IT of %u orders, %u instruments, %u samples and %u patterns", (unsigned)m->orders,
			(unsigned)m->instruments, (unsigned)m->samples, (unsigned)m->patterns);
	}
	if (m->has_instruments && compatible < IT_INSTRUMENT_VERSION) {
		return fail(f->path, "an IT made for version %X.%02X, whose instruments are laid out another way: save it again "
			"with Impulse Tracker 2.00 or later", compatible >> 8, compatible & 0xFF);
	}
	if (module_alloc(m)) {
		return 1;
	}
	for (unsigned c = 0; c < MODULE_CHANNELS_MAX; c++) {
		const unsigned pan = u8(f, 0x40 + c);
		m->muted[c] = (pan & 0x80) != 0;
		m->surround[c] = (pan & 0x7F) == 100;
		m->pan[c] = (int16_t)((pan & 0x7F) <= 64 && (flags & 1) ? (pan & 0x7F) * 4 : 128);
		m->volume[c] = u8(f, 0x80 + c) > 64 ? 64 : u8(f, 0x80 + c);
	}
	for (unsigned i = 0; i < m->orders; i++) {
		const unsigned o = u8(f, 0xC0 + i);
		m->order[i] = (uint16_t)(o == 255 ? ORDER_END : (o == 254 ? ORDER_SKIP : o));
	}
	const size_t instruments_at = 0xC0 + m->orders;
	const size_t samples_at = instruments_at + 4 * (size_t)m->instruments;
	const size_t patterns_at = samples_at + 4 * (size_t)m->samples;
	for (unsigned i = 0; i < m->instruments && m->has_instruments; i++) {
		ModuleInstrument *in = &m->instrument[i];
		const size_t h = u32le(f, instruments_at + 4 * i);
		name_read(f, h + 0x20, 26, in->name);
		in->nna = u8(f, h + 0x11);
		in->dct = u8(f, h + 0x12);
		in->dca = u8(f, h + 0x13);
		in->fadeout = (uint32_t)u16le(f, h + 0x14) * 64;	// of 1024
		in->pan_separation = (int8_t)u8(f, h + 0x16);
		in->pan_centre = u8(f, h + 0x17);
		in->global_volume = u8(f, h + 0x18) > 128 ? 128 : u8(f, h + 0x18);
		in->pan = (int16_t)(u8(f, h + 0x19) <= 64 ? u8(f, h + 0x19) * 4 : MODULE_PAN_NONE);
		in->random = u8(f, h + 0x1A) != 0 || u8(f, h + 0x1B) != 0;
		in->filter = (u8(f, h + 0x3A) & 0x80) != 0 || (u8(f, h + 0x3B) & 0x80) != 0;
		for (unsigned k = 0; k < MODULE_NOTES; k++) {
			in->note[k] = u8(f, h + 0x40 + 2 * k);
			in->sample[k] = u8(f, h + 0x41 + 2 * k);
			if (in->note[k] >= MODULE_NOTES) {
				in->note[k] = (uint8_t)k;
			}
		}
		for (unsigned k = 0; k < ENV_COUNT; k++) {
			it_envelope(f, h + 0x130 + k * IT_ENV_SIZE, &in->env[k]);
		}
	}
	for (unsigned i = 0; i < m->samples; i++) {
		ModuleSample *s = &m->sample[i];
		const size_t h = u32le(f, samples_at + 4 * i);
		const unsigned set = u8(f, h + 0x12), convert = u8(f, h + 0x2E), pan = u8(f, h + 0x2F);
		name_read(f, h + 0x14, 26, s->name);
		s->global_volume = u8(f, h + 0x11) > 64 ? 64 : u8(f, h + 0x11);
		s->volume = u8(f, h + 0x13) > 64 ? 64 : u8(f, h + 0x13);
		s->pan = MODULE_PAN_NONE;
		if (pan & 0x80) {
			s->pan = (int16_t)(((pan & 0x7F) > 64 ? 64 : (pan & 0x7F)) * 4);
		}
		s->bits = (set & 2) ? 16 : 8;
		s->rate = u32le(f, h + 0x3C) ? u32le(f, h + 0x3C) : MIDDLE_RATE;
		if (!(set & 1)) {
			continue;
		}
		s->count = u32le(f, h + 0x30);
		s->loop_start = u32le(f, h + 0x34);
		s->loop_end = u32le(f, h + 0x38);
		s->loop = (uint8_t)((set & 0x10) ? ((set & 0x40) ? LOOP_PINGPONG : LOOP_FORWARD) : LOOP_NONE);
		s->sustain_loop = (set & 0x20) != 0;
		s->stereo = (set & 4) != 0;
		s->vibrato_speed = u8(f, h + 0x4C);
		s->vibrato_depth = u8(f, h + 0x4D);
		s->vibrato_sweep = u8(f, h + 0x4E);
		s->vibrato_type = u8(f, h + 0x4F);
		const size_t data = u32le(f, h + 0x48);
		const unsigned width = s->bits / 8;
		const int packed = (set & 8) != 0;
		if (data > f->size || (packed ? s->count > PACKED_POINTS_MAX : s->count > (f->size - data) / width)) {
			f->cut = 1;
			return 1;
		}
		if (points_alloc(s)) {
			return 1;
		}
		if (packed) {
			if (it_unpack(f, data, s, (convert & 4) != 0) != 0) {
				return 1;
			}
		} else {
			for (uint32_t k = 0; k < s->count; k++) {
				const unsigned v = (width == 2) ? u16le(f, data + 2 * (size_t)k) : (unsigned)u8(f, data + k) << 8;
				s->points[k] = (int16_t)(uint16_t)((convert & 1) ? v : v ^ 0x8000);
			}
		}
		loop_check(s);
	}
	for (unsigned p = 0; p < m->patterns; p++) {
		const size_t h = u32le(f, patterns_at + 4 * p);
		const unsigned rows = h ? u16le(f, h + 2) : IT_ROWS_EMPTY;
		uint8_t mask[MODULE_CHANNELS_MAX] = { 0 }, last[MODULE_CHANNELS_MAX][5] = { { 0 } };
		size_t q = h + 8;
		if (rows == 0 || rows > 1024) {
			return fail(f->path, "pattern %u has %u rows", p, rows);
		}
		ModuleCell *cells = pattern_new(&m->pattern[p], rows, MODULE_CHANNELS_MAX);
		if (!cells) {
			return 1;
		}
		for (unsigned row = 0; row < rows && h && !f->cut;) {
			const unsigned what = u8(f, q++);
			if (what == 0) {
				row++;
				continue;
			}
			const unsigned ch = (what - 1) & 63;
			ModuleCell *c = &cells[row * MODULE_CHANNELS_MAX + ch];
			if (what & 0x80) {
				mask[ch] = u8(f, q++);
			}
			// Bits 0 to 3 say what follows, 4 to 7 what is the channel's last again.
			for (unsigned k = 0; k < 4; k++) {
				if (mask[ch] & 1u << k) {
					last[ch][k] = u8(f, q++);
					if (k == 3) {
						last[ch][4] = u8(f, q++);
					}
				}
			}
			const unsigned has = mask[ch] | mask[ch] >> 4;
			if (has & 1) {
				const unsigned n = last[ch][0];
				// 253 is Impulse Tracker's own mark for no note, and any other over the notes fades (measured).
				c->note = (uint8_t)(n < MODULE_NOTES ? n + 1 : (n >= NOTE_CUT ? n : (n == 253 ? NOTE_NONE : NOTE_FADE)));
			}
			if (has & 2) {
				c->instrument = last[ch][1];
			}
			if (has & 4) {
				volume_it(c, last[ch][2]);
			}
			if (has & 8) {
				effect_s3m(c, last[ch][3], last[ch][4], MODULE_IT);
			}
		}
	}
	return 0;
}

int
module_read(const char *path, const uint8_t *buf, size_t size, Module *module)
{
	File f = { path, buf, size, 0 };
	int failed;

	memset(module, 0, sizeof(*module));
	if (size >= 17 && memcmp(buf, "Extended Module: ", 17) == 0) {
		failed = xm_read(&f, module);
	} else if (size >= 4 && memcmp(buf, "IMPM", 4) == 0) {
		failed = it_read(&f, module);
	} else if (size >= S3M_TAG + 4 && memcmp(buf + S3M_TAG, "SCRM", 4) == 0) {
		failed = s3m_read(&f, module);
	} else if (size >= MOD_TAG + 4 && mod_channels(buf + MOD_TAG) != 0) {
		failed = mod_read(&f, module);
	} else {
		failed = fail(path, "not a MOD, XM, S3M or IT");
	}
	if (f.cut) {
		failed = fail(path, "cut short: it says it has more than its %lu bytes", (unsigned long)size);
	}
	if (failed) {
		module_free(module);
	}
	return failed;
}

void
module_free(Module *module)
{
	for (unsigned i = 0; module->pattern && i < module->patterns; i++) {
		free(module->pattern[i].cells);
	}
	for (unsigned i = 0; module->sample && i < module->samples; i++) {
		free(module->sample[i].points);
	}
	free(module->order);
	free(module->pattern);
	free(module->sample);
	free(module->instrument);
	memset(module, 0, sizeof(*module));
}
