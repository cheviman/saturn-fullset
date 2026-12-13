/**
 *    Name:         figure_4_10.h
 *    Description:  ST-058-R2's Figure 4.10 (1) to (8), p. 71-73, as the tests' one copy of it: what each bit of the
 *                  pattern name control's supplement, bits 7 to 0, holds for each character size, color count and
 *                  character number supplement mode. vdp2_fields' host.c checks vdp2_fields_pnc_supplement against
 *                  it, and vdp2_test vdp2_scrn_pnd_set's register (#671).
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026 (moved here from host.c, #671)
 *    Author:       Sebastian Toyos
 *
 *    Each bit is a palette number bit (FIGURE_4_10_P), a character number bit (FIGURE_4_10_C), or nothing the VDP2
 *    reads (shaded in the figure, FIGURE_4_10_IGNORED). Written from the manual (htmlsaturn's docs/ST-058-R2-060194.md),
 *    never from Janus's headers, so that a wrong rule there shows as a difference.
 */

#ifndef FIGURE_4_10_H
#define FIGURE_4_10_H

#include <stdbool.h>
#include <stdint.h>

#define FIGURE_4_10_P(n)	(0x100 | (n))
#define FIGURE_4_10_C(n)	(0x200 | (n))
#define FIGURE_4_10_IGNORED	0
#define FIGURE_4_10_BITS	8
#define FIGURE_4_10_FROM_PALETTE	0x100
#define FIGURE_4_10_BIT_NUMBER	0xFF

typedef struct {
	const char *name;
	bool two_by_two;
	bool sixteen_colors;
	bool mode1;
	unsigned bit[FIGURE_4_10_BITS];	// bits 7 to 0
} figure_4_10_form_t;

#define P(n)	FIGURE_4_10_P(n)
#define C(n)	FIGURE_4_10_C(n)
#define IGNORED	FIGURE_4_10_IGNORED

static const figure_4_10_form_t FIGURE_4_10[] = {
	{ "(1) 1x1, 16 colors, mode 0", false, true, false, { P(6), P(5), P(4), C(14), C(13), C(12), C(11), C(10) } },
	{ "(2) 1x1, 16 colors, mode 1", false, true, true, { P(6), P(5), P(4), C(14), C(13), C(12), IGNORED, IGNORED } },
	{ "(3) 1x1, more colors, mode 0", false, false, false,
		{ IGNORED, IGNORED, IGNORED, C(14), C(13), C(12), C(11), C(10) } },
	{ "(4) 1x1, more colors, mode 1", false, false, true,
		{ IGNORED, IGNORED, IGNORED, C(14), C(13), C(12), IGNORED, IGNORED } },
	{ "(5) 2x2, 16 colors, mode 0", true, true, false, { P(6), P(5), P(4), C(14), C(13), C(12), C(1), C(0) } },
	{ "(6) 2x2, 16 colors, mode 1", true, true, true, { P(6), P(5), P(4), C(14), IGNORED, IGNORED, C(1), C(0) } },
	{ "(7) 2x2, more colors, mode 0", true, false, false,
		{ IGNORED, IGNORED, IGNORED, C(14), C(13), C(12), C(1), C(0) } },
	{ "(8) 2x2, more colors, mode 1", true, false, true,
		{ IGNORED, IGNORED, IGNORED, C(14), IGNORED, IGNORED, C(1), C(0) } },
};

#undef P
#undef C
#undef IGNORED

#define FIGURE_4_10_FORMS	(sizeof(FIGURE_4_10) / sizeof(FIGURE_4_10[0]))

// The supplement's bits the VDP2 reads in a form.
static inline uint32_t
figure_4_10_read(const figure_4_10_form_t *form)
{
	uint32_t read = 0;

	for (unsigned b = 0; b < FIGURE_4_10_BITS; b++) {
		if (form->bit[b] != FIGURE_4_10_IGNORED) {
			read |= 1U << (FIGURE_4_10_BITS - 1 - b);
		}
	}
	return read;
}

// The bits the VDP2 reads, as the figure gives them for a character number and a palette number.
static inline uint32_t
figure_4_10_supplement(const figure_4_10_form_t *form, uint32_t character, uint32_t palette)
{
	uint32_t want = 0;

	for (unsigned b = 0; b < FIGURE_4_10_BITS; b++) {
		const unsigned source = form->bit[b];
		const uint32_t from = ((source & FIGURE_4_10_FROM_PALETTE) != 0) ? palette : character;

		if (source != FIGURE_4_10_IGNORED) {
			want |= ((from >> (source & FIGURE_4_10_BIT_NUMBER)) & 1U) << (FIGURE_4_10_BITS - 1 - b);
		}
	}
	return want;
}

#endif /* !FIGURE_4_10_H */
