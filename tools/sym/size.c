/**
 *    Name:         size.c
 *    Description:  satsym size: what each memory of the Saturn holds of a program, by section, function, variable
 *                  and file, with budgets and the difference against another ELF (#692).
 *    Version:      0.3.0
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.3.0: a mesh of bones, a mesh's Gouraud tables and bank of 256 colours, and the
 *                  arrays a model may not have, #1200); 28-12-2026 (0.2.0: each of a program's overlay regions, #1119); 24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Work RAM is measured from the ELF: every byte from its first section to its last is somebody's, a symbol's, a
 *    link map piece's without one (a string, a jump table) or the alignment's, so a memory's entries add up to it.
 *
 *    The other memories hold nothing at the link: a program copies there what its assets are. So their share is the
 *    assets', by what each format is for (ASSET_ARRAYS), from the manifest saturn.cmake writes, one line each with a
 *    tab between its fields:
 *        asset <format> <symbol>            linked into the program, as satasset wrote it
 *        file  <format> <symbol> <header>   a file for the disc, its arrays' sizes in the header (satasset --disc)
 *        disc  <name> <path>                a file of the disc's root
 *        budget <memory>=<bytes>            as --budget's (saturn_budget)
 *    An asset is found by its symbol, and one without it counts nothing: the link left it out, or GCC put its bytes
 *    among its own constants, as it does with a uint8_t array a memcpy() copies whole (24-12-2026, GCC 14.3.0). The
 *    two look the same in the ELF, so the report names them (unnamed). //? A program that loads its files in turns has fewer of them in
 *    VRAM at once than this adds: only the program knows which.
 *
 *    A program is compiled with link-time optimisation, so its functions come from no object: their file is their
 *    compile unit's, which DWARF keeps (dwarf_info.h's places). What has no DWARF is its object's, from the map.
 */

#include "size.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "debug.h"
#include "elf.h"
#include "functions.h"

#define SIZE_OK			0
#define SIZE_ERROR		1
#define SIZE_USAGE		2

// The partition of an SH-2 address (A31-A29, SH7604 hardware manual, table 8.2, p. 216): the cache-through one is
// the same memory.
#define ADDRESS_MASK		0x1FFFFFFFu

// The memories (SCU User's Manual, third version, figure 1.3, p. 4, and the VDP1's, VDP2's and SCSP's own).
#define HWRAM_START		0x06000000u
#define HWRAM_END		0x06100000u
#define LWRAM_START		0x00200000u
#define LWRAM_END		0x00300000u
#define WORK_RAM_SIZE		0x100000u
#define VRAM_SIZE		0x80000u	// 4 Mbit, the VDP1's and the VDP2's each
#define SOUND_RAM_SIZE		0x80000u	// 4 Mbit
#define COLOR_RAM_SIZE		0x1000u		// 4 KB

// What janus.x and the start code name (janus.x, saturn.cmake's --defsym, libsgl/sgl_layout.h).
#define SYMBOL_PROGRAM_END	"___end"
#define SYMBOL_LWRAM_END	"___lwram_end"
#define SYMBOL_SGL_START	"___janus_sgl_system_start"	// a program on libsgl: its heap ends there
#define SYMBOL_REGION_START	"___janus_overlay_region_start"
#define SYMBOL_REGION_END	"___janus_overlay_region_end"
// Those of a region with a name (#1119): the name goes between these two. A program with one has the two above as well,
// which are its first region's.
#define SYMBOL_REGION_PREFIX	"___janus_overlay_region_"
#define SYMBOL_REGION_START_OF	"_start"
#define SYMBOL_REGION_END_OF	"_end"

#define ELF_SHF_TLS		0x400u
#define ELF_STT_OBJECT		1u
#define ELF_SHN_LORESERVE	0xFF00u		// absolute and common symbols: in no section

#define TOP_DEFAULT		20u		// how many of the biggest the report lists
#define TOP_BUDGET		5u		// and a budget passed
#define ERROR_SIZE		512u
#define LINE_FIRST_SIZE		256u
#define ASSET_NAME_SIZE		256u

typedef enum zone {
	ZONE_HIGH,
	ZONE_LOW,
	ZONE_OVERLAY,			// what each overlay holds of its region, which HIGH or LOW counts once
	ZONE_OTHER,			// an address of no work RAM: a program's own linker script
	ZONE_VDP1,
	ZONE_VDP2,
	ZONE_COLOR,
	ZONE_SOUND,
	ZONE_DISC,
	ZONE_COUNT,
	ZONE_NONE = ZONE_COUNT
} zone_t;

typedef struct zone_info {
	const char *name;
	uint32_t capacity;		// 0 when it has none of its own
	bool budget;			// saturn_budget takes it
} zone_info_t;

static const zone_info_t ZONES[ZONE_COUNT] = {
	[ZONE_HIGH] = { "HIGH_WORK_RAM", WORK_RAM_SIZE, true },
	[ZONE_LOW] = { "LOW_WORK_RAM", WORK_RAM_SIZE, true },
	[ZONE_OVERLAY] = { "OVERLAYS", 0, false },
	[ZONE_OTHER] = { "OTHER", 0, false },
	[ZONE_VDP1] = { "VDP1_VRAM", VRAM_SIZE, true },
	[ZONE_VDP2] = { "VDP2_VRAM", VRAM_SIZE, true },
	[ZONE_COLOR] = { "COLOR_RAM", COLOR_RAM_SIZE, true },
	[ZONE_SOUND] = { "SOUND_RAM", SOUND_RAM_SIZE, true },
	[ZONE_DISC] = { "DISC", 0, true },
};

// Where a format's arrays go when the program shows or plays them; an array not here stays in work RAM. As the
// headers satasset writes say it: a font's glyphs are counted in the VDP1's VRAM, where satasset measures them too.
typedef struct asset_array {
	const char *format;		// the start of its name: "tile" is tile4 and tile8
	const char *suffix;		// "" for the main array
	zone_t zone;
	// satasset writes it only when the model has something for it: one that isn't there is no fault
	bool optional;
} asset_array_t;

static const asset_array_t ASSET_ARRAYS[] = {
	{ "rgb555", "", ZONE_VDP2, false },
	{ "pal", "", ZONE_VDP2, false },
	{ "pal", "palette", ZONE_COLOR, false },
	{ "tile", "", ZONE_VDP2, false },
	{ "tile", "map", ZONE_VDP2, false },
	{ "tile", "palette", ZONE_COLOR, false },
	{ "sprite", "", ZONE_VDP1, false },
	{ "sprite", "palette", ZONE_COLOR, false },
	{ "font", "", ZONE_VDP1, false },
	{ "font", "palette", ZONE_COLOR, false },
	{ "mesh", "characters", ZONE_VDP1, true },
	{ "mesh", "gourauds", ZONE_VDP1, true },	// the light the faces carry, which the program copies there
	{ "mesh", "palette", ZONE_COLOR, true },	// the bank of the faces of 256 colours
	// A mesh of bones (mic3d/bones.h): its other arrays are read by the SH-2s and stay in work RAM
	{ "bones", "characters", ZONE_VDP1, true },
	{ "bones", "colors", ZONE_COLOR, true },
	{ "bones", "palettes", ZONE_COLOR, true },
	{ "pcm", "", ZONE_SOUND, false },
	{ "song", "", ZONE_SOUND, false },
	{ "driver", "", ZONE_SOUND, false },	// saturn_add_sound_driver's image
};

typedef struct entry {
	zone_t zone;
	uint32_t size;
	char *name;
	char *file;			// "" when nothing says it
} entry_t;

// A section's own total, for the report's first lines.
typedef struct part {
	zone_t zone;
	const char *name;
	uint32_t size;
} part_t;

typedef struct piece {
	uint32_t start;
	uint32_t end;
	char *section;			// the output section it is in
	char *file;
} piece_t;

typedef struct report {
	const char *path;
	elf_t elf;
	dwarf_line_t lines;
	dwarf_info_t info;
	piece_t *pieces;		// the map's, by address
	size_t piece_count;
	size_t piece_capacity;
	entry_t *entries;
	size_t entry_count;
	size_t entry_capacity;
	part_t *parts;
	size_t part_count;
	size_t part_capacity;
	uint32_t total[ZONE_COUNT];
	uint32_t start[ZONE_COUNT];	// the work RAMs' first and last addresses
	uint32_t end[ZONE_COUNT];
	bool assets;			// a manifest was read
	entry_t *unnamed;		// the linked assets with no symbol, their size 0 here
	size_t unnamed_count;
	size_t unnamed_capacity;
	bool budgeted[ZONE_COUNT];
	uint32_t budget[ZONE_COUNT];
	char error[ERROR_SIZE];
} report_t;

// --- helpers ---

static bool fail(report_t *r, const char *format, ...) {
	va_list args;

	va_start(args, format);
	vsnprintf(r->error, sizeof(r->error), format, args);
	va_end(args);
	return false;
}

static bool grow(void **array, size_t *capacity, size_t count, size_t element_size) {
	size_t next = (*capacity == 0u) ? 256u : *capacity * 2u;
	void *p;

	if (count < *capacity)
		return true;
	p = realloc(*array, next * element_size);
	if (p == NULL)
		return false;
	*array = p;
	*capacity = next;
	return true;
}

static char *text_copy(const char *text, size_t length) {
	char *copy = malloc(length + 1u);

	if (copy != NULL) {
		memcpy(copy, text, length);
		copy[length] = '\0';
	}
	return copy;
}

// One line of a file, however long, without its end; NULL at the end of the file (or with no memory, which ends the
// reading: *failed). The caller frees *line once, after the last call.
static char *line_read(FILE *f, char **line, size_t *capacity, bool *failed) {
	size_t length = 0;
	int c;

	while ((c = fgetc(f)) != EOF && c != '\n') {
		if (length + 2u > *capacity) {
			size_t next = (*capacity == 0u) ? LINE_FIRST_SIZE : *capacity * 2u;
			char *p = realloc(*line, next);

			if (p == NULL) {
				*failed = true;
				return NULL;
			}
			*line = p;
			*capacity = next;
		}
		(*line)[length++] = (char)c;
	}
	if (c == EOF && length == 0u)
		return NULL;
	if (*line == NULL) {
		*line = malloc(LINE_FIRST_SIZE);
		if (*line == NULL) {
			*failed = true;
			return NULL;
		}
		*capacity = LINE_FIRST_SIZE;
	}
	if (length > 0u && (*line)[length - 1u] == '\r')
		length--;
	(*line)[length] = '\0';
	return *line;
}

static bool symbol_address(const elf_t *elf, const char *name, uint32_t *value) {
	for (uint32_t i = 0; i < elf->symbol_count; i++) {
		if (elf->symbols[i].shndx != ELF_SHN_UNDEF && strcmp(elf->symbols[i].name, name) == 0) {
			*value = elf->symbols[i].value;
			return true;
		}
	}
	return false;
}

static zone_t zone_of(uint32_t address) {
	address &= ADDRESS_MASK;
	if (address >= HWRAM_START && address < HWRAM_END)
		return ZONE_HIGH;
	if (address >= LWRAM_START && address < LWRAM_END)
		return ZONE_LOW;
	return ZONE_OTHER;
}

static zone_t zone_named(const char *name, size_t length) {
	for (int z = 0; z < ZONE_COUNT; z++) {
		if (strlen(ZONES[z].name) == length && memcmp(ZONES[z].name, name, length) == 0)
			return (zone_t)z;
	}
	return ZONE_NONE;
}

// The last two parts of a path, "mm/overlay.c": enough to know a file by, and the same from any build folder.
static char *file_short(const char *path) {
	const char *cut = path;
	const char *before = path;

	for (const char *p = path; *p != '\0'; p++) {
		if (*p == '/' || *p == '\\') {
			before = cut;
			cut = p + 1;
		}
	}
	{
		char *copy = text_copy(before, strlen(before));

		for (char *p = copy; p != NULL && *p != '\0'; p++) {
			if (*p == '\\')
				*p = '/';
		}
		return copy;
	}
}

// A symbol as its source names it: without the SH ABI's leading '_' and what GCC adds to a copy, a part or a local
// (".lto_priv.0", ".constprop.1", ".part.2", a static's ".1234"), whose numbers change from one build to the next.
static char *symbol_short(const char *name) {
	size_t length;

	if (*name == '_')
		name++;
	length = strcspn(name, ".");
	return text_copy(name, length > 0u ? length : strlen(name));
}

// Takes the name and the file, which it frees when it can't.
static bool entry_add(report_t *r, zone_t zone, uint32_t size, char *name, char *file) {
	if (size > 0u && name != NULL && file != NULL &&
	    grow((void **)&r->entries, &r->entry_capacity, r->entry_count, sizeof(*r->entries))) {
		entry_t *e = &r->entries[r->entry_count++];

		e->zone = zone;
		e->size = size;
		e->name = name;
		e->file = file;
		return true;
	}
	{
		bool ok = (size == 0u);

		free(name);
		free(file);
		return ok ? true : fail(r, "no memory for the report");
	}
}

static bool part_add(report_t *r, zone_t zone, const char *name, uint32_t size) {
	if (!grow((void **)&r->parts, &r->part_capacity, r->part_count, sizeof(*r->parts)))
		return fail(r, "no memory for the report");
	r->parts[r->part_count].zone = zone;
	r->parts[r->part_count].name = name;
	r->parts[r->part_count++].size = size;
	return true;
}

// --- the link map ---

static int piece_compare(const void *a, const void *b) {
	const piece_t *x = a;
	const piece_t *y = b;

	if (x->start != y->start)
		return (x->start > y->start) ? 1 : -1;
	return (x->end > y->end) - (x->end < y->end);
}

// Reads "0x<address> 0x<size> <file>" at p; false when it isn't that.
static bool piece_read(const char *p, uint32_t *start, uint32_t *size, const char **file) {
	char *stop;

	while (*p == ' ')
		p++;
	if (strncmp(p, "0x", 2) != 0)
		return false;
	*start = (uint32_t)strtoul(p, &stop, 16);
	for (p = stop; *p == ' '; p++)
		;
	if (strncmp(p, "0x", 2) != 0)
		return false;
	*size = (uint32_t)strtoul(p, &stop, 16);
	for (p = stop; *p == ' '; p++)
		;
	*file = p;
	return *p != '\0';
}

// ld's map: an output section starts a line at its first column; an input section is " <name> 0x<address> 0x<size>
// <file>", the name alone on its line when it is long.
static bool map_read(report_t *r, const char *path) {
	FILE *f = fopen(path, "rb");
	char *line = NULL;
	size_t capacity = 0;
	char *section = NULL;
	bool failed = false;
	bool started = false;
	bool named = false;		// the line before was a name alone

	if (f == NULL)
		return fail(r, "cannot open the map %s", path);
	while (!failed && line_read(f, &line, &capacity, &failed) != NULL) {
		const char *p = line;
		const char *file;
		uint32_t start, size;

		if (!started) {
			started = (strncmp(line, "Linker script and memory map", 28) == 0);
			continue;
		}
		if (line[0] == '.') {
			free(section);
			section = text_copy(line, strcspn(line, " "));
			failed = (section == NULL);
			named = false;
			continue;
		}
		if (line[0] != ' ' || section == NULL) {
			named = false;
			continue;
		}
		if (!named) {
			if (line[1] == ' ' || line[1] == '*' || line[1] == '\0')
				continue;
			p = line + 1 + strcspn(line + 1, " ");
			if (*p == '\0') {
				named = true;
				continue;
			}
		}
		named = false;
		if (!piece_read(p, &start, &size, &file) || size == 0u)
			continue;
		if (!grow((void **)&r->pieces, &r->piece_capacity, r->piece_count, sizeof(*r->pieces))) {
			failed = true;
			break;
		}
		{
			piece_t *piece = &r->pieces[r->piece_count];

			piece->start = start;
			piece->end = start + size;
			piece->section = text_copy(section, strlen(section));
			// A link-time optimised object is the link's own temporary file: its name is another in every build.
			piece->file = (strstr(file, ".ltrans") != NULL) ? text_copy("", 0) : file_short(file);
			r->piece_count++;
			failed = (piece->section == NULL || piece->file == NULL);
		}
	}
	fclose(f);
	free(line);
	free(section);
	if (failed)
		return fail(r, "no memory for the map %s", path);
	if (!started)
		return fail(r, "%s isn't a link map", path);
	qsort(r->pieces, r->piece_count, sizeof(*r->pieces), piece_compare);
	return true;
}

// The piece of that section at the address, or the next one after it; NULL when there is none.
static const piece_t *piece_at(const report_t *r, const char *section, uint32_t address) {
	size_t lo = 0, hi = r->piece_count;

	// The first that starts after the address, then back over the ones of other sections at the same addresses.
	while (lo < hi) {
		size_t mid = lo + (hi - lo) / 2u;

		if (r->pieces[mid].start <= address)
			lo = mid + 1u;
		else
			hi = mid;
	}
	for (size_t i = lo; i-- > 0u;) {
		if (strcmp(r->pieces[i].section, section) == 0) {
			if (r->pieces[i].end > address)
				return &r->pieces[i];
			break;
		}
	}
	for (size_t i = lo; i < r->piece_count; i++) {
		if (strcmp(r->pieces[i].section, section) == 0)
			return &r->pieces[i];
	}
	return NULL;
}

// --- the program's memory ---

// The source file of the function or variable at the address, by its name too when several are there (the overlays').
static const char *place_file(const report_t *r, uint32_t address, const char *symbol) {
	const char *found = NULL;	// at the address, by no name
	const char *named = NULL;
	uint32_t lo = 0, hi = r->info.place_count;

	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2u;

		if (r->info.places[mid].address < address)
			lo = mid + 1u;
		else
			hi = mid;
	}
	for (; lo < r->info.place_count && r->info.places[lo].address == address; lo++) {
		const char *file = r->info.places[lo].file;
		const char *name = r->info.places[lo].name;

		if (file == NULL || file[0] == '<')	// <artificial>: the link-time optimisation's own unit
			continue;
		if (found == NULL)
			found = file;
		// The symbol is "_<name>", and GCC's ".part.0" or the like after it.
		if (name != NULL && symbol[0] == '_' && strncmp(symbol + 1, name, strlen(name)) == 0 &&
		    (symbol[1 + strlen(name)] == '\0' || symbol[1 + strlen(name)] == '.')) {
			// Two overlays' of one name at one address: the map, which says each one's object, tells them apart.
			if (named != NULL && strcmp(named, file) != 0)
				return NULL;
			named = file;
		}
	}
	return (named != NULL) ? named : found;
}

static char *file_at(const report_t *r, const char *section, uint32_t address, const char *symbol) {
	const char *file = place_file(r, address, symbol);
	const piece_t *piece;

	if (file != NULL)
		return file_short(file);
	piece = piece_at(r, section, address);
	if (piece != NULL && piece->start <= address)
		return text_copy(piece->file, strlen(piece->file));
	return text_copy("", 0);
}

// The bytes from start to end that no symbol names: each object's of the map, and what is between them.
static bool gap_add(report_t *r, zone_t zone, const char *section, uint32_t start, uint32_t end) {
	char name[128];

	snprintf(name, sizeof(name), "(%s, no symbol)", section);
	while (start < end) {
		const piece_t *piece = piece_at(r, section, start);
		uint32_t next = end;
		bool inside = (piece != NULL && piece->start <= start);

		if (inside && piece->end < end)
			next = piece->end;
		else if (piece != NULL && !inside && piece->start < end)
			next = piece->start;
		if (inside || r->piece_count == 0u) {
			const char *file = inside ? piece->file : "";

			if (!entry_add(r, zone, next - start, text_copy(name, strlen(name)), text_copy(file, strlen(file))))
				return false;
		} else {
			// An overlay starts with its file's header (overlay_file.h), which the linker script writes.
			const char *what = (zone == ZONE_OVERLAY) ? "(header and alignment)" : "(alignment)";

			if (!entry_add(r, zone, next - start, text_copy(what, strlen(what)), text_copy("", 0)))
				return false;
		}
		start = next;
	}
	return true;
}

static int symbol_compare(const void *a, const void *b) {
	const elf_symbol_t *x = *(const elf_symbol_t *const *)a;
	const elf_symbol_t *y = *(const elf_symbol_t *const *)b;

	if (x->value != y->value)
		return (x->value > y->value) ? 1 : -1;
	if (x->size != y->size)
		return (x->size < y->size) ? 1 : -1;
	if ((x->bind == ELF_STB_LOCAL) != (y->bind == ELF_STB_LOCAL))
		return (x->bind == ELF_STB_LOCAL) ? 1 : -1;
	return strcmp(x->name, y->name);
}

// Whether a symbol of the section names a thing in it. With no size it does when it is a function, or a global of a
// code section: assembly's, up to the next one.
static bool symbol_names(const elf_symbol_t *s, const elf_section_t *sec, uint32_t index) {
	if (s->shndx != index || s->name[0] == '\0' || s->value < sec->addr || s->value - sec->addr >= sec->size)
		return false;
	if (s->type != ELF_STT_FUNC && s->type != ELF_STT_OBJECT && s->type != ELF_STT_NOTYPE)
		return false;
	return s->size > 0u || s->type == ELF_STT_FUNC ||
		(s->bind != ELF_STB_LOCAL && (sec->flags & ELF_SHF_EXECINSTR) != 0u);
}

// The size of a file linked in as it is (saturn.cmake's _saturn_builtin_asset, from bin2o): its symbol has none, and
// <symbol>_end is its end. 0 for any other symbol.
static uint32_t builtin_size(const elf_t *elf, const char *name, uint32_t value) {
	size_t length = strlen(name);

	for (uint32_t i = 0; i < elf->symbol_count; i++) {
		const elf_symbol_t *s = &elf->symbols[i];

		if (strncmp(s->name, name, length) == 0 && strcmp(s->name + length, "_end") == 0 && s->value > value)
			return s->value - value;
	}
	return 0;
}

static bool section_add(report_t *r, zone_t zone, uint32_t index) {
	const elf_section_t *sec = &r->elf.sections[index];
	const elf_symbol_t **symbols = malloc((r->elf.symbol_count + 1u) * sizeof(*symbols));
	uint32_t count = 0;
	uint32_t at = sec->addr;
	uint32_t end = sec->addr + sec->size;
	bool ok = true;

	if (symbols == NULL)
		return fail(r, "no memory for the symbols");
	for (uint32_t i = 0; i < r->elf.symbol_count; i++) {
		const elf_symbol_t *s = &r->elf.symbols[i];

		if (symbol_names(s, sec, index) || (s->shndx == index && s->size == 0u && s->type == ELF_STT_NOTYPE &&
		    s->bind == ELF_STB_GLOBAL && builtin_size(&r->elf, s->name, s->value) > 0u))
			symbols[count++] = s;
	}
	qsort(symbols, count, sizeof(*symbols), symbol_compare);

	for (uint32_t i = 0; ok && i < count; i++) {
		const elf_symbol_t *s = symbols[i];
		uint32_t stop = s->value + s->size;

		if (s->value < at)
			stop = (stop > at) ? stop : at;		// another name of what is already counted, or a piece of it
		if (s->size == 0u && s->value >= at) {
			uint32_t size = builtin_size(&r->elf, s->name, s->value);
			const piece_t *piece = piece_at(r, sec->name, s->value);

			stop = (size > 0u) ? s->value + size : end;
			for (uint32_t k = i + 1u; size == 0u && k < count; k++) {
				if (symbols[k]->value > s->value) {
					stop = symbols[k]->value;
					break;
				}
			}
			// Assembly's last symbol ends with its object.
			if (piece != NULL && piece->start <= s->value && piece->end < stop)
				stop = piece->end;
		}
		if (stop > end)
			stop = end;
		if (stop <= at)
			continue;
		if (s->value > at) {
			ok = gap_add(r, zone, sec->name, at, s->value);
			at = s->value;
		}
		ok = ok && entry_add(r, zone, stop - at, symbol_short(s->name), file_at(r, sec->name, s->value, s->name));
		at = stop;
	}
	free(symbols);
	return ok && gap_add(r, zone, sec->name, at, end);
}

// A range of a work RAM: a section, or an overlays' region.
typedef struct range {
	uint32_t start;			// without its partition
	uint32_t end;
	uint32_t index;			// the section's; 0 for a region
	const char *region;		// a region's name, not terminated: its length is the next; NULL for one with none
	size_t region_length;
} range_t;

static int range_compare(const void *a, const void *b) {
	const range_t *x = a;
	const range_t *y = b;

	return (x->start > y->start) - (x->start < y->start);
}

// A region's two symbols as a range, if the program has both.
static bool region_range(const elf_t *elf, const char *start, const char *end, range_t *range) {
	uint32_t from, to;

	if (!symbol_address(elf, start, &from) || !symbol_address(elf, end, &to) || to <= from)
		return false;
	*range = (range_t){ .start = from & ADDRESS_MASK, .end = to & ADDRESS_MASK };
	return true;
}

// The program's overlay regions (#905, #1119), into ranges when it isn't NULL; gives how many.
static uint32_t regions_read(const elf_t *elf, range_t *ranges) {
	const size_t prefix = strlen(SYMBOL_REGION_PREFIX);
	const size_t suffix = strlen(SYMBOL_REGION_START_OF);
	uint32_t count = 0;
	range_t range;

	for (uint32_t i = 0; i < elf->symbol_count; i++) {
		const char *symbol = elf->symbols[i].name;
		const size_t length = strlen(symbol);
		char end[ASSET_NAME_SIZE];

		if (length <= prefix + suffix || strncmp(symbol, SYMBOL_REGION_PREFIX, prefix) != 0 ||
		    strcmp(symbol + length - suffix, SYMBOL_REGION_START_OF) != 0)
			continue;
		snprintf(end, sizeof(end), "%.*s%s", (int)(length - suffix), symbol, SYMBOL_REGION_END_OF);
		if (!region_range(elf, symbol, end, &range))
			continue;
		range.region = symbol + prefix;
		range.region_length = length - prefix - suffix;
		if (ranges != NULL)
			ranges[count] = range;
		count++;
	}
	if (count == 0u && region_range(elf, SYMBOL_REGION_START, SYMBOL_REGION_END, &range)) {
		if (ranges != NULL)
			ranges[0] = range;
		count = 1;
	}
	return count;
}

static bool memory_read(report_t *r) {
	const elf_t *elf = &r->elf;
	range_t *ranges = malloc((elf->section_count + regions_read(elf, NULL) + 1u) * sizeof(*ranges));
	uint32_t count = 0;
	uint32_t at[ZONE_COUNT] = { 0 };
	bool ok = true;

	if (ranges == NULL)
		return fail(r, "no memory for the sections");
	for (uint32_t i = 1; ok && i < elf->section_count; i++) {
		const elf_section_t *sec = &elf->sections[i];

		if ((sec->flags & ELF_SHF_ALLOC) == 0u || sec->size == 0u)
			continue;
		// .tbss is a template of zeros: it takes no memory, each CPU's block does, in .bss (janus-tls-blocks.x).
		if ((sec->flags & ELF_SHF_TLS) != 0u && sec->type == ELF_SHT_NOBITS)
			continue;
		if (strncmp(sec->name, FUNCTIONS_OVERLAY_PREFIX, sizeof(FUNCTIONS_OVERLAY_PREFIX) - 1u) == 0) {
			r->total[ZONE_OVERLAY] += sec->size;
			ok = part_add(r, ZONE_OVERLAY, sec->name, sec->size) && section_add(r, ZONE_OVERLAY, i);
			continue;
		}
		ranges[count] = (range_t){ .start = sec->addr & ADDRESS_MASK, .index = i };
		ranges[count].end = ranges[count].start + sec->size;
		count++;
	}
	count += regions_read(elf, &ranges[count]);
	qsort(ranges, count, sizeof(*ranges), range_compare);

	for (uint32_t i = 0; ok && i < count; i++) {
		const range_t *g = &ranges[i];
		zone_t zone = zone_of(g->start);
		char region[ASSET_NAME_SIZE];
		const char *name = (g->index > 0u) ? elf->sections[g->index].name : region;

		if (g->region != NULL)
			snprintf(region, sizeof(region), "(overlays' region %.*s)", (int)g->region_length, g->region);
		else
			snprintf(region, sizeof(region), "(overlays' region)");

		if (at[zone] == 0u)
			r->start[zone] = g->start;
		else if (g->start > at[zone] && zone != ZONE_OTHER) {
			ok = entry_add(r, zone, g->start - at[zone], text_copy("(alignment)", 11), text_copy("", 0)) &&
				part_add(r, zone, "(alignment)", g->start - at[zone]);
			r->total[zone] += g->start - at[zone];
		}
		at[zone] = g->end;
		r->end[zone] = g->end;
		r->total[zone] += g->end - g->start;
		ok = ok && part_add(r, zone, name, g->end - g->start);
		if (g->index > 0u)
			ok = ok && section_add(r, zone, g->index);
		else
			ok = ok && entry_add(r, zone, g->end - g->start, text_copy(name, strlen(name)), text_copy("", 0));
	}
	free(ranges);
	return ok;
}

// --- the assets ---

// The bytes of a linked array, by its symbol; 0 when the link left it out.
static uint32_t linked_size(const elf_t *elf, const char *name) {
	size_t length = strlen(name);

	for (uint32_t i = 0; i < elf->symbol_count; i++) {
		const elf_symbol_t *s = &elf->symbols[i];

		if (s->shndx == ELF_SHN_UNDEF || s->shndx >= ELF_SHN_LORESERVE || s->name[0] != '_' ||
		    strncmp(s->name + 1, name, length) != 0)
			continue;
		if (s->name[1u + length] != '\0' && s->name[1u + length] != '.')
			continue;
		if (s->size > 0u)
			return s->size;
		if (s->name[1u + length] == '\0')
			return builtin_size(elf, s->name, s->value);
	}
	return 0;
}

// #define <SYMBOL>_<ARRAY>_SIZE's value in the header satasset --disc wrote (disc.c); the main array is DATA there.
static bool header_size(report_t *r, const char *path, const char *symbol, const char *suffix, bool optional,
	uint32_t *size) {
	char macro[ASSET_NAME_SIZE];
	FILE *f = fopen(path, "rb");
	char *line = NULL;
	size_t capacity = 0;
	size_t length;
	bool failed = false;
	bool found = false;

	if (f == NULL)
		return fail(r, "cannot open %s", path);
	snprintf(macro, sizeof(macro), "#define %s_%s_SIZE ", symbol, suffix[0] != '\0' ? suffix : "data");
	for (char *p = macro + 8; *p != '\0'; p++)
		*p = (char)toupper((unsigned char)*p);
	length = strlen(macro);
	while (!found && line_read(f, &line, &capacity, &failed) != NULL) {
		if (strncmp(line, macro, length) == 0) {
			*size = (uint32_t)strtoul(line + length, NULL, 10);
			found = true;
		}
	}
	fclose(f);
	free(line);
	if (!found && optional)
		*size = 0;
	return found || optional ? true : fail(r, "%s has no %s", path, macro + 8);
}

static bool disc_size(report_t *r, const char *path, uint32_t *size) {
	FILE *f = fopen(path, "rb");
	long length;

	if (f == NULL)
		return fail(r, "cannot open %s", path);
	length = (fseek(f, 0, SEEK_END) == 0) ? ftell(f) : -1;
	fclose(f);
	if (length < 0)
		return fail(r, "cannot measure %s", path);
	*size = (uint32_t)length;
	return true;
}

static bool asset_add(report_t *r, const char *format, const char *symbol, const char *header) {
	for (size_t i = 0; i < sizeof(ASSET_ARRAYS) / sizeof(ASSET_ARRAYS[0]); i++) {
		const asset_array_t *a = &ASSET_ARRAYS[i];
		char name[ASSET_NAME_SIZE];
		uint32_t size = 0;

		if (strncmp(format, a->format, strlen(a->format)) != 0)
			continue;
		snprintf(name, sizeof(name), "%s%s%s", symbol, a->suffix[0] != '\0' ? "_" : "", a->suffix);
		if (header == NULL)
			size = linked_size(&r->elf, name);
		else if (!header_size(r, header, symbol, a->suffix, a->optional, &size))
			return false;
		// An optional array that isn't there: a file's header says so by having no size for it, and a program that
		// holds the model's own struct would hold what of it the model has
		if (a->optional && size == 0u && (header != NULL || linked_size(&r->elf, symbol) > 0u))
			continue;
		if (header == NULL && size == 0u) {
			entry_t *e;

			if (!grow((void **)&r->unnamed, &r->unnamed_capacity, r->unnamed_count, sizeof(*r->unnamed)))
				return fail(r, "no memory for the assets");
			e = &r->unnamed[r->unnamed_count++];
			e->zone = a->zone;
			e->size = 0;
			e->name = text_copy(name, strlen(name));
			e->file = text_copy(format, strlen(format));
			if (e->name == NULL || e->file == NULL)
				return fail(r, "no memory for the assets");
		}
		r->total[a->zone] += size;
		if (!entry_add(r, a->zone, size, text_copy(name, strlen(name)), text_copy(format, strlen(format))))
			return false;
	}
	return true;
}

// <memory>=<bytes>, with K for 1024 and M for 1048576. The last one given for a memory is its budget.
static bool budget_read(report_t *r, const char *text) {
	const char *equals = strchr(text, '=');
	char *stop;
	unsigned long value;
	uint32_t unit = 1;
	zone_t zone;

	if (equals == NULL || equals[1] < '0' || equals[1] > '9')
		return false;
	zone = zone_named(text, (size_t)(equals - text));
	if (zone == ZONE_NONE || !ZONES[zone].budget)
		return false;
	value = strtoul(equals + 1, &stop, 10);
	if (*stop == 'K')
		unit = 1024u;
	else if (*stop == 'M')
		unit = 1024u * 1024u;
	if (unit > 1u)
		stop++;
	if (*stop != '\0' || value > 0xFFFFFFFFu / unit)
		return false;
	r->budgeted[zone] = true;
	r->budget[zone] = (uint32_t)value * unit;
	return true;
}

static bool manifest_read(report_t *r, const char *path) {
	FILE *f = fopen(path, "rb");
	char *line = NULL;
	size_t capacity = 0;
	bool failed = false;
	bool ok = true;

	if (f == NULL)
		return fail(r, "cannot open the assets' list %s", path);
	r->assets = true;
	while (ok && line_read(f, &line, &capacity, &failed) != NULL) {
		char *fields[4] = { NULL, NULL, NULL, NULL };
		int count = 0;

		if (line[0] == '\0')
			continue;
		for (char *p = line; p != NULL && count < 4; count++) {
			fields[count] = p;
			p = strchr(p, '\t');
			if (p != NULL)
				*p++ = '\0';
		}
		if (count == 3 && strcmp(fields[0], "asset") == 0) {
			ok = asset_add(r, fields[1], fields[2], NULL);
		} else if (count == 4 && strcmp(fields[0], "file") == 0) {
			ok = asset_add(r, fields[1], fields[2], fields[3]);
		} else if (count == 3 && strcmp(fields[0], "disc") == 0) {
			uint32_t size = 0;

			ok = disc_size(r, fields[2], &size);
			if (ok) {
				r->total[ZONE_DISC] += size;
				ok = entry_add(r, ZONE_DISC, size, text_copy(fields[1], strlen(fields[1])), text_copy("", 0));
			}
		} else if (count == 2 && strcmp(fields[0], "budget") == 0) {
			ok = budget_read(r, fields[1]) ? true : fail(r, "%s: no budget: %s", path, fields[1]);
		} else {
			ok = fail(r, "%s: a line that is none of asset, file, disc and budget: %s", path, fields[0]);
		}
	}
	fclose(f);
	free(line);
	return (ok && failed) ? fail(r, "no memory for %s", path) : ok;
}

// --- the report ---

static int entry_key_compare(const void *a, const void *b) {
	const entry_t *x = a;
	const entry_t *y = b;
	int order;

	if (x->zone != y->zone)
		return (x->zone > y->zone) ? 1 : -1;
	order = strcmp(x->name, y->name);
	return (order != 0) ? order : strcmp(x->file, y->file);
}

// The memories in order, the biggest first, by name when equal: the same list on every system.
static int entry_size_compare(const void *a, const void *b) {
	const entry_t *x = a;
	const entry_t *y = b;

	if (x->zone != y->zone)
		return (x->zone > y->zone) ? 1 : -1;
	if (x->size != y->size)
		return (x->size < y->size) ? 1 : -1;
	return entry_key_compare(a, b);
}

// One entry for each name of a file: GCC's copies and parts of a function count together.
static void entries_merge(entry_t *entries, size_t *count) {
	size_t kept = 0;

	qsort(entries, *count, sizeof(*entries), entry_key_compare);
	for (size_t i = 0; i < *count; i++) {
		if (kept > 0u && entry_key_compare(&entries[kept - 1u], &entries[i]) == 0) {
			entries[kept - 1u].size += entries[i].size;
			free(entries[i].name);
			free(entries[i].file);
		} else {
			entries[kept++] = entries[i];
		}
	}
	*count = kept;
}

static void report_free(report_t *r) {
	for (size_t i = 0; i < r->entry_count; i++) {
		free(r->entries[i].name);
		free(r->entries[i].file);
	}
	for (size_t i = 0; i < r->piece_count; i++) {
		free(r->pieces[i].section);
		free(r->pieces[i].file);
	}
	for (size_t i = 0; i < r->unnamed_count; i++) {
		free(r->unnamed[i].name);
		free(r->unnamed[i].file);
	}
	free(r->unnamed);
	free(r->entries);
	free(r->pieces);
	free(r->parts);
	dwarf_info_free(&r->info);
	dwarf_line_free(&r->lines);
	elf_free(&r->elf);
	memset(r, 0, sizeof(*r));
}

// The map beside an ELF is <name>.map, as saturn.cmake writes it. Without one, what no symbol names has no file.
static bool map_beside(report_t *r, const char *elf_path) {
	size_t length = strlen(elf_path);
	char *path;
	FILE *f;
	bool ok = true;

	if (length < 4u || strcmp(elf_path + length - 4u, ".elf") != 0)
		return true;
	path = text_copy(elf_path, length);
	if (path == NULL)
		return fail(r, "no memory for the map");
	memcpy(path + length - 3u, "map", 3);
	f = fopen(path, "rb");
	if (f != NULL) {
		fclose(f);
		ok = map_read(r, path);
	}
	free(path);
	return ok;
}

static bool report_make(report_t *r, const char *elf_path, const char *manifest) {
	r->path = elf_path;
	if (!elf_load(&r->elf, elf_path, r->error, sizeof(r->error)) ||
	    !debug_read(&r->elf, &r->lines, &r->info, r->error, sizeof(r->error)) || !map_beside(r, elf_path) ||
	    !memory_read(r) || (manifest != NULL && !manifest_read(r, manifest)))
		return false;
	entries_merge(r->entries, &r->entry_count);
	qsort(r->entries, r->entry_count, sizeof(*r->entries), entry_size_compare);
	return true;
}

// A line of a list: the file beside the name when there is one, and no blanks at the end when there isn't.
static void line_print(FILE *f, const char *bytes, const entry_t *e) {
	if (e->file[0] != '\0')
		fprintf(f, "    %10s  %-40s %s\n", bytes, e->name, e->file);
	else
		fprintf(f, "    %10s  %s\n", bytes, e->name);
}

static void entry_print(FILE *f, const entry_t *e) {
	char bytes[16];

	snprintf(bytes, sizeof(bytes), "%" PRIu32, e->size);
	line_print(f, bytes, e);
}

static bool files_print(const report_t *r, zone_t zone, uint32_t top) {
	entry_t *files = malloc((r->entry_count + 1u) * sizeof(*files));
	size_t count = 0;
	size_t kept = 0;

	if (files == NULL)
		return false;
	// By file: its name is the entries' name here, borrowed.
	for (size_t i = 0; i < r->entry_count; i++) {
		if (r->entries[i].zone == zone) {
			files[count] = r->entries[i];
			files[count].name = (r->entries[i].file[0] != '\0') ? r->entries[i].file : "(no file)";
			files[count++].file = "";
		}
	}
	qsort(files, count, sizeof(*files), entry_key_compare);
	for (size_t i = 0; i < count; i++) {
		if (kept > 0u && entry_key_compare(&files[kept - 1u], &files[i]) == 0)
			files[kept - 1u].size += files[i].size;
		else
			files[kept++] = files[i];
	}
	qsort(files, kept, sizeof(*files), entry_size_compare);
	printf("  by file:\n");
	for (size_t i = 0; i < kept && (top == 0u || i < top); i++)
		entry_print(stdout, &files[i]);
	if (top != 0u && kept > top)
		printf("    ... %zu more (--top 0 lists them all)\n", kept - top);
	free(files);
	return true;
}

static void zone_print(const report_t *r, zone_t zone, uint32_t top) {
	const zone_info_t *z = &ZONES[zone];
	bool memory = (zone == ZONE_HIGH || zone == ZONE_LOW);
	size_t shown = 0, count = 0;

	printf("%s: %" PRIu32 " bytes", z->name, r->total[zone]);
	if (z->capacity > 0u)
		printf(" of %" PRIu32 " (%.1f %%)", z->capacity, 100.0 * r->total[zone] / z->capacity);
	if (r->budgeted[zone])
		printf(", its budget %" PRIu32, r->budget[zone]);
	if (memory)
		printf(", 0x%08" PRIX32 " to 0x%08" PRIX32, r->start[zone], r->end[zone]);
	printf("\n");
	for (size_t i = 0; i < r->part_count; i++) {
		if (r->parts[i].zone == zone)
			printf("    %10" PRIu32 "  %s\n", r->parts[i].size, r->parts[i].name);
	}
	if (memory || zone == ZONE_OVERLAY || zone == ZONE_OTHER)
		printf("  the biggest:\n");
	for (size_t i = 0; i < r->entry_count; i++) {
		if (r->entries[i].zone != zone)
			continue;
		if (top == 0u || shown < top) {
			entry_print(stdout, &r->entries[i]);
			shown++;
		}
		count++;
	}
	if (count > shown)
		printf("    ... %zu more (--top 0 lists them all)\n", count - shown);
}

// What is left of each work RAM and the SH-2s' stacks, by the names the program was linked with.
static void reserves_print(const report_t *r) {
	static const char *const stacks[2][2] = {
		{ "master", "___master_stack" }, { "slave", "___slave_stack" }
	};
	const elf_t *elf = &r->elf;
	uint32_t low[2], high[2];
	bool have[2];
	uint32_t start;

	printf("Reserved:\n");
	for (int i = 0; i < 2; i++) {
		char end[32];

		snprintf(end, sizeof(end), "%s_end", stacks[i][1]);
		have[i] = symbol_address(elf, stacks[i][1], &high[i]) && symbol_address(elf, end, &low[i]) && high[i] > low[i];
		if (have[i])
			printf("    %10" PRIu32 "  the %s SH-2's stack, 0x%08" PRIX32 " to 0x%08" PRIX32 "\n", high[i] - low[i],
				stacks[i][0], low[i], high[i]);
	}
	for (int zone = ZONE_HIGH; zone <= ZONE_LOW; zone++) {
		uint32_t end = (zone == ZONE_HIGH) ? HWRAM_END : LWRAM_END;

		if (!symbol_address(elf, (zone == ZONE_HIGH) ? SYMBOL_PROGRAM_END : SYMBOL_LWRAM_END, &start))
			continue;
		if (zone == ZONE_HIGH)
			symbol_address(elf, SYMBOL_SGL_START, &end);
		// A stack a disc put above the program's sections (IP_MASTER_STACK_ADDR, #194) ends the heap before it.
		for (int i = 0; i < 2; i++) {
			uint32_t bottom = have[i] ? low[i] & ADDRESS_MASK : 0;

			if (have[i] && bottom >= start && bottom < end)
				end = bottom;
		}
		printf("    %10" PRIu32 "  the heap of %s, which both SH-2s share, 0x%08" PRIX32 " to 0x%08" PRIX32 "%s\n",
			(end > start) ? end - start : 0u, ZONES[zone].name, start, end,
			(zone == ZONE_HIGH) ? " (less a crash screen's symbols)" : "");
	}
}

// The assets of a memory, or of all with ZONE_NONE, that no symbol says are linked: the count is without them.
static void unnamed_print(FILE *f, const report_t *r, zone_t zone, const char *start) {
	bool any = false;

	for (size_t i = 0; i < r->unnamed_count; i++) {
		if (zone != ZONE_NONE && r->unnamed[i].zone != zone)
			continue;
		fprintf(f, "%s%s", any ? ", " : start, r->unnamed[i].name);
		any = true;
	}
	if (any)
		fprintf(f, ": no symbol in the program, so not counted. Unused, or copied whole by a memcpy() GCC knows the "
			"array of, which puts its bytes among its constants\n");
}

static bool report_print(const report_t *r, uint32_t top) {
	printf("%s\n", r->path);
	for (int z = 0; z < ZONE_COUNT; z++) {
		if (r->total[z] == 0u && !(z == ZONE_HIGH || (r->assets && ZONES[z].budget && z != ZONE_LOW)))
			continue;
		zone_print(r, (zone_t)z, top);
		if (z <= ZONE_OTHER && !files_print(r, (zone_t)z, top))
			return false;
	}
	unnamed_print(stdout, r, ZONE_NONE, "Not counted: ");
	reserves_print(r);
	return true;
}

// Every entry, a line each, for a script to read: memory, bytes, name and file, a tab between them.
static void tsv_print(const report_t *r) {
	for (size_t i = 0; i < r->entry_count; i++) {
		const entry_t *e = &r->entries[i];

		printf("%s\t%" PRIu32 "\t%s\t%s\n", ZONES[e->zone].name, e->size, e->name, e->file);
	}
}

// --- the difference ---

typedef struct delta {
	const entry_t *entry;
	int64_t bytes;
} delta_t;

static int delta_compare(const void *a, const void *b) {
	const delta_t *x = a;
	const delta_t *y = b;
	int64_t p = (x->bytes < 0) ? -x->bytes : x->bytes;
	int64_t q = (y->bytes < 0) ? -y->bytes : y->bytes;

	if (x->entry->zone != y->entry->zone)
		return (x->entry->zone > y->entry->zone) ? 1 : -1;
	if (p != q)
		return (p < q) ? 1 : -1;
	return entry_key_compare(x->entry, y->entry);
}

// What changed from the old program to the new one: only what changed.
static bool difference_print(report_t *now, report_t *old, uint32_t top) {
	delta_t *deltas = malloc((now->entry_count + old->entry_count + 1u) * sizeof(*deltas));
	size_t count = 0;
	size_t i = 0, k = 0;

	if (deltas == NULL)
		return fail(now, "no memory for the difference");
	qsort(now->entries, now->entry_count, sizeof(*now->entries), entry_key_compare);
	qsort(old->entries, old->entry_count, sizeof(*old->entries), entry_key_compare);
	while (i < now->entry_count || k < old->entry_count) {
		int order = (i == now->entry_count) ? 1 : (k == old->entry_count) ? -1 :
			entry_key_compare(&now->entries[i], &old->entries[k]);
		delta_t d = { NULL, 0 };

		if (order >= 0) {
			d.entry = &old->entries[k];
			d.bytes -= (int64_t)old->entries[k++].size;
		}
		if (order <= 0) {
			d.entry = &now->entries[i];
			d.bytes += (int64_t)now->entries[i++].size;
		}
		if (d.bytes != 0)
			deltas[count++] = d;
	}
	qsort(deltas, count, sizeof(*deltas), delta_compare);

	printf("%s against %s\n", now->path, old->path);
	if (count == 0u)
		printf("the same sizes\n");
	for (int z = 0; z < ZONE_COUNT; z++) {
		uint32_t shown = 0;
		uint32_t changed = 0;

		for (size_t n = 0; n < count; n++)
			changed += (deltas[n].entry->zone == (zone_t)z);
		if (changed == 0u)
			continue;
		printf("%s: %+" PRId64 " bytes, from %" PRIu32 " to %" PRIu32 "\n", ZONES[z].name,
			(int64_t)now->total[z] - (int64_t)old->total[z], old->total[z], now->total[z]);
		for (size_t n = 0; n < count; n++) {
			const entry_t *e = deltas[n].entry;
			char bytes[24];

			if (e->zone != (zone_t)z || (top != 0u && shown == top))
				continue;
			snprintf(bytes, sizeof(bytes), "%+" PRId64, deltas[n].bytes);
			line_print(stdout, bytes, e);
			shown++;
		}
		if (changed > shown)
			printf("    ... %" PRIu32 " more (--top 0 lists them all)\n", changed - shown);
	}
	free(deltas);
	return true;
}

// --- the budgets ---

static bool budget_check(const report_t *r, zone_t zone) {
	uint32_t budget = r->budget[zone];
	uint32_t shown = 0;

	if (!r->budgeted[zone])
		return true;
	if (r->unnamed_count > 0u) {
		char start[64];

		snprintf(start, sizeof(start), "satsym: warning: %s's budget: ", ZONES[zone].name);
		unnamed_print(stderr, r, zone, start);
	}
	if (r->total[zone] <= budget)
		return true;
	fprintf(stderr, "satsym: error: %s: %s holds %" PRIu32 " bytes, %" PRIu32 " over its budget of %" PRIu32
		". The biggest:\n", r->path, ZONES[zone].name, r->total[zone], r->total[zone] - budget, budget);
	for (size_t i = 0; i < r->entry_count && shown < TOP_BUDGET; i++) {
		const entry_t *e = &r->entries[i];

		if (e->zone == zone) {
			entry_print(stderr, e);
			shown++;
		}
	}
	return false;
}

// --- the command ---

void size_usage(void) {
	fprintf(stderr, "       satsym size <elf> [--assets <list>] [--budget <memory>=<bytes>[K|M]]... [--top <n>]\n");
	fprintf(stderr, "              [--diff <older elf>] [--tsv] [--quiet]\n");
	fprintf(stderr, "              <memory>: ");
	for (int z = 0, first = 1; z < ZONE_COUNT; z++) {
		if (ZONES[z].budget) {
			fprintf(stderr, "%s%s", first ? "" : ", ", ZONES[z].name);
			first = 0;
		}
	}
	fprintf(stderr, "\n");
}

int size_command(int argc, char **argv) {
	const char *elf_path = NULL;
	const char *old_path = NULL;
	const char *manifest = NULL;
	uint32_t top = TOP_DEFAULT;
	bool tsv = false, quiet = false;
	report_t given;			// the command's budgets, which win over the manifest's
	report_t now, old;
	int result = SIZE_ERROR;
	bool wrong = false;

	memset(&given, 0, sizeof(given));
	for (int i = 0; i < argc && !wrong; i++) {
		const char *value = (i + 1 < argc) ? argv[i + 1] : NULL;

		if (strcmp(argv[i], "--tsv") == 0) {
			tsv = true;
			continue;
		}
		if (strcmp(argv[i], "--quiet") == 0) {
			quiet = true;
			continue;
		}
		if (argv[i][0] != '-') {
			wrong = (elf_path != NULL);
			elf_path = argv[i];
			continue;
		}
		if (value == NULL) {
			wrong = true;
		} else if (strcmp(argv[i], "--diff") == 0) {
			old_path = value;
		} else if (strcmp(argv[i], "--assets") == 0) {
			manifest = value;
		} else if (strcmp(argv[i], "--budget") == 0) {
			wrong = !budget_read(&given, value);
		} else if (strcmp(argv[i], "--top") == 0) {
			char *stop;

			top = (uint32_t)strtoul(value, &stop, 10);
			wrong = (value[0] < '0' || value[0] > '9' || *stop != '\0');
		} else {
			wrong = true;
		}
		i++;
	}
	if (wrong || elf_path == NULL) {
		fprintf(stderr, "usage:\n");
		size_usage();
		return SIZE_USAGE;
	}

	memset(&now, 0, sizeof(now));
	memset(&old, 0, sizeof(old));
	if (!report_make(&now, elf_path, manifest)) {
		fprintf(stderr, "satsym: error: %s: %s\n", elf_path, now.error);
		goto cleanup;
	}
	result = SIZE_OK;
	for (int z = 0; z < ZONE_COUNT; z++) {
		if (given.budgeted[z]) {
			now.budgeted[z] = true;
			now.budget[z] = given.budget[z];
		}
	}
	if (old_path == NULL && !tsv && !quiet && !report_print(&now, top)) {
		result = SIZE_ERROR;
		goto cleanup;
	}
	// After the report, so that what is over is the last thing said.
	fflush(stdout);
	for (int z = 0; z < ZONE_COUNT; z++) {
		if (!budget_check(&now, (zone_t)z))
			result = SIZE_ERROR;
	}
	if (old_path != NULL) {
		// The memories the manifest gives aren't compared: it is this build's, not the older one's.
		if (!report_make(&old, old_path, NULL)) {
			fprintf(stderr, "satsym: error: %s: %s\n", old_path, old.error);
			result = SIZE_ERROR;
			goto cleanup;
		}
		while (now.entry_count > 0u && now.entries[now.entry_count - 1u].zone > ZONE_OTHER) {
			now.entry_count--;
			free(now.entries[now.entry_count].name);
			free(now.entries[now.entry_count].file);
		}
		if (!difference_print(&now, &old, top))
			result = SIZE_ERROR;
	} else if (tsv) {
		tsv_print(&now);
	}

cleanup:
	report_free(&now);
	report_free(&old);
	return result;
}
