/**
 *    Name:         order.c
 *    Description:  satsym order: the functions a frame runs, in the order that misses the SH-2's cache least by a trace
 *                  of the frame (#703), as a section ordering file for ld.
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     29-12-2026 (0.2.0: the slave's traces, the overlays' functions and the caches' purges)
 *    Author:       Sebastian Toyos
 *
 *    satsym order <program.map> <trace>... --out <file> [--slave <trace>]... [--overlay <NAME> <file>]...
 *        [--master-weight <n>] [--slave-weight <n>] [--functions <n>] [--steps <n>] [--starts <n>]
 *
 *    The map is the one ld wrote for the program the trace is of. GCC gives each function a section of its own
 *    (-ffunction-sections, with LTO too), and the map has each one's name, address and size, which is all that is
 *    needed: another order is the same code at other addresses.
 *
 *    A trace is what one SH-2 read through its cache, in order: big-endian longwords, each the address of a longword,
 *    with bit 0 set for data and clear for an instruction fetch (sdk/tests/function_order.py writes them, from the
 *    emulator). A longword of 2 is a purge of the whole cache (CCR's CP, SH7604 hardware manual, 8.4.6): the lines
 *    are gone from then on. An access to a function's section moves with it; the rest stay where they are. The traces
 *    given alone are the master's, --slave's the slave's: each SH-2 has a cache of its own, so each trace is run in a
 *    cache of its own, from empty.
 *
 *    One order serves both CPUs, since a function lies at one address. What is made least is the sum of every trace's
 *    misses, each CPU's times its weight (1 and 1: a miss brings the same line by the same bus on either). Where the
 *    two CPUs want different orders, the weights say which one the frame waits for: a program whose slave is the late
 *    one gives --slave-weight 4, say. The misses printed are each trace's own, unweighted, so what one CPU pays for
 *    the other is seen.
 *
 *    --overlay names an overlay (saturn_add_overlay) that was in its region all through the traces, and the file its
 *    functions' order goes to, for that saturn_add_overlay's FUNCTION_ORDER. An overlay's functions stay in its
 *    section, the program's in .text. Two overlays of one region can't be in at once, and naming both is an error;
 *    the functions of the others aren't known, and their accesses stay where they are.
 *
 *    The cache is simulated whole: 4 KB in 64 sets of 4 lines of 16 bytes, the least recently used line replaced,
 *    code and data together (SH7604 hardware manual, section 8). A write that misses brings no line in (8.4.2), so
 *    writes aren't in the trace. The search starts from the functions by use, moves one or swaps two at a time and
 *    keeps what misses no more than before. It uses its own numbers for chance, so the same map and traces give the
 *    same file on every machine.
 */

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "order.h"

#define CACHE_SETS		64u
#define CACHE_WAYS		4u
#define CACHE_LINE_SHIFT	4

// ld puts a function's section on the 4 bytes GCC asks for; one that asks for more isn't moved (map_read).
#define SECTION_ALIGN		4u

#define SECTION_PREFIX		".text."
// An overlay's (saturn.cmake's --prefix-alloc-sections): .overlay.<NAME>.text.<function>
#define OVERLAY_PREFIX		".overlay."
#define MAP_START		"Linker script and memory map"

#define ACCESS_DATA		1u
#define ACCESS_PURGE		2u
#define FIXED			UINT32_MAX
#define PURGE			(UINT32_MAX - 1u)

// The program and its overlays: the groups a function's section moves within. A program has few regions (#1119).
#define GROUPS_MAX		17u
#define PREFIX_SIZE		32u

// 40 functions are 98 % of what libmic3d's frames read; a program of its own with more says so. 6000 steps from each
// start: past them a start gains under 1 % more.
#define DEFAULT_FUNCTIONS	40u
#define DEFAULT_STEPS		6000u
#define DEFAULT_STARTS		4u

typedef struct section {
	char *name;		// whole, with .text.
	uint32_t address;
	uint32_t size;
	uint32_t uses;
	uint32_t group;		// 0 the program, 1 on the overlays
	bool aligned;		// a fill before it: it asked for more than SECTION_ALIGN
} section_t;

typedef struct group {
	char prefix[PREFIX_SIZE];	// its sections' names begin with it
	const char *name;		// the overlay's, NULL for the program
	const char *out;		// its order's file
	uint32_t start;			// where its first function's section is
} group_t;

typedef struct access {
	uint32_t section;	// or FIXED
	uint32_t offset;	// in the section, or the address
	bool data;
} access_t;

typedef struct trace {
	const char *path;
	access_t *accesses;
	size_t count;
	bool slave;
	uint32_t weight;
} trace_t;

typedef struct order {
	section_t *sections;
	uint32_t section_count;
	group_t groups[GROUPS_MAX];
	uint32_t group_count;
	trace_t *traces;
	uint32_t trace_count;
	uint32_t *bases;	// each section's address in the order being tried
} order_t;

void order_usage(void)
{
	fprintf(stderr, "       satsym order <map> <trace>... --out <file> [--slave <trace>]... [--overlay <NAME> <file>]...\n"
		"           [--master-weight <n>] [--slave-weight <n>] [--functions <n>] [--steps <n>] [--starts <n>]\n");
}

static bool file_read(const char *path, uint8_t **out, size_t *size)
{
	FILE *f = fopen(path, "rb");
	size_t room = 0;

	*out = NULL;
	*size = 0;
	if (f == NULL) {
		fprintf(stderr, "satsym: error: cannot open %s\n", path);
		return false;
	}
	for (;;) {
		uint8_t *more;
		size_t got;

		if (*size == room) {
			room = room == 0 ? 1u << 20 : room * 2;
			more = realloc(*out, room + 1);
			if (more == NULL) {
				fprintf(stderr, "satsym: error: no memory for %s\n", path);
				fclose(f);
				return false;
			}
			*out = more;
		}
		got = fread(*out + *size, 1, room - *size, f);
		*size += got;
		if (got == 0)
			break;
	}
	if (ferror(f)) {
		fprintf(stderr, "satsym: error: cannot read %s\n", path);
		fclose(f);
		return false;
	}
	fclose(f);
	(*out)[*size] = '\0';
	return true;
}

// ---------- The map ----------

static int section_compare(const void *a, const void *b)
{
	const section_t *x = a;
	const section_t *y = b;

	return x->address < y->address ? -1 : x->address > y->address;
}

// The group whose sections' names begin as name does, or group_count.
static uint32_t group_of(const order_t *order, const char *name)
{
	uint32_t g = 0;

	while (g < order->group_count && strncmp(name, order->groups[g].prefix, strlen(order->groups[g].prefix)) != 0)
		g++;
	return g;
}

// The input sections .text.<function> of the link, and the named overlays' .overlay.<NAME>.text.<function>. A line of
// the map is " <section> <address> <size> <object>", the numbers on the next one when the name is long. The ones the
// link left out are before MAP_START.
static bool map_read(const char *path, order_t *order)
{
	uint8_t *text;
	size_t size;
	char *at;
	bool filled = false;
	uint32_t room = 0;

	if (!file_read(path, &text, &size)) {
		free(text);
		return false;
	}
	at = strstr((char *)text, MAP_START);
	if (at == NULL) {
		fprintf(stderr, "satsym: error: %s is not a map of ld's\n", path);
		free(text);
		return false;
	}
	while ((at = strchr(at, '\n')) != NULL) {
		char *name;
		char *end;
		char *stop;
		unsigned long address;
		unsigned long bytes;

		at++;
		if (strncmp(at, " *fill*", 7) == 0) {
			filled = true;
			continue;
		}
		const uint32_t group = at[0] == ' ' ? group_of(order, at + 1) : order->group_count;

		if (group == order->group_count) {
			// Any other input section ends what the fill was for
			if (at[0] == ' ' && (at[1] == '.' || at[1] == '*'))
				filled = false;
			continue;
		}
		name = at + 1;
		end = name + strcspn(name, " \t\r\n");
		address = strtoul(end, &stop, 16);
		if (stop == end)
			continue;
		bytes = strtoul(stop, &stop, 16);
		if (address == 0 || bytes == 0 || address > UINT32_MAX || bytes > UINT32_MAX)
			continue;
		if (order->section_count == room) {
			section_t *more;

			room = room == 0 ? 256 : room * 2;
			more = realloc(order->sections, room * sizeof(section_t));
			if (more == NULL)
				goto nomem;
			order->sections = more;
		}
		section_t *section = &order->sections[order->section_count];

		section->name = malloc((size_t)(end - name) + 1);
		if (section->name == NULL)
			goto nomem;
		memcpy(section->name, name, (size_t)(end - name));
		section->name[end - name] = '\0';
		section->address = (uint32_t)address;
		section->size = (uint32_t)bytes;
		section->uses = 0;
		section->group = group;
		section->aligned = filled;
		order->section_count++;
		filled = false;
		at = stop;
	}
	free(text);
	if (order->section_count == 0) {
		fprintf(stderr, "satsym: error: %s has no " SECTION_PREFIX " section\n", path);
		return false;
	}
	qsort(order->sections, order->section_count, sizeof(section_t), section_compare);
	for (uint32_t g = 0; g < order->group_count; g++)
		order->groups[g].start = FIXED;
	for (uint32_t i = 0; i < order->section_count; i++) {
		const section_t *s = &order->sections[i];
		group_t *g = &order->groups[s->group];

		if (g->start == FIXED)
			g->start = s->address;
		// Two overlays of one region lie on each other: only one was in.
		if (i > 0 && s->address - order->sections[i - 1].address < order->sections[i - 1].size) {
			fprintf(stderr, "satsym: error: %s: %s and %s are at the same addresses: two overlays of one region "
				"aren't in at once, name the one the traces ran\n", path, order->sections[i - 1].name, s->name);
			return false;
		}
	}
	for (uint32_t g = 1; g < order->group_count; g++) {
		if (order->groups[g].start == FIXED) {
			fprintf(stderr, "satsym: error: %s has no %s section: no overlay %s of this program, or it has no function\n",
				path, order->groups[g].prefix, order->groups[g].name);
			return false;
		}
	}
	return true;
nomem:
	fprintf(stderr, "satsym: error: no memory for %s\n", path);
	free(text);
	return false;
}

// ---------- The traces ----------

static uint32_t section_find(const order_t *order, uint32_t address)
{
	uint32_t low = 0;
	uint32_t high = order->section_count;

	while (low < high) {
		const uint32_t middle = low + (high - low) / 2;

		if (order->sections[middle].address <= address)
			low = middle + 1;
		else
			high = middle;
	}
	if (low == 0 || address - order->sections[low - 1].address >= order->sections[low - 1].size)
		return FIXED;
	return low - 1;
}

static bool trace_read(order_t *order, trace_t *trace, const char *path)
{
	uint8_t *bytes;
	size_t size;

	trace->path = path;
	if (!file_read(path, &bytes, &size)) {
		free(bytes);
		return false;
	}
	trace->count = size / 4;
	trace->accesses = malloc((trace->count > 0 ? trace->count : 1) * sizeof(access_t));
	if (size == 0 || size % 4 != 0 || trace->accesses == NULL) {
		fprintf(stderr, "satsym: error: %s: %s\n", path, trace->accesses == NULL ? "no memory" : "not a trace");
		free(bytes);
		return false;
	}
	for (size_t i = 0; i < trace->count; i++) {
		const uint8_t *b = &bytes[i * 4];
		const uint32_t word = (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
		const uint32_t address = word & ~3u;
		access_t *access = &trace->accesses[i];

		access->data = (word & ACCESS_DATA) != 0;
		access->section = (word & ACCESS_PURGE) != 0 ? PURGE : section_find(order, address);
		access->offset = address;
		if (access->section != FIXED && access->section != PURGE) {
			access->offset -= order->sections[access->section].address;
			order->sections[access->section].uses += trace->weight;
		}
	}
	free(bytes);
	return true;
}

// ---------- The cache ----------

static void misses_count(const order_t *order, const trace_t *trace, uint32_t *fetches, uint32_t *reads)
{
	uint32_t lines[CACHE_SETS][CACHE_WAYS];	// each set's, the last used first
	uint32_t held[CACHE_SETS] = { 0 };
	uint32_t missed[2] = { 0, 0 };

	for (size_t i = 0; i < trace->count; i++) {
		const access_t *access = &trace->accesses[i];

		if (access->section == PURGE) {
			memset(held, 0, sizeof(held));
			continue;
		}

		const uint32_t base = access->section == FIXED ? 0 : order->bases[access->section];
		const uint32_t line = (base + access->offset) >> CACHE_LINE_SHIFT;
		const uint32_t set = line % CACHE_SETS;
		uint32_t *const in = lines[set];
		uint32_t way = 0;

		while (way < held[set] && in[way] != line)
			way++;
		if (way == held[set]) {
			missed[access->data]++;
			if (held[set] < CACHE_WAYS)
				held[set]++;
			else
				way = CACHE_WAYS - 1;
		}
		for (; way > 0; way--)
			in[way] = in[way - 1];
		in[0] = line;
	}
	*fetches = missed[0];
	*reads = missed[1];
}

static uint64_t misses_total(const order_t *order)
{
	uint64_t total = 0;

	for (uint32_t t = 0; t < order->trace_count; t++) {
		uint32_t fetches;
		uint32_t reads;

		misses_count(order, &order->traces[t], &fetches, &reads);
		total += ((uint64_t)fetches + reads) * order->traces[t].weight;
	}
	return total;
}

// ---------- The search ----------

static uint64_t chance;

static uint32_t chance_below(uint32_t limit)
{
	// Knuth's linear congruential generator for 64 bits; its high bits
	chance = chance * 6364136223846793005u + 1442695040888963407u;
	return (uint32_t)((chance >> 33) % limit);
}

static void order_lay(order_t *order, const uint32_t *list, uint32_t count)
{
	uint32_t at[GROUPS_MAX];

	for (uint32_t g = 0; g < order->group_count; g++)
		at[g] = order->groups[g].start;
	// The list's functions of each group follow each other from the group's start, whatever lies between them in it.
	for (uint32_t i = 0; i < count; i++) {
		const section_t *section = &order->sections[list[i]];

		order->bases[list[i]] = at[section->group];
		at[section->group] += (section->size + SECTION_ALIGN - 1) & ~(SECTION_ALIGN - 1);
	}
}

// Improves list in place; returns its misses. The functions not in it stay where the map has them: the frame hardly
// runs them, and where they end up isn't known until the link.
static uint64_t order_climb(order_t *order, uint32_t *list, uint32_t *tried, uint32_t count, uint32_t steps, uint32_t seed)
{
	uint64_t best;

	chance = seed;
	order_lay(order, list, count);
	best = misses_total(order);
	for (uint32_t step = 0; step < steps && count > 1; step++) {
		const uint32_t from = chance_below(count);
		const uint32_t to = chance_below(count);
		uint64_t misses;

		if (from == to)
			continue;
		memcpy(tried, list, count * sizeof(uint32_t));
		if (chance_below(2) != 0) {
			tried[from] = list[to];
			tried[to] = list[from];
		} else {
			memmove(&tried[from], &tried[from + 1], (count - 1 - from) * sizeof(uint32_t));
			memmove(&tried[to + 1], &tried[to], (count - 1 - to) * sizeof(uint32_t));
			tried[to] = list[from];
		}
		order_lay(order, tried, count);
		misses = misses_total(order);
		if (misses <= best) {
			best = misses;
			memcpy(list, tried, count * sizeof(uint32_t));
		}
	}
	order_lay(order, list, count);
	return best;
}

static const section_t *uses_sections;

static int uses_compare(const void *a, const void *b)
{
	const uint32_t x = *(const uint32_t *)a;
	const uint32_t y = *(const uint32_t *)b;

	if (uses_sections[x].uses != uses_sections[y].uses)
		return uses_sections[x].uses > uses_sections[y].uses ? -1 : 1;
	return x < y ? -1 : x > y;
}

// ---------- The command ----------

// How much of a section's name is the function's: GCC ends the names of the copies it makes in a count of them
// (.constprop.0, .lto_priv.12), which another function can change, so the file has a * in the count's place unless two
// functions of the program differ only in it.
static size_t name_stem(const order_t *order, const section_t *section)
{
	size_t stem = strlen(section->name);
	uint32_t same = 0;

	while (stem > 0 && section->name[stem - 1] >= '0' && section->name[stem - 1] <= '9')
		stem--;
	if (section->name[stem] == '\0' || stem <= strlen(order->groups[section->group].prefix)
		|| section->name[stem - 1] != '.')
		return 0;
	for (uint32_t i = 0; i < order->section_count; i++)
		same += strncmp(order->sections[i].name, section->name, stem) == 0;
	return same == 1 ? stem : 0;
}

static void pattern_write(const order_t *order, FILE *f, const section_t *section)
{
	const size_t stem = name_stem(order, section);

	if (stem > 0)
		fprintf(f, "  *(%.*s*)\n", (int)stem, section->name);
	else
		fprintf(f, "  *(%s)\n", section->name);
}

// The program's order is a section ordering file for ld's .text; an overlay's is the lines saturn.cmake puts in its
// overlay's section, before the rest of its .text.
static bool order_write(const order_t *order, uint32_t group, const uint32_t *list, uint32_t count)
{
	const char *path = order->groups[group].out;
	FILE *f = fopen(path, "wb");
	uint32_t written = 0;
	bool ok;

	if (f == NULL) {
		fprintf(stderr, "satsym: error: cannot write %s\n", path);
		return false;
	}
	fprintf(f, "/* Written by satsym order from a trace of the program (#703): make it again, don't edit it. */\n");
	// .text first: it begins with the program's entry, at the address the disc's boot jumps to
	if (group == 0)
		fprintf(f, ".text :\n{\n  *(.text)\n");
	for (uint32_t i = 0; i < count; i++) {
		if (order->sections[list[i]].group == group) {
			pattern_write(order, f, &order->sections[list[i]]);
			written++;
		}
	}
	if (group == 0)
		fprintf(f, "}\n");
	ok = ferror(f) == 0;
	if (fclose(f) != 0 || !ok) {
		fprintf(stderr, "satsym: error: cannot write %s\n", path);
		return false;
	}
	printf("%" PRIu32 " functions in %s\n", written, path);
	return true;
}

static bool number_parse(const char *text, uint32_t *out)
{
	char *stop;
	const unsigned long value = strtoul(text, &stop, 10);

	if (text[0] < '0' || text[0] > '9' || *stop != '\0' || value == 0 || value > 100000000ul)
		return false;
	*out = (uint32_t)value;
	return true;
}

static void misses_print(const order_t *order, const char *what)
{
	for (uint32_t t = 0; t < order->trace_count; t++) {
		uint32_t fetches;
		uint32_t reads;

		misses_count(order, &order->traces[t], &fetches, &reads);
		printf("%s  %s%s: %" PRIu32 " fetches and %" PRIu32 " reads miss, of %zu\n", what, order->traces[t].path,
			order->traces[t].slave ? " (slave)" : "", fetches, reads, order->traces[t].count);
	}
}

int order_command(int argc, char **argv)
{
	order_t order = { 0 };
	const char *map = NULL;
	const char *out = NULL;
	uint32_t master_weight = 1;
	uint32_t slave_weight = 1;
	uint32_t functions = DEFAULT_FUNCTIONS;
	uint32_t steps = DEFAULT_STEPS;
	uint32_t starts = DEFAULT_STARTS;
	uint32_t *by_use = NULL;
	uint32_t *list = NULL;
	uint32_t *tried = NULL;
	uint32_t *best = NULL;
	uint64_t least = UINT64_MAX;
	uint32_t count = 0;
	int code = 1;

	order.traces = calloc((size_t)argc + 1, sizeof(trace_t));
	if (order.traces == NULL)
		goto nomem;
	snprintf(order.groups[0].prefix, PREFIX_SIZE, "%s", SECTION_PREFIX);
	order.group_count = 1;
	for (int i = 0; i < argc; i++) {
		uint32_t *number = strcmp(argv[i], "--functions") == 0 ? &functions : strcmp(argv[i], "--steps") == 0 ? &steps :
			strcmp(argv[i], "--starts") == 0 ? &starts : strcmp(argv[i], "--master-weight") == 0 ? &master_weight :
			strcmp(argv[i], "--slave-weight") == 0 ? &slave_weight : NULL;

		if (number != NULL || strcmp(argv[i], "--out") == 0) {
			if (i + 1 >= argc || (number != NULL && !number_parse(argv[i + 1], number)))
				goto wrong;
			if (number == NULL)
				out = argv[i + 1];
			i++;
		} else if (strcmp(argv[i], "--slave") == 0) {
			if (i + 1 >= argc)
				goto wrong;
			order.traces[order.trace_count].slave = true;
			order.traces[order.trace_count++].path = argv[++i];
		} else if (strcmp(argv[i], "--overlay") == 0) {
			group_t *g = &order.groups[order.group_count];

			if (i + 2 >= argc || order.group_count == GROUPS_MAX
				|| snprintf(g->prefix, PREFIX_SIZE, OVERLAY_PREFIX "%s" SECTION_PREFIX, argv[i + 1]) >= (int)PREFIX_SIZE)
				goto wrong;
			g->name = argv[i + 1];
			g->out = argv[i + 2];
			order.group_count++;
			i += 2;
		} else if (argv[i][0] == '-') {
			goto wrong;
		} else if (map == NULL) {
			map = argv[i];
		} else {
			order.traces[order.trace_count++].path = argv[i];
		}
	}
	if (map == NULL || out == NULL || order.trace_count == 0)
		goto wrong;
	order.groups[0].out = out;
	for (uint32_t t = 0; t < order.trace_count; t++)
		order.traces[t].weight = order.traces[t].slave ? slave_weight : master_weight;

	if (!map_read(map, &order))
		goto done;
	for (uint32_t t = 0; t < order.trace_count; t++) {
		if (!trace_read(&order, &order.traces[t], order.traces[t].path))
			goto done;
	}

	order.bases = malloc(order.section_count * sizeof(uint32_t));
	by_use = malloc(order.section_count * sizeof(uint32_t));
	list = malloc(order.section_count * sizeof(uint32_t));
	tried = malloc(order.section_count * sizeof(uint32_t));
	best = malloc(order.section_count * sizeof(uint32_t));
	if (order.bases == NULL || by_use == NULL || list == NULL || tried == NULL || best == NULL)
		goto nomem;
	for (uint32_t i = 0; i < order.section_count; i++) {
		order.bases[i] = order.sections[i].address;
		if (order.sections[i].uses > 0 && !order.sections[i].aligned)
			by_use[count++] = i;
	}
	if (count == 0) {
		fprintf(stderr, "satsym: error: the traces run none of %s's functions\n", map);
		goto done;
	}
	uses_sections = order.sections;
	qsort(by_use, count, sizeof(uint32_t), uses_compare);
	count = count < functions ? count : functions;

	misses_print(&order, "as linked");
	for (uint32_t s = 1; s <= starts; s++) {
		uint64_t misses;

		memcpy(list, by_use, count * sizeof(uint32_t));
		for (uint32_t i = 0; i < order.section_count; i++)
			order.bases[i] = order.sections[i].address;
		misses = order_climb(&order, list, tried, count, steps, s);
		if (misses < least) {
			least = misses;
			memcpy(best, list, count * sizeof(uint32_t));
		}
	}
	for (uint32_t i = 0; i < order.section_count; i++)
		order.bases[i] = order.sections[i].address;
	order_lay(&order, best, count);
	misses_print(&order, "ordered  ");
	for (uint32_t g = 0; g < order.group_count; g++) {
		if (!order_write(&order, g, best, count))
			goto done;
	}
	code = 0;
	goto done;

wrong:
	fprintf(stderr, "usage:\n");
	order_usage();
	code = 2;
	goto done;
nomem:
	fprintf(stderr, "satsym: error: no memory\n");
done:
	for (uint32_t i = 0; i < order.section_count; i++)
		free(order.sections[i].name);
	for (uint32_t t = 0; order.traces != NULL && t < order.trace_count; t++)
		free(order.traces[t].accesses);
	free(order.sections);
	free(order.traces);
	free(order.bases);
	free(by_use);
	free(list);
	free(tried);
	free(best);
	return code;
}
