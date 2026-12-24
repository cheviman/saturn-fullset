/**
 *    Name:         colors.c
 *    Description:  The colours of a texture in a table of 16 or 256 (#704), for the VDP1's lookup table and colour bank
 *                  modes: the picture's own when they fit, and otherwise the colours a median cut and then k-means find.
 *                  Whole numbers from end to end, so every platform writes the same table.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The error a table leaves is the sum over the dots of the squared distance, in 5-bit steps of the three channels,
 *    between a dot's word and its entry. The cut starts with one box of every colour and halves the box with the most
 *    error, across the channel with the most of it, where the two halves together have the least; each box's entry is
 *    its dots' mean. k-means then moves each entry to the mean of the dots nearest to it until none moves.
 *    From the textbook descriptions of both; no other program's code was read.
 */

#include <stdlib.h>
#include <string.h>

#include "colors.h"
#include "pixel.h"

// The words of five bits a channel, without the opaque bit.
#define COLORS_WORDS 0x8000
#define COLORS_CHANNELS 3
// A k-means pass only lowers the error, so it ends by itself; the cap is this tool's, against a long tail.
#define COLORS_PASSES 64

typedef struct {
	int channel[COLORS_CHANNELS];
	uint16_t word;
	int64_t dots;
} Color;

// A run of the colours, and the channel its error is most in.
typedef struct {
	int first, count;
	int channel;
	int64_t error;
} Box;

static int
channel_of(uint16_t word, int channel)
{
	static const int shifts[COLORS_CHANNELS] = { RGB1555_RED_SHIFT, RGB1555_GREEN_SHIFT, RGB1555_BLUE_SHIFT };
	return (word >> shifts[channel]) & RGB1555_RED_MASK;
}

int
colors_distinct(const uint16_t *dots, size_t count, uint16_t *found, int most)
{
	int n = 0;
	for (size_t i = 0; i < count; i++) {
		if (!(dots[i] & RGB1555_ALPHA)) {
			continue;
		}
		int at = 0;
		while (at < n && found[at] != dots[i]) {
			at++;
		}
		if (at < n) {
			continue;
		}
		if (n == most) {
			return -1;
		}
		found[n++] = dots[i];
	}
	return n;
}

int
colors_nearest(const uint16_t *table, int count, uint16_t word)
{
	int best = 0;
	int least = -1;
	for (int i = 0; i < count; i++) {
		int square = 0;
		for (int c = 0; c < COLORS_CHANNELS; c++) {
			int d = channel_of(table[i], c) - channel_of(word, c);
			square += d * d;
		}
		if (least < 0 || square < least) {
			least = square;
			best = i;
		}
	}
	return best;
}

static int
by_channel(const Color *x, const Color *y, int channel)
{
	int d = x->channel[channel] - y->channel[channel];
	return d != 0 ? d : (int)x->word - (int)y->word;
}

static int by_red(const void *x, const void *y) { return by_channel(x, y, 0); }
static int by_green(const void *x, const void *y) { return by_channel(x, y, 1); }
static int by_blue(const void *x, const void *y) { return by_channel(x, y, 2); }

// The error of dots whose channel adds up to sum and its squares to squares, about their mean, rounded up.
static int64_t
error_of(int64_t dots, int64_t sum, int64_t squares)
{
	return dots > 0 ? squares - sum * sum / dots : 0;
}

static void
box_measure(const Color *colors, Box *box)
{
	int64_t most = -1;
	box->error = 0;
	for (int c = 0; c < COLORS_CHANNELS; c++) {
		int64_t dots = 0, sum = 0, squares = 0;
		for (int i = box->first; i < box->first + box->count; i++) {
			int64_t v = colors[i].channel[c];
			dots += colors[i].dots;
			sum += colors[i].dots * v;
			squares += colors[i].dots * v * v;
		}
		int64_t error = error_of(dots, sum, squares);
		box->error += error;
		if (error > most) {
			most = error;
			box->channel = c;
		}
	}
}

// Halves box, of two colours or more, into itself and half.
static void
box_cut(Color *colors, Box *box, Box *half)
{
	static int (*const orders[COLORS_CHANNELS])(const void *, const void *) = { by_red, by_green, by_blue };
	Color *run = &colors[box->first];
	int c = box->channel;
	qsort(run, (size_t)box->count, sizeof(Color), orders[c]);
	int64_t dots = 0, sum = 0, squares = 0;
	for (int i = 0; i < box->count; i++) {
		int64_t v = run[i].channel[c];
		dots += run[i].dots;
		sum += run[i].dots * v;
		squares += run[i].dots * v * v;
	}
	int64_t left_dots = 0, left_sum = 0, left_squares = 0;
	int64_t least = -1;
	int cut = 1;
	for (int i = 0; i + 1 < box->count; i++) {
		int64_t v = run[i].channel[c];
		left_dots += run[i].dots;
		left_sum += run[i].dots * v;
		left_squares += run[i].dots * v * v;
		int64_t error = error_of(left_dots, left_sum, left_squares)
			+ error_of(dots - left_dots, sum - left_sum, squares - left_squares);
		if (least < 0 || error < least) {
			least = error;
			cut = i + 1;
		}
	}
	half->first = box->first + cut;
	half->count = box->count - cut;
	box->count = cut;
	box_measure(colors, box);
	box_measure(colors, half);
}

static uint16_t
mean_word(int64_t dots, const int64_t *sums)
{
	static const int shifts[COLORS_CHANNELS] = { RGB1555_RED_SHIFT, RGB1555_GREEN_SHIFT, RGB1555_BLUE_SHIFT };
	uint16_t word = RGB1555_ALPHA;
	for (int c = 0; c < COLORS_CHANNELS; c++) {
		word |= (uint16_t)(((2 * sums[c] + dots) / (2 * dots)) << shifts[c]);
	}
	return word;
}

int
colors_reduce(const uint16_t *dots, size_t count, uint16_t *table, int most)
{
	int found = colors_distinct(dots, count, table, most);
	if (found >= 0) {
		return found;
	}
	int64_t *histogram = (int64_t *)calloc(COLORS_WORDS, sizeof(int64_t));
	Color *colors = (Color *)calloc(COLORS_WORDS, sizeof(Color));
	Box *boxes = (Box *)calloc((size_t)most, sizeof(Box));
	int64_t (*sums)[COLORS_CHANNELS + 1] = calloc((size_t)most, sizeof(*sums));
	int entries = -1;
	if (!histogram || !colors || !boxes || !sums) {
		goto done;
	}
	for (size_t i = 0; i < count; i++) {
		if (dots[i] & RGB1555_ALPHA) {
			histogram[dots[i] & ~RGB1555_ALPHA]++;
		}
	}
	int n = 0;
	for (int w = 0; w < COLORS_WORDS; w++) {
		if (histogram[w] > 0) {
			colors[n].word = (uint16_t)w;
			colors[n].dots = histogram[w];
			for (int c = 0; c < COLORS_CHANNELS; c++) {
				colors[n].channel[c] = channel_of((uint16_t)w, c);
			}
			n++;
		}
	}

	boxes[0].first = 0;
	boxes[0].count = n;
	box_measure(colors, &boxes[0]);
	for (entries = 1; entries < most; entries++) {
		int worst = -1;
		for (int b = 0; b < entries; b++) {
			if (boxes[b].count > 1 && (worst < 0 || boxes[b].error > boxes[worst].error)) {
				worst = b;
			}
		}
		// There is one: the colours are more than most, so than the boxes.
		box_cut(colors, &boxes[worst], &boxes[entries]);
	}
	for (int b = 0; b < entries; b++) {
		int64_t mean[COLORS_CHANNELS] = { 0, 0, 0 };
		int64_t in = 0;
		for (int i = boxes[b].first; i < boxes[b].first + boxes[b].count; i++) {
			in += colors[i].dots;
			for (int c = 0; c < COLORS_CHANNELS; c++) {
				mean[c] += colors[i].dots * colors[i].channel[c];
			}
		}
		table[b] = mean_word(in, mean);
	}

	int moved = 1;
	for (int pass = 0; moved && pass < COLORS_PASSES; pass++) {
		moved = 0;
		memset(sums, 0, (size_t)most * sizeof(*sums));
		for (int i = 0; i < n; i++) {
			int64_t *sum = sums[colors_nearest(table, entries, colors[i].word)];
			sum[COLORS_CHANNELS] += colors[i].dots;
			for (int c = 0; c < COLORS_CHANNELS; c++) {
				sum[c] += colors[i].dots * colors[i].channel[c];
			}
		}
		for (int b = 0; b < entries; b++) {
			// An entry nothing is nearest to (two boxes with one mean) stays as it is.
			if (sums[b][COLORS_CHANNELS] > 0) {
				uint16_t word = mean_word(sums[b][COLORS_CHANNELS], sums[b]);
				moved = moved || word != table[b];
				table[b] = word;
			}
		}
	}

done:
	free(histogram);
	free(colors);
	free(boxes);
	free(sums);
	return entries;
}
