/**
 *    Name:         main.c
 *    Description:  The test program of #1199: with TVMD's DISP at 0 the V blank is told by the V counter, which a read
 *                  of EXTEN latches, and with a Stunner plugged in EXTEN's EXLTEN is at 1. It waits three fields and
 *                  reads past the disc's end with EXLTEN at 0 and at 1, and leaves a shot not yet taken across a wait.
 *                  The shot is Janus's own note of TVSTAT's EXLTFG, set here: no gun is needed. Each wait is bounded by
 *                  the FRT before Janus's own, which has no bound, is asked for, so that a disc whose fields don't pass
 *                  says so instead of hanging. sdk/tests/vblank_exlten.py reads what it writes to its debug port:
 *                    "wait <exlten> seen=<0|1> ticks=<FRT ticks of 3 fields> exlten=<EXTEN's bit after it>"
 *                    "read <exlten> result=<cd_block_sector_read()'s> fields=<V-blank-ins it took>"
 *                    "shot latched=<0|1> same=<0|1> again=<0|1>"
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/* The byte port the native emulator's --mednafen-debug writes to a file (sdk/tests/isr_setters/main.c's) */
#define MEDNAFEN_DEBUG_PORT (0x22100001UL)
#define LINE_SIZE (128)

/* The lead-out in the TOC, its last entry, and an entry's address bits (cd_read_end's) */
#define TOC_LEAD_OUT (CD_BLOCK_TOC_ENTRIES - 1)
#define TOC_FAD_MASK (0x00FFFFFFUL)

#define WAIT_FIELDS (3)
/* Where the bounded wait gives up, in FRT ticks of 8 cycles: a field is 263 lines of 1708 cycles, 56150 ticks, so
 * some 8 fields */
#define WAIT_LIMIT_TICKS (450000UL)

static volatile uint32_t _vblank_ins;

static void
_print(const char *text)
{
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
}

static void
_vblank_in(void *work __unused)
{
	_vblank_ins++;
}

/* `count` fields by vdp2_tvmd_vblank_get(), from the next V blank's start, and their time; false past the limit */
static bool
_fields_bounded(uint32_t count, uint32_t *ticks)
{
	uint16_t last = cpu_frt_count_get();
	uint32_t total = 0;
	uint32_t from = 0;
	uint32_t seen = 0;
	bool was = vdp2_tvmd_vblank_get();

	while (seen <= count) {
		const bool is = vdp2_tvmd_vblank_get();
		const uint16_t now = cpu_frt_count_get();

		total += (uint16_t)(now - last);
		last = now;

		if (is && !was) {
			if (seen == 0) {
				from = total;
			}
			seen++;
		}
		was = is;

		if (total >= WAIT_LIMIT_TICKS) {
			return false;
		}
	}

	*ticks = total - from;

	return true;
}

static bool
_wait_case(bool exlten)
{
	volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

	vdp2_tvmd_external_latch_set(exlten);

	uint32_t ticks = 0;
	const bool seen = _fields_bounded(WAIT_FIELDS, &ticks);

	if (seen) {
		vdp2_tvmd_vblank_in_next_wait(WAIT_FIELDS);
	}

	char line[LINE_SIZE];

	(void)snprintf(line, sizeof(line), "wait %i seen=%i ticks=%lu exlten=%i\n", exlten, seen, ticks,
	    (vdp2_ioregs->exten & VDP2_EXTEN_EXLTEN) != 0);
	_print(line);

	return seen;
}

static void
_read_case(bool exlten, fad_t fad)
{
	static uint8_t sector[CDFS_SECTOR_SIZE] __aligned(4);

	vdp2_tvmd_external_latch_set(exlten);

	const uint32_t from = _vblank_ins;
	const int result = cd_block_sector_read(fad, sector);
	const uint32_t fields = _vblank_ins - from;

	char line[LINE_SIZE];

	(void)snprintf(line, sizeof(line), "read %i result=%i fields=%lu\n", exlten, result, fields);
	_print(line);
}

static void
_shot_case(void)
{
	/* The counters of this latch stand for the gun's: the flag says they are a shot nobody has taken */
	vdp2_tvmd_external_latch_set(false);
	vdp2_tvmd_extern_latch();

	const uint16_t shot_hcnt = vdp2_tvmd_hcount_get();
	const uint16_t shot_vcnt = vdp2_tvmd_vcount_get();

	vdp2_tvmd_external_latch_set(true);
	__vdp2_tvstat_latched |= VDP2_TVSTAT_EXLTFG;

	uint32_t ticks = 0;

	(void)_fields_bounded(WAIT_FIELDS, &ticks);

	uint16_t hcnt = 0;
	uint16_t vcnt = 0;
	const bool latched = vdp2_tvmd_external_latch_get(&hcnt, &vcnt);
	const bool same = latched && (hcnt == shot_hcnt) && (vcnt == shot_vcnt);
	const bool again = vdp2_tvmd_external_latch_get(&hcnt, &vcnt);

	char line[LINE_SIZE];

	(void)snprintf(line, sizeof(line), "shot latched=%i same=%i again=%i\n", latched, same, again);
	_print(line);
}

int
main(void)
{
	cd_block_toc_t toc;
	const bool disc = (cd_block_init() == 0) && (cd_block_toc_get(&toc) == 0);

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_clear();
	vdp2_sync();
	vdp2_sync_wait();

	vdp_sync_vblank_in_set(_vblank_in, NULL);

	bool seen = _wait_case(false);
	seen = _wait_case(true) && seen;

	/* A read with no field to count never ends */
	if (disc && seen) {
		const fad_t end = toc.entries[TOC_LEAD_OUT] & TOC_FAD_MASK;

		_read_case(false, end);
		_read_case(true, end);
	}

	_shot_case();

	_print("done\n");

	while (true) {
	}
}

void
user_init(void)
{
	smpc_peripheral_init();
}
