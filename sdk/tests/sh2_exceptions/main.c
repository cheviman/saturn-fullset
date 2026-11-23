/**
 *    Name:         main.c
 *    Description:  The SH-2 exceptions test disc (#161): runs each case of cases.sx with its own vector table,
 *                  prints what the CPU stacked (vector, PC, SR and how far R15 dropped), one row per case in hex,
 *                  judges each row against what the SH7604 hardware manual says, or the console where it
 *                  measured otherwise, and paints the back screen green when every judged row is as expected, red
 *                  when one is not.
 *    Version:      0.3.0
 *    Created:      22-11-2026
 *    Modified:     23-11-2026
 *    Author:       Sebastian Toyos
 *
 *    0.2.0, after the console's first photo (US Model 2, SAROO 0.9; docs/decisions.md): case 40 hung the console, so
 *    it no longer runs and its row says so; case 44 (TAS.B to an on-chip module register) is new; the rows keep their
 *    numbers but run in their own order, the fetch from the on-chip modules still last. Every case's end now counts
 *    in R6 the instructions that ran after the faulting one, and a second page, every PAGE_FRAMES frames, shows them.
 *
 *    0.3.0, after 0.2.0's photo (docs/decisions.md): rows 08-17 expect the console's late address error (#162), the
 *    stacked PC and R6 both judged; rows 45-52 are new and open, each a question 0.2.0 left (shown with '?', not
 *    judged):
 *    - 45, 46, 47: a word write at an odd address in the modules (SAR0 + 1), a byte write to another module register
 *      than row 15's (SAR0), a longword write in the modules' lower half (the SCI's four bytes, written back as they
 *      were): is row 15's two-late every write the modules take, that register's, or the byte writes'?
 *    - 48: a second address error in the instruction after the faulting one: one exception, at which PC?
 *    - 49, 50: a delayed branch after the faulting instruction (a read, one late; a module write, two late), with an
 *      ADD #1,R6 in its slot: is the error held through the slot, and do the branch and its slot count as two?
 *    - 51: a module write in a delay slot: does the slot's extra one (row 17, a read) add to the write's two?
 *    - 52, run last: a MOV.B read at H'E0003000, where TAS.B hung the console (#164): does any access there hang, or
 *      only TAS.B? A console that hangs there shows "RUN 52>" on the summary line and nothing after.
 *    Page 3 shows rows 45-52 with their R6.
 *
 *    The same cases as emu/tests/sh2/exceptions.cpp, on the console: until the serial cable exists (#1-#3) the console
 *    answers on the screen, a photo of the TV is read, and the native emulator's --png of this disc is the other side.
 *    The cases run in order of risk: the controls first, then the address errors a console takes without harm, the
 *    illegal instructions, the DMAC, and last the cases that, if the console took no exception, would write the cache's
 *    arrays or fetch code from the on-chip modules. Each row is printed before its case runs (its number and '>'), so a
 *    console that hangs shows the case it hung on.
 *
 *    Left out, and why:
 *    - The PC-relative reads into the purge and address array partitions: the code must sit within 1,020 bytes below
 *      H'40000000 or H'60000000 (MOV.L @(disp,PC) reaches 255 x 4 bytes), and on the Saturn the first is the top of the
 *      master's stack in work RAM-H (if it is mirrored there at all) and the second the purge area itself.
 *    - The writes to the synchronous DRAM mode space (H'FFFF8000-H'FFFFBFFF, note 1 of table 4.6): on the console they
 *      reprogram the work RAM's SDRAM mode register, which the BIOS set and this program can't put back.
 *    - The stacking with R15 off a multiple of four (4.8.3, p. 77): the manual leaves the stacked values undefined,
 *      and a console that loops there takes the photo with it.
 */

#include <janus.h>

// The CPU state cases.sx gives every case (keep in step with its SR_CASE): M, Q, I3-I0, S and T all 1 (SR, 2.1.3), so
// every bit a stacking keeps shows; an address error or illegal instruction leaves SR as it is (4.1.2, p. 66).
#define SR_CASE			0x000003F3UL
#define SR_T			0x00000001UL
#define SR_CASE_T_CLEAR		(SR_CASE & ~SR_T)

// What an exception pushes: PC and SR, a longword each (table 4.11, p. 76), so R15 drops by 8.
#define SP_DROP_STACKED		8UL

// Vector numbers, table 4.3 (p. 67); TRAPA's is its immediate (cases.sx's TRAPA_IMM, a user vector, 32-255).
#define VEC_GENERAL_ILLEGAL	4UL
#define VEC_SLOT_ILLEGAL	6UL
#define VEC_CPU_ADDRESS_ERROR	9UL
#define VEC_DMA_ADDRESS_ERROR	10UL
#define VEC_TRAPA		32UL
#define VEC_NONE		0xFFFFFFFFUL	// what cases.sx's _exc_none records
#define VBR_VECTORS		256		// the vector table's size (table 4.3)

// The on-chip peripheral modules' first address (table 7.3, p. 135): case 43 jumps there.
#define ONCHIP_LOW		0xFFFFFE00UL

// DMAC channel 0 and DMAOR (table 9.2, p. 235); TE is CHCR bit 1 (9.2.4, p. 240), AE DMAOR bit 2 and DME bit 0
// (9.2.7, p. 243). AE is cleared by reading it as 1 and writing 0 (p. 243).
#define DMAC_TCR0		0xFFFFFF88UL
#define DMAC_CHCR0		0xFFFFFF8CUL
#define DMAC_DMAOR		0xFFFFFFB0UL
#define CHCR_TE			0x00000002UL
#define DMAOR_AE		0x00000004UL
#define DMA_COUNT		4UL		// cases.sx's DMA_COUNT

// The DMAC's state after a DMA case in one word: DMAOR bits 3-0, TCR0 bits 11-0, CHCR0 bits 15-0. Judged: AE, TCR0
// and TE, what the manual states. After the aligned transfer AE is 0, TCR0 0 and TE 1; after the one with the address
// error AE is 1, TE is 0 (9.2.4, p. 240) and the faulty transfer is counted, TCR0 = 3 (9.2.7, p. 243; p. 283).
#define DMA_OBS(dmaor, tcr, chcr)	((((dmaor) & 0xFUL) << 28) | (((tcr) & 0xFFFUL) << 16) | ((chcr) & 0xFFFFUL))
#define DMA_OBS_MASK		DMA_OBS(DMAOR_AE, 0xFFFUL, CHCR_TE)

// The screen: 352 x 224 (HORZ_NORMAL_B), 44 columns of 8 pixels and 28 rows. Two columns of entries, 21 characters
// each, "NN*VV PPPPPPPP SSS DD": case, mark, vector, stacked PC, the stacked SR's low 10 bits (2.1.3: the rest read
// 0), how far R15 dropped. The mark: ' ' the manual's, '*' not the manual's, '?' a part the manual leaves open.
#define ENTRY_COLS		21
#define LEFT_COL		1
#define RIGHT_COL		24
#define TITLE_ROW		1
#define HEADER_ROW		2
#define FIRST_ROW		3
#define ROWS_PER_COLUMN		22
#define SUMMARY_ROW		26
#define SUM_ROW			27

// Page 2: the count of cases.sx's NONE_ADDS that ran (R6) for rows 01-44, "NN*CC", 11 rows of 4 groups.
#define PAGE2_ROWS		11
#define PAGE2_GROUP_COLS	11
#define PAGE_FRAMES		480		// 8 s at 60 Hz: time to take each photo
#define PAGE_COUNT		3
// Page 1 holds rows 01-44; page 3 the rest, one per line with its count after the entry, "NN*VV PPPPPPPP SSS DD CC".
#define PAGE1_IDS		(2 * ROWS_PER_COLUMN)
#define PAGE3_COUNT_COL		(LEFT_COL + ENTRY_COLS + 1)

// How many of the NONE_ADDS the console runs after an address error's trigger (#161's disc 0.2.0, docs/decisions.md):
// one after a MOV whose access errs (rows 08-14 and 16), two after a byte write to the on-chip modules (row 15) and
// after a read in a delay slot (row 17), none after TAS.B. The stacked PC is the first ADD that did not run.
#define LATE_ACCESS		1
#define LATE_ONCHIP_WRITE	2
#define LATE_SLOT_READ		2
#define LATE_TAS		0

// The back screen says the verdict: blue while the cases run, green when every judged row is the manual's, red when
// one is not. expected.json checks rows 25 and 28, which hold no text, for COLOR_PASS: change one, change the other.
#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_PASS		RGB1555(1, 0, 16, 0)
#define COLOR_FAIL		RGB1555(1, 16, 0, 0)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)

// The control (CMakeLists.txt): the same disc expecting TRAPA's vector one off, so its screen must come out red.
#ifndef SH2_EXC_CONTROL
#define SH2_EXC_CONTROL		0
#endif
#if SH2_EXC_CONTROL
#define VEC_TRAPA_EXPECTED	(VEC_TRAPA + 1)
#define TITLE			"SH7604 EXCEPTIONS #161 V3 CONTROL"
#else
#define VEC_TRAPA_EXPECTED	VEC_TRAPA
#define TITLE			"SH7604 EXCEPTIONS #161 V3"
#endif

// The checksum's rotation: each word is XORed into the sum rotated left by 5.
#define SUM_ROTATE		5

#define F_NONE		0x01	// no exception expected: the vector must be VEC_NONE and R15 must not drop
#define F_PC_OPEN	0x02	// the stacked PC is shown, not judged: the manual leaves it open
#define F_OPEN		0x04	// nothing judged: the manual leaves the whole case open
#define F_OBS		0x08	// the PC column shows the case's observation word, judged under obs_mask
#define F_NOT_RUN	0x10	// a row of observations of the case before it, not a case of its own
#define F_DMA		0x20	// the DMAC is cleared before and after, and its state read into an observation
#define F_PURGE		0x40	// the cache is purged after: had the console taken no exception, the arrays were written
// The stacked SR's T is shown, not judged: an address error waits for the instruction to complete (4.3.2, p. 72), so
// TAS.B still sets T from the byte it read (table 2.14), and the manual gives no byte for an access that errs.
#define F_T_OPEN	0x80
// Not run: case 40 hung the console in 0.1.0 (TAS.B to H'E0003000); its row says so and counts in no total.
#define F_SKIP		0x100
// R6, the NONE_ADDS that ran after the trigger, is judged against the case's count.
#define F_COUNT		0x200

// cases.sx's labels: each case's entry, and the address the manual says is stacked.
#define CASE(nn)	extern void case_##nn(void); extern const uint16_t case_##nn##_pc[]
CASE(01); CASE(02); CASE(03); CASE(04); CASE(05); CASE(06); CASE(07); CASE(08); CASE(09); CASE(10);
CASE(11); CASE(12); CASE(13); CASE(14); CASE(15); CASE(16); CASE(17); CASE(18); CASE(19); CASE(20);
CASE(21); CASE(22); CASE(23); CASE(24); CASE(25); CASE(26); CASE(27); CASE(28); CASE(29); CASE(30);
CASE(31); CASE(32); CASE(33); CASE(34); CASE(35); CASE(36); CASE(38); CASE(39); CASE(40); CASE(41);
CASE(42); CASE(43); CASE(44); CASE(45); CASE(46); CASE(47); CASE(48); CASE(49); CASE(50);
CASE(51); CASE(52);
extern const uint16_t case_38_land[];

extern void exc_run(void (*entry)(void));
extern void exc_vec4(void);
extern void exc_vec6(void);
extern void exc_vec9(void);
extern void exc_vec10(void);
extern void exc_vec32(void);
extern volatile uint32_t exc_rec[6];

#define REC_WORDS	6		// cases.sx's _exc_rec: vector, pc, sr, sp_drop, obs, count

// The vector table the cases run with (VBR a multiple of four, 4.8.2, p. 76): a copy of the one in force, with
// cases.sx's handlers in the five vectors the cases take. Referenced from cases.sx only.
uint32_t exc_vbr_table[VBR_VECTORS] __aligned(1024) __used;

typedef struct {
	uint8_t id;		// the row's number on the screen
	void (*entry)(void);
	uint32_t vector;
	const void *pc;
	uint32_t sr;
	uint32_t obs;
	uint32_t obs_mask;
	uint16_t flags;
	uint8_t count;		// R6 expected, with F_COUNT
} exc_case_t;

typedef struct {
	uint32_t vector;
	uint32_t pc;
	uint32_t sr;
	uint32_t sp_drop;
	uint32_t obs;
	uint32_t count;		// R6: the NONE_ADDS that ran after the case's trigger
	char mark;
} exc_result_t;

// A row's number from its two digits, read as decimal (08 alone would be an octal literal).
#define ID(nn)		(1##nn - 100)
// An address error taken `late` instructions after its trigger: the PC stacked is the first ADD that did not run.
#define AE(nn, late)	{ID(nn), case_##nn, VEC_CPU_ADDRESS_ERROR, &case_##nn##_pc[late], SR_CASE, 0, 0, F_COUNT, (late)}
#define CTL(nn, sr)	{ID(nn), case_##nn, VEC_NONE, NULL, (sr), 0, 0, F_NONE, 0}
#define SLOT(nn)	{ID(nn), case_##nn, VEC_SLOT_ILLEGAL, case_##nn##_pc, SR_CASE, 0, 0, 0, 0}
#define TAS_AE(nn)	{ID(nn), case_##nn, VEC_CPU_ADDRESS_ERROR, case_##nn##_pc, SR_CASE, 0, 0, \
			    F_PURGE | F_T_OPEN | F_COUNT, LATE_TAS}
// A question of 0.3.0: shown, not judged.
#define ASK(nn, flags)	{ID(nn), case_##nn, VEC_CPU_ADDRESS_ERROR, NULL, SR_CASE, 0, 0, F_OPEN | (flags), 0}

// One entry per row, in the order they run (the rows' numbers are their places on the screen). Table 4.11 (p. 76) gives every PC: an address error stacks the
// instruction after the one executed, TRAPA the one after it, a general illegal instruction its own address, a slot
// illegal instruction the delayed branch's target. Table 4.6 (p. 71) says which accesses err.
static const exc_case_t _cases[] = {
	// 01: the control. If TRAPA's row is not the manual's, no other row is trusted.
	{1, case_01, VEC_TRAPA_EXPECTED, case_01_pc, SR_CASE, 0, 0, 0, 0},
	// 02-07: table 4.6's "None (normal)" rows. TAS.B leaves T = 0 for a byte that wasn't 0 (case 06 reads 0x08).
	CTL(02, SR_CASE), CTL(03, SR_CASE), CTL(04, SR_CASE), CTL(05, SR_CASE), CTL(06, SR_CASE_T_CLEAR),
	// 07: a defined instruction in a delay slot runs: ADD #1 leaves R0 at 1.
	{7, case_07, VEC_NONE, NULL, SR_CASE, 1, 0xFFFFFFFFUL, F_NONE | F_OBS, 0},
	// 08-16: a word at an odd address, a longword off a 4-byte boundary, a byte in H'FFFFFF00-H'FFFFFFFF, a longword in
	// H'FFFFFE00-H'FFFFFEFF. Late as the console takes them (#162): one, two after the byte write to the modules (15).
	AE(08, LATE_ACCESS), AE(09, LATE_ACCESS), AE(10, LATE_ACCESS), AE(11, LATE_ACCESS), AE(12, LATE_ACCESS),
	AE(13, LATE_ACCESS), AE(14, LATE_ACCESS), AE(15, LATE_ONCHIP_WRITE), AE(16, LATE_ACCESS),
	// 17: an address error in a delay slot waits for the branch (table 4.10, 4.6.1, p. 75), and the console then runs
	// two instructions at the target (#162).
	AE(17, LATE_SLOT_READ),
	// 45-51: 0.3.0's questions about the late error (see the header).
	ASK(45, 0), ASK(46, 0), ASK(47, 0), ASK(48, 0), ASK(49, 0), ASK(50, 0), ASK(51, 0),
	// 18: undefined code.
	{18, case_18, VEC_GENERAL_ILLEGAL, case_18_pc, SR_CASE, 0, 0, 0, 0},
	// 19-25: undefined code, BRA, RTS, BT, TRAPA, JMP and BRAF in BRA's delay slot (4.5.4, p. 75).
	SLOT(19), SLOT(20), SLOT(21), SLOT(22), SLOT(23), SLOT(24), SLOT(25),
	// 26-33: undefined code after BSR, JMP, JSR, RTS, BRAF, BSRF, BT/S taken (T = 1) and BF/S taken (after CLRT).
	SLOT(26), SLOT(27), SLOT(28), SLOT(29), SLOT(30), SLOT(31), SLOT(32),
	{33, case_33, VEC_SLOT_ILLEGAL, case_33_pc, SR_CASE_T_CLEAR, 0, 0, 0, 0},
	//? 34: PREF @R1 (0x0183) is not among the SH7604's codes (tables 2.12-2.17). The console says which: '--' a no-op,
	//? '04' with its own address undefined code. 0.1.0's and 0.2.0's photos: 04 at its own address, and the native
	//? follows since #163. Left open here, as no manual says it: docs/decisions.md has the photo.
	{34, case_34, VEC_NONE, case_34_pc, SR_CASE, 0, 0, F_OPEN, 0},
	// 35: an aligned DMA transfer ends with TE and no exception (the wait loop's TST leaves T = 0 on TE = 1).
	{35, case_35, VEC_NONE, NULL, SR_CASE_T_CLEAR, DMA_OBS(0, 0, CHCR_TE), DMA_OBS_MASK, F_NONE | F_OBS | F_DMA, 0},
	//? 36: the DMAC's address error takes vector 10. The PC stacked is the instruction after the last one the CPU
	//? executed when the error came, which depends on when the DMAC reads (16 NOPs follow the start): shown, not judged.
	{36, case_36, VEC_DMA_ADDRESS_ERROR, NULL, SR_CASE, 0, 0, F_PC_OPEN | F_DMA, 0},
	// 37: the DMAC after case 36: AE set, the faulty transfer counted, TE not set.
	{37, NULL, VEC_NONE, NULL, 0, DMA_OBS(DMAOR_AE, DMA_COUNT - 1, 0), DMA_OBS_MASK, F_NOT_RUN | F_OBS, 0},
	//? 38: a fetch at an odd address: the native stacks that address (docs/decisions.md, #72), the manual doesn't say.
	{38, case_38, VEC_CPU_ADDRESS_ERROR, NULL, SR_CASE, 0, 0, F_PC_OPEN, 0},
	// 39-42: TAS.B in the purge, I/O, address array and data array partitions (A31-A29, table 8.2, p. 216).
	//? T after a TAS.B that errs: whatever the byte read was (F_T_OPEN); the console's says what these reads return.
	TAS_AE(39),
	// 40: TAS.B to H'E0003000, in the I/O partition outside the on-chip modules: it hung the console (0.1.0's photo,
	// "40>" and nothing after), so it is not run.
	{40, case_40, VEC_CPU_ADDRESS_ERROR, case_40_pc, SR_CASE, 0, 0, F_SKIP, 0},
	TAS_AE(41), TAS_AE(42),
	// 44: TAS.B to the SCI's TDR, a byte of the on-chip modules: the "on-chip I/O space" of table 4.6, if it is the
	// modules and not the partition.
	TAS_AE(44),
	// 43: a fetch from the on-chip modules: the PC stacked is the fetch's address, as exceptions.cpp expects. Last:
	// had the console taken no exception, it would run the modules' registers as code.
	{43, case_43, VEC_CPU_ADDRESS_ERROR, (const void *)ONCHIP_LOW, SR_CASE, 0, 0, 0, 0},
	// 52: a plain read at H'E0003000, where TAS.B hung the console (#164). Last of all: if it hangs, all else is drawn.
	// Without an exception the PC column shows the byte read.
	{52, case_52, VEC_NONE, NULL, SR_CASE, 0, 0, F_OPEN | F_OBS, 0},
};

#define CASE_COUNT	(sizeof(_cases) / sizeof(_cases[0]))

static exc_result_t _results[CASE_COUNT];

static void
_screen_flush(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// A row's place: rows 01-44 on page 1, two columns; the rest on page 3, one column.
static void
_entry_at(uint32_t id, uint16_t *row, uint16_t *col)
{
	const uint32_t i = id - 1;

	if (i >= PAGE1_IDS) {
		*row = FIRST_ROW + (i - PAGE1_IDS);
		*col = LEFT_COL;
		return;
	}

	*row = FIRST_ROW + (i % ROWS_PER_COLUMN);
	*col = (i < ROWS_PER_COLUMN) ? LEFT_COL : RIGHT_COL;
}

static void
_vbr_table_build(void)
{
	const uint32_t *current;

	__asm__ volatile ("stc vbr, %0" : "=r" (current));

	for (uint32_t v = 0; v < VBR_VECTORS; v++) {
		exc_vbr_table[v] = current[v];
	}

	exc_vbr_table[VEC_GENERAL_ILLEGAL] = (uint32_t)exc_vec4;
	exc_vbr_table[VEC_SLOT_ILLEGAL] = (uint32_t)exc_vec6;
	exc_vbr_table[VEC_CPU_ADDRESS_ERROR] = (uint32_t)exc_vec9;
	exc_vbr_table[VEC_DMA_ADDRESS_ERROR] = (uint32_t)exc_vec10;
	exc_vbr_table[VEC_TRAPA] = (uint32_t)exc_vec32;
}

// Channel 0 off, TE and AE cleared (each by reading 1 and writing 0), DMAOR back to what it was.
static void
_dmac_clear(uint32_t dmaor)
{
	(void)MEMORY_READ(32, DMAC_CHCR0);
	MEMORY_WRITE(32, DMAC_CHCR0, 0);
	(void)MEMORY_READ(32, DMAC_DMAOR);
	MEMORY_WRITE(32, DMAC_DMAOR, 0);
	MEMORY_WRITE(32, DMAC_DMAOR, dmaor & ~DMAOR_AE);
}

static uint32_t
_dmac_obs(void)
{
	return DMA_OBS(MEMORY_READ(32, DMAC_DMAOR), MEMORY_READ(32, DMAC_TCR0), MEMORY_READ(32, DMAC_CHCR0));
}

// ' ', '*' or '?' (see the screen's comment). Expected is the manual's, or the console's where it measured otherwise.
static char
_judge(const exc_case_t *c, const exc_result_t *r)
{
	bool bad = false;
	bool open = false;

	if ((c->flags & F_OPEN) != 0) {
		return '?';
	}

	if ((c->flags & F_NOT_RUN) == 0) {
		const uint32_t sr_judged = ((c->flags & F_T_OPEN) != 0) ? ~SR_T : 0xFFFFFFFFUL;

		if (r->vector != c->vector || (r->sr & sr_judged) != (c->sr & sr_judged)) {
			bad = true;
		}

		if ((c->flags & F_T_OPEN) != 0) {
			open = true;
		}

		if ((c->flags & F_NONE) != 0) {
			bad = bad || (r->sp_drop != 0);
		} else {
			bad = bad || (r->sp_drop != SP_DROP_STACKED);

			if ((c->flags & F_PC_OPEN) != 0) {
				open = true;
			} else if (r->pc != (uint32_t)c->pc) {
				bad = true;
			}
		}
	}

	if ((c->flags & F_OBS) != 0 && (r->obs & c->obs_mask) != (c->obs & c->obs_mask)) {
		bad = true;
	}

	if ((c->flags & F_COUNT) != 0 && r->count != c->count) {
		bad = true;
	}

	return bad ? '*' : (open ? '?' : ' ');
}

static void
_entry_print(uint32_t i)
{
	const exc_case_t * const c = &_cases[i];
	const exc_result_t * const r = &_results[i];
	uint16_t row;
	uint16_t col;

	_entry_at(c->id, &row, &col);
	dbgio_printf("\x1b[%u;%uH%02u%c", row, col, (unsigned int)c->id, r->mark);

	if ((c->flags & F_SKIP) != 0) {
		dbgio_puts("SKIPPED: HANGS V1");
		return;
	}

	if ((c->flags & F_NOT_RUN) != 0) {
		dbgio_printf("-- %08lX --- --", (unsigned long)r->obs);
		return;
	}

	if (r->vector == VEC_NONE) {
		dbgio_puts("--");
	} else {
		dbgio_printf("%02lX", (unsigned long)(r->vector & 0xFFUL));
	}

	if (r->vector == VEC_NONE) {
		if ((c->flags & F_OBS) != 0) {
			dbgio_printf(" %08lX", (unsigned long)r->obs);
		} else {
			dbgio_puts(" --------");
		}
	} else {
		dbgio_printf(" %08lX", (unsigned long)r->pc);
	}

	dbgio_printf(" %03lX %02lX", (unsigned long)(r->sr & 0x3FFUL), (unsigned long)(r->sp_drop & 0xFFUL));
}

static void
_page1_draw(void)
{
	dbgio_printf("\x1b[%u;%uHNN VV PC       SR  SP", HEADER_ROW, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHNN VV PC       SR  SP", HEADER_ROW, RIGHT_COL);

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		if (_cases[i].id <= PAGE1_IDS) {
			_entry_print(i);
		}
	}
}

static void
_page2_draw(void)
{
	dbgio_printf("\x1b[%u;%uHNN R6: ADDS RUN AFTER THE CASE'S END", HEADER_ROW, LEFT_COL);

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const exc_case_t * const c = &_cases[i];
		const uint32_t at = c->id - 1;

		if (c->id > PAGE1_IDS) {
			continue;	// page 3 has its count
		}

		dbgio_printf("\x1b[%u;%uH%02u%c", (unsigned int)(FIRST_ROW + (at % PAGE2_ROWS)),
		    (unsigned int)(LEFT_COL + (at / PAGE2_ROWS) * PAGE2_GROUP_COLS), (unsigned int)c->id,
		    _results[i].mark);

		if ((c->flags & (F_SKIP | F_NOT_RUN)) != 0) {
			dbgio_puts("--");
		} else {
			dbgio_printf("%02lX", (unsigned long)(_results[i].count & 0xFFUL));
		}
	}
}

// Page 3: rows 45 on, each entry followed by its R6.
static void
_page3_draw(void)
{
	dbgio_printf("\x1b[%u;%uHNN VV PC       SR  SP R6", HEADER_ROW, LEFT_COL);

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const exc_case_t * const c = &_cases[i];
		uint16_t row;
		uint16_t col;

		if (c->id <= PAGE1_IDS) {
			continue;
		}

		_entry_print(i);
		_entry_at(c->id, &row, &col);
		dbgio_printf("\x1b[%u;%uH%02lX", row, (unsigned int)PAGE3_COUNT_COL, (unsigned long)(_results[i].count & 0xFFUL));
	}
}

// Every page carries the title, the totals and the checksum, so each photo stands on its own.
static void
_page_draw(uint32_t page, uint32_t ok, uint32_t bad, uint32_t open, uint32_t sum)
{
	dbgio_puts("\x1b[H\x1b[2J");
	dbgio_printf("\x1b[%u;%uH" TITLE " PAGE %lu/%u", TITLE_ROW, LEFT_COL, (unsigned long)page, PAGE_COUNT);

	if (page == 1) {
		_page1_draw();
	} else if (page == 2) {
		_page2_draw();
	} else {
		_page3_draw();
	}

	dbgio_printf("\x1b[%u;%uHEXPECTED OK %02lu BAD %02lu OPEN %02lu  DONE", SUMMARY_ROW, LEFT_COL,
	    (unsigned long)ok, (unsigned long)bad, (unsigned long)open);
	dbgio_printf("\x1b[%u;%uHSUM %08lX", SUM_ROW, LEFT_COL, (unsigned long)sum);
	_screen_flush();
}

void
main(void)
{
	uint32_t ok = 0;
	uint32_t bad = 0;
	uint32_t open = 0;
	uint32_t sum = 0;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	dbgio_printf("\x1b[%u;%uH" TITLE " PAGE 1/%u", TITLE_ROW, LEFT_COL, PAGE_COUNT);
	dbgio_printf("\x1b[%u;%uHNN VV PC       SR  SP", HEADER_ROW, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHNN VV PC       SR  SP", HEADER_ROW, RIGHT_COL);
	_screen_flush();

	_vbr_table_build();

	const uint32_t dmaor = MEMORY_READ(32, DMAC_DMAOR);

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const exc_case_t * const c = &_cases[i];
		exc_result_t * const r = &_results[i];
		uint16_t row;
		uint16_t col;

		// A console that hangs shows the case it hung on: its row on page 1, or, for the rows of page 3, which is
		// not on the screen while the cases run, the summary line.
		if (c->id > PAGE1_IDS) {
			dbgio_printf("\x1b[%u;%uHRUN %02u>", SUMMARY_ROW, LEFT_COL, (unsigned int)c->id);
		} else {
			_entry_at(c->id, &row, &col);
			dbgio_printf("\x1b[%u;%uH%02u>", row, col, (unsigned int)c->id);
		}
		_screen_flush();

		if ((c->flags & F_SKIP) != 0) {
			r->mark = ' ';
			_entry_print(i);	// row 40, on page 1
			_screen_flush();
			continue;
		}

		if ((c->flags & F_NOT_RUN) != 0) {
			r->obs = _results[i - 1].obs;
			_results[i - 1].obs = 0;
		} else {
			if ((c->flags & F_DMA) != 0) {
				_dmac_clear(dmaor);
			}

			for (uint32_t w = 0; w < REC_WORDS; w++) {
				exc_rec[w] = 0;
			}

			exc_run(c->entry);

			r->vector = exc_rec[0];
			r->pc = exc_rec[1];
			r->sr = exc_rec[2];
			r->sp_drop = exc_rec[3];
			r->obs = exc_rec[4];
			r->count = exc_rec[5];

			if ((c->flags & F_DMA) != 0) {
				// Case 35's state is its own observation; case 36's goes to row 37 (picked up above).
				r->obs = _dmac_obs();
				_dmac_clear(dmaor);
			}

			if ((c->flags & F_PURGE) != 0) {
				cpu_cache_purge();
			}
		}

		r->mark = _judge(c, r);

		if (r->mark == '*') {
			bad++;
		} else if (r->mark == '?') {
			open++;
		} else {
			ok++;
		}

		if (c->id <= PAGE1_IDS) {
			_entry_print(i);
		}
		_screen_flush();
	}

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const uint32_t words[REC_WORDS] = {
			_results[i].vector, _results[i].pc, _results[i].sr, _results[i].sp_drop, _results[i].obs,
			_results[i].count
		};

		for (uint32_t w = 0; w < REC_WORDS; w++) {
			sum = ((sum << SUM_ROTATE) | (sum >> (32 - SUM_ROTATE))) ^ words[w];
		}
	}

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, (bad == 0) ? COLOR_PASS : COLOR_FAIL);

	// The pages take turns for as long as the console is on: one photo of each.
	for (uint32_t page = 1; ; page = (page % PAGE_COUNT) + 1) {
		_page_draw(page, ok, bad, open, sum);
		vdp2_tvmd_vblank_in_next_wait(PAGE_FRAMES);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
