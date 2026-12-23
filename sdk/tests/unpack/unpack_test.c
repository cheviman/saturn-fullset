/**
 *    Name:         unpack_test.c
 *    Description:  libbcl's decompressors on the PC: LZSA2, PRS, LZ77 and Huffman against what they gave before they
 *                  were changed (#942), the hash of the output of unpack_cases.h's streams; LZ4 against
 *                  LZ4_decompress_safe() run beside it on lz4_cases.h's blocks (#950).
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     22-12-2026 (0.2.0: LZ4, #950); 21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    unpack_test [--control | --control-lz4]: a control changes one byte of one output (PRS's, or LZ4's), and the test
 *    must fail. Each LZ4 case's input is an allocation of its own size, so that a build with a sanitizer
 *    (-fsanitize=address) sees a read past it.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bcl.h"
#include "expand_block_v2.h"
#include "lz4/lz4.h"
#include "lz4_cases.h"
#include "unpack_cases.h"

#define LZSA2_CASES	200000
#define PRS_CASES	40000
#define LZ77_CASES	40000
#define HUFFMAN_CASES	20000
#define SEED		930
#define LZ4_SEED	950
#define LZ4_GRID_STRIDE	1
#define LZ4_CASES	600000
// The case whose output the LZ4 control changes: one of the grid's.
#define LZ4_CONTROL_CASE	1000

static int _control;
static int _calls;

static int32_t
_lz4_reference(const void *in, void *out, uint32_t in_size, uint32_t out_size)
{
	return LZ4_decompress_safe(in, out, (int)in_size, (int)out_size);
}

static uint8_t *_lz4_input;

static const void *
_lz4_input_copy(const uint8_t *in, uint32_t in_size)
{
	free(_lz4_input);
	_lz4_input = malloc((in_size != 0) ? in_size : 1);
	if (_lz4_input == NULL) {
		abort();
	}
	(void)memcpy(_lz4_input, in, in_size);
	return _lz4_input;
}

// lz4_cases.h's blocks, and no source at all.
static int
_lz4(uint32_t control_case)
{
	static lz4_cases_work_t work;
	lz4_cases_result_t result;
	const lz4_cases_t cases = {
		&work, &result, _lz4_reference, bcl_lz4_decompress, bcl_lz4_decompress_service, _lz4_input_copy
	};
	uint8_t byte;

	work.control_case = control_case;
	lz4_cases_run(&cases, LZ4_SEED, LZ4_GRID_STRIDE, LZ4_CASES);
	free(_lz4_input);
	_lz4_input = NULL;

	const int null_ok = (_lz4_reference(NULL, &byte, 1, 1) < 0 && bcl_lz4_decompress(NULL, &byte, 1, 1) == -1);
	const int ok = (result.differ == 0 && result.past == 0 && result.unserviced == 0 && null_ok);

	printf("%s: lz4: %u cases, %u decoded, %u refused, %u differ from LZ4_decompress_safe (first %u), %u past the "
	    "output, %u short of service calls, no source %s\n", ok ? "ok" : "FAIL", result.cases, result.decoded,
	    result.refused, result.differ, result.first, result.past, result.unserviced, null_ok ? "ok" : "FAIL");
	return !ok;
}

static void
_prs(void *in, void *out)
{
	bcl_prs_decompress(in, out);
	if (_control && ++_calls == (PRS_CASES / 2)) {
		*(uint8_t *)out ^= 1;
	}
}

// The hashes, the cases' bytes and the writes past the output of libbcl at bdeb3613, before #942 (21-12-2026).
static const struct {
	const char *name;
	uint32_t hash;
	uint32_t bytes;
} _references[] = {
	{ "lzsa2", 0x1C67DE48u, 10436979 },
	{ "prs", 0x4D089731u, 161487143 },
	{ "lz77", 0x09D140AFu, 161513502 },
	{ "huffman", 0xD2EDDB8Du, 40851698 }
};

#define FORMATS	(int)(sizeof(_references) / sizeof(_references[0]))

int
main(int argc, char **argv)
{
	static unpack_work_t work;
	unpack_result_t results[FORMATS];
	int failed = 0;

	_control = (argc > 1 && strcmp(argv[1], "--control") == 0);
	failed |= _lz4((argc > 1 && strcmp(argv[1], "--control-lz4") == 0) ? LZ4_CONTROL_CASE : 0);

	unpack_lzsa2_cases(&work, &results[0], SEED, LZSA2_CASES, lzsa_decompressor_expand_block_v2,
	    lzsa_decompressor_expand_block_v2_service);
	unpack_prs_cases(&work, &results[1], SEED, PRS_CASES, _prs);
	unpack_lz77_cases(&work, &results[2], SEED, LZ77_CASES, bcl_lz_decompress);
	unpack_huffman_cases(&work, &results[3], SEED, HUFFMAN_CASES, bcl_huffman_decompress);

	for (int i = 0; i < FORMATS; i++) {
		const int ok = (results[i].hash == _references[i].hash && results[i].bytes == _references[i].bytes &&
		    results[i].past == 0);

		printf("%s: %s: hash %08X (%08X), %u cases decoded, %u bytes (%u), %u past the output\n", ok ? "ok" : "FAIL",
		    _references[i].name, results[i].hash, _references[i].hash, results[i].whole, results[i].bytes,
		    _references[i].bytes, results[i].past);
		failed |= !ok;
	}

	return failed;
}
