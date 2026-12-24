/**
 *    Name:         sha256.c
 *    Description:  SHA-256 (FIPS 180-4) of a file, which the updater checks a package and each of its files by (#43).
 *                  update_test.py compares it with Python's hashlib on files of every length around a block's end.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "sha256.h"

#define BLOCK 64
#define READ_SIZE (BLOCK * 4096)
/* The message's length in bits, the last 8 bytes of its last block (5.1.1). */
#define LENGTH_AT (BLOCK - 8)

/* 4.2.2: the fractional parts of the cube roots of the first 64 primes. */
static const uint32_t K[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

static uint32_t rotr(uint32_t x, int n)
{
	return (x >> n) | (x << (32 - n));
}

/* 6.2.2 for whole blocks. */
static void blocks(uint32_t h[8], const unsigned char *p, size_t count)
{
	uint32_t w[64];
	for (; count > 0; count--, p += BLOCK) {
		for (int t = 0; t < 16; t++)
			w[t] = (uint32_t)p[t * 4] << 24 | (uint32_t)p[t * 4 + 1] << 16 | (uint32_t)p[t * 4 + 2] << 8 | p[t * 4 + 3];
		for (int t = 16; t < 64; t++) {
			uint32_t s0 = rotr(w[t - 15], 7) ^ rotr(w[t - 15], 18) ^ (w[t - 15] >> 3);
			uint32_t s1 = rotr(w[t - 2], 17) ^ rotr(w[t - 2], 19) ^ (w[t - 2] >> 10);
			w[t] = s1 + w[t - 7] + s0 + w[t - 16];
		}
		uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
		for (int t = 0; t < 64; t++) {
			uint32_t t1 = k + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + K[t] + w[t];
			uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
			k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
		}
		h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
	}
}

int sha256_file(const char *path, char text[SHA256_TEXT_SIZE], unsigned long long *size)
{
	/* 5.3.3: the fractional parts of the square roots of the first 8 primes. */
	uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
	unsigned long long total = 0;
	FILE *f = open_rb(path);
	unsigned char *buf = f ? (unsigned char *)malloc(READ_SIZE) : NULL;
	int rc = -1;
	if (!buf) goto out;
	for (;;) {
		size_t n = fread(buf, 1, READ_SIZE, f);
		total += n;
		if (n == READ_SIZE) {
			blocks(h, buf, READ_SIZE / BLOCK);
			continue;
		}
		if (ferror(f)) goto out;
		/* The file's end: its last part of a block, a 1 bit, zeros and the length. */
		size_t whole = n / BLOCK, rest = n % BLOCK;
		blocks(h, buf, whole);
		unsigned char last[BLOCK * 2] = { 0 };
		memcpy(last, buf + whole * BLOCK, rest);
		last[rest] = 0x80;
		size_t end = rest < LENGTH_AT ? BLOCK : BLOCK * 2;
		for (int i = 0; i < 8; i++) last[end - 1 - i] = (unsigned char)((total * 8) >> (i * 8));
		blocks(h, last, end / BLOCK);
		break;
	}
	for (int i = 0; i < 8; i++) snprintf(text + i * 8, SHA256_TEXT_SIZE - (size_t)i * 8, "%08lx", (unsigned long)h[i]);
	*size = total;
	rc = 0;
out:
	free(buf);
	if (f) fclose(f);
	return rc;
}
