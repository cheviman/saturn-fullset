/*
 *    Name:         main.c
 *    Description:  The SCU DSP on a console, five pages of 8 s. Its programs are built here as words (tools/dsp's
 *                  dsp_isa.h has the fields, SCU User's Manual chapter 4) and driven through PPAF, PPD, PDA and PDD.
 *                  1. FRT ticks (phi/8) from the PPAF write to EX at 0: loops of 1,000 and 10,000 commands and DMAs of
 *                     64 and 256 long words each way with a JMP T0 wait (cheviman/saturn-chevoz#224), beside an SH-2
 *                     loop of 4,000 cycles as the method's control; and PPAF after END and others (#225).
 *                  2, 3. The DMA from data RAM to work RAM-H and VDP1 VRAM: what landed where at add 1, 2 and 4, and
 *                     where a second long word went, which is where WA0 was left (#214).
 *                  4. The same the other way, with work RAM-H, VDP1 VRAM, a RAM cartridge (A-bus CS0) and the CD
 *                     block's registers (CS2, read only) as sources at add 0, 1, 2 and 4 (#239).
 *                  5. A level's DMA and the DSP's together: whether the DSP's read sees the level's data (#255), and
 *                     DSTA read meanwhile (#277).
 *                  6. DSTA while two levels are at work, one started right after the other (the standby and interrupt
 *                     flags), and level 1 beside the DSP's DMA (#277).
 *                  A long word of the patterns is A0ii B0ii, its index ii in both halves: a half is shown as a or b
 *                  and the index, ".." one that nothing wrote, "??" anything else.
 *    Version:      0.2.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdio.h>
#include <string.h>

#define VERSION			"SCU DSP 0.2.0"

#define REG32(a)		(*(volatile uint32_t *)(a))
#define R_PPAF			REG32(0x25FE0080UL)
#define R_PPD			REG32(0x25FE0084UL)
#define R_PDA			REG32(0x25FE0088UL)
#define R_PDD			REG32(0x25FE008CUL)
#define R_DSTA			REG32(0x25FE007CUL)
#define D_R(n)			REG32(0x25FE0000UL + ((n) * 0x20UL))
#define D_W(n)			REG32(0x25FE0004UL + ((n) * 0x20UL))
#define D_C(n)			REG32(0x25FE0008UL + ((n) * 0x20UL))
#define D_AD(n)			REG32(0x25FE000CUL + ((n) * 0x20UL))
#define D_EN(n)			REG32(0x25FE0010UL + ((n) * 0x20UL))
#define D_MD(n)			REG32(0x25FE0014UL + ((n) * 0x20UL))

#define PPAF_LE			0x00008000UL
#define PPAF_EX			0x00010000UL
#define PPAF_ST			0x00020000UL
#define PPAF_T0			0x00800000UL

// The commands (dsp_isa.h).
#define W_NOP			0x00000000UL
#define W_BTM			0xE0000000UL
#define W_END			0xF0000000UL
#define W_ENDI			0xF8000000UL
#define W_MVI(dest, v)		(0x80000000UL | ((uint32_t)(dest) << 26) | ((uint32_t)(v) & 0x01FFFFFFUL))
#define W_D1(dest, v)		(0x00001000UL | ((uint32_t)(dest) << 8) | ((uint32_t)(v) & 0xFFUL))
#define W_JMP(a)		(0xD0000000UL | (a))
#define W_JMP_T0(a)		(0xD0000000UL | (1UL << 25) | (0x28UL << 19) | (a))
#define W_DMA(add, to_d0, ram, count) \
	(0xC0000000UL | ((uint32_t)(add) << 15) | ((uint32_t)(to_d0) << 12) | ((uint32_t)(ram) << 8) | ((count) & 0xFFUL))
#define W_HOLD			(1UL << 14)
#define W_COUNT_M3		((1UL << 13) | 3UL)	// the count from data RAM 3 at CT3

#define DEST_RA0		0x6
#define DEST_WA0		0x7
#define DEST_LOP		0xA
#define DEST_TOP		0xB
#define DEST_CT0		0xC
#define DEST_CT3		0xF

#define ADD_2			2	// the add code for the number 2: the next long word (jobs' transform.dsp)

#define VDP1_WRITE_AT		0x25C60000UL
#define VDP1_READ_AT		0x25C64000UL
#define VDP1_LEVEL_AT		0x25C50000UL
#define CART_AT			0x22400000UL
#define CART_ID			0x24FFFFFFUL
#define CS2_AT			0x25890018UL	// the CD block's CR1: read only

#define LINE			16
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)
#define PAGE_FIELDS		480
#define PAGES			6

#define PATTERN(i)		(0xA000B000UL | ((uint32_t)(i) << 16) | (uint32_t)(i))

// Work RAM-H the DSP reads and writes, through the cache-through address.
static uint32_t _hw_write[32] __aligned(16);
static uint32_t _hw_read[32] __aligned(16);
static uint32_t _hw_big[256] __aligned(16);
static uint32_t _level_source[0x10000 / 4] __aligned(16);

#define UNCACHED(p)		((volatile uint32_t *)((uint32_t)(p) | CPU_CACHE_THROUGH))
#define D0(a)			(((uint32_t)(a) & 0x07FFFFFFUL) >> 2)	// RA0 and WA0 count long words (p. 87)

// ---------- The DSP ----------

static void
_load(uint32_t at, const uint32_t *words, uint32_t count)
{
	R_PPAF = 0;
	R_PPAF = PPAF_LE | at;
	for (uint32_t i = 0; i < count; i++) {
		R_PPD = words[i];
	}
}

static void
_data_write(uint32_t bank, uint32_t at, uint32_t value)
{
	R_PDA = (bank << 6) | at;
	R_PDD = value;
}

static uint32_t
_data_read(uint32_t bank, uint32_t at)
{
	R_PDA = (bank << 6) | at;
	return R_PDD;
}

// Runs from pc and waits for EX to go to 0. The FRT's counts from the write, or 0xFFFF if it never stops.
static uint32_t
_run(uint32_t pc)
{
	cpu_frt_count_set(0);
	R_PPAF = PPAF_LE | pc;
	R_PPAF = PPAF_EX;
	for (uint32_t turns = 0; (R_PPAF & PPAF_EX) != 0; turns++) {
		if (turns == 200000) {
			R_PPAF = 0;
			return 0xFFFF;
		}
	}
	return cpu_frt_count_get();
}

// ---------- Page 1: the time (#224) and PPAF (#225) ----------

#define TIMES			8
#define PCS			10

static const char * const _time_names[TIMES] = {
	"SH2 4000 cyc", "END alone", "1000 cmds", "10000 cmds",
	"DMA 64 in", "DMA 256 in", "DMA 64 out", "DMA 256 out"
};
static uint32_t _times[TIMES];
static const char * const _pc_names[PCS] = {
	"END at 00", "END at 05", "END at 21", "ENDI at 05", "END in slot 04", "END at FF",
	"PC load 33", "step from 05", "running a", "running b"
};
static uint32_t _pcs[PCS];

static uint32_t
_sh2_loop(void)
{
	uint32_t n = 1000;

	cpu_frt_count_set(0);
	// dt and a taken bf: 4 cycles a round from the cache (SH7604 manual, the pipeline of each).
	__asm__ volatile (".align 2\n1:\tdt %0\n\tbf 1b" : "+r" (n) : : "t");
	return cpu_frt_count_get();
}

// The loop of commands: TOP at 2, eight NOPs, BTM and its slot, ten commands a round (BTM runs LOP + 1 rounds).
static uint32_t
_commands(uint32_t rounds)
{
	uint32_t p[14];
	uint32_t n = 0;

	p[n++] = W_MVI(DEST_LOP, rounds - 1);
	p[n++] = W_D1(DEST_TOP, 2);
	for (uint32_t i = 0; i < 8; i++) {
		p[n++] = W_NOP;
	}
	p[n++] = W_BTM;
	p[n++] = W_NOP;
	p[n++] = W_END;
	_load(0, p, n);
	return _run(0);
}

static uint32_t
_dma_time(uint32_t count, bool out)
{
	const uint32_t p[] = {
		W_MVI(out ? DEST_WA0 : DEST_RA0, D0(_hw_big)),
		W_D1(DEST_CT0, 0),
		W_DMA(ADD_2, out, 0, count),
		W_JMP_T0(3),
		W_NOP,
		W_END
	};

	_load(0, p, 6);
	return _run(0);
}

static uint32_t
_end_at(uint32_t at, uint32_t word)
{
	uint32_t nops[256];

	memset(nops, 0, sizeof(nops));
	nops[at] = word;
	_load(0, nops, 256);
	(void)_run((at == 0xFF) ? 0xFE : 0);
	return R_PPAF;
}

static void
_times_run(void)
{
	const uint32_t end = W_END;

	for (uint32_t i = 0; i < TIMES; i++) {
		_times[i] = 0xFFFF;
	}
	for (uint32_t rep = 0; rep < 3; rep++) {
		uint32_t t[TIMES];

		t[0] = _sh2_loop();
		_load(0, &end, 1);
		t[1] = _run(0);
		t[2] = _commands(100);
		t[3] = _commands(1000);
		t[4] = _dma_time(64, false);
		t[5] = _dma_time(256, false);
		t[6] = _dma_time(64, true);
		t[7] = _dma_time(256, true);
		for (uint32_t i = 0; i < TIMES; i++) {
			if (t[i] < _times[i]) {
				_times[i] = t[i];
			}
		}
	}
}

static void
_pcs_run(void)
{
	uint32_t words[256];

	_pcs[0] = _end_at(0x00, W_END);
	_pcs[1] = _end_at(0x05, W_END);
	_pcs[2] = _end_at(0x21, W_END);
	_pcs[3] = _end_at(0x05, W_ENDI);

	memset(words, 0, sizeof(words));
	words[3] = W_JMP(0x20);
	words[4] = W_END;
	_load(0, words, 256);
	(void)_run(0);
	_pcs[4] = R_PPAF;

	_pcs[5] = _end_at(0xFF, W_END);

	memset(words, 0, sizeof(words));
	_load(0, words, 256);
	R_PPAF = PPAF_LE | 0x33;
	_pcs[6] = R_PPAF;
	R_PPAF = PPAF_LE | 0x05;
	R_PPAF = PPAF_ST;
	for (volatile uint32_t i = 0; i < 100; i++) {
	}
	_pcs[7] = R_PPAF;

	words[0] = W_JMP(0);
	_load(0, words, 2);
	R_PPAF = PPAF_LE | 0;
	R_PPAF = PPAF_EX;
	_pcs[8] = R_PPAF;
	for (volatile uint32_t i = 0; i < 57; i++) {
	}
	_pcs[9] = R_PPAF;
	R_PPAF = 0;
}

// ---------- Pages 2 to 4: what the DMA moves (#214, #239) ----------

typedef struct {
	const char *label;
	uint8_t target;		// 0 work RAM-H, 1 VDP1 VRAM, 2 the RAM cartridge, 3 CS2
	uint8_t add;		// the code: 0, 1, 2, 3 for the numbers 0, 1, 2, 4
	bool from_ram;		// the count from data RAM
	bool hold;
} dma_case_t;

static const char * const _target_names[4] = {"HW", "V1", "CS0", "CS2"};

static const dma_case_t _writes[] = {
	{"HW 1", 0, 1, false, false}, {"HW 2 control", 0, 2, false, false}, {"HW 4", 0, 3, false, false},
	{"HW 2 count in RAM", 0, 2, true, false}, {"HW 2 held", 0, 2, false, true},
	{"V1 1", 1, 1, false, false}, {"V1 2", 1, 2, false, false}, {"V1 4", 1, 3, false, false},
	{"V1 2 count in RAM", 1, 2, true, false}, {"V1 2 held", 1, 2, false, true}
};

#define WRITES			10
#define WRITE_SHOWN		16
#define WRITE_SPAN		32

static uint32_t _written[WRITES][WRITE_SHOWN];
static int32_t _second_at[WRITES];	// the half word where the second DMA's long word landed, or -1

#define READS_OF(t) \
	{"", t, 0, false, false}, {"", t, 1, false, false}, {"", t, 2, false, false}, {"", t, 3, false, false}, \
	{"", t, 2, true, false}, {"", t, 2, false, true}
static const dma_case_t _reads[] = {READS_OF(0), READS_OF(1), READS_OF(2)};

#define READS			18
#define READ_SHOWN		8
#define CS2_READS		4

static uint32_t _read_in[READS][READ_SHOWN];
static uint32_t _cs2_in[CS2_READS][4];
static uint16_t _cs2_ref[4];
static uint32_t _cart_id;
static bool _cart;

// One DMA of four long words, its JMP T0 wait, and one more long word at add 2 with no new address, which shows where
// RA0 or WA0 was left.
static void
_two_dmas(const dma_case_t *c, bool out, uint32_t address)
{
	const uint32_t first = W_DMA(c->add, out, 0, c->from_ram ? 0 : 4) | (c->hold ? W_HOLD : 0) |
	    (c->from_ram ? W_COUNT_M3 : 0);
	const uint32_t p[] = {
		W_D1(DEST_CT0, 0),
		W_D1(DEST_CT3, 0),
		W_MVI(out ? DEST_WA0 : DEST_RA0, D0(address)),
		first,
		W_JMP_T0(4),
		W_NOP,
		W_DMA(ADD_2, out, 0, 1),
		W_JMP_T0(7),
		W_NOP,
		W_END
	};

	_data_write(3, 0, 4);
	_load(0, p, 10);
	(void)_run(0);
}

static volatile uint32_t *
_target(uint32_t t, bool write)
{
	switch (t) {
	case 0:
		return UNCACHED(write ? _hw_write : _hw_read);
	case 1:
		return (volatile uint32_t *)(write ? VDP1_WRITE_AT : VDP1_READ_AT);
	default:
		return (volatile uint32_t *)CART_AT;
	}
}

static void
_dma_runs(void)
{
	for (uint32_t i = 0; i < WRITES; i++) {
		volatile uint32_t * const dest = _target(_writes[i].target, true);

		for (uint32_t w = 0; w < WRITE_SPAN; w++) {
			dest[w] = 0xFFFFFFFFUL;
		}
		for (uint32_t w = 0; w < 8; w++) {
			_data_write(0, w, PATTERN(w));
		}
		_two_dmas(&_writes[i], true, (uint32_t)dest);
		_second_at[i] = -1;
		for (uint32_t h = 0; h < (WRITE_SPAN * 2); h++) {
			const uint16_t half = ((volatile uint16_t *)dest)[h];

			if (half == 0xA004) {
				_second_at[i] = (int32_t)h;
				break;
			}
		}
		for (uint32_t w = 0; w < WRITE_SHOWN; w++) {
			_written[i][w] = dest[w];
		}
	}

	// The patterns to read. The cartridge only when it says it is RAM: its DRAM holds nothing of the user's.
	_cart_id = *(volatile uint8_t *)CART_ID;
	_cart = (_cart_id == 0x5A) || (_cart_id == 0x5C);
	if (_cart) {
		REG32(0x25FE00B0UL) = 0x23301FF0UL;	// ASR0: the cartridge's A-bus timing, as Sega's bulletin gives it
		REG32(0x25FE00B8UL) = 0x00000013UL;	// AREF
	}
	for (uint32_t t = 0; t < 3; t++) {
		if ((t == 2) && !_cart) {
			continue;
		}
		for (uint32_t w = 0; w < 32; w++) {
			_target(t, false)[w] = PATTERN(w);
		}
	}

	for (uint32_t i = 0; i < READS; i++) {
		if ((_reads[i].target == 2) && !_cart) {
			continue;
		}
		for (uint32_t w = 0; w < READ_SHOWN; w++) {
			_data_write(0, w, 0xFFFFFFFFUL);
		}
		_two_dmas(&_reads[i], false, (uint32_t)(uintptr_t)_target(_reads[i].target, false));
		for (uint32_t w = 0; w < READ_SHOWN; w++) {
			_read_in[i][w] = _data_read(0, w);
		}
	}

	for (uint32_t i = 0; i < 4; i++) {
		_cs2_ref[i] = *(volatile uint16_t *)(CS2_AT + (i * 4));
	}
	for (uint32_t i = 0; i < CS2_READS; i++) {
		const dma_case_t c = {"", 3, (uint8_t)i, false, false};

		for (uint32_t w = 0; w < READ_SHOWN; w++) {
			_data_write(0, w, 0xFFFFFFFFUL);
		}
		_two_dmas(&c, false, CS2_AT);
		for (uint32_t w = 0; w < 4; w++) {
			_cs2_in[i][w] = _data_read(0, w);
		}
	}
}

// ---------- Page 5: a level's DMA and the DSP's (#255, #277) ----------

typedef struct {
	const char *label;
	int8_t level;		// -1: none
	bool dsp;
	bool dsp_first;
} wait_case_t;

static const wait_case_t _waits[] = {
	{"free (control)", -1, true, false},
	{"L0 then DSP", 0, true, false},
	{"L2 then DSP", 2, true, false},
	{"DSP then L0", 0, true, true},
	{"DSP then L2", 2, true, true},
	{"L0 alone", 0, false, false},
	{"L1 alone", 1, false, false},
	{"L2 alone", 2, false, false}
};

#define WAITS			8

typedef struct {
	uint32_t read[4];
	uint32_t ppaf;		// the first after both are started
	uint32_t dsta;		// the first
	uint32_t dsta_or;
	uint32_t dsp_ticks;
	uint32_t level_ticks;
} wait_seen_t;

static wait_seen_t _wait_seen[WAITS];

#define LEVEL_OLD		0x0DD00000UL
#define LEVEL_NEW		0x0EE00000UL
// DSTA's level bits (Figure 3.13): while any is set, a level or the DSP's DMA is at work.
#define DSTA_LEVELS		0x00007333UL

static void
_wait_run(const wait_case_t *c, wait_seen_t *seen)
{
	const uint32_t bytes = (c->level == 0) ? 0x10000UL : 0x0FF0UL;
	volatile uint32_t * const dest = (volatile uint32_t *)VDP1_LEVEL_AT;
	// What the DSP reads: the level's last four long words, or, when it starts first, 256 long words from the
	// level's start, of which the last four stay in data RAM.
	const uint32_t read_at = c->dsp_first ? VDP1_LEVEL_AT : (VDP1_LEVEL_AT + ((c->level < 0) ? 0x0FF0UL : bytes) - 16);
	const uint32_t count = c->dsp_first ? 256 : 4;
	const uint32_t p[] = {
		W_D1(DEST_CT0, 0),
		W_MVI(DEST_RA0, D0(read_at)),
		W_DMA(ADD_2, 0, 0, count),
		W_JMP_T0(3),
		W_NOP,
		W_END
	};

	for (uint32_t w = 0; w < (0x10000 / 4); w++) {
		dest[w] = LEVEL_OLD | w;
	}
	for (uint32_t w = 0; w < 4; w++) {
		_data_write(0, w, 0xFFFFFFFFUL);
	}
	_load(0, p, 6);

	if (c->level >= 0) {
		D_R(c->level) = (uint32_t)_level_source & 0x07FFFFFFUL;
		D_W(c->level) = VDP1_LEVEL_AT & 0x07FFFFFFUL;
		D_C(c->level) = bytes;
		D_AD(c->level) = 0x101;
		D_MD(c->level) = 7;
	}

	uint32_t ppaf = 0;
	uint32_t dsta = 0;
	uint32_t dsta_or = 0;
	uint32_t dsp_ticks = 0;
	uint32_t level_ticks = 0;

	// Loading left the PC past the program.
	R_PPAF = PPAF_LE;

	cpu_frt_count_set(0);
	if (c->dsp && c->dsp_first) {
		R_PPAF = PPAF_EX;
	}
	if (c->level >= 0) {
		D_EN(c->level) = 0x101;
	}
	if (c->dsp && !c->dsp_first) {
		R_PPAF = PPAF_EX;
	}
	ppaf = R_PPAF;
	dsta = R_DSTA;
	for (uint32_t turns = 0; turns < 100000; turns++) {
		const uint32_t now = R_DSTA;
		const bool running = c->dsp && ((R_PPAF & PPAF_EX) != 0);

		dsta_or |= now;
		if (c->dsp && !running && (dsp_ticks == 0)) {
			dsp_ticks = cpu_frt_count_get();
		}
		if ((now & DSTA_LEVELS) != 0) {
			level_ticks = cpu_frt_count_get();
		} else if (!running && (turns > 100)) {
			break;
		}
	}
	R_PPAF = 0;

	// Whatever DSTA says, long enough for the level to end before its registers are used again.
	for (volatile uint32_t i = 0; i < 100000; i++) {
	}

	for (uint32_t w = 0; w < 4; w++) {
		seen->read[w] = c->dsp ? _data_read(0, (count - 4 + w) & 63) : 0;
	}
	seen->ppaf = ppaf;
	seen->dsta = dsta;
	seen->dsta_or = dsta_or;
	seen->dsp_ticks = dsp_ticks;
	seen->level_ticks = level_ticks;
}

// ---------- Page 6: DSTA with two users at once (#277) ----------

typedef struct {
	const char *label;
	int8_t first;		// -1: the DSP's DMA
	int8_t second;		// -1: the DSP's DMA
} pair_case_t;

static const pair_case_t _pairs[] = {
	{"L0 then L1", 0, 1}, {"L1 then L0", 1, 0}, {"L0 then L2", 0, 2}, {"L2 then L0", 2, 0},
	{"L1 then L2", 1, 2}, {"L2 then L1", 2, 1}, {"L1 then DSP", 1, -1}, {"DSP then L1", -1, 1}
};

#define PAIRS			8
#define PAIR_SEEN		4

typedef struct {
	uint32_t first[PAIR_SEEN];	// the first four DSTA reads after both are started
	uint32_t seen_or;
	uint32_t after;			// once no level bit is left
} pair_seen_t;

static pair_seen_t _pair_seen[PAIRS];

static void
_pair_setup(int8_t level, uint32_t to)
{
	if (level < 0) {
		return;
	}
	D_R(level) = (uint32_t)_level_source & 0x07FFFFFFUL;
	D_W(level) = to & 0x07FFFFFFUL;
	D_C(level) = 0x0FF0UL;
	D_AD(level) = 0x101;
	D_MD(level) = 7;
}

static inline void
_pair_start(int8_t level)
{
	if (level < 0) {
		R_PPAF = PPAF_EX;
	} else {
		D_EN(level) = 0x101;
	}
}

static void
_pair_run(const pair_case_t *c, pair_seen_t *seen)
{
	// The DSP, when it takes part, reads 256 long words of VDP1 VRAM.
	const uint32_t p[] = {
		W_D1(DEST_CT0, 0),
		W_MVI(DEST_RA0, D0(VDP1_READ_AT)),
		W_DMA(ADD_2, 0, 0, 256),
		W_JMP_T0(3),
		W_NOP,
		W_END
	};
	uint32_t seen_or = 0;

	if ((c->first < 0) || (c->second < 0)) {
		_load(0, p, 6);
		R_PPAF = PPAF_LE;
	}
	_pair_setup(c->first, VDP1_LEVEL_AT);
	_pair_setup(c->second, VDP1_LEVEL_AT + 0x2000UL);
	_pair_start(c->first);
	_pair_start(c->second);
	for (uint32_t i = 0; i < PAIR_SEEN; i++) {
		seen->first[i] = R_DSTA;
		seen_or |= seen->first[i];
	}
	for (uint32_t turns = 0; turns < 100000; turns++) {
		const uint32_t now = R_DSTA;

		seen_or |= now;
		if (((now & DSTA_LEVELS) == 0) && (turns > 100)) {
			break;
		}
	}
	for (volatile uint32_t i = 0; i < 100000; i++) {
	}
	R_PPAF = 0;
	seen->seen_or = seen_or;
	seen->after = R_DSTA;
}

// ---------- The pages ----------

static uint32_t _row;

#define LINE_AT(...) \
	do { \
		dbgio_printf("\x1b[%lu;1H", (unsigned long)_row++); \
		dbgio_printf(__VA_ARGS__); \
	} while (false)

static void
_half(uint16_t half)
{
	const uint32_t index = half & 0x0FFFU;

	if (half == 0xFFFF) {
		dbgio_puts("..");
	} else if (((half & 0xF000U) >= 0xA000U) && ((half & 0xF000U) <= 0xB000U) && (index < 36)) {
		dbgio_printf("%c%c", ((half & 0xF000U) == 0xA000U) ? 'a' : 'b',
		    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[index]);
	} else {
		dbgio_puts("??");
	}
}

static void
_longs(const uint32_t *v, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		_half((uint16_t)(v[i] >> 16));
		_half((uint16_t)v[i]);
	}
}

static void
_page(uint32_t page)
{
	dbgio_puts("\x1b[2J");
	_row = 1;
	LINE_AT(VERSION "  %lu/%d", (unsigned long)page + 1, PAGES);
	switch (page) {
	case 0:
		LINE_AT("FRT ticks (phi/8), PPAF EX to EX=0");
		for (uint32_t i = 0; i < TIMES; i++) {
			LINE_AT("%-13s %5lu", _time_names[i], (unsigned long)_times[i]);
		}
		LINE_AT("control: SH2 4000 cyc is about 500");
		_row++;
		LINE_AT("PPAF read, PC in the last byte");
		for (uint32_t i = 0; i < PCS; i++) {
			LINE_AT("%-15s %08lX", _pc_names[i], (unsigned long)_pcs[i]);
		}
		break;
	case 1:
	case 2:
		LINE_AT("DMA out: 4 longs, then 1 more (a4)");
		for (uint32_t i = (page - 1) * 5; i < (page * 5); i++) {
			if (_second_at[i] < 0) {
				LINE_AT("%-18s a4 not found", _writes[i].label);
			} else {
				LINE_AT("%-18s a4 at byte %02lX", _writes[i].label, (unsigned long)(_second_at[i] * 2));
			}
			dbgio_printf("\x1b[%lu;1H", (unsigned long)_row++);
			_longs(&_written[i][0], 8);
			dbgio_printf("\x1b[%lu;1H", (unsigned long)_row++);
			_longs(&_written[i][8], 8);
		}
		break;
	case 3:
		LINE_AT("DMA in: 4 longs, then 1 more. RAM words");
		for (uint32_t i = 0; i < READS; i++) {
			const dma_case_t * const c = &_reads[i];
			static const char numbers[4] = {'0', '1', '2', '4'};

			dbgio_printf("\x1b[%lu;1H%-3s%c%c ", (unsigned long)_row++, _target_names[c->target], numbers[c->add],
			    c->from_ram ? 'r' : (c->hold ? 'h' : ' '));
			if ((c->target == 2) && !_cart) {
				dbgio_printf("no RAM cart (id %02lX)", (unsigned long)_cart_id);
			} else {
				// Six of the eight: four, the one more, and one that nothing should write.
				_longs(_read_in[i], 6);
				dbgio_puts(((_read_in[i][6] & _read_in[i][7]) == 0xFFFFFFFFUL) ? "" : "+");
			}
		}
		LINE_AT("CS2 CR1-4 by SH2: %04X %04X %04X %04X", _cs2_ref[0], _cs2_ref[1], _cs2_ref[2], _cs2_ref[3]);
		for (uint32_t i = 0; i < CS2_READS; i++) {
			LINE_AT("%c %08lX %08lX %08lX %08lX", "0124"[i], (unsigned long)_cs2_in[i][0],
			    (unsigned long)_cs2_in[i][1], (unsigned long)_cs2_in[i][2], (unsigned long)_cs2_in[i][3]);
		}
		break;
	case 5:
		LINE_AT("DSTA, two at once: 4 reads, or, after");
		for (uint32_t i = 0; i < PAIRS; i++) {
			const pair_seen_t * const s = &_pair_seen[i];

			LINE_AT("%-12s or %06lX after %06lX", _pairs[i].label, (unsigned long)s->seen_or,
			    (unsigned long)s->after);
			LINE_AT(" %06lX %06lX %06lX %06lX", (unsigned long)s->first[0], (unsigned long)s->first[1],
			    (unsigned long)s->first[2], (unsigned long)s->first[3]);
		}
		break;
	default:
		LINE_AT("DSP reads VDP1: 0DD old, 0EE level's");
		for (uint32_t i = 0; i < WAITS; i++) {
			const wait_seen_t * const s = &_wait_seen[i];

			LINE_AT("%-15s dsp %4lu lvl %5lu", _waits[i].label, (unsigned long)s->dsp_ticks,
			    (unsigned long)s->level_ticks);
			if (_waits[i].dsp) {
				LINE_AT(" %08lX %08lX %08lX %08lX", (unsigned long)s->read[0], (unsigned long)s->read[1],
				    (unsigned long)s->read[2], (unsigned long)s->read[3]);
			}
			LINE_AT(" PPAF %08lX DSTA %06lX or %06lX", (unsigned long)s->ppaf, (unsigned long)s->dsta,
			    (unsigned long)s->dsta_or);
		}
		break;
	}
}

static void
_flush(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_report(void)
{
	for (uint32_t i = 0; i < TIMES; i++) {
		(void)printf("dsp time %s %lu\n", _time_names[i], (unsigned long)_times[i]);
	}
	for (uint32_t i = 0; i < PCS; i++) {
		(void)printf("dsp ppaf %s %08lX\n", _pc_names[i], (unsigned long)_pcs[i]);
	}
	for (uint32_t i = 0; i < WRITES; i++) {
		(void)printf("dsp out %s second %ld:", _writes[i].label, (long)_second_at[i]);
		for (uint32_t w = 0; w < WRITE_SHOWN; w++) {
			(void)printf(" %08lX", (unsigned long)_written[i][w]);
		}
		(void)printf("\n");
	}
	for (uint32_t i = 0; i < READS; i++) {
		(void)printf("dsp in %lu:", (unsigned long)i);
		for (uint32_t w = 0; w < READ_SHOWN; w++) {
			(void)printf(" %08lX", (unsigned long)_read_in[i][w]);
		}
		(void)printf("\n");
	}
	for (uint32_t i = 0; i < PAIRS; i++) {
		const pair_seen_t * const s = &_pair_seen[i];

		(void)printf("dsp dsta %s or %06lX after %06lX first %06lX %06lX %06lX %06lX\n", _pairs[i].label,
		    (unsigned long)s->seen_or, (unsigned long)s->after, (unsigned long)s->first[0],
		    (unsigned long)s->first[1], (unsigned long)s->first[2], (unsigned long)s->first[3]);
	}
	for (uint32_t i = 0; i < WAITS; i++) {
		(void)printf("dsp wait %s ppaf %08lX dsta %06lX or %06lX\n", _waits[i].label,
		    (unsigned long)_wait_seen[i].ppaf, (unsigned long)_wait_seen[i].dsta,
		    (unsigned long)_wait_seen[i].dsta_or);
	}
	(void)printf("dsp done\n");
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf("\x1b[1;1H" VERSION "  running");
	_flush();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	for (uint32_t w = 0; w < (0x10000 / 4); w++) {
		UNCACHED(_level_source)[w] = LEVEL_NEW | w;
	}
	for (uint32_t w = 0; w < 256; w++) {
		UNCACHED(_hw_big)[w] = w;
	}
	// The data RAM the outward DMAs send.
	for (uint32_t w = 0; w < 64; w++) {
		_data_write(0, w, PATTERN(w));
	}

	const uint32_t mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	_times_run();
	_pcs_run();
	_dma_runs();
	for (uint32_t i = 0; i < WAITS; i++) {
		_wait_run(&_waits[i], &_wait_seen[i]);
	}
	for (uint32_t i = 0; i < PAIRS; i++) {
		_pair_run(&_pairs[i], &_pair_seen[i]);
	}
	R_PPAF = 0;
	scu_ic_mask_set(mask);

	_report();

	for (;;) {
		for (uint32_t page = 0; page < PAGES; page++) {
			_page(page);
			_flush();
			vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		}
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, RGB1555(1, 0, 0, 8));
	vdp2_tvmd_display_set();
}
