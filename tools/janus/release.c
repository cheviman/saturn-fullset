/**
 *    Name:         release.c
 *    Description:  janus release (#440): one command from a project to its release disc. It builds the project, checks
 *                  the disc against what a Saturn asks of one, runs it in the emulator to the project's own check, and
 *                  writes the disc's image and the folder a SAROO reads.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The requirements are the table below, one entry each, and nothing else decides whether a disc passes. Each has a
 *    source: a hardware manual's page, or a measurement in docs/decisions.md. Something the build does that nobody has
 *    measured nor any manual we use says (the maker's name, the version's form, the date's) is not a requirement, and
 *    isn't in it. sdk/docs/guides/release.md has the same table, compared with --list by tools/tests/release_test.py,
 *    which also has a disc that breaks each one alone.
 */

#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "project.h"
#include "release.h"
#include "sha256.h"

#define SECTOR 2048
/* A MODE1/2352 sector's 2048 bytes come after its sync and its header. */
#define RAW_SECTOR 2352
#define RAW_DATA 16
#define TRACKS_MAX 99

/* The IP.BIN's fields, as libjanus's ip.sx lays them out. */
#define IP_HARDWARE_ID "SEGA SEGASATURN "
#define IP_AREAS 0x40
#define IP_AREAS_SIZE 10
#define IP_SIZE 0xE0
#define IP_LOAD_ADDRESS 0xF0
#define IP_SECURITY 0x100
#define IP_SECURITY_SIZE 0xD00
#define IP_AREA_CODES 0xE00
#define IP_AREA_CODE_SIZE 32
#define SYSTEM_AREA_SECTORS 16

/* SCU User's Manual, figure 1.3 (p. 4): 1 MB. */
#define HWRAM_END 0x06100000u
/* The first address past the IP.BIN's own place (#194). */
#define PROGRAM_FROM 0x06004000u

/* ISO 9660: the primary volume's sector, and its fields (ECMA-119 8.4 and 9.1). */
#define VOLUME_SECTOR 16
#define VOLUME_SECTORS_AT 84	/* big-endian half of 8.4.8 */
#define VOLUME_ROOT 156
#define RECORD_EXTENT 6		/* big-endian half */
#define RECORD_BYTES 14		/* big-endian half */
#define RECORD_FLAGS 25
#define RECORD_NAME_SIZE 32
#define RECORD_NAME 33
#define FLAG_FOLDER 2
#define FOLDERS_DEEP 8		/* 6.8.2.1 */
/* The longest name seen to boot on the console, and what cdfs_filelist holds (#248). */
#define NAME_MAX_CHARS 31

#define RELEASE_DIR "release"
#define RELEASE_NOTE "janus-release.txt"
#define RELEASE_PRESET_DIR "build/saturn"

typedef struct {
	char *path;		/* the file, as this machine opens it */
	char *name;		/* as the cue names it */
	int audio;
	int raw;		/* MODE1/2352 */
	int bytes_known;
	unsigned long long bytes;
} track;

typedef struct {
	const char *root;	/* the installed Janus */
	const char *cue;
	char *folder;		/* the cue's */
	track tracks[TRACKS_MAX];
	int track_count;
	char cue_error[512];
	unsigned char *data;	/* track 1, whole */
	size_t size;
	uint32_t sectors;
	unsigned char *ip;	/* the system area, SYSTEM_AREA_SECTORS */
	int volume_ok;
	const unsigned char *root_record;
	unsigned char *program;	/* the build's binary, NULL when there is none beside the cue */
	size_t program_size;
	/* The root's first file, once volume and first-file passed. */
	uint32_t file_sector, file_bytes;
	int file_ok;
} disc;

static uint32_t be32(const unsigned char *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* A sector of track 1, or NULL past its end. */
static const unsigned char *sector_of(const disc *d, uint32_t n)
{
	if (n >= d->sectors) return NULL;
	return d->tracks[0].raw ? d->data + (size_t)n * RAW_SECTOR + RAW_DATA : d->data + (size_t)n * SECTOR;
}

/* What a check returns: the disc keeps it, breaks it, or can't be asked because one it needs is broken. */
typedef enum { KEEPS, BREAKS, NOT_ASKED } verdict;

typedef struct {
	char text[768];
} reason;

static verdict breaks(reason *r, const char *format, ...)
{
	va_list args;
	va_start(args, format);
	vsnprintf(r->text, sizeof r->text, format, args);
	va_end(args);
	return BREAKS;
}

/* ---- the cue ---- */

static verdict check_cue(disc *d, reason *r)
{
	return d->cue_error[0] ? breaks(r, "%s", d->cue_error) : KEEPS;
}

static int cue_fail(disc *d, const char *format, ...)
{
	va_list args;
	va_start(args, format);
	vsnprintf(d->cue_error, sizeof d->cue_error, format, args);
	va_end(args);
	return -1;
}

static char *word_after(char *line, const char *word)
{
	while (*line == ' ' || *line == '\t') line++;
	size_t n = strlen(word);
	return strncmp(line, word, n) == 0 && (line[n] == ' ' || line[n] == '\t') ? line + n + 1 : NULL;
}

/* A path a cue may name on a SAROO's SD card: from the cue's folder down, with '/'. */
static const char *outside_the_folder(const char *name)
{
	if (is_absolute(name) || name[0] == '/' || strchr(name, ':')) return "is not relative to the cue";
	if (strchr(name, '\\')) return "has a '\\', which only Windows takes";
	for (const char *p = name; p; p = strchr(p, '/') ? strchr(p, '/') + 1 : NULL)
		if (strncmp(p, "..", 2) == 0 && (p[2] == '/' || p[2] == '\0')) return "leaves the cue's folder";
	return NULL;
}

static int read_cue(disc *d)
{
	size_t size;
	char *text = read_text(d->cue, 1 << 16, &size);
	if (!text) return cue_fail(d, "%s can't be read", d->cue);
	char *file = NULL;
	int rc = 0;
	for (char *line = text, *next; line && rc == 0; line = next) {
		next = strchr(line, '\n');
		if (next) *next++ = '\0';
		line[strcspn(line, "\r")] = '\0';
		char *rest;
		if ((rest = word_after(line, "FILE")) != NULL) {
			char *open = strchr(rest, '"'), *close = open ? strchr(open + 1, '"') : NULL;
			if (!close) {
				rc = cue_fail(d, "a FILE with no name between quotes");
				break;
			}
			*close = '\0';
			file = open + 1;
			const char *why = outside_the_folder(file);
			if (why) rc = cue_fail(d, "its file \"%s\" %s", file, why);
		} else if ((rest = word_after(line, "TRACK")) != NULL) {
			if (!file) rc = cue_fail(d, "a TRACK before any FILE");
			else if (d->track_count >= TRACKS_MAX) rc = cue_fail(d, "more than %d tracks", TRACKS_MAX);
			else {
				track *t = &d->tracks[d->track_count];
				t->audio = strstr(rest, "AUDIO") != NULL;
				t->raw = strstr(rest, "MODE1/2352") != NULL;
				if (!t->audio && !t->raw && !strstr(rest, "MODE1/2048"))
					rc = cue_fail(d, "track %d is %s: a data track is MODE1/2048 or MODE1/2352", d->track_count + 1, rest);
				else if ((d->track_count == 0) == t->audio)
					rc = cue_fail(d, t->audio ? "track 1 is audio: the disc's data goes in track 1"
						: "track %d is data: the disc's data goes in track 1", d->track_count + 1);
				else if (d->track_count > 0 && strcmp(file, d->tracks[d->track_count - 1].name) == 0)
					rc = cue_fail(d, "two tracks in \"%s\": the build writes a file a track", file);
				else {
					t->name = str_dup(file);
					t->path = str_join(d->folder, file);
					FILE *f = t->path ? open_rb(t->path) : NULL;
					if (!f || !t->name) rc = cue_fail(d, "its file \"%s\" isn't there", file);
					else if (fseek(f, 0, SEEK_END) == 0) {
						long at = ftell(f);
						t->bytes_known = at >= 0;
						t->bytes = at >= 0 ? (unsigned long long)at : 0;
					}
					if (f) fclose(f);
					d->track_count++;
				}
			}
		}
	}
	if (rc == 0 && d->track_count == 0) rc = cue_fail(d, "%s names no track", d->cue);
	free(text);
	return rc;
}

/* ---- the IP.BIN ---- */

static verdict check_hardware_id(disc *d, reason *r)
{
	if (!d->ip) return NOT_ASKED;
	if (memcmp(d->ip, IP_HARDWARE_ID, sizeof IP_HARDWARE_ID - 1) == 0) return KEEPS;
	return breaks(r, "the disc's first 16 bytes aren't \"%s\"", IP_HARDWARE_ID);
}

/* A file of libyaul's that the BIOS compares byte for byte, from the install. Only compared, never shown: the clean
   room's rule (docs/cleanroom.md). */
static unsigned char *ip_blob(const disc *d, const char *name, size_t size)
{
	char *folder = str_join(d->root, "share/janus/ip/blobs"), *path = folder ? str_join(folder, name) : NULL;
	size_t got = 0;
	unsigned char *data = path ? read_file(path, &got) : NULL;
	if (data && got != size) {
		free(data);
		data = NULL;
	}
	free(folder);
	free(path);
	return data;
}

static verdict check_security(disc *d, reason *r)
{
	if (!d->ip) return NOT_ASKED;
	unsigned char *code = ip_blob(d, "sys_sec.bin", IP_SECURITY_SIZE);
	if (!code) return breaks(r, "%s/share/janus/ip/blobs/sys_sec.bin isn't there to compare with: is this an installed "
		"Janus?", d->root);
	int same = memcmp(d->ip + IP_SECURITY, code, IP_SECURITY_SIZE) == 0;
	free(code);
	return same ? KEEPS : breaks(r, "the IP.BIN's bytes %XH to %XH aren't the security code the console's ROM compares",
		IP_SECURITY, IP_SECURITY + IP_SECURITY_SIZE - 1);
}

static const struct { char symbol; const char *code, *where; } areas[] = {
	{ 'J', "sys_arej.bin", "Japan" }, { 'T', "sys_aret.bin", "Asia with NTSC" },
	{ 'U', "sys_areu.bin", "North America" }, { 'E', "sys_aree.bin", "Europe" },
};
#define AREA_SYMBOLS "JTUBKAEL"

static verdict check_area(disc *d, reason *r)
{
	if (!d->ip) return NOT_ASKED;
	char field[IP_AREAS_SIZE + 1];
	memcpy(field, d->ip + IP_AREAS, IP_AREAS_SIZE);
	field[IP_AREAS_SIZE] = '\0';
	size_t n = strcspn(field, " ");
	for (size_t i = 0; i < IP_AREAS_SIZE; i++)
		if (i < n ? !strchr(AREA_SYMBOLS, field[i]) : field[i] != ' ')
			return breaks(r, "the areas field is \"%s\": it takes the symbols " AREA_SYMBOLS " and then spaces", field);
	int coded = 0;
	for (size_t a = 0; a < sizeof areas / sizeof areas[0]; a++) {
		if (!memchr(field, areas[a].symbol, n)) continue;
		coded++;
		unsigned char *code = ip_blob(d, areas[a].code, IP_AREA_CODE_SIZE);
		if (!code) return breaks(r, "%s/share/janus/ip/blobs/%s isn't there to compare with: is this an installed Janus?",
			d->root, areas[a].code);
		int found = 0;
		for (size_t i = 0; i < n && !found; i++)
			found = memcmp(d->ip + IP_AREA_CODES + i * IP_AREA_CODE_SIZE, code, IP_AREA_CODE_SIZE) == 0;
		free(code);
		if (!found) return breaks(r, "the areas field is \"%.*s\", and the code of %c (%s) isn't among the IP.BIN's first "
			"%zu: a console of that area refuses the disc", (int)n, field, areas[a].symbol, areas[a].where, n);
	}
	return coded ? KEEPS : breaks(r, "the areas field is \"%.*s\", with none of J, T, U and E: no console starts the disc",
		(int)n, field);
}

static verdict check_ip_size(disc *d, reason *r)
{
	if (!d->ip) return NOT_ASKED;
	uint32_t size = be32(d->ip + IP_SIZE);
	/* No least: the ROM starts a disc that says 0 (#440). */
	if (size <= SYSTEM_AREA_SECTORS * SECTOR) return KEEPS;
	return breaks(r, "the IP.BIN says it is %XH bytes, and the most is %XH, the disc's %d first sectors: the console refuses "
		"the disc", (unsigned)size, SYSTEM_AREA_SECTORS * SECTOR, SYSTEM_AREA_SECTORS);
}

/* ---- the volume and the program ---- */

/* Every file and folder under a folder's record: what is wrong with one, by cb. depth: the root's is 1. */
typedef int (*record_cb)(const disc *d, const unsigned char *record, const char *path, reason *r);

static int walk(const disc *d, const unsigned char *folder, const char *path, int depth, record_cb cb, reason *r)
{
	uint32_t at = be32(folder + RECORD_EXTENT), bytes = be32(folder + RECORD_BYTES);
	if (depth > FOLDERS_DEEP) {
		breaks(r, "%s is past ISO 9660's %d levels of folders", path, FOLDERS_DEEP);
		return -1;
	}
	if (bytes == 0) {
		breaks(r, "the folder %s is 0 bytes: not even its own record is in it", *path ? path : "/");
		return -1;
	}
	for (uint32_t s = 0; s < bytes / SECTOR + (bytes % SECTOR != 0); s++) {
		const unsigned char *sector = sector_of(d, at + s);
		if (!sector) {
			breaks(r, "the folder %s is in sector %u, and the image has %u", *path ? path : "/", (unsigned)(at + s),
				(unsigned)d->sectors);
			return -1;
		}
		/* "." and "..", the folder's first two records, are folders that name themselves with one byte. */
		for (size_t o = 0; o < SECTOR && sector[o] != 0; o += sector[o]) {
			const unsigned char *record = sector + o;
			size_t n = record[0] > RECORD_NAME ? record[RECORD_NAME_SIZE] : 0;
			if (n == 0 || o + record[0] > SECTOR || RECORD_NAME + n > record[0]) {
				breaks(r, "the folder %s has a broken record", *path ? path : "/");
				return -1;
			}
			if (n == 1 && record[RECORD_NAME] <= 1) continue;
			char name[1024];
			snprintf(name, sizeof name, "%s/%.*s", path, (int)n, (const char *)record + RECORD_NAME);
			if (cb(d, record, name, r) != 0) return -1;
			if ((record[RECORD_FLAGS] & FLAG_FOLDER) && walk(d, record, name, depth + 1, cb, r) != 0) return -1;
		}
	}
	return 0;
}

static int record_inside(const disc *d, const unsigned char *record, const char *path, reason *r)
{
	uint64_t first = be32(record + RECORD_EXTENT), bytes = be32(record + RECORD_BYTES);
	uint64_t end = first + (bytes + SECTOR - 1) / SECTOR;
	if (bytes == 0 || end <= d->sectors) return 0;
	breaks(r, "%s ends in sector %llu, and the image has %u: it was cut", path, (unsigned long long)end - 1,
		(unsigned)d->sectors);
	return -1;
}

static verdict check_volume(disc *d, reason *r)
{
	if (!d->data) return NOT_ASKED;
	const unsigned char *v = sector_of(d, VOLUME_SECTOR);
	if (!v || v[0] != 1 || memcmp(v + 1, "CD001", 5) != 0)
		return breaks(r, "sector %d isn't an ISO 9660 primary volume, where the console's ROM looks for the program",
			VOLUME_SECTOR);
	if (be32(v + VOLUME_SECTORS_AT) > d->sectors)
		return breaks(r, "the volume says %u sectors, and the image has %u: it was cut",
			(unsigned)be32(v + VOLUME_SECTORS_AT), (unsigned)d->sectors);
	if (walk(d, v + VOLUME_ROOT, "", 1, record_inside, r) != 0) return BREAKS;
	d->root_record = v + VOLUME_ROOT;
	d->volume_ok = 1;
	return KEEPS;
}

static verdict check_first_file(disc *d, reason *r)
{
	if (!d->volume_ok) return NOT_ASKED;
	const unsigned char *sector = sector_of(d, be32(d->root_record + RECORD_EXTENT));
	size_t o = sector[0];
	if (o + sector[o] < SECTOR) o += sector[o];
	const unsigned char *record = sector + o;
	if (record[0] == 0) return breaks(r, "the disc's root has no file: the console starts its first one");
	char name[256];
	snprintf(name, sizeof name, "%.*s", record[RECORD_NAME_SIZE], (const char *)record + RECORD_NAME);
	if (record[RECORD_FLAGS] & FLAG_FOLDER)
		return breaks(r, "the root's first entry is the folder %s: the console starts the first one as the program", name);
	d->file_sector = be32(record + RECORD_EXTENT);
	d->file_bytes = be32(record + RECORD_BYTES);
	if (d->file_bytes == 0) return breaks(r, "the root's first file, %s, is empty: the console starts it as the program", name);
	/* What the build linked is known when this is a project's disc: the file has to be it. */
	if (d->program) {
		int same = d->program_size == d->file_bytes;
		for (uint32_t at = 0; same && at < d->file_bytes; at += SECTOR) {
			uint32_t n = d->file_bytes - at < SECTOR ? d->file_bytes - at : SECTOR;
			same = memcmp(sector_of(d, d->file_sector + at / SECTOR), d->program + at, n) == 0;
		}
		if (!same) return breaks(r, "the root's first file, %s, isn't the program the build linked: the console starts the "
			"first one, whatever its name", name);
	}
	d->file_ok = 1;
	return KEEPS;
}

static verdict check_load_address(disc *d, reason *r)
{
	if (!d->ip || !d->file_ok) return NOT_ASKED;
	uint32_t at = be32(d->ip + IP_LOAD_ADDRESS);
	if (at < PROGRAM_FROM || at >= HWRAM_END)
		return breaks(r, "the program is read to %08XH: it goes in high work RAM from %08XH, past the system's place and the "
			"IP.BIN's own, which is running while it is read", (unsigned)at, PROGRAM_FROM);
	if (d->file_bytes > HWRAM_END - at)
		return breaks(r, "the program is %u bytes from %08XH, %u more than high work RAM holds: put part of it in low work RAM "
			"(LOW_WORK_RAM) or in overlays", (unsigned)d->file_bytes, (unsigned)at,
			(unsigned)(d->file_bytes - (HWRAM_END - at)));
	return KEEPS;
}

static int name_allowed(const disc *d, const unsigned char *record, const char *path, reason *r)
{
	(void)d;
	const char *name = strrchr(path, '/') + 1;
	size_t n = strcspn(name, ";");
	int dots = 0;
	for (size_t i = 0; i < n; i++) {
		char c = name[i];
		dots += c == '.';
		if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || (c == '.' && !(record[RECORD_FLAGS] & FLAG_FOLDER)))
			continue;
		breaks(r, "%s has a character that isn't A-Z, 0-9 or _", path);
		return -1;
	}
	if (dots > 1 || n > NAME_MAX_CHARS) {
		breaks(r, dots > 1 ? "%s has more than one '.'" : "%s is longer than %d characters", path, NAME_MAX_CHARS);
		return -1;
	}
	return 0;
}

static verdict check_names(disc *d, reason *r)
{
	if (!d->volume_ok) return NOT_ASKED;
	return walk(d, d->root_record, "", 1, name_allowed, r) == 0 ? KEEPS : BREAKS;
}

static verdict check_audio(disc *d, reason *r)
{
	if (!d->data) return NOT_ASKED;
	for (int i = 1; i < d->track_count; i++) {
		const track *t = &d->tracks[i];
		if (t->bytes_known && t->bytes > 0 && t->bytes % RAW_SECTOR == 0) continue;
		return breaks(r, "track %d, %s, is %llu bytes, not whole audio sectors of %d", i + 1, t->name, t->bytes, RAW_SECTOR);
	}
	return KEEPS;
}

/* ---- the requirements ---- */

static const struct requirement {
	const char *name;
	const char *asks;
	const char *source;
	verdict (*check)(disc *d, reason *r);
} requirements[] = {
	{ "cue", "the cue's data is track 1, and it names files that are there, by paths relative to it",
		"docs/decisions.md, #178 and #177; a SAROO read such a cue, sdk/README.md, \"The sound on a console\"", check_cue },
	{ "volume", "sector 16 is an ISO 9660 primary volume and every file it names is whole in the image",
		"docs/decisions.md, #440 and #248", check_volume },
	{ "hardware-id", "the IP.BIN starts with \"SEGA SEGASATURN \"", "docs/decisions.md, #440", check_hardware_id },
	{ "security", "the IP.BIN holds the security code", "docs/decisions.md, 17-11-2026 and #440", check_security },
	{ "area", "the areas field names a console, and each one's code is among the first codes, as many as symbols",
		"docs/decisions.md, #39", check_area },
	{ "ip-size", "the IP.BIN's size is at most 8000H, the disc's 16 first sectors",
		"docs/decisions.md, #440", check_ip_size },
	{ "first-file", "the root's first entry is the program", "docs/decisions.md, #440 and #195", check_first_file },
	{ "load-address", "the program fits in high work RAM from 06004000H",
		"docs/decisions.md, #194 and #502; SCU User's Manual, figure 1.3, p. 4", check_load_address },
	{ "file-names", "names are A-Z, 0-9 and _, with one '.', up to 31 characters",
		"docs/decisions.md, #248", check_names },
	{ "audio-tracks", "an audio track is whole sectors of 2352 bytes", "docs/decisions.md, #177", check_audio },
};
#define REQUIREMENTS (sizeof requirements / sizeof requirements[0])

static void close_disc(disc *d)
{
	for (int i = 0; i < d->track_count; i++) {
		free(d->tracks[i].path);
		free(d->tracks[i].name);
	}
	free(d->folder);
	free(d->data);
	free(d->ip);
	free(d->program);
	memset(d, 0, sizeof *d);
}

/* Reads the disc a cue names. What it can't read is left out, and the requirement that asks for it says so. 0, or -1
   with no memory. */
static int open_disc(const char *root, const char *cue, disc *d)
{
	memset(d, 0, sizeof *d);
	d->root = root;
	d->cue = cue;
	char *name = last_component(cue);
	d->folder = str_dup(cue);
	if (!name || !d->folder) {
		free(name);
		return -1;
	}
	size_t folder = strlen(cue) - strlen(name);
	d->folder[folder] = '\0';
	strip_trailing_sep(d->folder);
	if (folder == 0) {
		free(d->folder);
		d->folder = str_dup(".");
	}
	free(name);
	if (!d->folder) return -1;
	if (read_cue(d) != 0) return 0;

	d->data = read_file(d->tracks[0].path, &d->size);
	if (!d->data) {
		cue_fail(d, "its file \"%s\" can't be read", d->tracks[0].name);
		return 0;
	}
	d->sectors = (uint32_t)(d->size / (d->tracks[0].raw ? RAW_SECTOR : SECTOR));
	if (d->sectors >= SYSTEM_AREA_SECTORS) {
		d->ip = (unsigned char *)malloc(SYSTEM_AREA_SECTORS * SECTOR);
		if (!d->ip) return -1;
		for (uint32_t i = 0; i < SYSTEM_AREA_SECTORS; i++) memcpy(d->ip + i * SECTOR, sector_of(d, i), SECTOR);
	}

	/* <name>.bin beside <name>.cue: what the build linked. */
	size_t n = strlen(cue);
	char *bin = str_dup(cue);
	if (bin && n > 4 && strcmp(cue + n - 4, ".cue") == 0) {
		memcpy(bin + n - 4, ".bin", 4);
		if (path_exists(bin) && strcmp(bin, d->tracks[0].path) != 0) d->program = read_file(bin, &d->program_size);
	}
	free(bin);
	return 0;
}

/* Every requirement, a line each. How many the disc doesn't keep. */
static int check_disc(disc *d)
{
	int broken = 0;
	for (size_t i = 0; i < REQUIREMENTS; i++) {
		reason r = { "" };
		switch (requirements[i].check(d, &r)) {
		case KEEPS:
			printf("ok    %s: %s\n", requirements[i].name, requirements[i].asks);
			break;
		case BREAKS:
			printf("FAIL  %s: %s\n      (%s)\n", requirements[i].name, r.text, requirements[i].source);
			broken++;
			break;
		case NOT_ASKED:
			printf("-     %s: not asked, it needs one that failed\n", requirements[i].name);
			break;
		}
	}
	return broken;
}

/* ---- the build ---- */

/* The cmake that configured the project's build, the package's beside janus, or the one on PATH. */
static char *find_cmake(const char *root, const char *build)
{
	char *cache = str_join(build, "CMakeCache.txt"), *found = NULL;
	size_t size;
	char *text = cache ? read_text(cache, 1 << 22, &size) : NULL;
	free(cache);
	const char *key = "\nCMAKE_COMMAND:INTERNAL=";
	char *at = text ? strstr(text, key) : NULL;
	if (at) {
		at += strlen(key);
		at[strcspn(at, "\r\n")] = '\0';
		if (path_exists(at)) found = str_dup(at);
	}
	free(text);
	if (found) return found;
	found = str_join(root, "bin/cmake" PROGRAM_SUFFIX);
	if (found && path_exists(found)) return found;
	free(found);
	return find_program("cmake");
}

static int run_step(char *const *argv)
{
	child_end end;
	printf("janus: %s", argv[0]);
	for (int i = 1; argv[i]; i++) printf(" %s", argv[i]);
	printf("\n");
	fflush(stdout);
	int code = run_process(argv, &end);
	if (!end.started) fprintf(stderr, "janus: %s did not start\n", argv[0]);
	return code;
}

static int build_project(const char *root, const char *project)
{
	int rc = 2;
	char *build = str_join(project, RELEASE_PRESET_DIR), *cache = build ? str_join(build, "CMakeCache.txt") : NULL;
	char *cmake = build ? find_cmake(root, build) : NULL;
	if (!cache) goto out;
	if (!cmake) {
		fprintf(stderr, "janus: no cmake beside janus or on PATH\n");
		goto out;
	}
	if (!path_exists(cache)) {
		char *configure[] = { cmake, "-S", (char *)project, "--preset", "saturn", NULL };
		if (run_step(configure) != 0) {
			printf("FAIL: the project isn't configured\n");
			rc = 1;
			goto out;
		}
	}
	char *make[] = { cmake, "--build", build, NULL };
	rc = run_step(make) == 0 ? 0 : 1;
	if (rc) printf("FAIL: the project doesn't build\n");
out:
	free(build);
	free(cache);
	free(cmake);
	return rc;
}

/* ---- what it writes ---- */

/* Copies the cue and its files into <folder>, a file beside the cue or in a folder of it as the cue names them, and adds
   each one's sum to the note under <as>. */
static int copy_disc(const disc *d, const char *folder, const char *as, FILE *note)
{
	if (make_dir(folder) != 0) return -1;
	char *cue_name = last_component(d->cue);
	int rc = cue_name ? 0 : -1;
	for (int i = -1; i < d->track_count && rc == 0; i++) {
		const char *from = i < 0 ? d->cue : d->tracks[i].path, *name = i < 0 ? cue_name : d->tracks[i].name;
		char *to = str_join(folder, name), sum[SHA256_TEXT_SIZE];
		unsigned long long size;
		rc = to ? 0 : -1;
		for (char *p = to ? to + strlen(folder) + 1 : NULL; p && (p = strchr(p, '/')) != NULL; p++) {
			*p = '\0';
			if (!path_is_dir(to) && make_dir(to) != 0) rc = -1;
			*p = '/';
		}
		if (rc == 0) rc = copy_file(from, to) == 0 && sha256_file(to, sum, &size) == 0 ? 0 : -1;
		if (rc == 0) fprintf(note, "%s  %s/%s\n", sum, as, name);
		else fprintf(stderr, "janus: cannot write %s\n", to ? to : name);
		free(to);
	}
	free(cue_name);
	return rc;
}

/* The release: <out>/disc and <out>/saroo/ISO/<saroo>, and the note that says what it is. <out> is a new folder, an empty
   one or an earlier release's, whose two folders are replaced: another one is never written in. */
static int write_release(const disc *d, const char *out, const char *saroo)
{
	int rc = -1;
	FILE *f = NULL;
	char as[512];
	char *note = str_join(out, RELEASE_NOTE), *disc_dir = str_join(out, "disc"), *saroo_dir = str_join(out, "saroo");
	char *iso = saroo_dir ? str_join(saroo_dir, "ISO") : NULL, *card = iso ? str_join(iso, saroo) : NULL;
	if (!note || !disc_dir || !card) goto out;
	if (!path_is_dir(out) && make_dir(out) != 0) {
		fprintf(stderr, "janus: cannot create %s\n", out);
		goto out;
	}
	if (!path_exists(note) && (path_exists(disc_dir) || path_exists(saroo_dir))) {
		fprintf(stderr, "janus: %s has a disc or a saroo folder and no " RELEASE_NOTE ": it isn't a release of janus's, and is "
			"left as it is\n", out);
		goto out;
	}
	if (path_exists(note) && ((path_exists(disc_dir) && remove_tree(disc_dir) != 0)
		|| (path_exists(saroo_dir) && remove_tree(saroo_dir) != 0))) {
		fprintf(stderr, "janus: cannot replace the release in %s\n", out);
		goto out;
	}
	f = open_wb(note);
	if (!f) {
		fprintf(stderr, "janus: cannot write %s\n", note);
		goto out;
	}
	fprintf(f, "A release disc written by janus release (Janus SDK %s).\n\n"
		"disc/        the image: burn it, or give it to an emulator\n"
		"saroo/ISO/   copy what is in it into the ISO folder of the SAROO's SD card\n\n"
		"Each file's SHA-256:\n\n", JANUS_SDK_VERSION);
	if (make_dir(saroo_dir) != 0 || make_dir(iso) != 0) goto out;
	snprintf(as, sizeof as, "saroo/ISO/%s", saroo);
	if (copy_disc(d, disc_dir, "disc", f) != 0 || copy_disc(d, card, as, f) != 0) goto out;
	fprintf(f, "\nThe requirements it was checked against (janus release --list):\n\n");
	for (size_t i = 0; i < REQUIREMENTS; i++) fprintf(f, "%s: %s\n", requirements[i].name, requirements[i].asks);
	rc = ferror(f) ? -1 : 0;
out:
	if (f && fclose(f) != 0) rc = -1;
	free(note); free(disc_dir); free(saroo_dir); free(iso); free(card);
	return rc;
}

/* A folder's name on the SAROO's FAT card. */
static int card_name(const char *name)
{
	size_t n = strlen(name);
	if (n == 0 || n > 64 || name[0] == '.' || name[0] == ' ' || name[n - 1] == '.' || name[n - 1] == ' ') return 0;
	for (const char *p = name; *p; p++)
		if (!isalnum((unsigned char)*p) && !strchr(" _-.()", *p)) return 0;
	return 1;
}

/* janus release [<project folder>] [--config <ini>] [--out <folder>] [--saroo <folder name>] [--no-build]
   janus release --disc <cue>: the requirements alone, on any disc; writes nothing
   janus release --list: the requirements and their sources
   0 the release was written (or the disc keeps every requirement), 1 it wasn't because of the project or its disc, 2 it
   can't be asked. */
int cmd_release(const char *root, int argc, char **argv)
{
	const char *project = ".", *config = NULL, *disc_arg = NULL, *out_arg = NULL, *saroo = NULL;
	int have_project = 0, build = 1, list = 0;
	for (int i = 2; i < argc; i++) {
		const char *a = argv[i], **value = NULL;
		if (strcmp(a, "--config") == 0) value = &config;
		else if (strcmp(a, "--disc") == 0) value = &disc_arg;
		else if (strcmp(a, "--out") == 0) value = &out_arg;
		else if (strcmp(a, "--saroo") == 0) value = &saroo;
		if (value) {
			if (i + 1 >= argc) { fprintf(stderr, "janus: %s requires a value\n", a); return 2; }
			*value = argv[++i];
		} else if (strcmp(a, "--no-build") == 0) {
			build = 0;
		} else if (strcmp(a, "--list") == 0) {
			list = 1;
		} else if (a[0] == '-' && a[1] != '\0') {
			fprintf(stderr, "janus: unknown option %s\n", a);
			return 2;
		} else if (!have_project) {
			project = a;
			have_project = 1;
		} else {
			fprintf(stderr, "janus: too many arguments\n");
			return 2;
		}
	}
	if (list) {
		for (size_t i = 0; i < REQUIREMENTS; i++)
			printf("%s: %s\n      (%s)\n", requirements[i].name, requirements[i].asks, requirements[i].source);
		return 0;
	}
	if (disc_arg && (have_project || config || out_arg || saroo || !build)) {
		fprintf(stderr, "janus: --disc checks a disc against the requirements and does nothing else: it goes alone\n");
		return 2;
	}
	if (saroo && !card_name(saroo)) {
		fprintf(stderr, "janus: --saroo %s: a folder's name, of letters, digits, spaces and _-.()\n", saroo);
		return 2;
	}

	int rc = 2;
	disc d;
	memset(&d, 0, sizeof d);
	char *cue = NULL, *name = NULL, *out = NULL, *releases = NULL;
	if (disc_arg) {
		if (!path_exists(disc_arg)) {
			fprintf(stderr, "janus: %s: no such disc\n", disc_arg);
			return 2;
		}
		if (open_disc(root, disc_arg, &d) == 0) {
			int broken = check_disc(&d);
			if (broken) printf("FAIL: %s breaks %d of %zu requirements\n", disc_arg, broken, REQUIREMENTS);
			else printf("PASS: %s keeps the %zu requirements\n", disc_arg, REQUIREMENTS);
			rc = broken ? 1 : 0;
		}
		close_disc(&d);
		return rc;
	}

	if (run_pinned(root, project, argc, argv, &rc)) return rc;
	if (build && (rc = build_project(root, project)) != 0) return rc;
	rc = 2;
	cue = find_disc(project, RELEASE_PRESET_DIR, "janus release without --no-build");
	if (!cue || open_disc(root, cue, &d) != 0) goto out;
	printf("\njanus: the requirements of %s\n", cue);
	int broken = check_disc(&d);
	if (broken) {
		printf("FAIL: %s breaks %d of %zu requirements; no release was written\n", cue, broken, REQUIREMENTS);
		rc = 1;
		goto out;
	}

	printf("\njanus: the project's check\n");
	fflush(stdout);
	char *check[8];
	int n = 0;
	check[n++] = argv[0];
	check[n++] = "check";
	check[n++] = (char *)project;
	check[n++] = "--disc";
	check[n++] = cue;
	if (config) { check[n++] = "--config"; check[n++] = (char *)config; }
	check[n] = NULL;
	rc = cmd_check(root, n, check);
	if (rc != 0) {
		printf("no release was written: the project's check has to pass\n");
		goto out;
	}

	rc = 2;
	name = last_component(cue);
	if (!name) goto out;
	name[strlen(name) - strlen(".cue")] = '\0';
	releases = str_join(project, RELEASE_DIR);
	out = out_arg ? str_dup(out_arg) : releases ? str_join(releases, name) : NULL;
	if (!out) goto out;
	strip_trailing_sep(out);
	if (!out_arg && !path_is_dir(releases) && make_dir(releases) != 0) {
		fprintf(stderr, "janus: cannot create %s\n", releases);
		goto out;
	}
	if (write_release(&d, out, saroo ? saroo : name) != 0) goto out;
	printf("\nrelease: %s\n  disc/       the image, to burn or to give to an emulator\n"
		"  saroo/ISO/  its folder for the SAROO's SD card, %s: no other folder of the card may start with the same letters,\n"
		"              or the SAROO may start that one (docs/decisions.md, #248)\n", out, saroo ? saroo : name);
	rc = 0;
out:
	close_disc(&d);
	free(cue); free(name); free(out); free(releases);
	return rc;
}
