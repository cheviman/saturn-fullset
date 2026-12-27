/*
 *    Name:         main.c
 *    Description:  What the SCU DMA's indirect hold stops, what it made before holding, and when the DMA-illegal
 *                  interrupt rises (cheviman/saturn-chevoz#216; scu_dma_illegal's i-in holds the console). A level 2
 *                  indirect table of two entries: 64 KB from work RAM-H to VDP2 VRAM bank B0, whose last word is the
 *                  back screen's colour (yellow), then work RAM-H to work RAM-H, the pair the console holds.
 *                  The control runs first, by itself: the same table with a second entry across buses; it ends, with
 *                  the end interrupt's bit and no illegal one, and its text is printed. 5 s later the held table
 *                  starts. The master then runs a loop from its cache that only writes its SCI, and after it one read
 *                  through the bus. The slave watches for 2 s from DxGO: IST's DMA-illegal bit and the back word.
 *                  The screen then says it in one colour: magenta the table started (stays: the first entry was not
 *                  made and the slave does not run), yellow the first entry was made (stays: the slave does not run,
 *                  or can't reach VDP2), then the slave's: RED no illegal bit in 2 s; GREEN the illegal bit was up
 *                  before the first entry ended (it rises at DxGO); CYAN it rose after (when the engine gets there);
 *                  GREY the first entry never ended. The slave's colour stays 10 s, then blinks: the slave still
 *                  runs. WHITE: the master came back, the hold ended. With button A held when the
 *                  screen asks (not at power on, where the boot ROM takes it) the slave makes no SCU or B-bus access
 *                  and only says "hold slave quiet n" on the SCI, so that a slave stopped and a slave whose SCU reads
 *                  wait can be told apart (the console's second run).
 *    Version:      0.1.1
 *    Created:      26-12-2026
 *    Modified:     27-12-2026 (0.1.1: two fields after the slave's restart, before its first notification: one sent
 *                  while it starts is lost, cheviman/saturn-chevoz#191),
 *                  26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define VERSION			"SCU DMA HOLD 0.1.1"
#define PHYS(a)			((uint32_t)(a) & 0x07FFFFFFUL)
#define THRU(a)			((uint32_t)(a) | CPU_CACHE_THROUGH)
#define LEVEL_REG(l, r)		SCU((r) + ((uint32_t)(l) * 0x20))
#define IND_END			0x80000000UL

// VDP2 VRAM bank B0's two halves: the first entry writes all of the bank's last 64 KB.
#define V2_DEST			VDP2_VRAM(0x50000)
#define BACK_WORD		VDP2_VRAM(0x5FFFE)
#define FIRST_BYTES		0x10000
#define SECOND_BYTES		0x40

#define YELLOW			0x83FF
#define MAGENTA			0xFC1F
#define RED			0x801F
#define GREEN			0x83E0
#define CYAN			0xFFE0
#define GREY			0xB9CE
#define WHITE			0xFFFF
#define BLACK			0x8000

#define CACHED_LINES		20
// FRT phi/128: 2 s is 419,000 ticks, more than 16 bits: the overflow flag is counted.
#define WATCH_OVERFLOWS		7

static uint32_t _source[FIRST_BYTES / 4] __aligned(16);
static uint32_t _spare[SECOND_BYTES / 4] __aligned(16);
static uint32_t _table[6] __aligned(32);

static volatile uint32_t _go __uncached;
static volatile uint32_t _armed __uncached;
static volatile uint32_t _watched __uncached;	// the slave's verdict is in
static volatile uint32_t _ill_at __uncached;	// ticks + 1 of the first look that saw the bit; 0 never
static volatile uint32_t _made_at __uncached;	// and of the first entry's last word
static volatile uint32_t _held __uncached;	// the run is the held one, not the control
static volatile uint8_t _sci[3] __uncached;	// the master's SMR, BRR and SCR, which printf's device set
static volatile uint32_t _quiet __uncached;	// the slave makes no SCU or B-bus access (button A)

static inline void
_back(uint16_t colour)
{
	MEMORY_WRITE(16, BACK_WORD, colour);
}

static uint32_t
_ticks(uint32_t *overflows)
{
	if ((MEMORY_READ(8, CPU(FTCSR)) & 0x02) != 0) {
		MEMORY_WRITE(8, CPU(FTCSR), 0);
		(*overflows)++;
	}
	return (*overflows << 16) | cpu_frt_count_get();
}

static void
_table_make(bool held)
{
	volatile uint32_t * const t = (volatile uint32_t *)THRU(_table);

	t[0] = FIRST_BYTES;
	t[1] = PHYS(V2_DEST);
	t[2] = PHYS(_source);
	t[3] = SECOND_BYTES;
	t[4] = held ? PHYS(_spare) : PHYS(VDP2_VRAM(0x40000));
	t[5] = PHYS(_spare) | IND_END;

	MEMORY_WRITE(32, LEVEL_REG(2, D0EN), 0);
	MEMORY_WRITE(32, LEVEL_REG(2, D0R), 0);
	MEMORY_WRITE(32, LEVEL_REG(2, D0W), PHYS(_table));
	MEMORY_WRITE(32, LEVEL_REG(2, D0C), 0);
	// DxRA 4; DxWA 001B, 2 bytes: the B-bus (Table 3.3). The second entry's work RAM-H write is never made.
	MEMORY_WRITE(32, LEVEL_REG(2, D0AD), 0x101);
	MEMORY_WRITE(32, LEVEL_REG(2, D0MD), 0x01000007);
}

// A line on the SCI by the registers, already set up by the printf before: on-chip, so it needs no bus. SSR's TDRE is
// bit 7 (SH7604 manual 13.2.7).
static void __noinline
_sci_cached(const char *text, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++) {
		while ((MEMORY_READ(8, CPU(SSR)) & 0x80) == 0) {
		}
		MEMORY_WRITE(8, CPU(TDR), (uint8_t)text[i]);
		MEMORY_WRITE(8, CPU(SSR), (uint8_t)(MEMORY_READ(8, CPU(SSR)) & ~0x80));
	}
}

static void _slave_watch(void);

// Button A: whether the slave runs at all. Its own FRT, work RAM-H and its SCI, nothing through the SCU: a line each
// half second or so, 40 of them.
static void
_slave_quiet(void)
{
	char line[20] = "hold slave quiet ..\n";

	for (uint32_t beat = 1; beat <= 40; beat++) {
		uint32_t overflows = 0;

		cpu_frt_count_set(0);
		MEMORY_WRITE(8, CPU(FTCSR), 0);
		while ((overflows < 2) && (_go != 0)) {
			(void)_ticks(&overflows);
		}
		line[17] = (char)('0' + (beat / 10));
		line[18] = (char)('0' + (beat % 10));
		_sci_cached(line, 20);
	}
	for (;;) {
	}
}

// The slave: from the master's go, when the illegal bit and the first entry's end are first seen. One entry for both
// runs: cpu_frt_init turns off the input capture interrupt that would call it again.
static void
_slave_entry(void)
{
	cpu_frt_init(CPU_FRT_CLOCK_DIV_128);
	// The slave's own SCI as the master's: SCR off while SMR and BRR change (SH7604 manual 13.3).
	MEMORY_WRITE(8, CPU(SCR), 0);
	MEMORY_WRITE(8, CPU(SMR), _sci[0]);
	MEMORY_WRITE(8, CPU(BRR), _sci[1]);
	cpu_frt_count_set(0);
	while (cpu_frt_count_get() < 64) {
	}
	MEMORY_WRITE(8, CPU(SCR), _sci[2]);
	_sci_cached("hold slave ready\n", 17);
	for (;;) {
		_armed = 1;
		while (_go == 0) {
		}
		if ((_quiet != 0) && (_held != 0)) {
			_slave_quiet();
		}
		_slave_watch();
		while (_go != 0) {
		}
	}
}

static void
_slave_watch(void)
{
	uint32_t overflows = 0;
	uint32_t ill_at = 0;
	uint32_t made_at = 0;

	if (_held != 0) {
		_sci_cached("hold slave go\n", 14);
	}
	cpu_frt_count_set(0);
	MEMORY_WRITE(8, CPU(FTCSR), 0);
	while (overflows < WATCH_OVERFLOWS) {
		const uint32_t now = _ticks(&overflows) + 1;

		if ((ill_at == 0) && ((MEMORY_READ(32, SCU(IST)) & SCU_IC_IST_DMA_ILLEGAL) != 0)) {
			ill_at = now;
		}
		if ((made_at == 0) && (MEMORY_READ(16, BACK_WORD) == YELLOW)) {
			made_at = now;
		}
	}
	_ill_at = ill_at;
	_made_at = made_at;
	_watched = 1;

	if (_held == 0) {
		return;
	}
	// The same poll saw both: the bit was not up any later than the entry's end.
	const uint16_t verdict = (made_at == 0) ? GREY : (ill_at == 0) ? RED : (ill_at < made_at) ? GREEN : CYAN;

	char line[48];

	_back(verdict);
	_sci_cached(line, (uint32_t)snprintf(line, sizeof(line), "hold slave ill %lu made %lu\n",
	    (unsigned long)ill_at, (unsigned long)made_at));

	uint32_t beat = 0;

	for (;;) {
		overflows = 0;
		cpu_frt_count_set(0);
		MEMORY_WRITE(8, CPU(FTCSR), 0);
		// About 10 s the first time, then half a second each.
		while (overflows < ((beat == 0) ? 32 : 2)) {
			(void)_ticks(&overflows);
		}
		beat++;
		if (MEMORY_READ(16, BACK_WORD) != WHITE) {
			_back(((beat & 1) != 0) ? BLACK : verdict);
		}
		if (beat <= 40) {
			_sci_cached(line, (uint32_t)snprintf(line, sizeof(line), "hold slave alive %lu\n",
			    (unsigned long)beat));
		}
	}
}

// The master after DxGO: from the cache only, then one read through the bus. The text is on the stack and read once
// before, so its lines are in the cache.
static uint32_t __noinline
_after_go(bool start)
{
	char line[16] = "hold cached ..\n";

	if (start) {
		MEMORY_WRITE(32, LEVEL_REG(2, D0EN), 0x101);
	}
	for (uint32_t i = 0; i < CACHED_LINES; i++) {
		line[12] = (char)('0' + (i / 10));
		line[13] = (char)('0' + (i % 10));
		_sci_cached(line, start ? 15 : 0);
	}
	return MEMORY_READ(32, THRU(_table));
}

static void
_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// One run: the slave armed, the table started. Returns when the master has the bus again.
static void
_run(bool held)
{
	_held = held ? 1 : 0;
	_armed = 0;
	_go = 0;
	_watched = 0;
	if (!held) {
		cpu_dual_slave_notify();
	}
	while (_armed == 0) {
	}
	_table_make(held);
	_back(MAGENTA);
	MEMORY_WRITE(32, SCU(IST), 0);
	// The master's code and stack of _after_go in its cache, before the start.
	(void)_after_go(false);
	_go = 1;
	(void)_after_go(true);
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "\x1b[3;1Hcontrol: running");
	_show();

	for (uint32_t i = 0; i < (FIRST_BYTES / 4); i++) {
		_source[i] = (YELLOW << 16) | YELLOW;
	}
	// The source is read by the SCU from memory: the cache writes through, so it is there.
	// Button A held in the first 3 s: the quiet slave.
	smpc_peripheral_digital_t digital;

	dbgio_printf("\x1b[4;1Hhold A now: slave with no SCU access");
	_show();
	_quiet = 0;
	for (uint32_t field = 0; field < 180; field++) {
		(void)smpc_peripheral_process();
		smpc_peripheral_digital_port(1, &digital);
		if (digital.held.button.a) {
			_quiet = 1;
		}
		vdp2_sync();
		vdp2_sync_wait();
	}
	dbgio_printf("\x1b[4;1H%s", (_quiet != 0) ? "slave: quiet (A)                    " :
	    "slave: watches the SCU              ");

	(void)printf("hold start\n");
	_sci[0] = MEMORY_READ(8, CPU(SMR));
	_sci[1] = MEMORY_READ(8, CPU(BRR));
	_sci[2] = MEMORY_READ(8, CPU(SCR));
	cpu_dual_comm_mode_set(CPU_DUAL_ENTRY_ICI);
	// The slave starts again: a notification before its FRT is set up is lost (cpu_frt_init clears FTCSR's ICF).
	_show();
	_show();
	cpu_dual_slave_set(_slave_entry);

	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(15);
	_run(false);
	while (_watched == 0) {
	}

	const uint32_t ist = MEMORY_READ(32, SCU(IST));
	const bool ok = ((ist & SCU_IC_IST_LEVEL_2_DMA_END) != 0) && ((ist & SCU_IC_IST_DMA_ILLEGAL) == 0) &&
	    (_ill_at == 0) && (_made_at != 0);
	const uint32_t made = _made_at;

	scu_ic_mask_set(scu_mask);
	cpu_intc_mask_set(cpu_mask);
	_back(BLACK);
	dbgio_printf("\x1b[3;1Hcontrol (second entry legal): %s", ok ? "OK    " : "FAIL  ");
	dbgio_printf("\x1b[5;1H end %u illegal %u entry 1 seen at %lu", ((ist & SCU_IC_IST_LEVEL_2_DMA_END) != 0) ? 1 : 0,
	    (_ill_at != 0) ? 1 : 0, (unsigned long)made);
	dbgio_printf("\x1b[6;1Hheld table in 5 s. Then the back:");
	dbgio_printf("\x1b[7;1H magenta/yellow stays: slave stopped");
	dbgio_printf("\x1b[8;1H RED no illegal  GREEN at DxGO");
	dbgio_printf("\x1b[9;1H CYAN at the engine  GREY no entry 1");
	dbgio_printf("\x1b[10;1H blinks: slave runs. WHITE: hold ended");
	_show();
	(void)printf("hold control %s ist %lu made %lu\n", ok ? "OK" : "FAIL", (unsigned long)ist, (unsigned long)made);
	vdp2_tvmd_vblank_in_next_wait(300);

	// The text is up: from here nothing syncs the screen again.
	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(15);
	_run(true);

	// Only a master that got its bus back comes here.
	_back(WHITE);
	(void)printf("hold ended\n");
	for (;;) {
	}
}

void
user_init(void)
{
	smpc_peripheral_init();

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_WORD, RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
