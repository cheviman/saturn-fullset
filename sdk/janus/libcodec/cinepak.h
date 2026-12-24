/**
 *    Name:         cinepak.h
 *    Description:  A decoder of Cinepak pictures (#936), the codec of the Saturn's own movies, for programs that play the
 *                  movies they already have: SGL's CPK functions go through it (libsgl). For a new video, codec/video.h
 *                  (#50) is this SDK's format.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief A decoder of Cinepak pictures, into 15-bit or 24-bit pixels, on one SH-2.
 */

#ifndef _JANUS_CODEC_CINEPAK_H_
#define _JANUS_CODEC_CINEPAK_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// How it works. A picture is one or more strips, bands of the whole width, and each strip is blocks of 4x4 pixels, left
// to right and top to bottom. A block is one entry of the strip's V1 codebook, its 2x2 pixels doubled, or four entries
// of its V4 codebook, one for each quarter, or it stays as in the picture before. An entry is four luminances and one
// U and V. The codebooks have 256 entries, a picture sends the ones that change, and each strip keeps its own from one
// picture to the next. The pictures are decoded over the one before, in the same buffer.
//
// The entries are kept as the pixels they draw, so the colour is worked out once for each entry sent, and a block only
// copies: the codebooks of a strip are CODEC_CINEPAK_STRIP_BYTES in 15 bits and twice that in 24.
//
// The format is the one its public descriptions give (multimedia.cx's Cinepak page, Tim Ferguson's text, FFmpeg's
// cinepak.c as a reference of behaviour); the colour's rule is the one measured on the Saturn's own player
// (spec/sgl/cinepak.md, CPK_SetColor): red is Y + 2V, blue Y + 2U and green Y - (U + 1 >> 1) - V, each kept from 0 to
// 255. FFmpeg's green is Y - U / 2 - V with U / 2 truncated, so it is one more than ours where U is odd and above 0.

/// @brief A strip's two codebooks as 15-bit pixels: 2 of 256 entries of 4 pixels of 2 bytes.
#define CODEC_CINEPAK_STRIP_BYTES	4096U

/// @brief The pixels a picture is decoded into.
typedef enum codec_cinepak_pixels {
	/// @brief 2 bytes a pixel, RGB555 with its top bit set: red in bits 4 to 0, green in 9 to 5, blue in 14 to 10,
	/// each channel its 8 bits divided by 8.
	CODEC_CINEPAK_RGB555 = 2,
	/// @brief 4 bytes a pixel, the VDP2's RGB888: 80H, blue, green, red.
	CODEC_CINEPAK_RGB888 = 4
} codec_cinepak_pixels_t;

/// @brief The bytes the codebooks of a movie of so many strips take, for codec_cinepak_init().
/// @param strips The strips the movie's pictures have at most.
/// @param pixels A codec_cinepak_pixels_t.
///
/// ### Example
/// @code{.c}
/// static uint32_t codebooks[CODEC_CINEPAK_MEMORY_SIZE(2, CODEC_CINEPAK_RGB555) / sizeof(uint32_t)];
/// @endcode
#define CODEC_CINEPAK_MEMORY_SIZE(strips, pixels)						\
	((strips) * (CODEC_CINEPAK_STRIP_BYTES / 2) * (uint32_t)(pixels))

/// @brief A decoder of one movie.
typedef struct codec_cinepak {
	/// @brief The codebooks: each strip's V4 and then its V1.
	uint32_t *codebooks;
	/// @brief The strips there is room for.
	uint8_t strips;
	/// @brief A codec_cinepak_pixels_t.
	uint8_t pixels;
} codec_cinepak_t;

/// @brief Begins a movie: the next picture decoded must be a key one.
/// @param decoder Receives the decoder.
/// @param codebooks The program's memory for the codebooks, CODEC_CINEPAK_MEMORY_SIZE(strips, pixels) bytes, on a
/// boundary of 4: work RAM. They are kept from one picture to the next.
/// @param strips The most strips a picture of the movie has, 1 or more. Most encoders use 1 or 2.
/// @param pixels A codec_cinepak_pixels_t.
///
/// ### Example
/// @code{.c}
/// static uint32_t codebooks[CODEC_CINEPAK_MEMORY_SIZE(2, CODEC_CINEPAK_RGB555) / sizeof(uint32_t)];
/// codec_cinepak_t decoder;
///
/// codec_cinepak_init(&decoder, codebooks, 2, CODEC_CINEPAK_RGB555);
/// @endcode
extern void codec_cinepak_init(codec_cinepak_t *decoder, void *codebooks, uint8_t strips,
    codec_cinepak_pixels_t pixels);

/// @brief Decodes a picture over the one before.
/// @param decoder The movie's decoder.
/// @param data The picture's bytes, on any boundary: a frame of the file, its header first.
/// @param size How many there are.
/// @param to Where the picture's first pixel goes, the buffer the picture before was decoded into. On a boundary of 4.
/// Work RAM, or VDP1's or VDP2's VRAM: it is written 2 bytes at a time at least, and never read.
/// @param line_bytes The bytes from a line to the next, a multiple of 4.
/// @param width_max The pixels of a line there is room for.
/// @param height_max The lines there is room for.
/// @return true, or false with nothing written for a picture with more blocks of 4x4 across or down than width_max by
/// height_max has, a line longer than line_bytes, or more strips than the decoder has room for; or false with data that
/// isn't a Cinepak picture or is cut short: what was decoded until there stays.
/// @details Nothing is written past width_max or height_max, nor past the picture's own size. The format has whole
/// blocks of 4x4; of one that passes the right or lower side, when the size isn't a multiple of 4, what is past it is
/// left out. So an output of exactly the picture's size is enough.
///
/// ### Example
/// @code{.c}
/// extern codec_cinepak_t decoder; // from codec_cinepak_init
/// extern const uint8_t *picture;  // the program's own: a picture of the file
/// extern uint32_t size;
/// static uint32_t pixels[(320 * 224 * 2) / sizeof(uint32_t)];
///
/// bool decoded = codec_cinepak_decode(&decoder, picture, size, pixels, 320 * 2, 320, 224);
/// @endcode
extern bool codec_cinepak_decode(codec_cinepak_t *decoder, const uint8_t *data, uint32_t size, void *to,
    uint32_t line_bytes, uint32_t width_max, uint32_t height_max);

#ifdef __cplusplus
}
#endif

#endif /* !_JANUS_CODEC_CINEPAK_H_ */
