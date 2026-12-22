/**
 *    Name:         encode.c
 *    Description:  satvideo's encoder (#50): see encode.h; codec/video.h describes the file.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Scenes are cut where the picture changes, and at key_frames at the latest. Each scene trains its codebooks (and,
 *    for 256 colours, its palette) from its own blocks. Each chunk's blocks are then chosen by the cost D + lambda * R,
 *    and lambda is searched for the smallest whose chunk fits its bytes. Everything is in integers, so the same frames
 *    give the same file on every platform.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "encode.h"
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
#define LAMBDA_FIRST		40
#define LAMBDA_LAST		199
// A key frame's chunk may spend this many of its halves of budget more, repaid by the ones after it.
#define KEY_BORROW_HALVES	1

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

typedef struct {
	const VideoSettings *s;
	unsigned w, h, bw, bh, blocks;		// pixels and blocks across and down
	unsigned pixel;				// bytes of a pixel in the frame
	Yuv *yuv;				// every frame
	Yuv codes[32768];			// what each code looks like
	uint16_t palette[ENTRIES];
	unsigned palette_count;
	Book one, four;
	uint16_t *recon[2];			// frame n goes into recon[n & 1]
	Analysis *analysis;			// of the segment's frames
	int8_t (*global)[2][2];			// of the segment's frames, per half
	uint8_t *types;				// of the segment's frames' blocks, as last encoded
} Encoder;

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

static void
book_set(Encoder *e, Book *book, const int16_t *centroids, unsigned count)
{
	book->count = count;
	for (unsigned i = 0; i < count * book->pixels; i++) {
		book->code[i] = frame_code(e, centroids + (size_t)i * 3);
		memcpy(&book->yuv[i * 3], look(e, book->code[i]), sizeof(Yuv));
	}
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

// Whether a block of a scene is in the training: every block of its first frame, then the ones that change.
static int
trains(const Encoder *e, unsigned long first, unsigned long k, unsigned block, const uint8_t *coded, unsigned type)
{
	if (coded) {
		return coded[(size_t)k * e->blocks + block] == type;
	}
	if (k == 0) {
		return 1;
	}

	const unsigned x = (block % e->bw) * BLOCK, y = (block / e->bw) * BLOCK;

	return luma_sad(e, frame_yuv(e, first + k), x, y, frame_yuv(e, first + k - 1), x, y, UINT32_MAX) > CHANGED_SAD;
}

// Trains both codebooks of a scene: from the blocks that change, or, with coded, from the blocks coded with each.
static int
books_train(Encoder *e, unsigned long first, unsigned long length, const uint8_t *coded)
{
	for (unsigned four = 0; four < 2; four++) {
		Book * const book = four ? &e->four : &e->one;
		const unsigned type = four ? TYPE_FOUR : TYPE_ONE;
		const unsigned size = four ? BLOCK / 2 : BLOCK;
		const unsigned parts = four ? 4 : 1;
		const unsigned dim = book->pixels * 3;
		const unsigned long most = four ? TRAIN_FOUR : TRAIN_ONE;
		unsigned long total = 0, n = 0, seen = 0;

		for (unsigned long k = 0; k < length; k++) {
			for (unsigned b = 0; b < e->blocks; b++) {
				total += trains(e, first, k, b, coded, type) ? parts : 0;
			}
		}
		// A scene that never used a book keeps what it had.
		if (total == 0) {
			continue;
		}

		const unsigned long step = total / most + 1;
		int16_t *vectors = malloc((total / step + 1) * dim * sizeof(*vectors));

		if (!vectors) {
			fprintf(stderr, "satvideo: out of memory\n");
			return 1;
		}
		for (unsigned long k = 0; k < length; k++) {
			for (unsigned b = 0; b < e->blocks; b++) {
				if (!trains(e, first, k, b, coded, type)) {
					continue;
				}
				for (unsigned part = 0; part < parts; part++) {
					if (seen++ % step == 0) {
						source_vector(e, first + k, (b % e->bw) * BLOCK + (part & 1) * size,
							(b / e->bw) * BLOCK + (part >> 1) * size, size, vectors + (size_t)n++ * dim);
					}
				}
			}
		}

		const int failed = book_train(e, book, vectors, n);

		free(vectors);
		if (failed) {
			return 1;
		}
	}
	return 0;
}

// What each block of a frame can be coded with: the nearest entries, and how the source moved.
static void
frame_analyze(Encoder *e, unsigned long first, unsigned long k)
{
	const unsigned long frame = first + k;
	Analysis * const out = e->analysis + (size_t)k * e->blocks;

	for (unsigned b = 0; b < e->blocks; b++) {
		const unsigned x = (b % e->bw) * BLOCK, y = (b / e->bw) * BLOCK;
		Analysis * const a = &out[b];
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

		a->dx = a->dy = 0;
		a->changed = 0;
		if (k == 0) {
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

	for (unsigned half = 0; half < 2; half++) {
		static unsigned seen[2 * GLOBAL_MAX + 1][2 * GLOBAL_MAX + 1];
		const unsigned first_block = half * (e->blocks / 2);
		unsigned most = 0;
		int gx = 0, gy = 0;

		memset(seen, 0, sizeof(seen));
		for (unsigned b = first_block; b < first_block + e->blocks / 2; b++) {
			const Analysis * const a = &out[b];

			if (a->changed && (a->dx || a->dy) && a->dx >= -GLOBAL_MAX && a->dx <= GLOBAL_MAX && a->dy >= -GLOBAL_MAX &&
				a->dy <= GLOBAL_MAX) {
				const unsigned n = ++seen[a->dy + GLOBAL_MAX][a->dx + GLOBAL_MAX];

				if (n > most) {
					most = n;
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
half_encode(Encoder *e, unsigned long first, unsigned long k, unsigned half, int key, uint64_t lambda, Buffer *out,
	VideoStats *stats)
{
	const unsigned long frame = first + k;
	uint16_t * const current = e->recon[frame & 1];
	const uint16_t * const previous = e->recon[(frame + 1) & 1];
	const Analysis * const analysis = e->analysis + (size_t)k * e->blocks;
	uint8_t * const types = e->types + (size_t)k * e->blocks;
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
					cost = (uint64_t)block_distance(e, source, previous, (unsigned)((int)x + gx),
						(unsigned)((int)y + gy), UINT32_MAX) * 16 + lambda * R_SAME;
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

					const uint64_t c = (uint64_t)block_distance(e, source, previous, (unsigned)((int)x + tx),
						(unsigned)((int)y + ty), UINT32_MAX) * 16 + lambda * R_MOTION;

					if (c < cost) {
						cost = c;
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
			}
			if (four < cost) {
				type = TYPE_FOUR;
			}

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
			if (stats) {
				stats->blocks[type]++;
			}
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

// A codebook as a frame carries it: whole, or its first count entries with their numbers.
static int
book_write(const Encoder *e, const Book *book, Buffer *out)
{
	if (book->count < ENTRIES) {
		uint8_t numbers[ENTRIES + 3] = { 0 };

		for (unsigned i = 0; i < book->count; i++) {
			numbers[i] = (uint8_t)i;
		}
		if (buffer_put(out, numbers, (book->count + 3) & ~3U)) {
			return 1;
		}
	}
	for (unsigned i = 0; i < book->count * book->pixels; i++) {
		uint8_t p[2];

		if (e->pixel == 2) {
			put16(p, book->code[i]);
		} else {
			p[0] = (uint8_t)book->code[i];
		}
		if (buffer_put(out, p, e->pixel)) {
			return 1;
		}
	}
	return 0;
}

// One frame's data at the end of out.
static int
frame_encode(Encoder *e, unsigned long first, unsigned long k, uint64_t lambda, Buffer *out, VideoStats *stats)
{
	const int key = (k == 0);
	const unsigned long start = out->size;
	uint8_t header[CODEC_VIDEO_FRAME_SIZE] = { 0 };
	unsigned flags = 0;

	if (buffer_put(out, header, sizeof(header))) {
		return 1;
	}
	if (key) {
		flags = CODEC_VIDEO_FLAG_KEY;
		if (e->pixel == 1) {
			flags |= CODEC_VIDEO_FLAG_PALETTE;
			for (unsigned i = 0; i < ENTRIES; i++) {
				uint8_t p[2];

				put16(p, e->palette[i]);
				if (buffer_put(out, p, 2)) {
					return 1;
				}
			}
		}
		put16(header + 2, e->four.count);
		put16(header + 4, e->one.count);
		if (book_write(e, &e->four, out) || book_write(e, &e->one, out)) {
			return 1;
		}
		if (stats) {
			stats->book_bytes += out->size - start - sizeof(header);
		}
	}
	put16(header, flags);
	for (unsigned half = 0; half < 2; half++) {
		const unsigned long at = out->size;

		header[8 + 2 * half] = (uint8_t)e->global[k][half][0];
		header[9 + 2 * half] = (uint8_t)e->global[k][half][1];
		if (half_encode(e, first, k, half, key, lambda, out, stats)) {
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
		const unsigned long frame = first + k;

		memcpy(e->recon[(frame + 1) & 1], e->recon[frame & 1], (size_t)e->w * e->h * sizeof(uint16_t));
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

int
video_encode(const uint8_t *rgb, unsigned long count, const VideoSound *sound, const VideoSettings *s,
	uint8_t **file, unsigned long *file_size, VideoStats *stats)
{
	Encoder *e = calloc(1, sizeof(*e));
	Verify *verify = calloc(1, sizeof(*verify));
	Buffer out = { 0 }, video = { 0 };
	uint8_t *saved[2] = { NULL, NULL };
	unsigned long sound_at = 0, sound_done = 0, previous_chunk = 0, chunk_count = 0;
	unsigned long first_sectors = 0, sectors_max = 0, frame_max = 0;
	long long carry = 0;
	int status = 1;

	memset(stats, 0, sizeof(*stats));
	if (!e || !verify || count == 0) {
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

	e->yuv = malloc(count * pixels * sizeof(Yuv));
	e->recon[0] = calloc(1, recon_bytes);
	e->recon[1] = calloc(1, recon_bytes);
	e->analysis = malloc((size_t)s->key_frames * e->blocks * sizeof(*e->analysis));
	e->global = malloc((size_t)s->key_frames * sizeof(*e->global));
	e->types = malloc((size_t)s->key_frames * e->blocks);
	saved[0] = malloc(recon_bytes);
	saved[1] = malloc(recon_bytes);
	verify->buffers[0] = calloc(pixels, e->pixel);
	verify->buffers[1] = calloc(pixels, e->pixel);
	if (!e->yuv || !e->recon[0] || !e->recon[1] || !e->analysis || !e->global || !e->types || !saved[0] ||
		!saved[1] || !verify->buffers[0] || !verify->buffers[1]) {
		fprintf(stderr, "satvideo: out of memory\n");
		goto done;
	}
	codes_init(e);
	for (size_t i = 0; i < count * pixels; i++) {
		yuv_of(rgb[3 * i], rgb[3 * i + 1], rgb[3 * i + 2], e->yuv[i]);
	}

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

		if ((e->pixel == 1 && palette_train(e, first, length)) || books_train(e, first, length, NULL)) {
			goto done;
		}
		stats->keys++;

		// What the passes start from: the frames, the rate left over, the sound.
		uint8_t * const recon_at[2] = { (uint8_t *)e->recon[0], (uint8_t *)e->recon[1] };
		uint8_t *segment_recon = malloc(2 * recon_bytes);

		if (!segment_recon) {
			fprintf(stderr, "satvideo: out of memory\n");
			goto done;
		}
		memcpy(segment_recon, recon_at[0], recon_bytes);
		memcpy(segment_recon + recon_bytes, recon_at[1], recon_bytes);

		const long long segment_carry = carry;

		for (unsigned pass = 0; pass < s->passes; pass++) {
			const int last = (pass + 1 == s->passes);

			if (pass != 0) {
				if (books_train(e, first, length, e->types)) {
					free(segment_recon);
					goto done;
				}
				memcpy(recon_at[0], segment_recon, recon_bytes);
				memcpy(recon_at[1], segment_recon + recon_bytes, recon_bytes);
				carry = segment_carry;
			}
			for (unsigned long k = 0; k < length; k++) {
				frame_analyze(e, first, k);
			}

			for (unsigned long k = 0; k < length;) {
				const unsigned frames = (length - k < s->chunk_frames) ? (unsigned)(length - k) : s->chunk_frames;
				const unsigned long first_frame = first + k;
				const unsigned long end_frame = first_frame + frames;

				// The sound: the QOA frames that start before this chunk's last picture ends.
				unsigned long sound_size = 0;
				uint32_t done_samples = (uint32_t)sound_done;

				if (sound->channels) {
					const uint64_t end = (uint64_t)end_frame * s->rate_den * sound->rate;

					while (sound_at + sound_size + CODEC_VIDEO_ALIGN * 2 <= sound->size &&
						((uint64_t)done_samples * s->rate_num < end || end_frame == count)) {
						const uint8_t * const q = sound->frames + sound_at + sound_size;

						done_samples += (uint32_t)((q[4] << 8) | q[5]);
						sound_size += (unsigned long)((q[6] << 8) | q[7]);
					}
				}

				const long long budget = (long long)((uint64_t)s->bytes_a_second * frames * s->rate_den / s->rate_num);
				long long target = budget + carry + ((k == 0) ? budget * KEY_BORROW_HALVES / 2 : 0);
				unsigned low = LAMBDA_FIRST, high = LAMBDA_LAST;

				memcpy(saved[0], e->recon[0], recon_bytes);
				memcpy(saved[1], e->recon[1], recon_bytes);

				// The smallest lambda whose chunk fits, then the chunk with it.
				for (;;) {
					const unsigned i = (low + high) / 2;
					const int final = (low >= high);

					memcpy(e->recon[0], saved[0], recon_bytes);
					memcpy(e->recon[1], saved[1], recon_bytes);
					video.size = 0;

					VideoStats counted = { 0 };

					for (unsigned n = 0; n < frames; n++) {
						const unsigned long before = video.size;

						if (frame_encode(e, first, k + n, lambda_of(final ? low : i), &video,
							(final && last) ? &counted : NULL)) {
							free(segment_recon);
							goto done;
						}
						if (final && last && video.size - before > frame_max) {
							frame_max = video.size - before;
						}
					}

					const unsigned long total = CODEC_VIDEO_CHUNK_SIZE + sound_size + video.size;
					const unsigned long sectors = (total + SECTOR - 1) / SECTOR;
					const long long picture = (long long)(sectors * SECTOR - sound_size);

					if (final) {
						carry += budget - picture;
						carry = (carry > budget) ? budget : (carry < -budget) ? -budget : carry;
						if (!last) {
							break;
						}
						for (unsigned t = 0; t < TYPES; t++) {
							stats->blocks[t] += counted.blocks[t];
						}
						stats->book_bytes += counted.book_bytes;

						const unsigned long at = out.size;
						uint8_t header[CODEC_VIDEO_CHUNK_SIZE] = { 'S', 'V', 'C', 'K' };

						put32(header + 4, first_frame);
						put16(header + 8, frames);
						put16(header + 10, (k == 0) ? CODEC_VIDEO_FLAG_KEY : 0);
						put16(header + 12, (unsigned)sectors);
						put32(header + 16, CODEC_VIDEO_CHUNK_SIZE);
						put32(header + 20, sound_size);
						put32(header + 24, CODEC_VIDEO_CHUNK_SIZE + sound_size);
						put32(header + 28, video.size);
						if (buffer_put(&out, header, sizeof(header)) ||
							(sound_size && buffer_put(&out, sound->frames + sound_at, sound_size)) ||
							buffer_put(&out, video.data, video.size) ||
							buffer_put(&out, NULL, sectors * SECTOR - total)) {
							free(segment_recon);
							goto done;
						}
						if (chunk_count) {
							put16(out.data + previous_chunk + 14, (unsigned)sectors);
						} else {
							first_sectors = sectors;
						}
						previous_chunk = at;
						chunk_count++;
						sectors_max = (sectors > sectors_max) ? sectors : sectors_max;
						stats->sound_bytes += sound_size;
						sound_at += sound_size;
						sound_done = done_samples;
						if (chunk_verify(e, verify, video.data, video.size, first_frame, frames)) {
							free(segment_recon);
							goto done;
						}
						break;
					}
					if (picture <= target) {
						high = i;
					} else {
						low = i + 1;
					}
				}
				k += frames;
			}
		}
		free(segment_recon);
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
	}
	if (verify) {
		free(verify->buffers[0]);
		free(verify->buffers[1]);
	}
	free(saved[0]);
	free(saved[1]);
	free(video.data);
	free(out.data);
	free(verify);
	free(e);
	return status;
}
