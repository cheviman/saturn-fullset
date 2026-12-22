/**
 *    Name:         main.c
 *    Description:  The SH-2 exceptions test disc (#161): runs each case of cases.sx with its own vector table,
 *                  prints what the CPU stacked (vector, PC, SR and how far R15 dropped), one row per case in hex,
 *                  judges each row against what the SH7604 hardware manual says, or the console where it
 *                  measured otherwise, and paints the back screen green when every judged row is as expected, red
 *                  when one is not.
 *    Version:      0.7.1
 *    Created:      22-11-2026
 *    Modified:     21-12-2026 (0.7.1: comments, what the console gave, chevoz#43), 21-12-2026 (0.7.0: DME 0 before rows 35 and 36, row 41 again, last, chevoz#43), 21-12-2026 (0.6.3: row 52 not run, chevoz#43), 21-12-2026 (0.6.2: row 44 not run, chevoz#43), 21-12-2026 (0.6.1: the step disc, chevoz#43), 21-12-2026 (0.6.0: row 41 not run, chevoz#43),
 *                  30-11-2026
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
 *    0.4.0 (#233): what a misaligned access reads and writes on the bus. The manual says only that "the data accessed
 *    cannot be guaranteed" (2.2.2, p. 18) and shows aligned accesses alone (7.3, figures 7.2-7.4, p. 148), and the
 *    address error is taken after the bus cycle (4.3.2, p. 72), so the cycle is made. Rows 53-82, not judged ('?'),
 *    run before the TAS.B rows (39 on), so a console that hangs on those has drawn them. Each row fills one cache
 *    line with a known pattern, makes one access (a longword write at 4n+1, 4n+2, 4n+3, a word write at 2n+1 and
 *    2n+3, the same reads) and shows the line's middle 8 bytes after the handler returns, read through the
 *    cache-through partition (what reached the memory), with R3 for a read. Three groups of ten: high work RAM
 *    through the cache-through partition (53-62) and through the cacheable one with the cache on and the line
 *    loaded first, so the access hits it (63-72), on page 4; low work RAM through the cache-through partition
 *    (73-82), where #233 says the bus state controller splits a longword in two words, on page 5.
 *
 *    0.4.1, after 0.4.0 on the console (SAROO): the screen went blue after the cases, before a photo of pages 4-5.
 *    Low work RAM is the one memory these rows write that is not the program's own, so each low work RAM row puts
 *    the line's 16 bytes back as it found them; and the pages start at page 4 once the cases are done.
 *    //? Whether SAROO keeps anything in low work RAM is not known: 0.4.1 on the console says if this was it.
 *
 *    0.4.2, after 0.4.1 on the console (SAROO, a video): rows 53-82 all ran, then 39, and on row 41 (TAS.B to the
 *    cache's address array, H'60003000), which 0.2.0 and 0.3.0 passed, the screen went black before the pages were
 *    drawn. So pages 4 and 5 are shown for PAGE_FRAMES each right after rows 53-82, before rows 39 on run, and the
 *    run goes on after them. //? Why row 41 now kills the console is not known: the code moved, and a TAS.B that
 *    writes the address array may leave a line valid that the handler's path then hits.
 *
 *    0.5.0, after 0.4.2 on the console (30-11-2026, photos of pages 4 and 5; docs/decisions.md, #233): rows 53-82 are
 *    judged by what the console gave, _mis_expected's rule. High work RAM, through the cache-through partition and
 *    through the cache alike, drops the address bits the size doesn't use: a longword lands at +4 whatever the offset
 *    (C1C2C3C4 88898A8B), a word at +4 or +6 (D1D28687, 8485D1D2), a longword read loads 84858687 and a word read
 *    FFFF8485 or FFFF8687. Low work RAM, a 16-bit bus, makes a longword as two words, the upper at the address with
 *    A0 dropped and the lower at that address with A1 set, not + 2: at +6 and +7 both land on the same word, so the
 *    write leaves 8485C3C4 and the read loads 86878687; at +5 they are the high work RAM's. Every row vector 09, F
 *    blank, R6 = 1, except the word writes (56, 57, 66, 67, 76, 77): R6 = 2 on both buses, where row 09, a word write
 *    at an odd address too, has 1 (LATE_WORD_WRITE). After pages 4 and 5 the console hung again, as 0.4.1's video
 *    showed on row 41; the //? above stands.
 *
 *    0.6.0, after 0.5.0 on the console (21-12-2026, photos of pages 4 and 5, which gave 30-11's rows again): going on
 *    to row 39 the console reset, on the third run that died past pages 4-5, so pages 1-3 were never drawn. Row 41 is
 *    not run, as row 40 isn't, so the run can end and every page be photographed. //? Why it kills the console is
 *    still not known; it gets its own disc once pages 1-3 are read.
 *
 *    0.6.1, after 0.6.0 on the console (21-12-2026, pages 4 and 5 as before): it still died after them, so row 41
 *    is not the only one, or not the one. sh2_exceptions_step (CMakeLists.txt, SH2_EXC_STEP) is the same disc that
 *    holds each row's marker on the screen for STEP_FRAMES before running it, from row 39 on: the last marker a
 *    video shows is the row that kills the console. sh2_exceptions itself runs as 0.6.0 did.
 *
 *    0.6.2, after the step disc on the console (21-12-2026): rows 39 and 42 ran, then "ROW 44 NEXT" and the program
 *    started again from row 01, with no reset of the console: "ROW 43 NEXT" never showed. Row 44, TAS.B to the SCI's
 *    TDR, is what killed the earlier runs, and the asynchronous screen showed row 41 then. On that second run the
 *    program hung at row 47, which the first run had passed: row 44 left something behind. Row 44 is not run.
 *    //? Row 41 skipped since 0.6.0 may well be harmless; it runs again once pages 1-3 are read.
 *
 *    0.6.3, after 0.6.2's step disc on the console (21-12-2026): rows 39, 42 and 43 ran (43: vector 09, PC H'FFFFFE00,
 *    as exceptions.cpp expects), then "ROW 52 NEXT", and the screen lost its signal with no BIOS logo and the program
 *    started again from row 01, hanging at row 47 as 0.6.1's did after row 44. Row 52, a plain read at H'E0003000,
 *    does what row 44's TAS.B did, so it is not run either: the run ends and pages 1-3 can be photographed.
 *    //? What restarts the program without the BIOS, and what row 47 then hangs on, is not known.
 *
 *    0.7.0, after 0.6.3's step disc ran to its end on the console (21-12-2026; docs/decisions.md): rows 35 and 36 start
 *    with DMAOR's DME at 0, so the DMAC can't start before the case's DMAOR store. Until now DMAOR was as Janus left
 *    it, and row 36's PC (the console's after the DMAOR store, the native's after the CHCR0 store) could be either's
 *    start. DMAOR as the program found it is on page 3. Row 41, blamed for row 44's restart, runs again, last of all:
 *    if it does kill the console, "ROW 41 NEXT" on the step disc is the last marker, with page 1's rows drawn.
 *    On the console (21-12-2026): OK 66 BAD 00 OPEN 13, SUM 01CD9B80. Row 41 takes vector 9, as the native. Row 36's PC
 *    is seven NOPs after the DMAOR store (H'0600464C), where the native has none (H'0600463E): chevoz#324.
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
#define DMAOR_DME		0x00000001UL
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
#define PAGE3_DMAOR_ROW		20	// below page 3's eight rows

// Page 2: the count of cases.sx's NONE_ADDS that ran (R6) for rows 01-44, "NN*CC", 11 rows of 4 groups.
#define PAGE2_ROWS		11
#define PAGE2_GROUP_COLS	11
#define PAGE_FRAMES		480		// 8 s at 60 Hz: time to take each photo
#define PAGE_COUNT		5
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
// A misaligned word write lets two run (#233's rows 56, 57, 66, 67, 76, 77 of disc 0.4.2, on both buses), where row
// 09's, a MOV.W at an odd address too, let one. //? The rule between them is the native's choice (emu/src/sh2/sh2.cpp,
// AE_LATE_WORD_WRITE): what differs is the write's place in its fetch longword (row 09's MOV.W is the second half of
// one, the rows' the first, the ADD after it fetched with it) and the loads before it.
#define LATE_WORD_WRITE		2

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
#ifndef SH2_EXC_STEP
#define SH2_EXC_STEP		0
#endif
#if SH2_EXC_CONTROL
#define VEC_TRAPA_EXPECTED	(VEC_TRAPA + 1)
#define TITLE			"SH7604 EXCEPTIONS #161 V7.0 CONTROL"
#elif SH2_EXC_STEP
#define VEC_TRAPA_EXPECTED	VEC_TRAPA
#define TITLE			"SH7604 EXCEPTIONS #161 V7.0 STEP"
#else
#define VEC_TRAPA_EXPECTED	VEC_TRAPA
#define TITLE			"SH7604 EXCEPTIONS #161 V7.0"
#endif

// The step disc (0.6.1): how long each row's marker stays on the screen before the row runs, from row 39 on. Two
// seconds at 60 Hz, for a video at any frame rate, or a photo, to read it.
#define STEP_FRAMES		120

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
extern volatile uint32_t exc_rec[7];
extern void case_mis_lw(void);
extern void case_mis_ww(void);
extern void case_mis_lr(void);
extern void case_mis_wr(void);
extern volatile uint32_t exc_mis_args[2];

#define REC_WORDS	6		// cases.sx's _exc_rec: vector, pc, sr, sp_drop, obs, count, summed per row
#define REC_RD		6		// and R3, a misaligned read's load (#233)
#define REC_ALL_WORDS	7
#define MIS_ARG_ADDR	0		// cases.sx's _exc_mis_args: the address the access is made at
#define MIS_ARG_VALUE	1		// and the value written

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
	TAS_AE(42),
	// 44: TAS.B to the SCI's TDR, a byte of the on-chip modules: the "on-chip I/O space" of table 4.6, if it is the
	// modules and not the partition.
	// 44: it restarted the program on the console, which then hung at row 47 (the step disc, 21-12-2026), so it is
	// not run.
	{ID(44), case_44, VEC_CPU_ADDRESS_ERROR, case_44_pc, SR_CASE, 0, 0, F_SKIP, 0},
	// 43: a fetch from the on-chip modules: the PC stacked is the fetch's address, as exceptions.cpp expects. Last:
	// had the console taken no exception, it would run the modules' registers as code.
	{43, case_43, VEC_CPU_ADDRESS_ERROR, (const void *)ONCHIP_LOW, SR_CASE, 0, 0, 0, 0},
	// 52: a plain read at H'E0003000, where TAS.B hung the console (#164). Last of all: if it hangs, all else is drawn.
	// Without an exception the PC column shows the byte read.
	// On the console it restarted the program, which then hung at row 47 (0.6.2's step disc, 21-12-2026): not run.
	{52, case_52, VEC_NONE, NULL, SR_CASE, 0, 0, F_SKIP, 0},
	// 41: TAS.B to the cache's address array (H'60003000): it passed in 0.2.0 and 0.3.0; 0.6.0 to 0.6.3 left it out for
	// what row 44 did. Last of all, in case it does kill the console.
	TAS_AE(41),
};

#define CASE_COUNT	(sizeof(_cases) / sizeof(_cases[0]))

static exc_result_t _results[CASE_COUNT];
static uint32_t _dmaor_found;	// DMAOR as the program found it, on page 3 (row 36)

static void
_screen_flush(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// #233's rows (see the header). Each is one cache line (CPU_CACHE_LINE_SIZE, 16 bytes) filled with
// MIS_PATTERN_FIRST, +1, ...; the access aims at the longword MIS_TARGET bytes in, so the 8 bytes shown from there
// hold both an access aligned down (MIS_TARGET..+3, Mednafen's rule, and the console's on a 32-bit bus) and one made
// at the address as given (up to MIS_TARGET + 3 + 3, the native's before #233), and the 4 bytes on each side are the
// guard: 'G' when one changed. Since 0.5.0 each row is judged by the console's rule (_mis_expected).
#define MIS_SPAN		CPU_CACHE_LINE_SIZE
#define MIS_TARGET		4
#define MIS_SHOWN		8
#define MIS_PATTERN_FIRST	0x80
#define MIS_LONG_VALUE		0xC1C2C3C4UL	// what a longword write writes: no byte of the pattern
#define MIS_WORD_VALUE		0x0000D1D2UL	// and a word write, its low 16 bits (MOV.W Rm,@Rn)
// The partition bits A31-A29 (table 8.2, p. 216), cleared to get an address's cacheable twin.
#define MIS_PARTITION_MASK	0xE0000000UL
// Where low work RAM's rows go: any line of the MB would do, nothing of Janus or this program uses low work RAM
// (lwram.h), and the BIOS's work area is in high work RAM.
#define MIS_LOW_OFFSET		0x00080000UL
#define MIS_FIRST_ID		53
// They run right before this row, the first TAS.B: what follows may hang the console or write the cache's arrays.
#define MIS_RUN_BEFORE		39
#define MIS_PAGE_LOW		5
#define MIS_PAGE_FIRST		4	// the page shown first once the cases are done
#define MIS_LEGEND_ROW		23	// two lines, 23 and 24: row 25 stays empty for expected.json
#define MIS_HEADER_PAIRS	(MIS_SHOWN / 2)
#define MIS_RD_UNSET		0x5A5A5A5AUL	// cases.sx's MIS_RD_UNSET: R3 before a read (keep in step)

// The groups, in the order they run and are numbered.
#define MIS_HIGH_THROUGH	0	// high work RAM through the cache-through partition
#define MIS_HIGH_CACHED		1	// high work RAM through the cacheable partition, cache on, the line loaded
#define MIS_LOW_THROUGH		2	// low work RAM through the cache-through partition
#define MIS_REGIONS		3

static const char * const _mis_region_names[MIS_REGIONS] = {"HT", "HC", "LT"};

// The accesses, cases.sx's _case_mis_*.
#define MIS_LONG_WRITE		0
#define MIS_WORD_WRITE		1
#define MIS_LONG_READ		2
#define MIS_WORD_READ		3

static void (* const _mis_entries[])(void) = {case_mis_lw, case_mis_ww, case_mis_lr, case_mis_wr};

typedef struct {
	uint8_t kind;
	uint8_t offset;		// from the longword at MIS_TARGET
	char name[4];		// the label: L(ongword) or W(ord), W(rite) or R(ead), the offset
} mis_op_t;

static const mis_op_t _mis_ops[] = {
	{MIS_LONG_WRITE, 1, "LW1"}, {MIS_LONG_WRITE, 2, "LW2"}, {MIS_LONG_WRITE, 3, "LW3"},
	{MIS_WORD_WRITE, 1, "WW1"}, {MIS_WORD_WRITE, 3, "WW3"},
	{MIS_LONG_READ, 1, "LR1"}, {MIS_LONG_READ, 2, "LR2"}, {MIS_LONG_READ, 3, "LR3"},
	{MIS_WORD_READ, 1, "WR1"}, {MIS_WORD_READ, 3, "WR3"},
};

#define MIS_OPS		(sizeof(_mis_ops) / sizeof(_mis_ops[0]))
#define MIS_ROWS	(MIS_REGIONS * MIS_OPS)

typedef struct {
	uint32_t vector;
	uint32_t count;		// R6, as the other rows'
	uint32_t rd;		// R3: what a read loaded (cases.sx's MIS_RD_UNSET if nothing)
	uint8_t mem[MIS_SPAN];	// the line through the cache-through partition after the handler returned
	char flag;		// ' ', 'G' a guard byte changed, 'C' the cacheable read differs from memory, 'B' both
	char mark;		// ' ' the console's (_mis_expected), '*' not
} mis_result_t;

static mis_result_t _mis_results[MIS_ROWS];
static uint8_t _mis_high[MIS_SPAN] __aligned(MIS_SPAN);
static uint8_t _mis_ccr;	// CCR while the cached group runs, shown on pages 4 and 5

static uint32_t
_mis_base(uint32_t region)
{
	if (region == MIS_LOW_THROUGH) {
		return LWRAM_UNCACHED(MIS_LOW_OFFSET);
	}

	const uint32_t cached = (uint32_t)_mis_high & ~MIS_PARTITION_MASK;

	return (region == MIS_HIGH_CACHED) ? cached : (cached | CPU_CACHE_THROUGH);
}

// What the console gave the row (disc 0.4.2's photos, 30-11-2026; docs/decisions.md, #233), as the rule the 30 rows
// fit: the bits of the address the size doesn't use are dropped, A0 for a word and A1-A0 for a longword, on the bus
// and in the cache alike; on low work RAM's 16-bit bus a longword is two words, the upper at the address with A0
// dropped and the lower at that address with A1 set (with A1 already set, the same word: a write leaves the lower
// half, a read gives the word twice). The address error comes one instruction late (#162), two for a word write.
static void
_mis_expected(uint32_t m, uint8_t bytes[MIS_SHOWN], uint32_t *rd, uint32_t *count)
{
	const uint32_t region = m / MIS_OPS;
	const mis_op_t * const op = &_mis_ops[m % MIS_OPS];
	const uint32_t at = MIS_TARGET + op->offset;
	const uint32_t word_at = at & ~1UL;
	const uint32_t long_at = at & ~3UL;
	const uint32_t upper_at = word_at;		// low work RAM's two words of a longword
	const uint32_t lower_at = word_at | 2UL;
	const bool low = (region == MIS_LOW_THROUGH);
	uint8_t line[MIS_SPAN];

	for (uint32_t i = 0; i < MIS_SPAN; i++) {
		line[i] = (uint8_t)(MIS_PATTERN_FIRST + i);
	}

	*rd = MIS_RD_UNSET;
	*count = (op->kind == MIS_WORD_WRITE) ? LATE_WORD_WRITE : LATE_ACCESS;

	switch (op->kind) {
	case MIS_LONG_WRITE:
		if (low) {
			line[upper_at] = (uint8_t)(MIS_LONG_VALUE >> 24);
			line[upper_at + 1] = (uint8_t)(MIS_LONG_VALUE >> 16);
			line[lower_at] = (uint8_t)(MIS_LONG_VALUE >> 8);
			line[lower_at + 1] = (uint8_t)MIS_LONG_VALUE;
		} else {
			for (uint32_t i = 0; i < sizeof(uint32_t); i++) {
				line[long_at + i] = (uint8_t)(MIS_LONG_VALUE >> (24 - 8 * i));
			}
		}
		break;
	case MIS_WORD_WRITE:
		line[word_at] = (uint8_t)(MIS_WORD_VALUE >> 8);
		line[word_at + 1] = (uint8_t)MIS_WORD_VALUE;
		break;
	case MIS_LONG_READ:
		if (low) {
			*rd = ((uint32_t)line[upper_at] << 24) | ((uint32_t)line[upper_at + 1] << 16) |
			    ((uint32_t)line[lower_at] << 8) | line[lower_at + 1];
		} else {
			*rd = ((uint32_t)line[long_at] << 24) | ((uint32_t)line[long_at + 1] << 16) |
			    ((uint32_t)line[long_at + 2] << 8) | line[long_at + 3];
		}
		break;
	default:	// MIS_WORD_READ: MOV.W sign-extends
		*rd = (uint32_t)(int32_t)(int16_t)(((uint32_t)line[word_at] << 8) | line[word_at + 1]);
		break;
	}

	for (uint32_t i = 0; i < MIS_SHOWN; i++) {
		bytes[i] = line[MIS_TARGET + i];
	}
}

static void
_mis_run(uint32_t m)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
	const uint32_t region = m / MIS_OPS;
	const mis_op_t * const op = &_mis_ops[m % MIS_OPS];
	const uint32_t base = _mis_base(region);
	volatile uint8_t * const mem = (volatile uint8_t *)((base & ~MIS_PARTITION_MASK) | CPU_CACHE_THROUGH);
	volatile uint8_t * const seen = (volatile uint8_t *)base;
	mis_result_t * const r = &_mis_results[m];
	const uint8_t ccr = cpu_ioregs->ccr;
	uint8_t kept[MIS_SPAN];
	bool guard = false;
	bool cache = false;

	for (uint32_t i = 0; i < MIS_SPAN; i++) {
		kept[i] = mem[i];
		mem[i] = MIS_PATTERN_FIRST + i;
	}

	cpu_cache_purge();

	if (region == MIS_HIGH_CACHED) {
		cpu_cache_enable();
		_mis_ccr = cpu_ioregs->ccr;

		// The line in the cache before the access, so a write hits it (the cache is write-through: a write
		// that misses goes to memory alone, as the cache-through group's).
		for (uint32_t i = 0; i < MIS_SPAN; i += sizeof(uint32_t)) {
			(void)*(volatile uint32_t *)(base + i);
		}
	}

	exc_mis_args[MIS_ARG_ADDR] = base + MIS_TARGET + op->offset;
	exc_mis_args[MIS_ARG_VALUE] = (op->kind == MIS_WORD_WRITE) ? MIS_WORD_VALUE : MIS_LONG_VALUE;

	for (uint32_t w = 0; w < REC_ALL_WORDS; w++) {
		exc_rec[w] = 0;
	}

	exc_run(_mis_entries[op->kind]);

	r->vector = exc_rec[0];
	r->count = exc_rec[5];
	r->rd = exc_rec[REC_RD];

	for (uint32_t i = 0; i < MIS_SPAN; i++) {
		r->mem[i] = mem[i];

		if ((i < MIS_TARGET || i >= MIS_TARGET + MIS_SHOWN) && r->mem[i] != (uint8_t)(MIS_PATTERN_FIRST + i)) {
			guard = true;
		}

		if (region == MIS_HIGH_CACHED && seen[i] != r->mem[i]) {
			cache = true;
		}
	}

	r->flag = guard ? (cache ? 'B' : 'G') : (cache ? 'C' : ' ');

	// Judged by the console (0.5.0): the vector, the 8 bytes shown, the flag, R3 and R6.
	{
		uint8_t expected[MIS_SHOWN];
		uint32_t rd;
		uint32_t count;
		bool bad;

		_mis_expected(m, expected, &rd, &count);
		bad = (r->vector != VEC_CPU_ADDRESS_ERROR) || (r->flag != ' ') || (r->rd != rd) || (r->count != count);

		for (uint32_t i = 0; i < MIS_SHOWN; i++) {
			if (r->mem[MIS_TARGET + i] != expected[i]) {
				bad = true;
			}
		}

		r->mark = bad ? '*' : ' ';
	}

	// The line as it was: low work RAM is not this program's (lwram.h), high work RAM's line is _mis_high.
	for (uint32_t i = 0; i < MIS_SPAN; i++) {
		mem[i] = kept[i];
	}

	cpu_cache_purge();
	cpu_ioregs->ccr = ccr;
	cpu_cache_ccr_sync();
}

// "NN*AT OP  VV BBBBBBBBBBBBBBBB F RRRRRRRR CC": row, the mark (' ' the console's, '*' not), group, access, vector,
// the 8 bytes from MIS_TARGET, the flag, R3 for a read, R6.
static void
_mis_print(uint32_t m)
{
	const uint32_t region = m / MIS_OPS;
	const mis_op_t * const op = &_mis_ops[m % MIS_OPS];
	const mis_result_t * const r = &_mis_results[m];
	const uint32_t line = (region == MIS_LOW_THROUGH) ? (m % MIS_OPS) : m;

	dbgio_printf("\x1b[%u;%uH%02u%c%s %s ", (unsigned int)(FIRST_ROW + line), LEFT_COL,
	    (unsigned int)(MIS_FIRST_ID + m), r->mark, _mis_region_names[region], op->name);

	if (r->vector == VEC_NONE) {
		dbgio_puts("--");
	} else {
		dbgio_printf("%02lX", (unsigned long)(r->vector & 0xFFUL));
	}

	dbgio_puts(" ");

	for (uint32_t i = MIS_TARGET; i < MIS_TARGET + MIS_SHOWN; i++) {
		dbgio_printf("%02X", (unsigned int)r->mem[i]);
	}

	dbgio_printf(" %c ", r->flag);

	if (op->kind == MIS_LONG_READ || op->kind == MIS_WORD_READ) {
		dbgio_printf("%08lX", (unsigned long)r->rd);
	} else {
		dbgio_puts("--------");
	}

	dbgio_printf(" %02lX", (unsigned long)(r->count & 0xFFUL));
}

// Page 4: the high work RAM groups; page 5: low work RAM's. Both with the header and the legend.
static void
_mis_page_draw(uint32_t page)
{
	dbgio_printf("\x1b[%u;%uHNN AT OP  VV ", HEADER_ROW, LEFT_COL);

	for (uint32_t i = 0; i < MIS_HEADER_PAIRS; i++) {
		dbgio_printf("+%X  ", (unsigned int)(MIS_TARGET + 2 * i));
	}

	dbgio_puts(" F RD       R6");

	for (uint32_t m = 0; m < MIS_ROWS; m++) {
		const uint32_t region = m / MIS_OPS;

		if ((region == MIS_LOW_THROUGH) == (page == MIS_PAGE_LOW)) {
			_mis_print(m);
		}
	}

	dbgio_printf("\x1b[%u;%uHPATTERN %02X-%02X, L %08lX, W %04lX, CCR %02X", MIS_LEGEND_ROW, LEFT_COL,
	    MIS_PATTERN_FIRST, (unsigned int)(MIS_PATTERN_FIRST + MIS_SPAN - 1), (unsigned long)MIS_LONG_VALUE,
	    (unsigned long)MIS_WORD_VALUE, (unsigned int)_mis_ccr);
	dbgio_printf("\x1b[%u;%uHF: G +0-%X OR +%X-%X CHANGED, C CACHE DIFFERS", MIS_LEGEND_ROW + 1, LEFT_COL,
	    MIS_TARGET - 1, MIS_TARGET + MIS_SHOWN, (unsigned int)(MIS_SPAN - 1));
}

// The rows of #233, each announced on the summary line first, as page 3's.
static void
_mis_run_all(void)
{
	for (uint32_t m = 0; m < MIS_ROWS; m++) {
		dbgio_printf("\x1b[%u;%uHRUN %02u>", SUMMARY_ROW, LEFT_COL, (unsigned int)(MIS_FIRST_ID + m));
		_screen_flush();
		_mis_run(m);
	}
}

static uint32_t
_sum_fold(uint32_t sum, uint32_t word)
{
	return ((sum << SUM_ROTATE) | (sum >> (32 - SUM_ROTATE))) ^ word;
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

// Channel 0 off, TE and AE cleared (each by reading 1 and writing 0), DMAOR left as `dmaor` says, AE aside.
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
		// Row 40 hung 0.1.0 and row 41 from 0.4.1 on: the rows' comments say which version.
		dbgio_puts("SKIPPED: HANGS");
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

	dbgio_printf("\x1b[%u;%uHDMAOR AT START %08lX", PAGE3_DMAOR_ROW, LEFT_COL, (unsigned long)_dmaor_found);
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
	} else if (page == 3) {
		_page3_draw();
	} else {
		_mis_page_draw(page);
	}

	dbgio_printf("\x1b[%u;%uHEXPECTED OK %02lu BAD %02lu OPEN %02lu  DONE", SUMMARY_ROW, LEFT_COL,
	    (unsigned long)ok, (unsigned long)bad, (unsigned long)open);
	dbgio_printf("\x1b[%u;%uHSUM %08lX", SUM_ROW, LEFT_COL, (unsigned long)sum);
	_screen_flush();
}

// Pages 4 and 5 as soon as #233's rows are done, before the rows that may hang the console (0.4.2): a photo of
// each, whatever happens after.
static void
_mis_pages_hold(void)
{
	for (uint32_t page = MIS_PAGE_FIRST; page <= PAGE_COUNT; page++) {
		dbgio_puts("\x1b[H\x1b[2J");
		dbgio_printf("\x1b[%u;%uH" TITLE " PAGE %lu/%u", TITLE_ROW, LEFT_COL, (unsigned long)page, PAGE_COUNT);
		_mis_page_draw(page);
		dbgio_printf("\x1b[%u;%uHROWS %02u-%02u DONE, %02u ON NEXT", SUMMARY_ROW, LEFT_COL, MIS_FIRST_ID,
		    (unsigned int)(MIS_FIRST_ID + MIS_ROWS - 1), MIS_RUN_BEFORE);
		_screen_flush();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FRAMES);
	}
}

// Page 1 again with the rows run so far (the first `upto` of _cases), for the run to go on.
static void
_page1_resume(uint32_t upto)
{
	dbgio_puts("\x1b[H\x1b[2J");
	dbgio_printf("\x1b[%u;%uH" TITLE " PAGE 1/%u", TITLE_ROW, LEFT_COL, PAGE_COUNT);
	dbgio_printf("\x1b[%u;%uHNN VV PC       SR  SP", HEADER_ROW, LEFT_COL);
	dbgio_printf("\x1b[%u;%uHNN VV PC       SR  SP", HEADER_ROW, RIGHT_COL);

	for (uint32_t j = 0; j < upto; j++) {
		if (_cases[j].id <= PAGE1_IDS) {
			_entry_print(j);
		}
	}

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

	_dmaor_found = dmaor;

	for (uint32_t i = 0; i < CASE_COUNT; i++) {
		const exc_case_t * const c = &_cases[i];
		exc_result_t * const r = &_results[i];
		uint16_t row;
		uint16_t col;

		if (c->id == MIS_RUN_BEFORE) {
			_mis_run_all();

			for (uint32_t m = 0; m < MIS_ROWS; m++) {
				if (_mis_results[m].mark == '*') {
					bad++;
				} else {
					ok++;
				}
			}

			_mis_pages_hold();
			_page1_resume(i);
		}

		// A console that hangs shows the case it hung on: its row on page 1, or, for the rows of page 3, which is
		// not on the screen while the cases run, the summary line.
		if (c->id > PAGE1_IDS) {
			dbgio_printf("\x1b[%u;%uHRUN %02u>", SUMMARY_ROW, LEFT_COL, (unsigned int)c->id);
		} else {
			_entry_at(c->id, &row, &col);
			dbgio_printf("\x1b[%u;%uH%02u>", row, col, (unsigned int)c->id);
		}
		_screen_flush();

#if SH2_EXC_STEP
		// The step disc: the row about to run, held, so the last one a video shows is the row that killed the console.
		if (c->id >= MIS_RUN_BEFORE) {
			dbgio_printf("\x1b[%u;%uHSTEP: ROW %02u NEXT", SUM_ROW, LEFT_COL, (unsigned int)c->id);
			_screen_flush();
			vdp2_tvmd_vblank_in_next_wait(STEP_FRAMES);
		}
#endif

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
				_dmac_clear(dmaor & ~DMAOR_DME);	// only the case's own DMAOR store may start the channel
			}

			for (uint32_t w = 0; w < REC_ALL_WORDS; w++) {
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
			sum = _sum_fold(sum, words[w]);
		}
	}

	for (uint32_t m = 0; m < MIS_ROWS; m++) {
		const mis_result_t * const r = &_mis_results[m];

		sum = _sum_fold(sum, r->vector);
		sum = _sum_fold(sum, r->count);
		sum = _sum_fold(sum, r->rd);

		for (uint32_t i = 0; i < MIS_SPAN; i += sizeof(uint32_t)) {
			sum = _sum_fold(sum, ((uint32_t)r->mem[i] << 24) | ((uint32_t)r->mem[i + 1] << 16) |
			    ((uint32_t)r->mem[i + 2] << 8) | r->mem[i + 3]);
		}

		sum = _sum_fold(sum, (uint32_t)r->flag);
	}

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, (bad == 0) ? COLOR_PASS : COLOR_FAIL);

	// The pages take turns for as long as the console is on: one photo of each.
	// Page 4 first: #233's rows, the ones a photo is wanted of now (0.4.1).
	for (uint32_t page = MIS_PAGE_FIRST; ; page = (page % PAGE_COUNT) + 1) {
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
