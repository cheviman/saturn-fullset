/**
 *    Name:         encode.c
 *    Description:  satvideo's encoder (#50): see encode.h; codec/video.h describes the file.
 *    Version:      0.2.0
 *    Created:      22-12-2026
 *    Modified:     24-12-2026 (0.2.0: threads, #987); 22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Scenes are cut where the picture changes, and at key_frames at the latest. Each scene trains its codebooks (and,
 *    for 256 colours, its palette) from its own blocks. Each chunk's blocks are then chosen by the cost D + lambda * R,
 *    and lambda is searched for the smallest whose chunk fits its bytes. Everything is in integers, so the same frames
 *    give the same file on every platform.
 *
 *    The threads (#987, jobs.h) share out what is worked out for each block, vector or frame by itself: the colours, the
 *    motion, the nearest entries; and lambda's search, where the next encodings of the search are done at once and the
 *    ones it doesn't get to thrown away. What is chosen from them is chosen on one thread, in the order one thread would,
 *    so any number of threads gives the same file.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "encode.h"
#include "jobs.h"
#include "video.h"
#include "vq.h"

#define BLOCK			CODEC_VIDEO_BLOCK
#define BLOCK_PIXELS		(BLOCK * BLOCK)
#define SUB_PIXELS		4
#define GROUP			4
#define ENTRIES			CODEC_VIDEO_ENTRIES
#define SECTOR			CODEC_VIDEO_SECTOR

enum { TYPE_SAME, TYPE_MOTION, TYPE_ONE, TYPE_FOUR, TYPES };

// The weights of a pixel's three components in a distance: luma, and the two colour differences, each halved.
static const uint8_t WEIGHTS[3] = { 4, 2, 2 };
// BT.601's luma in 1/256ths.
#define LUMA_R			77
#define LUMA_G			150
#define LUMA_B			29

// A block has changed from the frame before when its luma differs this much in all, 2 a pixel.
#define CHANGED_SAD		32
// The most vectors a codebook or a palette is trained on, taken evenly.
#define TRAIN_ONE		12000
#define TRAIN_FOUR		32000
#define TRAIN_PALETTE		32000
#define TRAIN_ITERATIONS	6
// A scene is cut where the mean difference of luma is over this and three times the scene's so far plus CUT_MARGIN.
#define CUT_DIFFERENCE		20
#define CUT_MARGIN		6
// Motion: how far the source is searched, and the reach of a motion byte.
#define SEARCH			8
#define LOCAL_MIN		(-8)
#define LOCAL_MAX		7
// A half's vector is its most frequent motion, when that share of its blocks move by it.
#define GLOBAL_MAX		7
#define GLOBAL_SHARE_DIVISOR	5
// The rate of each type, in 1/16ths of a byte: two bits of the control byte and the data.
#define R_SAME			2
#define R_MOTION		(4 + 16)
#define R_ONE			(4 + 16)
#define R_FOUR			(4 + 64)
// lambda(i) = (8 + i % 8) << (i / 8) >> 3, so each step is under 2^(1/8) apart. In distance units for 1/16 byte.
// The search starts at lambda 8 (24): from 32 (40) a cuts clip spent 31 of 200 KB/s and left a box's trail (SSIM
// 0.9953 in RGB555; 0.9981 at 37 KB/s from 8). Under 8 nothing changes: the codebooks are the limit then.
#define LAMBDA_FIRST		24
#define LAMBDA_LAST		199
// A key frame's chunk may spend half its budget more, repaid by the ones after it; no chunk more than twice.
#define KEY_BORROW_DIVISOR	2
#define TARGET_MOST		2
// A chunk's codebook entries are refined this many times, and one is sent when what it gains over the chunk's blocks
// is past lambda times its bytes over this: it stays for the chunks after it.
#define ADAPT_ITERATIONS	4
#define ADAPT_WORTH_DIVISOR	2
// The least lambda an entry's bytes are weighed with: where the rate doesn't press, an entry that gains next to
// nothing still costs its bytes.
#define ADAPT_LAMBDA_LEAST	256

// Lambda's search is done this many steps ahead at most, each encoding that a step may ask for on a thread of its own: 1
// step is 1 encoding, 2 are 3, 3 are 7.
#define AHEAD_MOST		4
#define PASSES_MOST		((1 << AHEAD_MOST) - 1)
// Items a thread takes at once: enough of them that taking them costs nothing beside the work.
#define PART_BLOCKS		256
#define PART_ENTRIES		64

typedef int16_t Yuv[3];

typedef struct {
	uint16_t code[ENTRIES * BLOCK_PIXELS];	// the pixels, as the frame holds them
	int16_t yuv[ENTRIES * BLOCK_PIXELS * 3];	// what they look like
	unsigned count;
	unsigned pixels;			// of an entry
} Book;

typedef struct {
	uint32_t one_d, four_d;
	uint8_t one, four[4];
	int8_t dx, dy;				// the source's motion
	uint8_t changed;
} Analysis;

typedef struct {
	uint8_t *data;
	unsigned long size, room;
} Buffer;

// One encoding of a chunk, at one lambda: what it writes is its own, so several run at once.
typedef struct {
	uint16_t *recon[2];			// frame n goes into recon[n & 1]
	uint8_t *types;				// of the chunk's frames' blocks
	uint32_t *distortion;			// of each of them
	uint64_t distortion_sum;
	Buffer video;
	VideoStats counted;
	uint64_t lambda;
	unsigned long frame_max;
	unsigned low, high;			// the step of the search it is
	int failed;
} Pass;

typedef struct {
	const VideoSettings *s;
	unsigned w, h, bw, bh, blocks;		// pixels and blocks across and down
	unsigned pixel;				// bytes of a pixel in the frame
	Yuv *yuv;				// every frame
	Yuv codes[32768];			// what each code looks like
	uint16_t palette[ENTRIES];
	unsigned palette_count;
	Book one, four;
	uint16_t *recon[2];			// as last encoded, as are the types and the distortion
	Analysis *analysis;			// of the chunk's frames
	int8_t (*global)[2][2];			// of the chunk's frames, per half
	uint8_t *types;				// of the chunk's frames' blocks, as last encoded
	uint32_t *distortion;			// of each of them
	uint64_t distortion_sum;		// of the blocks of the last encoding
	Pass passes[PASSES_MOST];
	unsigned ahead;				// the steps of lambda's search done at once
} Encoder;

// The entries a chunk writes into each codebook: 0 is the 2x2 one, 1 the 4x4.
typedef struct {
	uint8_t numbers[2][ENTRIES];
	unsigned count[2];
} Update;

static int
buffer_put(Buffer *b, const void *data, unsigned long size)
{
	if (b->size + size > b->room) {
		unsigned long room = b->room ? b->room : 65536;

		while (room < b->size + size) {
			room *= 2;
		}
		uint8_t *grown = realloc(b->data, room);

		if (!grown) {
			return 1;
		}
		b->data = grown;
		b->room = room;
	}
	if (data) {
		memcpy(b->data + b->size, data, size);
	} else {
		memset(b->data + b->size, 0, size);
	}
	b->size += size;
	return 0;
}

static void
put16(uint8_t *p, unsigned v)
{
	p[0] = (uint8_t)(v >> 8);
	p[1] = (uint8_t)v;
}

static void
put32(uint8_t *p, unsigned long v)
{
	put16(p, (unsigned)((v >> 16) & 0xFFFF));
	put16(p + 2, (unsigned)(v & 0xFFFF));
}

static void
yuv_of(int r, int g, int b, int16_t *yuv)
{
	const int y = (LUMA_R * r + LUMA_G * g + LUMA_B * b + 128) >> 8;

	yuv[0] = (int16_t)y;
	yuv[1] = (int16_t)((b - y) / 2);
	yuv[2] = (int16_t)((r - y) / 2);
}

// The VDP2's RGB555 word nearest a colour: bit 15, then blue, green and red, five bits each.
static uint16_t
code_of(const int16_t *yuv)
{
	int r = yuv[0] + 2 * yuv[2];
	int b = yuv[0] + 2 * yuv[1];
	int g = (256 * yuv[0] - LUMA_R * r - LUMA_B * b) / LUMA_G;
	int rgb[3] = { r, g, b };

	for (int c = 0; c < 3; c++) {
		const int v = (rgb[c] < 0) ? 0 : (rgb[c] > 255) ? 255 : rgb[c];

		rgb[c] = (v * 31 + 127) / 255;
	}
	return (uint16_t)(0x8000 | (rgb[2] << 10) | (rgb[1] << 5) | rgb[0]);
}

static void
codes_init(Encoder *e)
{
	for (unsigned c = 0; c < 32768; c++) {
		const int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;

		yuv_of((r << 3) | (r >> 2), (g << 3) | (g >> 2), (b << 3) | (b >> 2), e->codes[c]);
	}
}

// What a frame's code looks like: a palette's number or a 555 word.
static inline const int16_t *
look(const Encoder *e, uint16_t code)
{
	return (e->pixel == 1) ? e->codes[e->palette[code] & 0x7FFF] : e->codes[code & 0x7FFF];
}

static inline uint32_t
pixel_distance(const int16_t *a, const int16_t *b)
{
	const int d0 = a[0] - b[0], d1 = a[1] - b[1], d2 = a[2] - b[2];

	return (uint32_t)(WEIGHTS[0] * d0 * d0 + WEIGHTS[1] * d1 * d1 + WEIGHTS[2] * d2 * d2);
}

// The code a frame holds for a colour: its 555 word, or the nearest of the palette.
static uint16_t
frame_code(const Encoder *e, const int16_t *yuv)
{
	if (e->pixel == 2) {
		return code_of(yuv);
	}

	uint32_t best = UINT32_MAX;
	unsigned at = 0;

	for (unsigned i = 0; i < e->palette_count; i++) {
		const uint32_t d = pixel_distance(yuv, e->codes[e->palette[i] & 0x7FFF]);

		if (d < best) {
			best = d;
			at = i;
		}
	}
	return (uint16_t)at;
}

static const Yuv *
frame_yuv(const Encoder *e, unsigned long frame)
{
	return (const Yuv *)e->yuv + (size_t)frame * e->w * e->h;
}

// A block's pixels of a source frame into a vector, size x size at (x, y).
static void
source_vector(const Encoder *e, unsigned long frame, unsigned x, unsigned y, unsigned size, int16_t *out)
{
	const Yuv * const p = frame_yuv(e, frame);

	for (unsigned row = 0; row < size; row++) {
		memcpy(out, p[(size_t)(y + row) * e->w + x], size * sizeof(Yuv));
		out += size * 3;
	}
}

static unsigned
luma_sad(const Encoder *e, const Yuv *a, unsigned ax, unsigned ay, const Yuv *b, unsigned bx, unsigned by,
	unsigned limit)
{
	unsigned sum = 0;

	for (unsigned row = 0; row < BLOCK && sum < limit; row++) {
		for (unsigned col = 0; col < BLOCK; col++) {
			const int d = a[(size_t)(ay + row) * e->w + ax + col][0] - b[(size_t)(by + row) * e->w + bx + col][0];

			sum += (unsigned)(d < 0 ? -d : d);
		}
	}
	return sum;
}

// The mean difference of luma between a frame and the one before.
static unsigned
frame_difference(const Encoder *e, unsigned long frame)
{
	const Yuv * const a = frame_yuv(e, frame), * const b = frame_yuv(e, frame - 1);
	uint64_t sum = 0;

	for (size_t i = 0; i < (size_t)e->w * e->h; i++) {
		const int d = a[i][0] - b[i][0];

		sum += (uint64_t)(d < 0 ? -d : d);
	}
	return (unsigned)(sum / ((uint64_t)e->w * e->h));
}

// The frames from first that share their codebooks: up to a cut, or key_frames.
static unsigned long
segment_length(const Encoder *e, unsigned long first, unsigned long count)
{
	unsigned long n = 1;
	unsigned long sum = 0;

	while (first + n < count && n < e->s->key_frames) {
		const unsigned d = frame_difference(e, first + n);

		if (d > CUT_DIFFERENCE && (n == 1 || d > 3 * sum / (n - 1) + CUT_MARGIN)) {
			break;
		}
		sum += d;
		n++;
	}
	return n;
}

typedef struct {
	const Encoder *e;
	Book *book;
	const int16_t *centroids;
} BookSet;

static void
book_set_part(void *work, unsigned long first, unsigned long end)
{
	const BookSet * const w = work;

	for (unsigned long i = first * w->book->pixels; i < end * w->book->pixels; i++) {
		w->book->code[i] = frame_code(w->e, w->centroids + (size_t)i * 3);
		memcpy(&w->book->yuv[i * 3], look(w->e, w->book->code[i]), sizeof(Yuv));
	}
}

static void
book_set(const Encoder *e, Book *book, const int16_t *centroids, unsigned count)
{
	BookSet work = { e, book, centroids };

	book->count = count;
	jobs_run(count, PART_ENTRIES, book_set_part, &work);
}

// Trains a book of size x size entries on count vectors, TRAIN at most.
static int
book_train(Encoder *e, Book *book, const int16_t *vectors, unsigned long count)
{
	const unsigned dim = book->pixels * 3;
	static int16_t centroids[ENTRIES * VQ_DIM_MAX];

	if (count == 0) {
		book->count = 0;
		return 0;
	}

	const unsigned entries = vq_train(vectors, count, dim, WEIGHTS, ENTRIES, TRAIN_ITERATIONS, centroids);

	if (entries == 0) {
		fprintf(stderr, "satvideo: out of memory\n");
		return 1;
	}
	book_set(e, book, centroids, entries);
	return 0;
}

// The palette of a scene: 256 of its pixels' colours, as 555 words.
static int
palette_train(Encoder *e, unsigned long first, unsigned long length)
{
	const size_t total = (size_t)length * e->w * e->h;
	const size_t step = total / TRAIN_PALETTE + 1;
	int16_t *vectors = malloc((total / step + 1) * sizeof(Yuv));
	static int16_t centroids[ENTRIES * 3];
	unsigned long n = 0;

	if (!vectors) {
		fprintf(stderr, "satvideo: out of memory\n");
		return 1;
	}
	for (size_t i = 0; i < total; i += step) {
		memcpy(&vectors[n++ * 3], frame_yuv(e, first)[i], sizeof(Yuv));
	}

	const unsigned entries = vq_train(vectors, n, 3, WEIGHTS, ENTRIES, TRAIN_ITERATIONS, centroids);

	free(vectors);
	if (entries == 0) {
		fprintf(stderr, "satvideo: out of memory\n");
		return 1;
	}
	memset(e->palette, 0, sizeof(e->palette));
	for (unsigned i = 0; i < entries; i++) {
		e->palette[i] = code_of(centroids + (size_t)i * 3);
	}
	e->palette_count = entries;
	return 0;
}

// Whether a block is in a training from scratch: every block of the first frame, then the ones that change.
static int
trains(const Encoder *e, unsigned long first, unsigned long k, unsigned block)
{
	if (k == 0) {
		return 1;
	}

	const unsigned x = (block % e->bw) * BLOCK, y = (block / e->bw) * BLOCK;

	return luma_sad(e, frame_yuv(e, first + k), x, y, frame_yuv(e, first + k - 1), x, y, UINT32_MAX) > CHANGED_SAD;
}

// The vectors of a book's size from the blocks of length frames that want() says, at most "most" of them, taken
// evenly. NULL with *n 0 when there are none; *failed when out of memory.
static int16_t *
vectors_take(const Encoder *e, unsigned long first, unsigned long length, int four,
	int (*want)(const Encoder *, unsigned long, unsigned long, unsigned, const void *), const void *work,
	unsigned long most, unsigned long *n, int *failed)
{
	const unsigned size = four ? BLOCK / 2 : BLOCK;
	const unsigned parts = four ? 4 : 1;
	const unsigned dim = size * size * 3;
	unsigned long total = 0, seen = 0;

	*n = 0;
	*failed = 0;
	for (unsigned long k = 0; k < length; k++) {
		for (unsigned b = 0; b < e->blocks; b++) {
			total += want(e, first, k, b, work) ? parts : 0;
		}
	}
	if (total == 0) {
		return NULL;
	}

	const unsigned long step = total / most + 1;
	int16_t *vectors = malloc((total / step + 1) * dim * sizeof(*vectors));

	if (!vectors) {
		fprintf(stderr, "satvideo: out of memory\n");
		*failed = 1;
		return NULL;
	}
	for (unsigned long k = 0; k < length; k++) {
		for (unsigned b = 0; b < e->blocks; b++) {
			if (!want(e, first, k, b, work)) {
				continue;
			}
			for (unsigned part = 0; part < parts; part++) {
				if (seen++ % step == 0) {
					source_vector(e, first + k, (b % e->bw) * BLOCK + (part & 1) * size,
						(b / e->bw) * BLOCK + (part >> 1) * size, size, vectors + (size_t)(*n)++ * dim);
				}
			}
		}
	}
	return vectors;
}

static int
want_changed(const Encoder *e, unsigned long first, unsigned long k, unsigned block, const void *work)
{
	(void)work;
	return trains(e, first, k, block);
}

// Trains both codebooks from scratch on the frames from first.
static int
books_train(Encoder *e, unsigned long first, unsigned long length)
{
	for (int four = 0; four < 2; four++) {
		Book * const book = four ? &e->four : &e->one;
		unsigned long n;
		int failed;
		int16_t *vectors = vectors_take(e, first, length, four, want_changed, NULL, four ? TRAIN_FOUR : TRAIN_ONE, &n,
			&failed);

		if (failed) {
			return 1;
		}
		failed = book_train(e, book, vectors, n);
		free(vectors);
		if (failed) {
			return 1;
		}
	}
	return 0;
}

// The blocks the last encoding of a chunk coded with the book, or coded worse than most.
typedef struct {
	unsigned type;
	uint32_t threshold;
} Wanted;

static int
want_coded(const Encoder *e, unsigned long first, unsigned long k, unsigned block, const void *work)
{
	const Wanted * const w = work;
	const size_t at = (size_t)k * e->blocks + block;

	(void)first;
	return e->types[at] == w->type || e->distortion[at] > w->threshold;
}

static void
entry_copy(Book *to, unsigned at, const Book *from, unsigned entry)
{
	const size_t a = (size_t)at * to->pixels, b = (size_t)entry * from->pixels;

	memmove(&to->code[a], &from->code[b], to->pixels * sizeof(*to->code));
	memmove(&to->yuv[a * 3], &from->yuv[b * 3], to->pixels * 3 * sizeof(*to->yuv));
}

// Leaves in both codebooks only the entries the chunk's last encoding used, first.
static void
books_prune(Encoder *e, unsigned frames)
{
	uint8_t used[2][ENTRIES] = { { 0 } };

	for (size_t at = 0; at < (size_t)frames * e->blocks; at++) {
		if (e->types[at] == TYPE_ONE) {
			used[1][e->analysis[at].one] = 1;
		} else if (e->types[at] == TYPE_FOUR) {
			for (unsigned part = 0; part < 4; part++) {
				used[0][e->analysis[at].four[part]] = 1;
			}
		}
	}
	for (unsigned list = 0; list < 2; list++) {
		Book * const book = list ? &e->one : &e->four;
		unsigned kept = 0;

		for (unsigned i = 0; i < book->count; i++) {
			if (used[list][i]) {
				entry_copy(book, kept++, book, i);
			}
		}
		book->count = kept;
	}
}

// What each vector gains from a book moved toward it.
typedef struct {
	const int16_t *vectors;
	unsigned dim;
	const Book *now, *before;
	uint8_t *at;		// the entry of the new book it takes
	int64_t *gain;		// how much nearer it is than the old one's
} Gains;

static void
gains_part(void *work, unsigned long first, unsigned long end)
{
	const Gains * const w = work;

	for (unsigned long i = first; i < end; i++) {
		const int16_t * const v = w->vectors + (size_t)i * w->dim;
		uint32_t now, then;

		w->at[i] = (uint8_t)vq_nearest(v, w->now->yuv, w->now->count, WEIGHTS, w->dim, &now);
		(void)vq_nearest(v, w->before->yuv, w->before->count, WEIGHTS, w->dim, &then);
		w->gain[i] = (int64_t)then - (int64_t)now;
	}
}

// Moves both codebooks toward what a chunk's last encoding needed, and lists the entries worth sending: the ones whose
// gain over the chunk is past what their bytes cost at lambda.
static int
books_adapt(Encoder *e, unsigned long first, unsigned frames, uint64_t lambda, Update *update)
{
	const uint32_t mean = (uint32_t)(e->distortion_sum / ((uint64_t)frames * e->blocks));

	for (int four = 0; four < 2; four++) {
		Book * const book = four ? &e->four : &e->one;
		const Wanted wanted = { four ? TYPE_FOUR : TYPE_ONE, mean };
		const unsigned dim = book->pixels * 3;
		static int16_t centroids[ENTRIES * VQ_DIM_MAX];
		static int64_t gain[ENTRIES];
		unsigned long n;
		int failed;
		int16_t *vectors = vectors_take(e, first, frames, four, want_coded, &wanted, four ? TRAIN_FOUR : TRAIN_ONE, &n,
			&failed);

		update->count[four ? 0 : 1] = 0;
		if (failed) {
			return 1;
		}
		if (!vectors) {
			continue;
		}

		unsigned used = book->count;
		static Book before;

		before = *book;
		memcpy(centroids, book->yuv, (size_t)used * dim * sizeof(*centroids));
		vq_refine(vectors, n, dim, WEIGHTS, ENTRIES, ADAPT_ITERATIONS, centroids, &used);
		book_set(e, book, centroids, used);

		Gains gains = { vectors, dim, book, &before, malloc(n), malloc(n * sizeof(*gains.gain)) };

		if (!gains.at || !gains.gain) {
			fprintf(stderr, "satvideo: out of memory\n");
			free(gains.at);
			free(gains.gain);
			free(vectors);
			return 1;
		}
		jobs_run(n, PART_BLOCKS, gains_part, &gains);
		memset(gain, 0, sizeof(gain));
		for (unsigned long i = 0; i < n; i++) {
			gain[gains.at[i]] += gains.gain[i];
		}
		free(gains.at);
		free(gains.gain);
		free(vectors);

		// An entry is worth its number and its pixels; what it isn't, stays as it was.
		const uint64_t weight = (lambda > ADAPT_LAMBDA_LEAST) ? lambda : ADAPT_LAMBDA_LEAST;
		const int64_t worth = (int64_t)(weight * (1 + book->pixels * e->pixel) / ADAPT_WORTH_DIVISOR);
		const unsigned list = four ? 0 : 1;

		unsigned kept = before.count;

		for (unsigned i = 0; i < before.count; i++) {
			const size_t pixel = (size_t)i * book->pixels;

			if (!memcmp(&book->code[pixel], &before.code[pixel], book->pixels * sizeof(*book->code))) {
				continue;
			}
			if (gain[i] > worth) {
				update->numbers[list][update->count[list]++] = (uint8_t)i;
			} else {
				entry_copy(book, i, &before, i);
			}
		}
		// The new ones worth it, moved down to follow the entries there are.
		for (unsigned i = before.count; i < used; i++) {
			if (gain[i] > worth) {
				entry_copy(book, kept, book, i);
				update->numbers[list][update->count[list]++] = (uint8_t)kept++;
			}
		}
		book->count = kept;
	}
	return 0;
}

// The blocks of a chunk's frames, one frame after another.
typedef struct {
	Encoder *e;
	unsigned long first;		// the chunk's first frame
	int key;			// it takes nothing from the one before
} Blocks;

// What each block of a chunk can be coded with: the nearest entries.
static void
entries_part(void *work, unsigned long first, unsigned long end)
{
	const Blocks * const w = work;
	const Encoder * const e = w->e;

	for (unsigned long i = first; i < end; i++) {
		const unsigned b = (unsigned)(i % e->blocks);
		const unsigned long frame = w->first + i / e->blocks;
		const unsigned x = (b % e->bw) * BLOCK, y = (b / e->bw) * BLOCK;
		Analysis * const a = &e->analysis[i];
		int16_t vector[VQ_DIM_MAX];

		source_vector(e, frame, x, y, BLOCK, vector);
		a->one = (uint8_t)vq_nearest(vector, e->one.yuv, e->one.count, WEIGHTS, BLOCK_PIXELS * 3, &a->one_d);
		a->four_d = 0;
		for (unsigned part = 0; part < 4; part++) {
			uint32_t d;

			source_vector(e, frame, x + (part & 1) * 2, y + (part >> 1) * 2, 2, vector);
			a->four[part] = (uint8_t)vq_nearest(vector, e->four.yuv, e->four.count, WEIGHTS, SUB_PIXELS * 3, &d);
			a->four_d += d;
		}
	}
}

// How the source moved: each block's.
static void
motion_part(void *work, unsigned long first, unsigned long end)
{
	const Blocks * const w = work;
	const Encoder * const e = w->e;

	for (unsigned long i = first; i < end; i++) {
		const unsigned b = (unsigned)(i % e->blocks);
		const unsigned long frame = w->first + i / e->blocks;
		const int key = w->key && i < e->blocks;
		const unsigned x = (b % e->bw) * BLOCK, y = (b / e->bw) * BLOCK;
		Analysis * const a = &e->analysis[i];

		a->dx = a->dy = 0;
		a->changed = 0;
		if (key) {
			continue;
		}

		const Yuv * const now = frame_yuv(e, frame), * const before = frame_yuv(e, frame - 1);
		unsigned best = luma_sad(e, now, x, y, before, x, y, UINT32_MAX);

		a->changed = best > CHANGED_SAD;
		if (!a->changed) {
			continue;
		}
		for (int dy = -SEARCH; dy <= SEARCH; dy++) {
			for (int dx = -SEARCH; dx <= SEARCH; dx++) {
				const int rx = (int)x + dx, ry = (int)y + dy;

				if (rx < 0 || ry < 0 || rx + BLOCK > (int)e->w || ry + BLOCK > (int)e->h) {
					continue;
				}

				const unsigned sad = luma_sad(e, now, x, y, before, (unsigned)rx, (unsigned)ry, best);

				if (sad < best) {
					best = sad;
					a->dx = (int8_t)dx;
					a->dy = (int8_t)dy;
				}
			}
		}
	}
}

// How the source moved in a chunk: each block's, and each frame's halves' vectors.
static void
motion_analyze(Encoder *e, unsigned long first, unsigned frames, int key)
{
	Blocks work = { e, first, key };

	jobs_run((unsigned long)frames * e->blocks, PART_BLOCKS, motion_part, &work);
	for (unsigned n = 0; n < 2 * frames; n++) {
		const unsigned k = n / 2, half = n % 2;
		const Analysis * const out = e->analysis + (size_t)k * e->blocks;
		static unsigned seen[2 * GLOBAL_MAX + 1][2 * GLOBAL_MAX + 1];
		const unsigned first_block = half * (e->blocks / 2);
		unsigned most = 0;
		int gx = 0, gy = 0;

		memset(seen, 0, sizeof(seen));
		for (unsigned b = first_block; b < first_block + e->blocks / 2; b++) {
			const Analysis * const a = &out[b];

			if (a->changed && (a->dx || a->dy) && a->dx >= -GLOBAL_MAX && a->dx <= GLOBAL_MAX && a->dy >= -GLOBAL_MAX &&
				a->dy <= GLOBAL_MAX) {
				const unsigned times = ++seen[a->dy + GLOBAL_MAX][a->dx + GLOBAL_MAX];

				if (times > most) {
					most = times;
					gx = a->dx;
					gy = a->dy;
				}
			}
		}
		if (most < e->blocks / 2 / GLOBAL_SHARE_DIVISOR) {
			gx = gy = 0;
		}
		e->global[k][half][0] = (int8_t)gx;
		e->global[k][half][1] = (int8_t)gy;
	}
}

static uint32_t
block_distance(const Encoder *e, const int16_t *source, const uint16_t *recon, unsigned x, unsigned y, uint32_t limit)
{
	uint32_t sum = 0;

	for (unsigned row = 0; row < BLOCK && sum < limit; row++) {
		const uint16_t * const line = recon + (size_t)(y + row) * e->w + x;

		for (unsigned col = 0; col < BLOCK; col++, source += 3) {
			sum += pixel_distance(source, look(e, line[col]));
		}
	}
	return sum;
}

static void
block_copy(const Encoder *e, uint16_t *to, const uint16_t *from, unsigned x, unsigned y, int dx, int dy)
{
	for (unsigned row = 0; row < BLOCK; row++) {
		memcpy(to + (size_t)(y + row) * e->w + x, from + (size_t)((int)(y + row) + dy) * e->w + x + dx,
			BLOCK * sizeof(uint16_t));
	}
}

static void
book_put_block(const Encoder *e, uint16_t *to, const uint16_t *entry, unsigned x, unsigned y, unsigned size)
{
	for (unsigned row = 0; row < size; row++) {
		memcpy(to + (size_t)(y + row) * e->w + x, entry + row * size, size * sizeof(uint16_t));
	}
}

static int
inside(const Encoder *e, unsigned x, unsigned y, int dx, int dy)
{
	return (int)x + dx >= 0 && (int)y + dy >= 0 && (int)x + dx + BLOCK <= (int)e->w && (int)y + dy + BLOCK <= (int)e->h;
}

// Chooses and writes the blocks of one half of a frame into recon, and its bytes into out.
static int
half_encode(const Encoder *e, Pass *p, unsigned long first, unsigned long k, unsigned half, int key)
{
	const uint64_t lambda = p->lambda;
	Buffer * const out = &p->video;
	const unsigned long frame = first + k;
	uint16_t * const current = p->recon[frame & 1];
	const uint16_t * const previous = p->recon[(frame + 1) & 1];
	const Analysis * const analysis = e->analysis + (size_t)k * e->blocks;
	uint8_t * const types = p->types + (size_t)k * e->blocks;
	const int gx = e->global[k][half][0], gy = e->global[k][half][1];
	const unsigned first_block = half * (e->blocks / 2);
	const unsigned groups = e->blocks / 2 / GROUP;
	unsigned long run_at = 0;	// the run byte of the run of groups that are the same, 0: none

	for (unsigned g = 0; g < groups; g++) {
		uint8_t control = 0;
		uint8_t data[GROUP * 4];
		unsigned size = 0;

		for (unsigned i = 0; i < GROUP; i++) {
			const unsigned b = first_block + g * GROUP + i;
			const unsigned x = (b % e->bw) * BLOCK, y = (b / e->bw) * BLOCK;
			const Analysis * const a = &analysis[b];
			int16_t source[VQ_DIM_MAX];
			uint64_t cost = UINT64_MAX;
			uint32_t chosen = 0, d;
			unsigned type = TYPE_FOUR;
			int mx = 0, my = 0;

			source_vector(e, frame, x, y, BLOCK, source);
			if (!key) {
				int same;

				if (gx == 0 && gy == 0) {
					same = 1;
					for (unsigned row = 0; row < BLOCK && same; row++) {
						const size_t at = (size_t)(y + row) * e->w + x;

						same = !memcmp(current + at, previous + at, BLOCK * sizeof(uint16_t));
					}
				} else {
					same = inside(e, x, y, gx, gy);
				}
				if (same) {
					chosen = block_distance(e, source, previous, (unsigned)((int)x + gx), (unsigned)((int)y + gy),
						UINT32_MAX);
					cost = (uint64_t)chosen * 16 + lambda * R_SAME;
					type = TYPE_SAME;
				}

				// The source's motion, one pixel around it, and no motion at all.
				static const int8_t AROUND[5][2] = { { 0, 0 }, { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };

				for (unsigned n = 0; n < 6; n++) {
					const int tx = (n < 5) ? a->dx + AROUND[n][0] : 0;
					const int ty = (n < 5) ? a->dy + AROUND[n][1] : 0;

					if (tx - gx < LOCAL_MIN || tx - gx > LOCAL_MAX || ty - gy < LOCAL_MIN || ty - gy > LOCAL_MAX ||
						!inside(e, x, y, tx, ty) || cost <= lambda * R_MOTION) {
						continue;
					}

					d = block_distance(e, source, previous, (unsigned)((int)x + tx), (unsigned)((int)y + ty), UINT32_MAX);

					const uint64_t c = (uint64_t)d * 16 + lambda * R_MOTION;

					if (c < cost) {
						cost = c;
						chosen = d;
						type = TYPE_MOTION;
						mx = tx;
						my = ty;
					}
				}
			}

			const uint64_t one = (uint64_t)a->one_d * 16 + lambda * R_ONE;
			const uint64_t four = (uint64_t)a->four_d * 16 + lambda * R_FOUR;

			if (one < cost) {
				cost = one;
				type = TYPE_ONE;
				chosen = a->one_d;
			}
			if (four < cost) {
				type = TYPE_FOUR;
				chosen = a->four_d;
			}
			p->distortion[(size_t)k * e->blocks + b] = chosen;
			p->distortion_sum += chosen;

			types[b] = (uint8_t)type;
			control = (uint8_t)((control << 2) | type);
			switch (type) {
			case TYPE_SAME:
				if (gx || gy) {
					block_copy(e, current, previous, x, y, gx, gy);
				}
				break;
			case TYPE_MOTION:
				data[size++] = (uint8_t)((((mx - gx) & 15) << 4) | ((my - gy) & 15));
				block_copy(e, current, previous, x, y, mx, my);
				break;
			case TYPE_ONE:
				data[size++] = a->one;
				book_put_block(e, current, &e->one.code[a->one * BLOCK_PIXELS], x, y, BLOCK);
				break;
			default:
				for (unsigned part = 0; part < 4; part++) {
					data[size++] = a->four[part];
					book_put_block(e, current, &e->four.code[a->four[part] * SUB_PIXELS], x + (part & 1) * 2,
						y + (part >> 1) * 2, 2);
				}
				break;
			}
			p->counted.blocks[type]++;
		}

		if (control == 0 && run_at != 0 && out->data[run_at] < 255) {
			out->data[run_at]++;
			continue;
		}
		run_at = 0;
		if (buffer_put(out, &control, 1)) {
			return 1;
		}
		if (control == 0) {
			const uint8_t none = 0;

			run_at = out->size;
			if (buffer_put(out, &none, 1)) {
				return 1;
			}
		} else if (buffer_put(out, data, size)) {
			return 1;
		}
	}
	return 0;
}

// The entries of a codebook as a frame carries them: their numbers, unless all 256, and their pixels.
static int
book_write(const Encoder *e, const Book *book, const uint8_t *numbers, unsigned count, Buffer *out)
{
	if (count != 0 && count < ENTRIES) {
		uint8_t padded[ENTRIES + 3] = { 0 };

		memcpy(padded, numbers, count);
		if (buffer_put(out, padded, (count + 3) & ~3U)) {
			return 1;
		}
	}
	for (unsigned n = 0; n < count; n++) {
		for (unsigned i = 0; i < book->pixels; i++) {
			const uint16_t code = book->code[numbers[n] * book->pixels + i];
			uint8_t p[2];

			if (e->pixel == 2) {
				put16(p, code);
			} else {
				p[0] = (uint8_t)code;
			}
			if (buffer_put(out, p, e->pixel)) {
				return 1;
			}
		}
	}
	return 0;
}

// One frame's data at the end of the pass's. slot: its place in the chunk, for what was analyzed. update: the codebook
// entries it writes, NULL for none.
static int
frame_encode(const Encoder *e, Pass *pass, unsigned long first, unsigned long slot, int key, const Update *update)
{
	Buffer * const out = &pass->video;
	const unsigned long start = out->size;
	uint8_t header[CODEC_VIDEO_FRAME_SIZE] = { 0 };
	unsigned flags = key ? CODEC_VIDEO_FLAG_KEY : 0;

	if (buffer_put(out, header, sizeof(header))) {
		return 1;
	}
	if (key && e->pixel == 1) {
		flags |= CODEC_VIDEO_FLAG_PALETTE;
		for (unsigned i = 0; i < ENTRIES; i++) {
			uint8_t p[2];

			put16(p, e->palette[i]);
			if (buffer_put(out, p, 2)) {
				return 1;
			}
		}
	}
	if (update) {
		put16(header + 2, update->count[0]);
		put16(header + 4, update->count[1]);
		if (book_write(e, &e->four, update->numbers[0], update->count[0], out) ||
			book_write(e, &e->one, update->numbers[1], update->count[1], out)) {
			return 1;
		}
	}
	pass->counted.book_bytes += out->size - start - sizeof(header);
	put16(header, flags);
	for (unsigned half = 0; half < 2; half++) {
		const unsigned long at = out->size;

		header[8 + 2 * half] = (uint8_t)e->global[slot][half][0];
		header[9 + 2 * half] = (uint8_t)e->global[slot][half][1];
		if (half_encode(e, pass, first, slot, half, key)) {
			return 1;
		}
		put32(header + 12 + 4 * half, out->size - at);
	}
	if (buffer_put(out, NULL, (CODEC_VIDEO_ALIGN - (out->size - start) % CODEC_VIDEO_ALIGN) % CODEC_VIDEO_ALIGN)) {
		return 1;
	}
	put32(header + 20, out->size - start);
	memcpy(out->data + start, header, sizeof(header));

	// A key frame is in both buffers, as the decoder leaves it.
	if (key) {
		const unsigned long frame = first + slot;

		memcpy(pass->recon[(frame + 1) & 1], pass->recon[frame & 1], (size_t)e->w * e->h * sizeof(uint16_t));
	}
	return 0;
}

static uint64_t
lambda_of(unsigned i)
{
	return (uint64_t)((8 + i % 8) << (i / 8)) >> 3;
}

// The decoder's own frames, to check the encoder's against.
typedef struct {
	codec_video_decoder_t decoder;
	uint8_t *buffers[2];
} Verify;

static int
chunk_verify(const Encoder *e, Verify *v, const uint8_t *video, unsigned long size, unsigned long first_frame,
	unsigned frames)
{
	unsigned long at = 0;

	for (unsigned n = 0; n < frames; n++) {
		const unsigned long frame = first_frame + n;
		codec_video_frame_t f;
		const int32_t bytes = codec_video_frame_begin(&v->decoder, video + at, (uint32_t)(size - at), &f);

		if (bytes == CODEC_VIDEO_ERROR) {
			fprintf(stderr, "satvideo: frame %lu: the decoder refuses what was written\n", frame);
			return 1;
		}
		at += (unsigned long)bytes;
		for (unsigned half = 0; half < 2; half++) {
			if (codec_video_half_decode(&v->decoder, &f, half, v->buffers[frame & 1], v->buffers[(frame + 1) & 1])) {
				fprintf(stderr, "satvideo: frame %lu: the decoder refuses half %u\n", frame, half);
				return 1;
			}
		}
	}

	// The last two frames: the ones the encoder still holds, on which every one before them has a part.
	for (unsigned b = 0; b < 2; b++) {
		for (size_t i = 0; i < (size_t)e->w * e->h; i++) {
			const uint16_t code = e->recon[b][i];
			const uint8_t * const p = v->buffers[b] + i * e->pixel;

			if ((e->pixel == 2) ? (p[0] != (code >> 8) || p[1] != (code & 0xFF)) : p[0] != code) {
				fprintf(stderr, "satvideo: the decoder's frame is not the encoder's, at pixel %zu of the chunk "
					"at frame %lu\n", i, first_frame);
				return 1;
			}
		}
	}
	return 0;
}

// A chunk being coded: its frames, what it starts from and what it has to fit in.
typedef struct {
	unsigned long first;
	unsigned frames;
	int key;
	unsigned long sound_size;
	long long target;
	uint16_t *start[2];	// both buffers before the chunk
} Chunk;

// One way of coding it.
typedef struct {
	Buffer video;
	VideoStats counted;
	uint64_t distortion, lambda;
	unsigned long sectors, frame_max;
} Attempt;

// The pass the search ended at: its buffers, types and distortion become the encoder's, and its data the attempt's.
static void
pass_take(Encoder *e, Pass *p, Attempt *out)
{
	const Buffer video = out->video;

	for (unsigned b = 0; b < 2; b++) {
		uint16_t * const recon = e->recon[b];

		e->recon[b] = p->recon[b];
		p->recon[b] = recon;
	}

	uint8_t * const types = e->types;
	uint32_t * const distortion = e->distortion;

	e->types = p->types;
	e->distortion = p->distortion;
	e->distortion_sum = p->distortion_sum;
	p->types = types;
	p->distortion = distortion;
	out->video = p->video;
	p->video = video;
	out->counted = p->counted;
	out->distortion = p->distortion_sum;
	out->lambda = p->lambda;
	out->frame_max = p->frame_max;
}

// The lambda a step of the search encodes at: the middle of what is left, or the one left, which ends it.
static unsigned
step_lambda(const Pass *p)
{
	return (p->low >= p->high) ? p->low : (p->low + p->high) / 2;
}

typedef struct {
	Encoder *e;
	const Chunk *chunk;
	const Update *update;
	unsigned todo[PASSES_MOST];	// the passes to do, by their place in the encoder's
} Passes;

static void
passes_part(void *work, unsigned long first, unsigned long end)
{
	const Passes * const w = work;
	const Encoder * const e = w->e;
	const Chunk * const chunk = w->chunk;
	const size_t recon_bytes = (size_t)e->w * e->h * sizeof(uint16_t);

	for (unsigned long t = first; t < end; t++) {
		Pass * const p = &w->e->passes[w->todo[t]];

		memcpy(p->recon[0], chunk->start[0], recon_bytes);
		memcpy(p->recon[1], chunk->start[1], recon_bytes);
		p->video.size = 0;
		p->frame_max = 0;
		p->lambda = lambda_of(step_lambda(p));
		memset(&p->counted, 0, sizeof(p->counted));
		p->distortion_sum = 0;
		p->failed = 0;
		for (unsigned n = 0; n < chunk->frames && !p->failed; n++) {
			const unsigned long before = p->video.size;

			p->failed = frame_encode(e, p, chunk->first, n, chunk->key && n == 0, n == 0 ? w->update : NULL);
			if (p->video.size - before > p->frame_max) {
				p->frame_max = p->video.size - before;
			}
		}
	}
}

// Codes the chunk with the books as they are, its first frame writing update: the smallest lambda whose chunk fits.
// It leaves the buffers, the types and the distortion of that coding in the encoder.
static int
chunk_code(Encoder *e, const Chunk *chunk, const Update *update, Attempt *out)
{
	const unsigned nodes = (1U << e->ahead) - 1;
	Blocks blocks = { e, chunk->first, 0 };
	Passes passes = { e, chunk, update, { 0 } };
	unsigned low = LAMBDA_FIRST, high = LAMBDA_LAST;

	jobs_run((unsigned long)chunk->frames * e->blocks, PART_BLOCKS, entries_part, &blocks);
	for (;;) {
		// The steps the search may take from here, as a tree: after pass n, 2n + 1 when it fits and 2n + 2 when it
		// doesn't, and none after the search's last.
		int there[PASSES_MOST] = { 1 };
		unsigned count = 0;

		e->passes[0].low = low;
		e->passes[0].high = high;
		for (unsigned n = 0; n < nodes; n++) {
			const Pass * const p = &e->passes[n];

			if (!there[n]) {
				continue;
			}
			passes.todo[count++] = n;
			if (p->low < p->high && 2 * n + 2 < nodes) {
				Pass * const fits = &e->passes[2 * n + 1], * const passed = &e->passes[2 * n + 2];

				there[2 * n + 1] = there[2 * n + 2] = 1;
				fits->low = p->low;
				fits->high = step_lambda(p);
				passed->low = step_lambda(p) + 1;
				passed->high = p->high;
			}
		}
		jobs_run(count, 1, passes_part, &passes);

		for (unsigned n = 0; n < nodes;) {
			Pass * const p = &e->passes[n];

			if (p->failed) {
				return 1;
			}
			out->sectors = (CODEC_VIDEO_CHUNK_SIZE + chunk->sound_size + p->video.size + SECTOR - 1) / SECTOR;
			if (p->low >= p->high) {
				pass_take(e, p, out);
				return 0;
			}
			if ((long long)(out->sectors * SECTOR - chunk->sound_size) <= chunk->target) {
				low = p->low;
				high = step_lambda(p);
				n = 2 * n + 1;
			} else {
				low = step_lambda(p) + 1;
				high = p->high;
				n = 2 * n + 2;
			}
		}
	}
}

typedef struct {
	const uint8_t *rgb;
	Yuv *yuv;
	size_t pixels;		// of a frame
} Colours;

static void
colours_part(void *work, unsigned long first, unsigned long end)
{
	const Colours * const w = work;

	for (size_t i = first * w->pixels; i < end * w->pixels; i++) {
		yuv_of(w->rgb[3 * i], w->rgb[3 * i + 1], w->rgb[3 * i + 2], w->yuv[i]);
	}
}

int
video_encode(const uint8_t *rgb, unsigned long count, const VideoSound *sound, const VideoSettings *s,
	uint8_t **file, unsigned long *file_size, VideoStats *stats)
{
	Encoder *e = calloc(1, sizeof(*e));
	Verify *verify = calloc(1, sizeof(*verify));
	Attempt *a = calloc(1, sizeof(*a)), *b = calloc(1, sizeof(*b));
	Book *kept = calloc(2, sizeof(*kept));
	Buffer out = { 0 };
	Chunk chunk = { 0 };
	uint16_t *ended[2] = { NULL, NULL };
	unsigned long sound_at = 0, sound_done = 0, previous_chunk = 0, chunk_count = 0;
	unsigned long first_sectors = 0, sectors_max = 0, frame_max = 0;
	long long carry = 0;
	int status = 1;

	memset(stats, 0, sizeof(*stats));
	if (!e || !verify || !a || !b || !kept || count == 0) {
		goto done;
	}
	e->s = s;
	e->w = s->width;
	e->h = s->height;
	e->bw = s->width / BLOCK;
	e->bh = s->height / BLOCK;
	e->blocks = e->bw * e->bh;
	e->pixel = CODEC_VIDEO_PIXEL_SIZE(s->format);
	e->one.pixels = BLOCK_PIXELS;
	e->four.pixels = SUB_PIXELS;

	const size_t pixels = (size_t)e->w * e->h;
	const size_t recon_bytes = pixels * sizeof(uint16_t);
	const size_t slots = (size_t)s->chunk_frames * e->blocks;

	e->yuv = malloc(count * pixels * sizeof(Yuv));
	e->recon[0] = calloc(1, recon_bytes);
	e->recon[1] = calloc(1, recon_bytes);
	e->analysis = malloc(slots * sizeof(*e->analysis));
	e->global = malloc((size_t)s->chunk_frames * sizeof(*e->global));
	e->types = malloc(slots);
	e->distortion = malloc(slots * sizeof(*e->distortion));
	chunk.start[0] = malloc(recon_bytes);
	chunk.start[1] = malloc(recon_bytes);
	ended[0] = malloc(recon_bytes);
	ended[1] = malloc(recon_bytes);
	verify->buffers[0] = calloc(pixels, e->pixel);
	verify->buffers[1] = calloc(pixels, e->pixel);
	if (!e->yuv || !e->recon[0] || !e->recon[1] || !e->analysis || !e->global || !e->types || !e->distortion ||
		!chunk.start[0] || !chunk.start[1] || !ended[0] || !ended[1] ||
		!verify->buffers[0] || !verify->buffers[1]) {
		fprintf(stderr, "satvideo: out of memory\n");
		goto done;
	}
	for (e->ahead = 1; e->ahead < AHEAD_MOST && jobs_count() >= (2U << e->ahead) - 1;) {
		e->ahead++;
	}
	for (unsigned n = 0; n < (1U << e->ahead) - 1; n++) {
		Pass * const p = &e->passes[n];

		p->recon[0] = malloc(recon_bytes);
		p->recon[1] = malloc(recon_bytes);
		p->types = malloc(slots);
		p->distortion = malloc(slots * sizeof(*p->distortion));
		if (!p->recon[0] || !p->recon[1] || !p->types || !p->distortion) {
			fprintf(stderr, "satvideo: out of memory\n");
			goto done;
		}
	}
	codes_init(e);

	Colours colours = { rgb, e->yuv, pixels };

	jobs_run(count, 1, colours_part, &colours);

	codec_video_info_t info = { 0 };

	info.width = (uint16_t)s->width;
	info.height = (uint16_t)s->height;
	info.format = (uint16_t)s->format;
	codec_video_decoder_init(&verify->decoder, &info);

	if (buffer_put(&out, NULL, SECTOR)) {
		goto done;
	}

	for (unsigned long first = 0; first < count;) {
		const unsigned long length = segment_length(e, first, count);

		if (e->pixel == 1 && palette_train(e, first, length)) {
			goto done;
		}
		stats->keys++;

		for (unsigned long k = 0; k < length; k += chunk.frames) {
			chunk.first = first + k;
			chunk.frames = (length - k < s->chunk_frames) ? (unsigned)(length - k) : s->chunk_frames;
			chunk.key = (k == 0);

			const unsigned long end_frame = chunk.first + chunk.frames;

			// A scene's books start from its first chunk, or from the whole scene when they stay as they are.
			if (chunk.key && books_train(e, first, s->adapt ? chunk.frames : length)) {
				goto done;
			}

			// The sound: the QOA frames that start before this chunk's last picture ends.
			uint32_t done_samples = (uint32_t)sound_done;

			chunk.sound_size = 0;
			if (sound->channels) {
				const uint64_t end = (uint64_t)end_frame * s->rate_den * sound->rate;

				while (sound_at + chunk.sound_size + CODEC_VIDEO_ALIGN * 2 <= sound->size &&
					((uint64_t)done_samples * s->rate_num < end || end_frame == count)) {
					const uint8_t * const q = sound->frames + sound_at + chunk.sound_size;

					done_samples += (uint32_t)((q[4] << 8) | q[5]);
					chunk.sound_size += (unsigned long)((q[6] << 8) | q[7]);
				}
			}

			const long long budget = (long long)((uint64_t)s->bytes_a_second * chunk.frames * s->rate_den / s->rate_num);

			chunk.target = budget + carry + (chunk.key ? budget / KEY_BORROW_DIVISOR : 0);
			chunk.target = (chunk.target > TARGET_MOST * budget) ? TARGET_MOST * budget : chunk.target;
			memcpy(chunk.start[0], e->recon[0], recon_bytes);
			memcpy(chunk.start[1], e->recon[1], recon_bytes);
			motion_analyze(e, chunk.first, chunk.frames, chunk.key);

			Update whole = { { { 0 } }, { e->four.count, e->one.count } };
			Update changed = { { { 0 } }, { 0, 0 } };
			const Attempt *chosen = a;

			for (unsigned i = 0; i < ENTRIES; i++) {
				whole.numbers[0][i] = whole.numbers[1][i] = (uint8_t)i;
			}
			if (chunk_code(e, &chunk, chunk.key ? &whole : NULL, a)) {
				goto done;
			}
			// A key frame carries only the entries its chunk uses; with books that stay, the whole scene's.
			if (chunk.key && s->adapt) {
				books_prune(e, chunk.frames);
				whole.count[0] = e->four.count;
				whole.count[1] = e->one.count;
				if (chunk_code(e, &chunk, &whole, a)) {
					goto done;
				}
			}
			if (s->adapt && !chunk.key) {
				// The same chunk with the books moved toward it, and the better of the two.
				memcpy(ended[0], e->recon[0], recon_bytes);
				memcpy(ended[1], e->recon[1], recon_bytes);
				kept[0] = e->four;
				kept[1] = e->one;
				if (books_adapt(e, chunk.first, chunk.frames, a->lambda, &changed) ||
					chunk_code(e, &chunk, &changed, b)) {
					goto done;
				}
				if (b->distortion < a->distortion) {
					chosen = b;
				} else {
					memcpy(e->recon[0], ended[0], recon_bytes);
					memcpy(e->recon[1], ended[1], recon_bytes);
					e->four = kept[0];
					e->one = kept[1];
				}
			}

			const long long picture = (long long)(chosen->sectors * SECTOR - chunk.sound_size);

			carry += budget - picture;
			carry = (carry > budget) ? budget : (carry < -budget) ? -budget : carry;
			for (unsigned t = 0; t < TYPES; t++) {
				stats->blocks[t] += chosen->counted.blocks[t];
			}
			stats->book_bytes += chosen->counted.book_bytes;
			frame_max = (chosen->frame_max > frame_max) ? chosen->frame_max : frame_max;

			const unsigned long at = out.size;
			const unsigned long total = CODEC_VIDEO_CHUNK_SIZE + chunk.sound_size + chosen->video.size;
			uint8_t header[CODEC_VIDEO_CHUNK_SIZE] = { 'S', 'V', 'C', 'K' };

			put32(header + 4, chunk.first);
			put16(header + 8, chunk.frames);
			put16(header + 10, chunk.key ? CODEC_VIDEO_FLAG_KEY : 0);
			put16(header + 12, (unsigned)chosen->sectors);
			put32(header + 16, CODEC_VIDEO_CHUNK_SIZE);
			put32(header + 20, chunk.sound_size);
			put32(header + 24, CODEC_VIDEO_CHUNK_SIZE + chunk.sound_size);
			put32(header + 28, chosen->video.size);
			if (buffer_put(&out, header, sizeof(header)) ||
				(chunk.sound_size && buffer_put(&out, sound->frames + sound_at, chunk.sound_size)) ||
				buffer_put(&out, chosen->video.data, chosen->video.size) ||
				buffer_put(&out, NULL, chosen->sectors * SECTOR - total)) {
				goto done;
			}
			if (chunk_count) {
				put16(out.data + previous_chunk + 14, (unsigned)chosen->sectors);
			} else {
				first_sectors = chosen->sectors;
			}
			previous_chunk = at;
			chunk_count++;
			sectors_max = (chosen->sectors > sectors_max) ? chosen->sectors : sectors_max;
			stats->sound_bytes += chunk.sound_size;
			sound_at += chunk.sound_size;
			sound_done = done_samples;
			if (chunk_verify(e, verify, chosen->video.data, chosen->video.size, chunk.first, chunk.frames)) {
				goto done;
			}
		}
		first += length;
	}

	if (sectors_max > 0xFFFF) {
		fprintf(stderr, "satvideo: a chunk of %lu sectors: fewer frames a chunk, or a lower rate\n", sectors_max);
		goto done;
	}

	uint8_t * const h = out.data;

	memcpy(h, "SVID", 4);
	put16(h + 4, CODEC_VIDEO_VERSION);
	put16(h + 6, CODEC_VIDEO_HEADER_SIZE);
	put16(h + 8, s->width);
	put16(h + 10, s->height);
	put16(h + 12, s->format);
	put16(h + 14, s->rate_num);
	put16(h + 16, s->rate_den);
	put16(h + 18, sound->channels);
	put32(h + 20, sound->rate);
	put32(h + 24, sound->samples);
	put32(h + 28, count);
	put32(h + 32, chunk_count);
	put16(h + 36, (unsigned)first_sectors);
	put16(h + 38, (unsigned)sectors_max);
	put32(h + 40, frame_max);

	stats->frames = count;
	stats->chunks = chunk_count;
	stats->picture_bytes = out.size - stats->sound_bytes;
	stats->largest_chunk = sectors_max * SECTOR;
	*file = out.data;
	*file_size = out.size;
	out.data = NULL;
	status = 0;

done:
	if (e) {
		free(e->yuv);
		free(e->recon[0]);
		free(e->recon[1]);
		free(e->analysis);
		free(e->global);
		free(e->types);
		free(e->distortion);
		for (unsigned n = 0; n < PASSES_MOST; n++) {
			free(e->passes[n].recon[0]);
			free(e->passes[n].recon[1]);
			free(e->passes[n].types);
			free(e->passes[n].distortion);
			free(e->passes[n].video.data);
		}
	}
	if (verify) {
		free(verify->buffers[0]);
		free(verify->buffers[1]);
	}
	free(chunk.start[0]);
	free(chunk.start[1]);
	free(ended[0]);
	free(ended[1]);
	if (a) {
		free(a->video.data);
	}
	if (b) {
		free(b->video.data);
	}
	free(a);
	free(b);
	free(kept);
	free(out.data);
	free(verify);
	free(e);
	return status;
}
