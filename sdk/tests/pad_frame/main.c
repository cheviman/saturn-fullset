/**
 *    Name:         main.c
 *    Description:  The field in which a loop's input_update() shows each press, with frames that don't take the same
 *                  before they read the pads (#998): sdk/tests/pad_frame.py presses at known fields and compares
 *    Version:      0.1.0
 *    Created:      23-12-2026
 *    Modified:     23-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The loop is a game's: the list and the registers synced, both waits, and what it still does before reading (its
 *    meter, a line of text), which is not the same every frame. Both waits end at VBLANK-OUT and the collection is
 *    whole a third of a millisecond later (318 to 383 us on the native, 23-12-2026; //? not measured on the console),
 *    so by that work the read finds this field's collection or the one before's. Each phase runs the loop with one
 *    work and one of the driver's two ways (smpc_peripheral_steady_set), and gives every change of the pad with the
 *    field it was seen in.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <input.h>

// A second for the first readings, and the fields of a phase
#define WARM_UP		60
#define PHASE_FIELDS	180
// The changes a phase can hold, over the one every 5 fields pad_frame.py makes
#define EDGES_MAX	64

// The work before the read, in microseconds. 1500 is well past the collection's end, 0 well before it.
#define LATE_US		1500
#define WORKS		7

typedef struct {
	const char *name;
	// The VBLANK-INs a frame takes
	uint32_t fields;
	bool steady;
	uint16_t work_us[WORKS];
} phase_t;

typedef struct {
	uint32_t field;
	input_buttons_t held;
} edge_t;

#define WORK_NONE	{ 0, 0, 0, 0, 0, 0, 0 }
#define WORK_LATE	{ LATE_US, LATE_US, LATE_US, LATE_US, LATE_US, LATE_US, LATE_US }
#define WORK_VARIED	{ 0, LATE_US, 0, 0, LATE_US, LATE_US, 0 }

static const phase_t _phases[] = {
	{ "early", 1, false, WORK_NONE },
	{ "late", 1, false, WORK_LATE },
	{ "varied", 1, false, WORK_VARIED },
	{ "varied_30", 2, false, WORK_VARIED },
	{ "steady_early", 1, true, WORK_NONE },
	{ "steady_late", 1, true, WORK_LATE },
	{ "steady_varied", 1, true, WORK_VARIED },
	{ "steady_varied_30", 2, true, WORK_VARIED }
};

#define PHASES		(sizeof(_phases) / sizeof(_phases[0]))

static volatile uint32_t _fields;
static vdp1_cmdt_t _list;
static edge_t _edges[EDGES_MAX];

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_frame_wait(void)
{
	vdp1_sync_cmdt_put(&_list, 1, 0);
	vdp1_sync_render();
	vdp1_sync();
	vdp2_sync();
	vdp1_sync_wait();
	vdp2_sync_wait();
}

static void
_work(uint32_t us)
{
	const uint32_t ticks = (us * cpu_frt_count_1ms_get()) / 1000;
	const uint32_t start = cpu_perf_count_get();

	while ((cpu_perf_count_get() - start) < ticks) {
	}
}

static void
_phase_run(const phase_t *phase)
{
	uint32_t edges = 0;
	uint32_t frames = 0;
	uint32_t readings = 0;
	input_buttons_t before = 0;

	smpc_peripheral_steady_set(phase->steady);
	// The way before's last collections go, and what is held by then is where the phase starts from
	for (uint32_t i = 0; i < 4; i++) {
		_frame_wait();
		(void)input_update();
	}

	const input_device_t *device = input_find(1, 0);

	before = (device != NULL) ? device->held : 0;

	const uint32_t first = _fields;

	while ((_fields - first) < PHASE_FIELDS) {
		for (uint32_t i = 0; i < phase->fields; i++) {
			_frame_wait();
		}
		_work(phase->work_us[frames % WORKS]);
		frames++;

		const uint32_t field = _fields;

		readings += input_update() ? 1 : 0;
		device = input_find(1, 0);

		const input_buttons_t held = (device != NULL) ? device->held : 0;

		if ((held != before) && (edges < EDGES_MAX)) {
			_edges[edges].field = field;
			_edges[edges].held = held;
			edges++;
		}
		before = held;
	}

	printf("phase %s step=%lu fields=%lu-%lu frames=%lu readings=%lu\n", phase->name, (unsigned long)phase->fields,
	    (unsigned long)first, (unsigned long)_fields, (unsigned long)frames, (unsigned long)readings);
	for (uint32_t i = 0; i < edges; i++) {
		printf("edge %lu %04x\n", (unsigned long)_edges[i].field, (unsigned int)_edges[i].held);
	}
}

void
main(void)
{
	cpu_perf_init();
	input_init();
	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp1_cmdt_end_set(&_list);

	for (uint32_t i = 0; i < WARM_UP; i++) {
		_frame_wait();
		(void)input_update();
	}

	// pad_frame.py puts its presses' frames in this count by the frame the line goes out in
	vdp2_sync();
	vdp2_sync_wait();
	printf("field %lu\n", (unsigned long)_fields);

	for (uint32_t i = 0; i < PHASES; i++) {
		_phase_run(&_phases[i]);
	}
	printf("pad_frame end\n");

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
