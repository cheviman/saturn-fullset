/**
 *    Name:         song.c
 *    Description:  satasset's song format (#107): a .mid and its .sf2, or a tracker's module (#707), into a song image for
 *                  Janus's 68000 sound driver (scsp/song.h), as a C array a program loads with
 *                  scsp_sound_song_load(); song_build.c works the notes out, smf.c and sf2.c read the files;
 *                  module_song.c and module.c do for a module.
 *    Version:      0.5.0
 *    Created:      25-11-2026
 *    Modified:     24-12-2026 (0.5.0: MOD, XM, S3M and IT, #707); 22-12-2026 (0.4.0: --rate, --loss and --silence, #974); 21-12-2026 (0.3.0: --driver is optional, #27); 26-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Usage: satasset song <input.mid> <output.c> <output.h> <symbol> --soundfont <file.sf2> [--driver <driver.bin>]
 *                         [--rate <hz>|auto] [--loss <dB>] [--silence <dB>]
 *           satasset song <input.mod|xm|s3m|it> <output.c> <output.h> <symbol> [--voices <1-32>] [--driver <driver.bin>]
 *                         [--rate <hz>|auto] [--loss <dB>] [--silence <dB>]
 *           Which of the two it is comes from the file itself. --voices is how many slots the game leaves the music: a
 *           module that needs more is refused.
 *           The .mid must have at most SCSP_SONG_TRACKS_MAX tracks; the .sf2's zones a note plays must fit a slot
 *           (65,536 points). The three options are the pcm format's, for the instruments' samples (rate.h, #974):
 *           each at the lowest rate that keeps it, a line for each on stdout, and the notes at the pitch they had.
 *    Exit: 0 written (warnings or not), 1 an input could not be converted, 2 a usage error.
 *
 *    What it reads: the .mid by smf_read, the .sf2 by sf2_read, and the driver's image (its mailbox's driver end
 *    and version). What it writes (<SYMBOL> the symbol uppercased): <SYMBOL>_SIZE, _VOICES, _TRACKS, _LENGTH, and
 *    const uint8_t <symbol>[<SYMBOL>_SIZE], the song image (scsp/song.h) as the SCSP reads it, for the program to
 *    copy into sound RAM. Its helpers (basename, uppercase, the array's lines) repeat satasset.c's, which are
 *    static there; they write the same text.
 *
 *    Written from the SCSP's manual, the SoundFont 2.01 specification and the SMF 1.0 specification; no other
 *    converter's code was read.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>

#include "module.h"
#include "module_song.h"
#include "song.h"
#include "disc.h"
#include "symbol.h"
#include <scsp/song.h>
#include <scsp/sound.h>

// The SCSP's output rate (ST-077-R2 p. 10, p. 73 Figure 4.51).
#define SCSP_RATE 44100
#define VALUES_PER_LINE 16
#define SYMBOL_MAX 256

// The SoundFont 2.01 generator names (section 8.1.2), for the ignored generators' warning.
static const char *const gen_names[SF2_GEN_COUNT] = {
	"startAddrsOffset", "endAddrsOffset", "startloopAddrsOffset", "endloopAddrsOffset",
	"startAddrsCoarseOffset", "modLfoToPitch", "vibLfoToPitch", "modEnvToPitch",
	"initialFilterFc", "initialFilterQ", "modLfoToFilterFc", "modEnvToFilterFc",
	"endAddrsCoarseOffset", "modLfoToVolume", "unused1", "chorusEffectsSend",
	"reverbEffectsSend", "pan", "unused2", "unused3",
	"unused4", "delayModLFO", "freqModLFO", "delayVibLFO",
	"freqVibLFO", "delayModEnv", "attackModEnv", "holdModEnv",
	"decayModEnv", "sustainModEnv", "releaseModEnv", "keynumToModEnvHold",
	"keynumToModEnvDecay", "delayVolEnv", "attackVolEnv", "holdVolEnv",
	"decayVolEnv", "sustainVolEnv", "releaseVolEnv", "keynumToVolEnvHold",
	"keynumToVolEnvDecay", "instrument", "reserved1", "keyRange",
	"velRange", "startloopAddrsCoarseOffset", "keynum", "velocity",
	"initialAttenuation", "reserved2", "endloopAddrsCoarseOffset", "coarseTune",
	"fineTune", "sampleID", "sampleModes", "reserved3",
	"scaleTuning", "exclusiveClass", "overridingRootKey", "unused5",
	"endOper"
};

static void
die_usage(void)
{
	fprintf(stderr, "usage: satasset song <input.mid> <output.c> <output.h> <symbol> --soundfont <file.sf2> "
		"[--driver <driver.bin>] " RATE_USAGE "\n");
	fprintf(stderr, "       satasset song <input.mod|xm|s3m|it> <output.c> <output.h> <symbol> [--voices <1-32>] "
		"[--driver <driver.bin>] " RATE_USAGE "\n");
	exit(2);
}

static void
die_write(const char *path)
{
	fprintf(stderr, "satasset: %s: cannot write\n", path);
	exit(1);
}

static void *
alloc_or_die(size_t count, size_t size)
{
	void *p = calloc(count ? count : 1, size);
	if (!p) {
		fprintf(stderr, "satasset: out of memory\n");
		exit(1);
	}
	return p;
}

static int
fail_input(const char *path, const char *fmt, ...)
{
	va_list ap;
	fprintf(stderr, "satasset: %s: ", path);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fprintf(stderr, "\n");
	return 1;
}

static const char *
basename_of(const char *path)
{
	const char *p = path, *last = path;
	while (*p) {
		if (*p == '/' || *p == '\\') {
			last = p + 1;
		}
		p++;
	}
	return last;
}

static void
to_upper(char *s)
{
	while (*s) {
		if (*s >= 'a' && *s <= 'z') {
			*s = (char)(*s - 'a' + 'A');
		}
		s++;
	}
}

static void
be16(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)(v >> 8);
	p[1] = (uint8_t)(v & 0xFF);
}

static void
be32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)(v & 0xFF);
}

static uint16_t
be16_read(const uint8_t *p)
{
	return (uint16_t)((uint16_t)p[0] << 8 | (uint16_t)p[1]);
}

static uint32_t
be32_read(const uint8_t *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3];
}

// The bytes an event takes, with the WAITs event_put() writes before it when its delta is more than a delta holds
// (scsp/song.h).
static uint64_t
event_bytes(uint32_t delta, uint8_t op)
{
	uint32_t size = SCSP_SONG_EVENT_SIZE;
	if (op == SCSP_SONG_OP_KEY_ON) {
		size = SCSP_SONG_KEY_ON_SIZE;
	} else if (op == SCSP_SONG_OP_PITCH || op == SCSP_SONG_OP_LEVEL) {
		size = SCSP_SONG_CHANGE_SIZE;
	}
	return (uint64_t)(delta > SCSP_SONG_DELTA_MAX ? (delta - 1) / SCSP_SONG_DELTA_MAX : 0) * SCSP_SONG_EVENT_SIZE + size;
}

// Writes an event's delta, with a WAIT before it for each SCSP_SONG_DELTA_MAX it holds past the first, and its op
// word; returns where the event's other words go.
static uint8_t *
event_put(uint8_t *ep, uint32_t delta, uint16_t op_word)
{
	while (delta > SCSP_SONG_DELTA_MAX) {
		be16(ep + SCSP_SONG_E_DELTA, SCSP_SONG_DELTA_MAX);
		be16(ep + SCSP_SONG_E_OP, (uint16_t)(SCSP_SONG_OP_WAIT << SCSP_SONG_OP_SHIFT));
		ep += SCSP_SONG_EVENT_SIZE;
		delta -= SCSP_SONG_DELTA_MAX;
	}
	be16(ep + SCSP_SONG_E_DELTA, (uint16_t)delta);
	be16(ep + SCSP_SONG_E_OP, op_word);
	return ep;
}

int
song_image(const Song *song, const Sf2 *sf2, uint8_t **image, uint32_t *size)
{
	// The layout (scsp/song.h): the header, the zone table, the events, then the points.
	const uint32_t zones_off = SCSP_SONG_HEADER_SIZE;
	const uint64_t events_at = zones_off + (uint64_t)song->zone_count * SCSP_SONG_ZONE_SIZE;
	uint64_t events_size = 0;
	uint32_t prev = 0;
	for (size_t i = 0; i < song->event_count; i++) {
		events_size += event_bytes(song->events[i].time - prev, song->events[i].op);
		prev = song->events[i].time;
	}
	events_size += event_bytes(song->length - prev, SCSP_SONG_OP_END);

	uint32_t *offsets = calloc(song->zone_count ? song->zone_count : 1, sizeof(uint32_t));
	if (!offsets) {
		return 1;
	}
	uint64_t sum = events_at + events_size;
	for (size_t i = 0; i < song->zone_count; i++) {
		const size_t owner = song_points_owner(song, i);
		if (owner == i) {
			offsets[i] = (uint32_t)sum;
			// An 8-bit sample's points may be odd, and what comes after it starts even (scsp/song.h).
			sum += ((uint64_t)song->zones[i].count * song_point_bytes(&song->zones[i]) + 1) & ~(uint64_t)1;
		} else {
			offsets[i] = offsets[owner];
		}
	}
	// The image's offsets and size are longs; the sound RAM ends far below, and what is over it is only warned of.
	if (sum > INT32_MAX) {
		fprintf(stderr, "satasset: the song takes %.0f MB: the sound RAM has %u KB\n", (double)sum / (1024 * 1024),
			(unsigned)(SCSP_SOUND_RAM_SIZE / 1024));
		free(offsets);
		return 1;
	}
	const uint32_t events_off = (uint32_t)events_at, total = (uint32_t)sum;
	uint8_t *img = calloc(total, 1);
	if (!img) {
		free(offsets);
		return 1;
	}

	be16(img + SCSP_SONG_H_MAGIC, SCSP_SONG_MAGIC);
	be16(img + SCSP_SONG_H_FORMAT, SCSP_SONG_FORMAT);
	// A song with no notes still plays (and ends): the driver refuses a song of no voices.
	be16(img + SCSP_SONG_H_VOICES, song->voices ? song->voices : 1);
	be16(img + SCSP_SONG_H_TRACKS, song->tracks);
	be32(img + SCSP_SONG_H_ZONES, zones_off);
	be32(img + SCSP_SONG_H_EVENTS, events_off);
	be32(img + SCSP_SONG_H_SIZE, total);
	be32(img + SCSP_SONG_H_LENGTH, song->once != 0 ? song->once : song->length);

	for (size_t i = 0; i < song->zone_count; i++) {
		const SongZone *z = &song->zones[i];
		uint8_t *zp = img + zones_off + (uint32_t)i * SCSP_SONG_ZONE_SIZE;
		be32(zp + SCSP_SONG_Z_SA, offsets[i] + z->skip * song_point_bytes(z));
		be16(zp + SCSP_SONG_Z_CONTROL, z->control);
		be16(zp + SCSP_SONG_Z_LSA, z->lsa);
		be16(zp + SCSP_SONG_Z_LEA, z->lea);
		be16(zp + SCSP_SONG_Z_EG_ATTACK, z->eg_attack);
		be16(zp + SCSP_SONG_Z_EG_RELEASE, z->eg_release);
	}

	uint8_t *ep = img + events_off;
	prev = 0;
	for (size_t i = 0; i < song->event_count; i++) {
		const SongEvent *e = &song->events[i];
		ep = event_put(ep, e->time - prev, (uint16_t)((e->op << SCSP_SONG_OP_SHIFT)
			| ((e->track & SCSP_SONG_TRACK_MASK) << SCSP_SONG_TRACK_SHIFT) | (e->voice & SCSP_SONG_VOICE_MASK)));
		if (e->op == SCSP_SONG_OP_KEY_ON) {
			be16(ep + SCSP_SONG_E_ZONE, e->zone);
			be16(ep + SCSP_SONG_E_PITCH, e->pitch);
			be16(ep + SCSP_SONG_E_LEVEL, e->level);
			ep += SCSP_SONG_KEY_ON_SIZE;
		} else if (e->op == SCSP_SONG_OP_PITCH || e->op == SCSP_SONG_OP_LEVEL) {
			be16(ep + SCSP_SONG_E_VALUE, e->op == SCSP_SONG_OP_PITCH ? e->pitch : e->level);
			ep += SCSP_SONG_CHANGE_SIZE;
		} else {
			ep += SCSP_SONG_EVENT_SIZE;
		}
		prev = e->time;
	}
	ep = event_put(ep, song->length - prev, (uint16_t)(SCSP_SONG_OP_END << SCSP_SONG_OP_SHIFT));

	// The points, big-endian as the SCSP reads them; a looping zone's last point is its loop start's (ST-077-R2
	// p. 38: the data at LSA and at LEA are the same).
	for (size_t i = 0; i < song->zone_count; i++) {
		const SongZone *z = &song->zones[i];
		if (song_points_owner(song, i) != i) {
			continue;
		}
		uint8_t *pp = img + offsets[i];
		for (uint32_t k = 0; k < z->count; k++) {
			// Lowered points come with the loop's first at the end.
			int16_t v = z->points ? z->points[k] : sf2->data[z->start + k];
			if (!z->points && z->loop_copy != SONG_NO_LOOP_COPY && k == z->count - 1) {
				v = sf2->data[z->loop_copy];
			}
			if (song_point_bytes(z) == 1) {
				// An 8-bit sample's points are whole bytes, or lowered ones rounded to them.
				const int byte = (v + 128) >> 8;
				pp[k] = (uint8_t)(byte > INT8_MAX ? INT8_MAX : byte);
			} else {
				be16(pp + 2 * k, (uint16_t)v);
			}
		}
	}

	*image = img;
	*size = total;
	free(offsets);
	return 0;
}

static FILE *
open_or_die(const char *path)
{
	FILE *f = fopen(path, "wb");
	if (!f) {
		die_write(path);
	}
	return f;
}

static void
close_or_die(FILE *f, const char *path)
{
	if (fclose(f) != 0) {
		die_write(path);
	}
}

// Reads the file whole into a malloc'd buffer. Returns 0, or 1 after printing "satasset: <path>: cannot read".
static int
read_file(const char *path, uint8_t **buf, unsigned long *size)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		return fail_input(path, "cannot read");
	}
	long end = -1;
	if (fseek(f, 0, SEEK_END) == 0) {
		end = ftell(f);
	}
	if (end < 0 || fseek(f, 0, SEEK_SET) != 0) {
		fclose(f);
		return fail_input(path, "cannot read");
	}
	*size = (unsigned long)end;
	*buf = alloc_or_die(*size ? *size : 1, 1);
	if (*size > 0 && fread(*buf, 1, *size, f) != *size) {
		free(*buf);
		fclose(f);
		return fail_input(path, "cannot read");
	}
	fclose(f);
	return 0;
}

int
song_main(int argc, char **argv)
{
	if (argc < 6) {
		die_usage();
	}
	const char *mid_path = argv[2], *out_c = argv[3], *out_h = argv[4], *symbol = argv[5];
	const char *sf2_path = NULL, *driver_path = NULL;
	unsigned voices_max = 0;	// 0: not given
	RateOptions options;

	rate_options_init(&options);
	for (int i = 6; i < argc; i++) {
		const int taken = rate_option_take(argc, argv, &i, &options);
		if (taken < 0) {
			die_usage();
		}
		if (taken) {
			continue;
		}
		if (strcmp(argv[i], "--soundfont") == 0) {
			if (i + 1 >= argc) {
				die_usage();
			}
			sf2_path = argv[++i];
		} else if (strcmp(argv[i], "--driver") == 0) {
			if (i + 1 >= argc) {
				die_usage();
			}
			driver_path = argv[++i];
		} else if (strcmp(argv[i], "--voices") == 0) {
			char *end = NULL;
			const long n = i + 1 < argc ? strtol(argv[i + 1], &end, 10) : 0;
			if (n < 1 || n > SCSP_SONG_VOICES_MAX || *end != 0) {
				fprintf(stderr, "satasset: --voices takes 1 to %d\n", SCSP_SONG_VOICES_MAX);
				die_usage();
			}
			voices_max = (unsigned)n;
			i++;
		} else {
			fprintf(stderr, "satasset: '%s' is not an option of song\n", argv[i]);
			die_usage();
		}
	}
	if (rate_options_check(&options) != 0) {
		die_usage();
	}
	if (symbol_refused(symbol)) {
		exit(2);
	}
	if (strlen(symbol) >= SYMBOL_MAX) {
		fprintf(stderr, "satasset: '%s': symbol too long\n", symbol);
		return 1;
	}

	// The files, the .mid or the module first: which of the two it is says what else it takes.
	uint8_t *mid_buf, *sf2_buf = NULL, *drv_buf = NULL;
	unsigned long mid_size, sf2_size = 0, drv_size = 0;
	if (read_file(mid_path, &mid_buf, &mid_size) != 0) {
		return 1;
	}
	const int tracker = module_is(mid_buf, mid_size);
	if (tracker ? sf2_path != NULL : (!sf2_path || voices_max != 0)) {
		free(mid_buf);
		if (tracker) {
			fprintf(stderr, "satasset: %s: a module has its own samples: --soundfont is for a .mid\n", mid_path);
		} else if (sf2_path) {
			fprintf(stderr, "satasset: %s: --voices is for a module\n", mid_path);
		} else {
			fprintf(stderr, "satasset: %s: a .mid needs --soundfont, and this is no MOD, XM, S3M or IT\n", mid_path);
		}
		die_usage();
	}
	if (sf2_path && read_file(sf2_path, &sf2_buf, &sf2_size) != 0) {
		free(mid_buf);
		return 1;
	}
	if (driver_path && read_file(driver_path, &drv_buf, &drv_size) != 0) {
		free(mid_buf);
		free(sf2_buf);
		return 1;
	}

	Smf smf;
	Sf2 sf2;		// a module's: its samples' points alone (module_song.h)
	Module module;
	Song song;
	memset(&smf, 0, sizeof(smf));
	memset(&sf2, 0, sizeof(sf2));
	memset(&module, 0, sizeof(module));
	memset(&song, 0, sizeof(song));
	// sf2_read keeps pointers into sf2_buf's tables, so it lives until sf2 is freed.
	int failed;
	if (tracker) {
		failed = module_read(mid_path, mid_buf, mid_size, &module) != 0
			|| module_song_build(mid_path, &module, voices_max ? voices_max : SCSP_SONG_VOICES_MAX, &sf2, &song) != 0;
		module_free(&module);
	} else {
		failed = smf_read(mid_path, mid_buf, mid_size, &smf) != 0 || sf2_read(sf2_path, sf2_buf, sf2_size, &sf2) != 0
			|| song_build(mid_path, &smf, &sf2, &song) != 0;
	}
	free(mid_buf);
	const int lowering = options.lowers || options.cuts;
	const uint32_t points_before = failed ? 0 : song_points_bytes(&song);
	if (!failed && lowering) {
		failed = song_lower(mid_path, &options, &sf2, &song);
	}
	if (!failed && driver_path && drv_size < SCSP_SOUND_MAILBOX + SCSP_SOUND_MAILBOX_SIZE) {
		fail_input(driver_path, "not a sound driver image (shorter than its mailbox)");
		failed = 1;
	}
	if (failed) {
		free(drv_buf);
		song_free(&song);
		sf2_free(&sf2);
		free(sf2_buf);
		smf_free(&smf);
		return 1;
	}

	// Without a driver (a build for the PC, #27) nothing says how much sound RAM is left, so the size isn't checked.
	uint32_t free_ram = SCSP_SOUND_RAM_SIZE;
	if (driver_path) {
		uint32_t drv_end = be32_read(drv_buf + SCSP_SOUND_MAILBOX + SCSP_SOUND_MB_DRIVER_END);
		uint16_t drv_ver = be16_read(drv_buf + SCSP_SOUND_MAILBOX + SCSP_SOUND_MB_VERSION);

		free(drv_buf);
		if (drv_ver != SCSP_SOUND_VERSION) {
			fprintf(stderr, "satasset: %s: a driver of mailbox version %u; this satasset writes songs for "
				"version %u\n", driver_path, (unsigned)drv_ver, (unsigned)SCSP_SOUND_VERSION);
			song_free(&song);
			sf2_free(&sf2);
			free(sf2_buf);
			smf_free(&smf);
			return 1;
		}
		free_ram = SCSP_SOUND_RAM_SIZE - ((drv_end + 3) & ~3u);
	}

	// The song image.
	uint8_t *image = NULL;
	uint32_t size = 0;
	if (song_image(&song, &sf2, &image, &size) != 0) {
		song_free(&song);
		sf2_free(&sf2);
		free(sf2_buf);
		smf_free(&smf);
		return 1;
	}

	// The warnings, on stderr; the process still exits 0.
	if (song.voices_needed > SCSP_SONG_VOICES_MAX) {
		fprintf(stderr, "satasset: %s: warning: %u voices at once at %.3f s; the SCSP has 32 slots: "
			"%u notes took the voice of an older one\n", mid_path, (unsigned)song.voices_needed,
			(double)song.voices_needed_at / (double)SCSP_RATE, (unsigned)song.stolen);
	}
	if (tracker && song.stolen != 0) {
		fprintf(stderr, "satasset: %s: warning: %u notes left behind by a new one (their instruments' new note action) "
			"were cut for its slot: the music has %u\n", mid_path, (unsigned)song.stolen,
			voices_max ? voices_max : (unsigned)SCSP_SONG_VOICES_MAX);
	}
	if (driver_path && size > free_ram) {
		fprintf(stderr, "satasset: %s: warning: the song takes %u bytes of sound RAM; %u are free after "
			"the driver (%s): %u bytes over\n", mid_path, (unsigned)size, (unsigned)free_ram,
			driver_path, (unsigned)(size - free_ram));
	}
	if (song.unplayed) {
		fprintf(stderr, "satasset: %s: warning: %u notes play no sample (%u of them with no preset for "
			"their bank and program)\n", mid_path, (unsigned)song.unplayed, (unsigned)song.no_preset);
	}
	if (song.pitch_clamped) {
		fprintf(stderr, "satasset: %s: warning: %u notes are past OCT's range (ST-077-R2 p. 73) and play "
			"at its end\n", mid_path, (unsigned)song.pitch_clamped);
	}
	if (song.ignored_generators) {
		fprintf(stderr, "satasset: %s: warning: the .sf2's zones the notes play set generators the song "
			"format doesn't carry: ", mid_path);
		int first = 1;
		for (int n = 0; n < SF2_GEN_COUNT; n++) {
			if (song.ignored_generators & (1ULL << n)) {
				if (!first) {
					fprintf(stderr, ", ");
				}
				fprintf(stderr, "%s (%d)", gen_names[n], n);
				first = 0;
			}
		}
		fprintf(stderr, "\n");
	}
	if (song.controllers + song.pressures > 0) {
		fprintf(stderr, "satasset: %s: warning: the .mid's %u controller changes (other than 0, 6, 7, 10, 11, 38, "
			"64, 100 and 101) and %u pressure events are not carried\n", mid_path, (unsigned)song.controllers,
			(unsigned)song.pressures);
	}

	// The generated files.
	char upper[SYMBOL_MAX + 16];
	snprintf(upper, sizeof(upper), "%s", symbol);
	to_upper(upper);

	const char *mid_base = basename_of(mid_path);
	// What the files are made from, for their first line.
	char from[2 * SYMBOL_MAX];
	if (sf2_path) {
		snprintf(from, sizeof(from), "%s and %s", mid_base, basename_of(sf2_path));
	} else {
		snprintf(from, sizeof(from), "%s", mid_base);
	}
	const char *h_base = basename_of(out_h);

	FILE *fh = open_or_die(out_h);
	fprintf(fh, "/* Generated by satasset from %s (song): the build writes it again, do not edit. */\n", from);
	fprintf(fh, "#ifndef SATASSET_%s_H\n", upper);
	fprintf(fh, "#define SATASSET_%s_H\n", upper);
	fprintf(fh, "\n");
	fprintf(fh, "#include <stdint.h>\n");
	fprintf(fh, "\n");
	fprintf(fh, "#define %s_SIZE %u\n", upper, (unsigned)size);
	fprintf(fh, "#define %s_VOICES %u\n", upper, (unsigned)(song.voices ? song.voices : 1));
	fprintf(fh, "#define %s_TRACKS %u\n", upper, (unsigned)song.tracks);
	fprintf(fh, "#define %s_LENGTH %u\n", upper, (unsigned)(song.once != 0 ? song.once : song.length));
	fprintf(fh, "\n");
	if (disc_asked) {
		disc_array(NULL, "uint8_t", 0);
		for (uint32_t i = 0; i < size; i++) {
			disc_value(image[i], 1);
		}
		disc_declare(fh, symbol, upper);
	} else {
		fprintf(fh, "extern const uint8_t %s[%s_SIZE];\n", symbol, upper);
	}
	fprintf(fh, "\n");
	fprintf(fh, "#endif\n");
	close_or_die(fh, out_h);

	if (disc_asked) {
		if (disc_write(out_c)) {
			return 1;
		}
	} else {
		FILE *fc = open_or_die(out_c);
		fprintf(fc, "/* Generated by satasset from %s (song): the build writes it again, do not edit. */\n", from);
		fprintf(fc, "#include \"%s\"\n", h_base);
		fprintf(fc, "\n");
		fprintf(fc, "const uint8_t %s[%s_SIZE] __attribute__((aligned(4))) = {\n", symbol, upper);
		for (uint32_t i = 0; i < size; i++) {
			if (i % VALUES_PER_LINE == 0) {
				if (i > 0) {
					fprintf(fc, ",\n");
				}
				fprintf(fc, "\t");
			} else {
				fprintf(fc, ", ");
			}
			fprintf(fc, "0x%02X", (unsigned)image[i]);
		}
		fprintf(fc, ",\n");
		fprintf(fc, "};\n");
		close_or_die(fc, out_c);
	}

	if (lowering) {
		printf("satasset: %s: song, its samples %lu bytes (from %lu), %lu in all\n", mid_path,
			(unsigned long)song_points_bytes(&song), (unsigned long)points_before, (unsigned long)size);
	}
	free(image);
	song_free(&song);
	sf2_free(&sf2);
	free(sf2_buf);
	smf_free(&smf);
	return 0;
}
