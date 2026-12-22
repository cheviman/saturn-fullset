/**
 *    Name:         video.c
 *    Description:  The Saturn's own video codec's decoder (#50): video.h says the file and the calls. The same source
 *                  is the SH-2's and the PC's (satvideo decodes with it), so their frames are the same bytes: it moves
 *                  pixels and never reads what they say.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#if defined(__sh__)
#include <cpu/cache.h>
#endif

#include "video.h"

// What a block is, its two bits in the control byte (video.h).
#define TYPE_SAME		0
#define TYPE_MOTION		1
#define TYPE_ONE		2
#define TYPE_FOUR		3
#define TYPE_BITS		2
#define TYPE_MASK		3
#define BLOCKS_PER_GROUP	4

// A motion byte's x is its top four bits, its y the bottom four, both two's complement.
#define VECTOR_Y_BITS		4
#define VECTOR_MASK		15
#define VECTOR_SIGN		8

#define MAGIC_FILE		0x53564944UL	// "SVID"
#define MAGIC_CHUNK		0x5356434BUL	// "SVCK"

#define PALETTE_BYTES		(CODEC_VIDEO_ENTRIES * 2)
// The pixels of an entry of each codebook.
#define FOUR_PIXELS		4
#define ONE_PIXELS		16

// The frame's pixels are written as words and longwords whatever their format.
#if defined(__GNUC__)
typedef uint16_t __attribute__((may_alias)) word_t;
typedef uint32_t __attribute__((may_alias)) long_t;
#define INLINE			static inline __attribute__((always_inline))
#else
typedef uint16_t word_t;
typedef uint32_t long_t;
#define INLINE			static __forceinline
#endif

INLINE uint32_t
_word(const uint8_t *p)
{
	return ((uint32_t)p[0] << 8) | p[1];
}

INLINE uint32_t
_long(const uint8_t *p)
{
	return (_word(p) << 16) | _word(p + 2);
}

INLINE uint32_t
_aligned(uint32_t bytes)
{
	return (bytes + CODEC_VIDEO_ALIGN - 1) & ~(uint32_t)(CODEC_VIDEO_ALIGN - 1);
}

int32_t
codec_video_info_get(const void *header, uint32_t size, codec_video_info_t *info)
{
	const uint8_t * const p = header;

	if (size < CODEC_VIDEO_HEADER_SIZE || _long(p) != MAGIC_FILE || _word(p + 4) != CODEC_VIDEO_VERSION ||
	    _word(p + 6) < CODEC_VIDEO_HEADER_SIZE) {
		return CODEC_VIDEO_ERROR;
	}

	info->width = (uint16_t)_word(p + 8);
	info->height = (uint16_t)_word(p + 10);
	info->format = (uint16_t)_word(p + 12);
	info->rate_num = (uint16_t)_word(p + 14);
	info->rate_den = (uint16_t)_word(p + 16);
	info->sound_channels = (uint16_t)_word(p + 18);
	info->sound_rate = _long(p + 20);
	info->sound_samples = _long(p + 24);
	info->frames = _long(p + 28);
	info->chunks = _long(p + 32);
	info->first_sectors = (uint16_t)_word(p + 36);
	info->sectors_max = (uint16_t)_word(p + 38);
	info->frame_bytes_max = _long(p + 40);

	if (info->width == 0 || info->width % (BLOCKS_PER_GROUP * CODEC_VIDEO_BLOCK) != 0 ||
	    info->width > CODEC_VIDEO_WIDTH_MAX || info->height > CODEC_VIDEO_HEIGHT_MAX ||
	    info->height == 0 || info->height % (CODEC_VIDEO_HALVES * CODEC_VIDEO_BLOCK) != 0 ||
	    info->format > CODEC_VIDEO_RGB555 || info->rate_num == 0 || info->rate_den == 0 ||
	    info->sound_channels > 2) {
		return CODEC_VIDEO_ERROR;
	}
	return 0;
}

int32_t
codec_video_chunk_get(const void *data, uint32_t size, codec_video_chunk_t *chunk)
{
	const uint8_t * const p = data;

	if (size < CODEC_VIDEO_CHUNK_SIZE || _long(p) != MAGIC_CHUNK) {
		return CODEC_VIDEO_ERROR;
	}

	chunk->first_frame = _long(p + 4);
	chunk->frames = _word(p + 8);
	chunk->flags = _word(p + 10);
	chunk->sectors = _word(p + 12);
	chunk->next_sectors = _word(p + 14);

	const uint32_t sound_offset = _long(p + 16);
	const uint32_t video_offset = _long(p + 24);
	uint32_t limit = chunk->sectors * CODEC_VIDEO_SECTOR;

	chunk->sound_size = _long(p + 20);
	chunk->video_size = _long(p + 28);
	if (limit > size) {
		limit = size;
	}
	// Each sum is checked as a difference, which a damaged field can't wrap.
	if (sound_offset < CODEC_VIDEO_CHUNK_SIZE || sound_offset > limit || chunk->sound_size > limit - sound_offset ||
	    video_offset < CODEC_VIDEO_CHUNK_SIZE || video_offset > limit || chunk->video_size > limit - video_offset ||
	    video_offset % CODEC_VIDEO_ALIGN != 0) {
		return CODEC_VIDEO_ERROR;
	}
	chunk->sound = p + sound_offset;
	chunk->video = p + video_offset;
	return 0;
}

void
codec_video_decoder_init(codec_video_decoder_t *decoder, const codec_video_info_t *info)
{
	decoder->width = info->width;
	decoder->height = info->height;
	decoder->format = info->format;

	const int32_t pixel = CODEC_VIDEO_PIXEL_SIZE(info->format);
	const int32_t pitch = info->width * pixel;

	for (uint32_t i = 0; i < CODEC_VIDEO_ENTRIES; i++) {
		const int32_t x = (int32_t)(((i >> VECTOR_Y_BITS) ^ VECTOR_SIGN) - VECTOR_SIGN);
		const int32_t y = (int32_t)(((i & VECTOR_MASK) ^ VECTOR_SIGN) - VECTOR_SIGN);

		decoder->vectors[i] = y * pitch + x * pixel;

		uint32_t bytes = 0;

		for (uint32_t block = 0; block < BLOCKS_PER_GROUP; block++) {
			const uint32_t type = (i >> (block * TYPE_BITS)) & TYPE_MASK;

			bytes += (type == TYPE_SAME) ? 0 : (type == TYPE_FOUR) ? 4 : 1;
		}
		decoder->data_bytes[i] = (uint8_t)bytes;
	}
}

// Writes a codebook's entries from the frame: its bytes, or 0 when they don't fit in what is left.
static uint32_t
_book_read(uint32_t *book, uint32_t entry_longs, uint32_t stride_longs, uint32_t count, const uint8_t *data,
    uint32_t size)
{
	const uint32_t entry_bytes = entry_longs * 4;
	const uint32_t numbers = (count == CODEC_VIDEO_ENTRIES) ? 0 : _aligned(count);
	const uint32_t bytes = numbers + count * entry_bytes;

	if (bytes > size) {
		return 0;
	}

	const uint8_t *entry = data + numbers;

	for (uint32_t i = 0; i < count; i++, entry += entry_bytes) {
		const uint32_t number = (numbers == 0) ? i : data[i];

		memcpy(&book[number * stride_longs], entry, entry_bytes);
	}
	return bytes;
}

int32_t
codec_video_frame_begin(codec_video_decoder_t *decoder, const void *data, uint32_t size, codec_video_frame_t *frame)
{
	const uint8_t * const p = data;

	if (size < CODEC_VIDEO_FRAME_SIZE) {
		return CODEC_VIDEO_ERROR;
	}

	const uint32_t flags = _word(p);
	const uint32_t four_count = _word(p + 2);
	const uint32_t one_count = _word(p + 4);
	const uint32_t top = _long(p + 12);
	const uint32_t bottom = _long(p + 16);
	const uint32_t bytes = _long(p + 20);

	if (bytes < CODEC_VIDEO_FRAME_SIZE || bytes > size || bytes % CODEC_VIDEO_ALIGN != 0 ||
	    four_count > CODEC_VIDEO_ENTRIES || one_count > CODEC_VIDEO_ENTRIES) {
		return CODEC_VIDEO_ERROR;
	}

	uint32_t at = CODEC_VIDEO_FRAME_SIZE;

	if ((flags & CODEC_VIDEO_FLAG_PALETTE) != 0) {
		if (bytes - at < PALETTE_BYTES) {
			return CODEC_VIDEO_ERROR;
		}
		for (uint32_t i = 0; i < CODEC_VIDEO_ENTRIES; i++) {
			decoder->palette[i] = (uint16_t)_word(p + at + 2 * i);
		}
		at += PALETTE_BYTES;
	}

	const uint32_t pixel = CODEC_VIDEO_PIXEL_SIZE(decoder->format);

	if (four_count != 0) {
		const uint32_t used = _book_read(&decoder->four[0][0], FOUR_PIXELS * pixel / 4, 2, four_count, p + at, bytes - at);

		if (used == 0) {
			return CODEC_VIDEO_ERROR;
		}
		at += used;
	}
	if (one_count != 0) {
		const uint32_t used = _book_read(&decoder->one[0][0], ONE_PIXELS * pixel / 4, 8, one_count, p + at, bytes - at);

		if (used == 0) {
			return CODEC_VIDEO_ERROR;
		}
		at += used;
	}
	if (top > bytes - at || bottom > bytes - at - top) {
		return CODEC_VIDEO_ERROR;
	}

	frame->flags = flags;
	frame->blocks[0] = p + at;
	frame->blocks_size[0] = top;
	frame->blocks[1] = p + at + top;
	frame->blocks_size[1] = bottom;
	for (uint32_t half = 0; half < CODEC_VIDEO_HALVES; half++) {
		frame->vector[half][0] = (int8_t)p[8 + 2 * half];
		frame->vector[half][1] = (int8_t)p[9 + 2 * half];
	}
	return (int32_t)bytes;
}

// A block copied from the previous frame. pixel is a constant at every call, so each format gets its own loop.
INLINE void
_block_copy(uint8_t *to, const uint8_t *from, uint32_t pitch, const uint32_t pixel)
{
	const uint32_t align = (uint32_t)(uintptr_t)from & 3;

	if (align == 0) {
		for (uint32_t row = 0; row < CODEC_VIDEO_BLOCK; row++, to += pitch, from += pitch) {
			((long_t *)to)[0] = ((const long_t *)from)[0];
			if (pixel == 2) {
				((long_t *)to)[1] = ((const long_t *)from)[1];
			}
		}
	} else if (align == 2) {
		for (uint32_t row = 0; row < CODEC_VIDEO_BLOCK; row++, to += pitch, from += pitch) {
			((word_t *)to)[0] = ((const word_t *)from)[0];
			((word_t *)to)[1] = ((const word_t *)from)[1];
			if (pixel == 2) {
				((word_t *)to)[2] = ((const word_t *)from)[2];
				((word_t *)to)[3] = ((const word_t *)from)[3];
			}
		}
	} else {
		// Only a frame of bytes gets here: a word's address is even.
		for (uint32_t row = 0; row < CODEC_VIDEO_BLOCK; row++, to += pitch, from += pitch) {
			to[0] = from[0];
			to[1] = from[1];
			to[2] = from[2];
			to[3] = from[3];
		}
	}
}

INLINE void
_block_one(uint8_t *to, const uint32_t *entry, uint32_t pitch, const uint32_t pixel)
{
	for (uint32_t row = 0; row < CODEC_VIDEO_BLOCK; row++, to += pitch) {
		((long_t *)to)[0] = *entry++;
		if (pixel == 2) {
			((long_t *)to)[1] = *entry++;
		}
	}
}

// The 2x2 entries of two blocks side by side, into two rows.
INLINE void
_pair(uint8_t *to, const uint32_t *left, const uint32_t *right, uint32_t pitch, const uint32_t pixel)
{
	if (pixel == 2) {
		((long_t *)to)[0] = left[0];
		((long_t *)to)[1] = right[0];
		((long_t *)(to + pitch))[0] = left[1];
		((long_t *)(to + pitch))[1] = right[1];
	} else {
#if defined(__sh__)
		// Big-endian, so an entry's first row is its top half: two longwords written where four words would be.
		const uint32_t l = left[0];
		const uint32_t r = right[0];

		((long_t *)to)[0] = (l & 0xFFFF0000UL) | (r >> 16);
		((long_t *)(to + pitch))[0] = (l << 16) | (r & 0xFFFFUL);
#else
		const word_t * const l = (const word_t *)left;
		const word_t * const r = (const word_t *)right;

		((word_t *)to)[0] = l[0];
		((word_t *)to)[1] = r[0];
		((word_t *)(to + pitch))[0] = l[1];
		((word_t *)(to + pitch))[1] = r[1];
#endif
	}
}

INLINE int32_t
_half_decode(const codec_video_decoder_t *decoder, const codec_video_frame_t *frame, uint32_t half, uint8_t *current,
    const uint8_t *previous, const uint32_t pixel)
{
	const uint32_t width = decoder->width;
	const uint32_t pitch = width * pixel;
	const uint32_t half_rows = decoder->height / CODEC_VIDEO_HALVES;
	const uint32_t block_bytes = CODEC_VIDEO_BLOCK * pixel;
	const uint32_t groups_across = width / (BLOCKS_PER_GROUP * CODEC_VIDEO_BLOCK);
	// The last offset a block of the previous frame may start at, so that all of it is in the frame.
	const uint32_t last = decoder->height * pitch - (CODEC_VIDEO_BLOCK - 1) * pitch - block_bytes;
	const int32_t shift = frame->vector[half][1] * (int32_t)pitch + frame->vector[half][0] * (int32_t)pixel;

	const uint8_t *p = frame->blocks[half];
	const uint8_t * const end = p + frame->blocks_size[half];

	// The block row's offset in the frame, the groups left of it, and the runs of groups that are the same.
	uint32_t row = half * half_rows * pitch;
	uint32_t at = row;
	uint32_t across = 0;
	uint32_t run = 0;

	for (uint32_t groups = groups_across * (half_rows / CODEC_VIDEO_BLOCK); groups != 0; groups--) {
		uint32_t control = 0;

		if (run != 0) {
			run--;
		} else {
			if (p >= end) {
				return CODEC_VIDEO_ERROR;
			}
			control = *p++;
			if (control == 0) {
				if (p >= end) {
					return CODEC_VIDEO_ERROR;
				}
				run = *p++;
			} else if ((uint32_t)(end - p) < decoder->data_bytes[control]) {
				return CODEC_VIDEO_ERROR;
			}
		}

		if (control == 0 && shift == 0) {
			at += BLOCKS_PER_GROUP * block_bytes;
		} else {
			// The next block's type is always in the top two bits: a shift by a constant, never by a count.
			for (uint32_t bits = control << (32 - 8), n = BLOCKS_PER_GROUP; n != 0; n--, bits <<= TYPE_BITS,
			    at += block_bytes) {
				const uint32_t type = bits >> (32 - TYPE_BITS);
				uint8_t * const to = current + at;

				if (type == TYPE_FOUR) {
					_pair(to, decoder->four[p[0]], decoder->four[p[1]], pitch, pixel);
					_pair(to + 2 * pitch, decoder->four[p[2]], decoder->four[p[3]], pitch, pixel);
					p += 4;
				} else if (type == TYPE_ONE) {
					_block_one(to, decoder->one[*p++], pitch, pixel);
				} else {
					int32_t from = (int32_t)at + shift;

					if (type == TYPE_MOTION) {
						from += decoder->vectors[*p++];
					} else if (shift == 0) {
						continue;
					}
					if ((uint32_t)from > last) {
						return CODEC_VIDEO_ERROR;
					}
					_block_copy(to, previous + from, pitch, pixel);
				}
			}
		}

		if (++across == groups_across) {
			across = 0;
			row += CODEC_VIDEO_BLOCK * pitch;
			at = row;
		}
	}
	return 0;
}

int32_t
codec_video_half_decode(const codec_video_decoder_t *decoder, const codec_video_frame_t *frame, uint32_t half,
    void *current, void *previous)
{
#if defined(__sh__)
	// The other CPU wrote the codebooks, and the frames before this one were its to write too.
	cpu_cache_purge();
#endif

	if (half >= CODEC_VIDEO_HALVES) {
		return CODEC_VIDEO_ERROR;
	}

	const int32_t result = (decoder->format == CODEC_VIDEO_RGB555) ?
	    _half_decode(decoder, frame, half, current, previous, 2) :
	    _half_decode(decoder, frame, half, current, previous, 1);

	if (result == 0 && (frame->flags & CODEC_VIDEO_FLAG_KEY) != 0) {
		const uint32_t bytes = CODEC_VIDEO_BUFFER_SIZE(decoder->width, decoder->height, decoder->format) /
		    CODEC_VIDEO_HALVES;

		memcpy((uint8_t *)previous + half * bytes, (const uint8_t *)current + half * bytes, bytes);
	}
	return result;
}
