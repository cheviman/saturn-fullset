/**
 *    Name:         unpack_test.c
 *    Description:  libbcl's LZSA2, PRS, LZ77 and Huffman decompressors on the PC (#942), against what they gave before
 *                  they were changed: the hash of the output of unpack_cases.h's streams.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    unpack_test [--control]: the control changes one byte of one output, and the test must fail.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bcl.h"
#include "expand_block_v2.h"
#include "unpack_cases.h"

#define LZSA2_CASES	200000
#define PRS_CASES	40000
#define LZ77_CASES	40000
#define HUFFMAN_CASES	20000
#define SEED		930

static int _control;
static int _calls;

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
