/**
 *    Name:         main.c
 *    Description:  The compression disc (#34): reads every corpus file from the disc once per candidate (the file
 *                  as it is and its stream in each format), unpacks each stream to high work RAM, VDP1 VRAM and
 *                  VDP2 VRAM with the SDK's decoders, times the reads and the unpacking with the master's FRT
 *                  (cpu_perf, #114), checks every output against the file, runs the two controls (memcpy against
 *                  the manual's and bus_timing's cycles, one flipped byte), writes it all to VDP2 VRAM for
 *                  sdk/tests/compress.py, and shows it on the screen for a console with no link. While it
 *                  measures, the back screen's bars say the phase and the file (compress_test.h); built with
 *                  COMPRESS_TRACE the display never goes off and a line of text names each step before it runs.
 *    Version:      0.2.5
 *    Created:      29-11-2026
 *    Modified:     21-12-2026 (0.2.5: the memcpy control's copy is control_copy, the loop its references are of, #926),
 *                  18-12-2026 (0.2.4: the screen's title says the disc's version, #850),
 *                  17-12-2026 (0.2.3: the memcpy control's windows at SR mask 15, so the FRT's overflow handler never runs
 *                  inside one, and the wrap control that proves it, #850),
 *                  30-11-2026 (0.2.0: the progress bars and the trace build: the console's run of 0.1.0 stayed
 *                  black for long, with the display off from the start and nothing drawn before the end; 0.2.1: the
 *                  memcpy control against the console's figures, and a file page's rows within 40 columns; 0.2.2:
 *                  memalign from Janus's <malloc.h>, #334)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <bcl.h>
#include <crc.h>
#include <malloc.h> /* memalign (#334) */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "compress_test.h"

// Written by compress.py: CORPUS_FILES, the folder, the extensions, and each file's name, kind, size and the
// CRC of each of its streams as the build wrote them.
#include "corpus.h"

#define RECORD		((volatile uint32_t *)VDP2_VRAM_ADDR(0, COMPRESS_RECORD_OFFSET))
#define BACK		((volatile uint16_t *)VDP2_VRAM_ADDR(0, COMPRESS_BACK_OFFSET))
#define BACK_VRAM	VDP2_VRAM_ADDR(0, COMPRESS_BACK_OFFSET)

_Static_assert(COMPRESS_RECORD_OFFSET + COMPRESS_RECORD_WORDS * 4 <= COMPRESS_BACK_OFFSET,
    "the back screen's table is past the record");
_Static_assert(COMPRESS_BACK_SLOT0 + CORPUS_FILES * COMPRESS_BACK_SLOT_LINES <= COMPRESS_BACK_LINES,
    "a bar for every corpus file");
#define PATH_MAX_LENGTH	32

// The FRT's interrupt only, as frt_perf's FRT_ONLY case: the CPU at 14 lets the OVI (15) count the wraps, and
// the SCU masked keeps its V-BLANK-IN (also 15 on the master) out of the time. The unpacking's windows last many
// wraps, so they need it: the handler's ticks, about one in 4000 of a wrap, stay in them. The memcpy control's windows
// don't (compress_test.h's COMPRESS_CTL_MASK).
#define MASK_FRT_ONLY	14

static cpu_perf_t _perf;
static uint32_t _failures;

// ---------- Timing ----------

static uint8_t _saved_cpu_mask;
static uint32_t _saved_scu_mask;

static void
_quiet_begin(uint8_t cpu_mask)
{
	_saved_scu_mask = scu_ic_mask_get();
	scu_ic_mask_set(SCU_IC_MASK_ALL);
	_saved_cpu_mask = cpu_intc_mask_get();
	cpu_intc_mask_set(cpu_mask);
	cpu_perf_clear(&_perf);
	cpu_perf_start(&_perf);
}

static uint32_t
_quiet_end(void)
{
	cpu_perf_stop(&_perf);
	cpu_intc_mask_set(_saved_cpu_mask);
	scu_ic_mask_set(_saved_scu_mask);
	return cpu_perf_ticks_get(&_perf);
}

// The display register is written at the sync's VBLANK, so wait until it actually changes (bus_timing's).
static void
_display_wait(bool on)
{
	if (on) {
		vdp2_tvmd_display_set();
	} else {
		vdp2_tvmd_display_clear();
	}
	vdp2_sync();
	vdp2_sync_wait();
	while (vdp2_tvmd_display() != on) {
	}
}

// ---------- The progress, for a console with no link ----------

enum {
	PH_BOOT,
	PH_MEMCPY,
	PH_OPEN,
	PH_MEASURE,
	PH_FLIP,
	PH_PHASES
};

// A colour a phase, told apart on a photo: white, yellow, cyan, green, magenta.
static const rgb1555_t _phase_color[PH_PHASES] = {
	RGB1555_INITIALIZER(1, 31, 31, 31),
	RGB1555_INITIALIZER(1, 31, 31, 0),
	RGB1555_INITIALIZER(1, 0, 31, 31),
	RGB1555_INITIALIZER(1, 0, 31, 0),
	RGB1555_INITIALIZER(1, 31, 0, 31)
};
static const rgb1555_t _bar_done = RGB1555_INITIALIZER(1, 31, 31, 31);
static const rgb1555_t _bar_ahead = RGB1555_INITIALIZER(1, 8, 8, 8);
static const rgb1555_t _black = RGB1555_INITIALIZER(1, 0, 0, 0);

// The back screen's table: vdp2_sync copies it to BACK_VRAM when one runs; between them _progress writes both.
static rgb1555_t _back[COMPRESS_BACK_LINES];

// The bars for phase on corpus file f (compress_test.h). The CPU writes the table to VRAM itself: from the
// display going off to the pages no vdp2_sync runs. A few hundred writes, never inside a timed window.
static void
_progress(uint32_t phase, uint32_t f)
{
	for (uint32_t l = 0; l < COMPRESS_BACK_LINES; l++) {
		rgb1555_t color = _black;

		if (l < COMPRESS_BACK_PHASE_LINES) {
			color = _phase_color[phase];
		} else if (l >= COMPRESS_BACK_SLOT0) {
			const uint32_t slot = (l - COMPRESS_BACK_SLOT0) / COMPRESS_BACK_SLOT_LINES;
			const uint32_t in_slot = (l - COMPRESS_BACK_SLOT0) % COMPRESS_BACK_SLOT_LINES;

			if (slot < CORPUS_FILES && in_slot < COMPRESS_BACK_SLOT_BAR) {
				if (phase < PH_OPEN || slot > f) {
					color = _bar_ahead;
				} else if (slot < f) {
					color = _bar_done;
				} else {
					color = _phase_color[phase];
				}
			}
		}
		_back[l] = color;
		BACK[l] = color.raw;
	}
}

#ifdef COMPRESS_TRACE
static void _trace(const char *step, uint32_t f, uint32_t rep, uint32_t c, uint32_t d);
#define TRACE(step, f, rep, c, d)	_trace((step), (f), (rep), (c), (d))
#else
#define TRACE(step, f, rep, c, d)	((void)0)
#endif
// TRACE's "none" for a file, rep, candidate or destination the step has no use for.
#define NONE			UINT32_MAX

// ---------- Destinations and decoders ----------

static uint8_t *_out_hwram;

static uint8_t *
_dest(uint32_t d)
{
	if (d == COMPRESS_DEST_HWRAM) {
		return _out_hwram;
	}
	if (d == COMPRESS_DEST_VDP1) {
		return (uint8_t *)VDP1_VRAM(COMPRESS_VDP1_OFFSET);
	}
	return (uint8_t *)VDP2_VRAM_ADDR(COMPRESS_VDP2_BANK, 0);
}

// Unpacks candidate c's stream into out, whose file is size bytes. Returns the bytes written, or -1 when the
// decoder refused the stream. libbcl's RLE, LZ77, Huffman and PRS return nothing: they are taken to have written
// the file, and the CRC says whether they did.
static int32_t
_unpack(uint32_t c, uint8_t *in, uint32_t in_size, uint8_t *out, uint32_t size)
{
	switch (c) {
	case COMPRESS_CAND_COPY:
		(void)memcpy(out, in, in_size);
		return (int32_t)in_size;
	case COMPRESS_CAND_RLE:
		bcl_rle_decompress(in, out, in_size);
		return (int32_t)size;
	case COMPRESS_CAND_LZ77:
		bcl_lz_decompress(in, out, in_size);
		return (int32_t)size;
	case COMPRESS_CAND_HUFFMAN:
		bcl_huffman_decompress(in, out, in_size, size);
		return (int32_t)size;
	case COMPRESS_CAND_PRS:
		bcl_prs_decompress(in, out);
		return (int32_t)size;
	case COMPRESS_CAND_LZ4:
		return bcl_lz4_decompress(in, out, in_size, size);
	default:
		return bcl_lzsa2_decompress(in, out, in_size, size);
	}
}

static void
_guard_fill(uint8_t *out, uint32_t size)
{
	(void)memset(out + size, COMPRESS_GUARD_BYTE, COMPRESS_GUARD);
}

static bool
_guard_intact(const uint8_t *out, uint32_t size)
{
	for (uint32_t i = 0; i < COMPRESS_GUARD; i++) {
		if (out[size + i] != COMPRESS_GUARD_BYTE) {
			return false;
		}
	}
	return true;
}

// ---------- The memcpy control ----------

static void
_control_memcpy(void)
{
	uint8_t * const src = memalign(16, COMPRESS_CTL_SIZE);
	uint8_t * const hwram = memalign(16, COMPRESS_CTL_SIZE);

	assert(src != NULL && hwram != NULL);
	for (uint32_t i = 0; i < COMPRESS_CTL_SIZE; i++) {
		src[i] = (uint8_t)(i * 7 + 1);
	}

	for (uint32_t d = 0; d < COMPRESS_DESTS; d++) {
		uint8_t * const dst = (d == COMPRESS_DEST_HWRAM) ? hwram : _dest(d);

		TRACE("memcpy", NONE, NONE, NONE, d);
		// Twice before: the source's lines and the copy's are in the cache when the time starts.
		control_copy(dst, src, COMPRESS_CTL_SIZE);
		control_copy(dst, src, COMPRESS_CTL_SIZE);

		_quiet_begin(COMPRESS_CTL_MASK);
		for (uint32_t k = 0; k < COMPRESS_CTL_COPIES; k++) {
			control_copy(dst, src, COMPRESS_CTL_SIZE);
		}
		const uint32_t full = _quiet_end();

		_quiet_begin(COMPRESS_CTL_MASK);
		for (uint32_t k = 0; k < COMPRESS_CTL_COPIES; k++) {
			control_copy(dst, src, COMPRESS_CTL_SIZE / 2);
		}
		const uint32_t half = _quiet_end();

		// At mask 15 a window counts one wrap at most (compress_test.h): a longer one reads wrong, not slow.
		if (full >= COMPRESS_FRC_TICKS) {
			_failures++;
		}

		RECORD[COMPRESS_W_CTL + 2 * d] = full;
		RECORD[COMPRESS_W_CTL + 2 * d + 1] = half;
	}

	free(hwram);
	free(src);
}

// The wrap control (#850): the memcpy control's whole-copies window to high work RAM twice, once with FRC set to 0, so
// the wrap is past the window, and once with FRC set so that the wrap falls in the window's middle, as the VDP2's
// window fell on it in the join that found the handler's ticks in a figure. FRC is set to a value before the window
// starts, and cpu_perf_start reads it after: the interval is what it counts from there. The two must be within
// COMPRESS_WRAP_TOLERANCE_TICKS (compress.py); at COMPRESS_CTL_MASK 14 the second holds the overflow handler.
static void
_control_wrap(void)
{
	uint8_t * const src = memalign(16, COMPRESS_CTL_SIZE);
	uint8_t * const dst = memalign(16, COMPRESS_CTL_SIZE);

	assert(src != NULL && dst != NULL);
	for (uint32_t i = 0; i < COMPRESS_CTL_SIZE; i++) {
		src[i] = (uint8_t)(i * 7 + 1);
	}

	TRACE("wrap", NONE, NONE, NONE, NONE);
	control_copy(dst, src, COMPRESS_CTL_SIZE);
	control_copy(dst, src, COMPRESS_CTL_SIZE);

	uint32_t ticks[2] = { 0, 0 };

	for (uint32_t w = 0; w < 2; w++) {
		// The first pass starts FRC at 0; the second starts it half of what the first took short of the wrap, so
		// the wrap falls in the middle of the window.
		cpu_frt_count_set((uint16_t)((w == 0) ? 0 : (COMPRESS_FRC_TICKS - ticks[0] / 2)));

		_quiet_begin(COMPRESS_CTL_MASK);
		for (uint32_t k = 0; k < COMPRESS_CTL_COPIES; k++) {
			control_copy(dst, src, COMPRESS_CTL_SIZE);
		}
		ticks[w] = _quiet_end();
	}

	// The first window must be one the half can be taken of, and well under a wrap.
	if (ticks[0] == 0 || ticks[0] >= COMPRESS_FRC_TICKS / 2) {
		_failures++;
	}
	RECORD[COMPRESS_W_WRAP] = ticks[0];
	RECORD[COMPRESS_W_WRAP + 1] = ticks[1];

	free(dst);
	free(src);
}

// ---------- The corpus ----------

// The file as it is (the outputs' reference, read once), the stream of the candidate being measured, and where
// each candidate's file is on the disc. One stream at a time: a long PCM file is 160 KB, and seven streams of
// it don't fit in high work RAM beside the program.
static uint8_t *_raw;
static uint8_t *_buf;
static fad_t _fad[COMPRESS_CANDS];
static uint32_t _size[COMPRESS_CANDS];

static volatile uint32_t *
_cand_record(uint32_t f, uint32_t c)
{
	return &RECORD[COMPRESS_W_FILE0 + f * COMPRESS_FILE_WORDS + COMPRESS_F_CAND0 + c * COMPRESS_CAND_WORDS];
}

// Finds each candidate's file of corpus file f, allocates the buffers and reads the file as it is. False when
// one is missing.
static bool
_corpus_open(uint32_t f)
{
	const corpus_file_t * const file = &corpus[f];
	uint32_t biggest = 0;
	bool ok = true;

	assert(file->size <= COMPRESS_FILE_MAX);

	for (uint32_t c = 0; c < COMPRESS_CANDS; c++) {
		char path[PATH_MAX_LENGTH];
		cdfs_path_entry_t entry;

		(void)snprintf(path, sizeof(path), "%s/%s.%s", CORPUS_FOLDER, file->name, corpus_ext[c]);
		if (cdfs_path_find(path, &entry) != 0 || entry.type != CDFS_ENTRY_TYPE_FILE) {
			_cand_record(f, c)[COMPRESS_C_STATUS] |= COMPRESS_S_MISSING;
			ok = false;
			continue;
		}
		_fad[c] = entry.starting_fad;
		_size[c] = entry.size;
		_cand_record(f, c)[COMPRESS_C_SIZE] = entry.size;
		biggest = (entry.size > biggest) ? entry.size : biggest;
	}
	if (!ok) {
		return false;
	}

	_raw = malloc(file->size);
	_buf = malloc(biggest);
	assert(_raw != NULL && _buf != NULL);
	if (_size[COMPRESS_CAND_COPY] != file->size ||
	    cd_block_sectors_read(_fad[COMPRESS_CAND_COPY], _raw, file->size) != 0 ||
	    crc_calculate(_raw, file->size) != file->crc[COMPRESS_CAND_COPY]) {
		_cand_record(f, COMPRESS_CAND_COPY)[COMPRESS_C_STATUS] |= COMPRESS_S_READ_CRC;
		return false;
	}
	return true;
}

static void
_corpus_close(void)
{
	free(_buf);
	free(_raw);
	_buf = NULL;
	_raw = NULL;
}

// Reads candidate c's stream into _buf, timed, and checks its bytes against the build's CRC: a read that gives
// other bytes (the SAROO's multi-sector reads are suspected of it, not measured) shows as a failure, not as a
// fast decoder.
static void
_read(uint32_t f, uint32_t c, uint32_t rep)
{
	volatile uint32_t * const rec = _cand_record(f, c);

	cpu_perf_clear(&_perf);
	cpu_perf_start(&_perf);
	const int r = cd_block_sectors_read(_fad[c], _buf, _size[c]);
	cpu_perf_stop(&_perf);
	rec[COMPRESS_C_READ + rep] = cpu_perf_ticks_get(&_perf);

	if (r != 0 || crc_calculate(_buf, _size[c]) != corpus[f].crc[c]) {
		rec[COMPRESS_C_STATUS] |= COMPRESS_S_READ_CRC;
	}
}

// Unpacks _buf (candidate c's stream) to destination d, timed, from a cache purged before: every candidate
// starts from the same cache, as a load does after other work. Then checks the output.
static void
_unpack_timed(uint32_t f, uint32_t c, uint32_t d, uint32_t rep)
{
	volatile uint32_t * const rec = _cand_record(f, c);
	const uint32_t size = corpus[f].size;
	uint8_t * const out = _dest(d);

	(void)memset(out, 0, size);
	_guard_fill(out, size);
	cpu_cache_purge();

	_quiet_begin(MASK_FRT_ONLY);
	const int32_t r = _unpack(c, _buf, _size[c], out, size);
	rec[COMPRESS_C_UNPACK + d * COMPRESS_REPS + rep] = _quiet_end();

	uint32_t status = 0;
	if (r < 0) {
		status |= COMPRESS_S_REFUSED;
	}
	if (crc_calculate(out, size) != corpus[f].crc[COMPRESS_CAND_COPY]) {
		status |= COMPRESS_S_OUT_CRC;
	}
	if (rep == 0 && memcmp(out, _raw, size) != 0) {
		status |= COMPRESS_S_OUT_BYTES;
	}
	if (!_guard_intact(out, size)) {
		status |= COMPRESS_S_GUARD;
	}
	rec[COMPRESS_C_STATUS] |= status;
}

// Each rep takes every candidate once, in the rep's rotated order: its read, then its unpacking to each
// destination.
static void
_corpus_measure(uint32_t f)
{
	for (uint32_t rep = 0; rep < COMPRESS_REPS; rep++) {
		for (uint32_t i = 0; i < COMPRESS_CANDS; i++) {
			const uint32_t c = (i + rep) % COMPRESS_CANDS;

			TRACE("read", f, rep, c, NONE);
			_read(f, c, rep);
			for (uint32_t d = 0; d < COMPRESS_DESTS; d++) {
				TRACE("unpack", f, rep, c, d);
				_unpack_timed(f, c, d, rep);
			}
		}
	}
}

// The flipped byte, on the first corpus file's streams (compress_test.h): only the decoders that bound their
// output.
static void
_control_flip(void)
{
	const uint32_t size = corpus[0].size;

	for (uint32_t c = 0; c < COMPRESS_CANDS; c++) {
		uint32_t result = COMPRESS_FLIP_NOT_RUN;

		if (c == COMPRESS_CAND_LZ4 || c == COMPRESS_CAND_LZSA2) {
			TRACE("flip", 0, NONE, c, COMPRESS_DEST_HWRAM);
			if (cd_block_sectors_read(_fad[c], _buf, _size[c]) != 0) {
				_failures++;
			}
			_buf[_size[c] / 2] ^= COMPRESS_FLIP_XOR;

			_guard_fill(_out_hwram, size);
			const int32_t r = _unpack(c, _buf, _size[c], _out_hwram, size);

			if (r < 0) {
				result = COMPRESS_FLIP_REFUSED;
			} else if (crc_calculate(_out_hwram, size) != corpus[0].crc[COMPRESS_CAND_COPY]) {
				result = COMPRESS_FLIP_CRC;
			} else {
				result = COMPRESS_FLIP_MISSED;
				_failures++;
			}
			if (!_guard_intact(_out_hwram, size)) {
				_failures++;
			}
		}
		RECORD[COMPRESS_W_FLIP + c] = result;
	}
}

// ---------- The screen, for a console ----------

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#ifdef COMPRESS_TRACE
#define VERSION			"compress 0.2.5 trace (#34)"
#else
#define VERSION			"compress 0.2.5 (#34)"
#endif
#define PAGE_FIELDS		480	// 8 s at 60 Hz a page, then the next, round and round, for a photo of each
#define X10			10
#define X100			100
#define PERCENT_X100		10000

static const char * const _cand_names[COMPRESS_CANDS] = { "copy", "rle", "lz77", "huff", "prs", "lz4", "lzsa2" };
static const char * const _dest_names[COMPRESS_DESTS] = { "hwram", "vdp1", "vdp2" };

#ifdef COMPRESS_TRACE
// The step about to run, on the screen before it runs: when the console stops, the screen names the step it
// stopped in. The display is on throughout in this build, so its times aren't the measuring disc's.
static void
_trace(const char *step, uint32_t f, uint32_t rep, uint32_t c, uint32_t d)
{
	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);
	dbgio_printf(AT(3, 1) "step  %s", step);
	if (f != NONE) {
		dbgio_printf(AT(4, 1) "file  %lu/%lu %s", (unsigned long)(f + 1), (unsigned long)CORPUS_FILES,
		    corpus[f].name);
	}
	if (rep != NONE) {
		dbgio_printf(AT(5, 1) "rep   %lu/%lu", (unsigned long)(rep + 1), (unsigned long)COMPRESS_REPS);
	}
	if (c != NONE) {
		dbgio_printf(AT(6, 1) "cand  %s", _cand_names[c]);
	}
	if (d != NONE) {
		dbgio_printf(AT(7, 1) "dest  %s", _dest_names[d]);
	}
	dbgio_printf(AT(9, 1) "failures so far %lu", (unsigned long)_failures);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}
#endif

// The median of the reps (an odd count) and their spread, max - min.
static void
_reps(volatile const uint32_t *ticks, uint32_t *median, uint32_t *spread)
{
	uint32_t v[COMPRESS_REPS];

	for (uint32_t i = 0; i < COMPRESS_REPS; i++) {
		uint32_t t = ticks[i];
		uint32_t j = i;
		for (; j > 0 && v[j - 1] > t; j--) {
			v[j] = v[j - 1];
		}
		v[j] = t;
	}
	*median = v[COMPRESS_REPS / 2];
	*spread = v[COMPRESS_REPS - 1] - v[0];
}

// The memcpy control's iteration in hundredths of a cycle, and its error against the expected, in hundredths
// of a percent.
static uint32_t
_ctl_cycles_x100(uint32_t d)
{
	const uint32_t full = RECORD[COMPRESS_W_CTL + 2 * d];
	const uint32_t half = RECORD[COMPRESS_W_CTL + 2 * d + 1];
	const uint64_t cycles_x100 = (uint64_t)(full - half) * COMPRESS_TICK_CYCLES * X100;

	return (uint32_t)((cycles_x100 + COMPRESS_CTL_ITERATIONS / 2) / COMPRESS_CTL_ITERATIONS);
}

static const uint32_t _ctl_expected_x100[COMPRESS_DESTS] = {
	COMPRESS_CTL_CYCLES_X100_HWRAM, COMPRESS_CTL_CYCLES_X100_VDP1, COMPRESS_CTL_CYCLES_X100_VDP2
};

static void
_page_controls(void)
{

	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "files %lu failures %lu", (unsigned long)RECORD[COMPRESS_W_FILES],
	    (unsigned long)RECORD[COMPRESS_W_FAILURES]);
	dbgio_printf(AT(4, 1) "memcpy cycles/longword, 1%% ok");
	dbgio_printf(AT(5, 1) "dest   measured console  err%%");
	for (uint32_t d = 0; d < COMPRESS_DESTS; d++) {
		const uint32_t m = _ctl_cycles_x100(d);
		const uint32_t e = _ctl_expected_x100[d];
		const uint32_t off = (m > e) ? (m - e) : (e - m);
		const uint32_t err = (off * PERCENT_X100 + e / 2) / e;

		dbgio_printf("\x1b[%lu;1H%-6s %4lu.%02lu %5lu.%02lu %lu.%02lu %s", (unsigned long)(6 + d), _dest_names[d],
		    (unsigned long)(m / X100), (unsigned long)(m % X100), (unsigned long)(e / X100),
		    (unsigned long)(e % X100), (unsigned long)(err / X100), (unsigned long)(err % X100),
		    (err <= COMPRESS_CTL_TOLERANCE_X100) ? "ok" : "OFF");
	}
	{
		const uint32_t off = RECORD[COMPRESS_W_WRAP];
		const uint32_t on = RECORD[COMPRESS_W_WRAP + 1];
		const uint32_t diff = (on > off) ? (on - off) : (off - on);

		dbgio_printf(AT(9, 1) "wrap off %lu on %lu %s", (unsigned long)off, (unsigned long)on,
		    (diff <= COMPRESS_WRAP_TOLERANCE_TICKS) ? "ok" : "OFF");
	}
	dbgio_printf(AT(10, 1) "flipped byte: 1 crc 2 refused 3 MISSED");
	for (uint32_t c = 0; c < COMPRESS_CANDS; c++) {
		dbgio_printf("\x1b[%lu;1H%-6s %lu", (unsigned long)(11 + c), _cand_names[c],
		    (unsigned long)RECORD[COMPRESS_W_FLIP + c]);
	}
}

// A value in tenths as a field of 5 or 6 characters, its leading space included: with its decimal while it fits,
// whole when it has more digits, capped past that. The console's run of 0.2.0 showed why: a Huffman row with three
// digits of cycles a byte went past the screen's 40 columns and wrapped, and its read was cut.
#define FIELD_C_B			4	// " 52.8", "  205"
#define FIELD_WIDE			5	// " 296.1", "  1558", ">99999"
static void
_x10_print(uint32_t x10, uint32_t width)
{
	const uint32_t whole = x10 / X10;

	if (width == FIELD_C_B) {
		if (whole < 100) {
			dbgio_printf(" %2lu.%lu", (unsigned long)whole, (unsigned long)(x10 % X10));
		} else {
			dbgio_printf(" %4lu", (unsigned long)((whole < 10000) ? whole : 9999));
		}
	} else if (whole < 1000) {
		dbgio_printf(" %3lu.%lu", (unsigned long)whole, (unsigned long)(x10 % X10));
	} else if (whole < 100000) {
		dbgio_printf(" %5lu", (unsigned long)whole);
	} else {
		dbgio_printf(">99999");
	}
}

// A file's page: per candidate its stream's size and ratio, the median cycles a byte into each destination and
// the median read in ms; then each of those four's spread, max - min of the reps, in percent of its median.
static void
_page_file(uint32_t f)
{
	const uint32_t size = corpus[f].size;
	const cpu_perf_clock_t clock = (cpu_perf_clock_t)RECORD[COMPRESS_W_CLOCK];

	dbgio_printf("\x1b[2J" AT(1, 1) "%s %s %lu bytes, %lu reps", corpus[f].name, corpus[f].kind,
	    (unsigned long)size, (unsigned long)COMPRESS_REPS);
	dbgio_printf(AT(2, 1) "c       size  rat%%   hw   v1   v2 rd ms");
	dbgio_printf(AT(11, 1) "spread %% hw    v1    v2    rd   st");

	for (uint32_t c = 0; c < COMPRESS_CANDS; c++) {
		volatile const uint32_t * const rec = _cand_record(f, c);
		const uint32_t stream = rec[COMPRESS_C_SIZE];
		const uint32_t ratio_x10 = (uint32_t)(((uint64_t)stream * 100 * X10 + size / 2) / size);
		uint32_t med[COMPRESS_DESTS + 1];
		uint32_t spr[COMPRESS_DESTS + 1];

		for (uint32_t d = 0; d < COMPRESS_DESTS; d++) {
			_reps(&rec[COMPRESS_C_UNPACK + d * COMPRESS_REPS], &med[d], &spr[d]);
		}
		_reps(&rec[COMPRESS_C_READ], &med[COMPRESS_DESTS], &spr[COMPRESS_DESTS]);

		dbgio_printf("\x1b[%lu;1H%-5s %6lu %3lu.%lu", (unsigned long)(3 + c), _cand_names[c], (unsigned long)stream,
		    (unsigned long)(ratio_x10 / X10), (unsigned long)(ratio_x10 % X10));
		for (uint32_t d = 0; d < COMPRESS_DESTS; d++) {
			const uint32_t cpb_x10 = (uint32_t)(((uint64_t)med[d] * COMPRESS_TICK_CYCLES * X10 + size / 2) / size);
			_x10_print(cpb_x10, FIELD_C_B);
		}
		const uint32_t read_us = cpu_perf_ticks_us(med[COMPRESS_DESTS], CPU_FRT_CLOCK_DIV_8, clock);
		_x10_print(read_us / 100, FIELD_WIDE);

		dbgio_printf("\x1b[%lu;1H%-5s", (unsigned long)(12 + c), _cand_names[c]);
		for (uint32_t d = 0; d <= COMPRESS_DESTS; d++) {
			const uint32_t pct_x10 = (med[d] == 0) ? 0 :
			    (uint32_t)(((uint64_t)spr[d] * 100 * X10 + med[d] / 2) / med[d]);
			_x10_print(pct_x10, FIELD_WIDE);
		}
		dbgio_printf("  %02lX", (unsigned long)rec[COMPRESS_C_STATUS]);
	}
}

// ---------- Main ----------

void
main(void)
{
	// The boot bars with the display on (user_init's table): the control that the bars reach the screen. What the
	// console shows with the display off, the back screen or black, is not known (#249): if the bars go black when
	// the display goes off below, the trace build is the one that says where a run stops.
	vdp2_sync();
	vdp2_sync_wait();
	vdp2_tvmd_vblank_in_next_wait(COMPRESS_BOOT_FIELDS);
#ifdef COMPRESS_TRACE
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	TRACE("boot", NONE, NONE, NONE, NONE);
#endif

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_perf_init();

	for (uint32_t i = 0; i < COMPRESS_RECORD_WORDS; i++) {
		RECORD[i] = 0;
	}
	RECORD[COMPRESS_W_MAGIC] = COMPRESS_MAGIC;
	RECORD[COMPRESS_W_CLOCK] = cpu_perf_clock_get();

	assert(CORPUS_FILES <= COMPRESS_FILES_MAX);
	if (cd_block_init() != 0) {
		_failures++;
	}

	uint32_t biggest = 0;
	for (uint32_t f = 0; f < CORPUS_FILES; f++) {
		biggest = (corpus[f].size > biggest) ? corpus[f].size : biggest;
	}
	_out_hwram = malloc(biggest + COMPRESS_GUARD);
	assert(_out_hwram != NULL);

	// Every time below with the display off, as bus_timing measured the figures the control expects; the VDP2
	// then gives the CPU its VRAM without waiting for a blanking (#228). The trace build keeps it on.
#ifndef COMPRESS_TRACE
	_display_wait(false);
#endif

	_progress(PH_MEMCPY, 0);
	_control_memcpy();
	_control_wrap();

	for (uint32_t f = 0; f < CORPUS_FILES; f++) {
		RECORD[COMPRESS_W_FILE0 + f * COMPRESS_FILE_WORDS + COMPRESS_F_SIZE] = corpus[f].size;
		_progress(PH_OPEN, f);
		TRACE("open", f, NONE, NONE, NONE);
		if (_corpus_open(f)) {
			_progress(PH_MEASURE, f);
			_corpus_measure(f);
			if (f == 0) {
				_progress(PH_FLIP, f);
				_control_flip();
			}
		}
		for (uint32_t c = 0; c < COMPRESS_CANDS; c++) {
			if (_cand_record(f, c)[COMPRESS_C_STATUS] != 0) {
				_failures++;
			}
		}
		_corpus_close();
		RECORD[COMPRESS_W_FILES] = f + 1;
	}

	RECORD[COMPRESS_W_FAILURES] = _failures;
	RECORD[COMPRESS_W_DONE] = COMPRESS_DONE;
	printf("compress: done, %lu files, %lu failures\n", (unsigned long)CORPUS_FILES, (unsigned long)_failures);

	// The screen after the record, as frt_perf's: its text is in bank B1, on 0.1.0's black back screen.
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	_display_wait(true);
#ifndef COMPRESS_TRACE
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
#endif

	for (uint32_t page = 0; true; page = (page + 1) % (CORPUS_FILES + 1)) {
		if (page == 0) {
			_page_controls();
		} else {
			_page_file(page - 1);
		}
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	// The bars on the back screen, a colour a line; BDCLMD 1 so that, if the console shows the border with the
	// display off, the border is the back screen and not black (ST-058-R2 p.267; #249).
	_progress(PH_BOOT, 0);
	vdp2_scrn_back_buffer_set(BACK_VRAM, _back, COMPRESS_BACK_LINES);
	vdp2_tvmd_border_set(true);
	vdp2_tvmd_display_set();
}
