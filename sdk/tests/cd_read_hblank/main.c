/**
 *    Name:         main.c
 *    Description:  How late an H-blank-in handler comes while a file is read in the background (#996). The handler
 *                  takes the FRT's count at every line, and its delay is how far that is from the lines' own grid; a
 *                  line whose interrupt found the one before still waiting is lost. First with no read, the control,
 *                  and then with one, its sectors copied by the DMAC and by the CPU. It reads the disc's own first
 *                  sectors, so it needs no file.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines, on the screen for a console and on the master's SCI for sdk/tests/cd_read_hblank.py, numbers decimal:
 *      "<name> <lines> <lost> <worst> <late> <sectors>"  the handler's calls inside the display, the lines lost
 *                  there, the worst delay in the CPU's cycles, the calls LATE_CYCLES late or more, and the read's
 *                  sectors taken meanwhile
 *      "done"
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#ifdef CD_READ_HBLANK_OLD
#define VERSION		"cd_read_hblank old 0.1.0 (#996)"
#else
#define VERSION		"cd_read_hblank 0.1.0 (#996)"
#endif

#define READ_FAD	(150U + 16U)
#define READ_SECTORS	200U
#define READ_BYTES	(READ_SECTORS * CDFS_SECTOR_SIZE)
// The fields of each part: the read of 200 sectors takes a 2x drive 80, and the seek.
#define PART_FIELDS	100U

// A line of the 320 dots modes is 427 dots of 4 CPU cycles, 1,708 (ST-058-R2's HCNT; the same clock makes both), and a
// tick of the FRT 8 cycles, so a line is 427 half ticks. The delays are kept in half ticks: 4 cycles.
#define LINE_HALVES	427U
#define HALF_CYCLES	4U
// The lines judged: inside the display, away from what the V blank's own handlers hold, which come with or without a
// read. Counted from the VBLANK-OUT.
#define LINE_FIRST	8U
#define LINE_LAST	210U
// A write of this line's register is still in its H blank until about here: 107 dots of 4 cycles, 427 less the 320
// that show.
#define LATE_CYCLES	428U

typedef struct part {
	const char *name;
	bool read;
	uint8_t copy;
} part_t;

// The first finds the lines' grid, and its figures say nothing
static const part_t _parts[] = {
	{ "grid", false, CD_READ_COPY_DMA },
	{ "none", false, CD_READ_COPY_DMA },
	{ "dmac", true, CD_READ_COPY_DMA },
	{ "cpu", true, CD_READ_COPY_CPU }
};

#define PARTS		(sizeof(_parts) / sizeof(*_parts))

static uint8_t _buffer[READ_BYTES] __aligned(4);

static volatile uint32_t _fields;

// The handler's own. into is the half ticks since the last line of the lines' grid began, and phases, in the first part
// alone, the calls at each of its places, from which the grid's own place comes.
static struct {
	bool on;
	uint16_t last;
	uint32_t into;
	uint32_t line;
	uint32_t lines;
	uint32_t lost;
	uint32_t worst;
	uint32_t late;
	uint32_t phases[LINE_HALVES];
} _h;

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_vblank_out(void *work __unused)
{
	_h.line = 0;
}

static void
_hblank_in(void)
{
	const uint16_t now = cpu_frt_count_get();
	uint32_t into = _h.into + (uint32_t)(uint16_t)(now - _h.last) * 2;
	uint32_t begun = 0;

	_h.last = now;
	while (into >= LINE_HALVES) {
		into -= LINE_HALVES;
		begun++;
	}
	_h.into = into;
	_h.line += begun;

	if (!_h.on || _h.line < LINE_FIRST || _h.line > LINE_LAST) {
		return;
	}

	// This call is the first of the lines begun since the last one: the SCU keeps one interrupt waiting, not two
	const uint32_t behind = (begun > 1) ? begun - 1 : 0;
	const uint32_t cycles = (into + behind * LINE_HALVES) * HALF_CYCLES;

	_h.lines++;
	_h.lost += behind;
	_h.phases[into]++;
	if (cycles > _h.worst) {
		_h.worst = cycles;
	}
	if (cycles >= LATE_CYCLES) {
		_h.late++;
	}
}

static void
_field_wait(void)
{
	const uint32_t field = _fields;

	while (_fields == field) {
	}
}

static void
_print(const char *line)
{
	printf("%s", line);
	dbgio_puts(line);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// The grid put where the lines are: at the first of the places of a part with no read, whose calls are nearly all
// together.
static void
_grid_place(void)
{
	uint32_t at = 0;

	for (uint32_t i = 0; i < LINE_HALVES; i++) {
		if (_h.phases[i] > _h.phases[at]) {
			at = i;
		}
	}
	// Back from there while calls still came
	while (_h.phases[(at + LINE_HALVES - 1) % LINE_HALVES] != 0) {
		at = (at + LINE_HALVES - 1) % LINE_HALVES;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(15);
	_h.into = (_h.into + LINE_HALVES - at) % LINE_HALVES;
	cpu_intc_mask_set(mask);
}

static void
_part(const part_t *part)
{
	static cd_read_t read;
	cd_read_config_t config = CD_READ_CONFIG_DEFAULT;
	cd_read_stats_t before;
	cd_read_stats_t after;
	char line[80];

	config.copy = part->copy;
	(void)cd_read_config_set(&config);

	_h.lines = 0;
	_h.lost = 0;
	_h.worst = 0;
	_h.late = 0;
	for (uint32_t i = 0; i < LINE_HALVES; i++) {
		_h.phases[i] = 0;
	}

	cd_read_stats_get(&before);
	if (part->read) {
		read = (cd_read_t){ .fad = READ_FAD, .length = READ_BYTES, .buffer = _buffer };
		(void)cd_read_start(&read);
	}
	_field_wait();
	_h.on = true;
	for (uint32_t i = 0; i < PART_FIELDS; i++) {
		cd_read_update();
		cd_read_idle();
		_field_wait();
	}
	_h.on = false;
	cd_read_stats_get(&after);
	if (part->read) {
		(void)cd_read_wait(&read, 0);
		cd_read_update();
	}

	snprintf(line, sizeof(line), "%s %lu %lu %lu %lu %lu\n", part->name, (unsigned long)_h.lines,
	    (unsigned long)_h.lost, (unsigned long)_h.worst, (unsigned long)_h.late,
	    (unsigned long)(after.sectors - before.sectors));
	_print(line);
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	_print(VERSION "\n");

	if (cd_block_init() != 0) {
		_print("no disc\ndone\n");
		while (true) {
		}
	}

	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp_sync_vblank_out_set(_vblank_out, NULL);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_HBLANK_IN, _hblank_in);
	scu_ic_mask_chg(~SCU_IC_MASK_HBLANK_IN, SCU_IC_MASK_NONE);

	for (uint32_t i = 0; i < PARTS; i++) {
		_part(&_parts[i]);
		if (i == 0) {
			_grid_place();
		}
	}

	_print("done\n");

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 3, 7));
}
