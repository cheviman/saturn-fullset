/**
 *    Name:         video.h
 *    Description:  The Saturn's own video codec (#50): the file tools/video's satvideo writes, and its decoder, into a
 *                  frame in work RAM that the program copies to VDP2 VRAM. No colour conversion on the console.
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The Saturn's own video codec (#50): the file satvideo writes and its decoder, into a frame in work RAM.
 *
 * ## The file
 *
 * Every field is big-endian. The file is a header of one sector and then chunks, each starting on a sector (2,048
 * bytes), so that one sequential read of the file feeds the picture and the sound.
 *
 * The header, at offset 0 (the rest of its sector is zero):
 *
 * | offset | size | field |
 * |---|---|---|
 * | 0 | 4 | "SVID" |
 * | 4 | 2 | version, 1 |
 * | 6 | 2 | bytes of the header that are used, 44 |
 * | 8 | 2 | width, in pixels: a multiple of 16 |
 * | 10 | 2 | height: a multiple of 8 |
 * | 12 | 2 | pixel format: CODEC_VIDEO_PALETTE_256 or CODEC_VIDEO_RGB555 |
 * | 14 | 2 | frames a second, numerator |
 * | 16 | 2 | frames a second, denominator |
 * | 18 | 2 | sound channels: 0 (no sound), 1 or 2 |
 * | 20 | 4 | sound rate, in Hz |
 * | 24 | 4 | sound samples of each channel |
 * | 28 | 4 | frames |
 * | 32 | 4 | chunks |
 * | 36 | 2 | sectors of the first chunk |
 * | 38 | 2 | sectors of the largest chunk |
 * | 40 | 4 | bytes of the largest frame's data |
 *
 * A chunk holds some frames and the sound of their time. Its header, then its sound, then its frames, padded to a
 * sector:
 *
 * | offset | size | field |
 * |---|---|---|
 * | 0 | 4 | "SVCK" |
 * | 4 | 4 | the number of its first frame |
 * | 8 | 2 | frames |
 * | 10 | 2 | flags: CODEC_VIDEO_FLAG_KEY when its first frame is a key frame |
 * | 12 | 2 | sectors of this chunk |
 * | 14 | 2 | sectors of the next one, 0 after the last |
 * | 16 | 4 | the sound's offset in the chunk |
 * | 20 | 4 | the sound's bytes |
 * | 24 | 4 | the frames' offset in the chunk |
 * | 28 | 4 | the frames' bytes |
 *
 * The sound is whole QOA frames (codec/qoa.h): the chunks' sound one after another is a QOA file without its 8-byte
 * file header. A chunk carries the QOA frames that start before its last picture ends and that no chunk before it
 * carried, so the sound is never behind the picture.
 *
 * A frame's data, each frame after the one before, its bytes a multiple of 4:
 *
 * | offset | size | field |
 * |---|---|---|
 * | 0 | 2 | flags: CODEC_VIDEO_FLAG_KEY, CODEC_VIDEO_FLAG_PALETTE |
 * | 2 | 2 | entries of the 2x2 codebook this frame writes, 0 to 256 |
 * | 4 | 2 | entries of the 4x4 codebook it writes |
 * | 6 | 2 | 0 |
 * | 8 | 4 | the two halves' vectors, signed bytes: top x, top y, bottom x, bottom y |
 * | 12 | 4 | bytes of the top half's blocks |
 * | 16 | 4 | bytes of the bottom half's blocks |
 * | 20 | 4 | bytes of this frame's data, to the next one |
 *
 * After it: the palette (256 words of the VDP2's RGB555) if the flag says so; the 2x2 codebook's entries; the 4x4
 * codebook's; the top half's blocks; the bottom half's; zeros to a multiple of 4. A codebook written whole (256
 * entries) is its entries; written in part it is the entries' numbers, a byte each, zeros to a multiple of 4, then
 * the entries. An entry is its pixels, row after row: 4 pixels of 2x2, 16 of 4x4, a byte each or a word each.
 *
 * A half's blocks are 4x4, in raster order, four to a control byte, whose two bits for each block, the first in the
 * top two, say what it is, and whose data follows it in the blocks' order:
 *
 *  - 0, same: the previous frame's block displaced by the half's vector. With a vector of 0, 0 nothing is written:
 *    the frame being decoded into already holds that block.
 *  - 1, motion: a byte, x in its top four bits and y in its bottom four, each -8 to 7, added to the half's vector:
 *    the previous frame's block there.
 *  - 2, one: a byte, the 4x4 codebook's entry.
 *  - 3, four: four bytes, the 2x2 codebook's entries for the top left, top right, bottom left and bottom right.
 *
 * A control byte of 0 (four blocks the same) is followed by a byte n: n more groups of four are the same too.
 *
 * ## Decoding
 *
 * The program keeps two frames in work RAM, width x height pixels (a byte or a word each), 4-byte aligned, and gives
 * them in turn: the one before last as the frame to decode into, the last one as the previous. A block that is the
 * same costs nothing, and a key frame is written into both, so a program can start at any key frame whatever the two
 * held. Then it copies the decoded frame to VDP2 VRAM: a bitmap screen of 256 colours, its palette in colour RAM, or
 * of RGB555.
 *
 * codec_video_frame_begin() reads a frame and writes its codebooks and palette into the decoder; then each half is
 * decoded on its own, by codec_video_half_decode(), with nothing from the other: one SH-2 can take each. A half
 * purges the calling CPU's cache first, so it reads what the other CPU wrote. The CPU that then reads the frame (to
 * copy it, or to hash it) purges its own, cpu_cache_purge(), since part of the frame may be old in it; DMA reads
 * memory and needs no purge.
 *
 * ## Showing it
 *
 * The frame goes to a VDP2 bitmap of 512x256, a row of width pixels every 512:
 *
 *  - 256 colours: the bitmap fits VRAM-A0, with 2 character pattern reads a cycle. With VRAM-A split, VRAM-A1 must have
 *    no access, not the CPU's, at those two timings: a CPU access there takes A0's read and nothing shows (#136).
 *    Show the screen with its transparent bit set (VDP2_SCRN_DISP_NBG0, not DISPTP), or dot 0 is a hole. The palette
 *    goes to colour RAM when a frame carries one, with that frame.
 *  - RGB555: the bitmap takes VRAM-A0 and A1, with 4 reads a cycle in each. Every pixel has its top bit set.
 *
 * ## What it takes
 *
 * 12 KB for the decoder, two frames (143 KB at 320x224 in 256 colours, 287 KB in RGB555), and the chunk being decoded.
 *
 * At 320x224 and 200 KB/s, on the native emulator (tests/video_codec.py, #50): a frame takes one SH-2 3 to 20 ms in
 * the mean and 25 ms at most, or 2 to 13 ms split between the two, 17 ms at most. On a console, for a film whose whole
 * picture moves: 17.5 ms in 256 colours and 20.4 in RGB555 in the mean, or 11.5 and 14.7 split; memcpy() puts it in VRAM
 * in 5.8 ms (256 colours) or 16.6 (RGB555), SCU DMA in 6.1 or 10.2.
 */

#ifndef _JANUS_CODEC_VIDEO_H_
#define _JANUS_CODEC_VIDEO_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// @brief What the calls answer when the bytes are not a video's, or are damaged.
#define CODEC_VIDEO_ERROR		(-1)

/// @brief A pixel is a byte, a colour of the frame's palette.
#define CODEC_VIDEO_PALETTE_256		0
/// @brief A pixel is a word, the VDP2's RGB555 with its top bit set.
#define CODEC_VIDEO_RGB555		1

/// @brief The frame needs nothing from any frame before it.
#define CODEC_VIDEO_FLAG_KEY		0x0001
/// @brief The frame carries a palette.
#define CODEC_VIDEO_FLAG_PALETTE	0x0002

/// @brief The file's version this decoder reads.
#define CODEC_VIDEO_VERSION		1
/// @brief The sector every chunk starts on, in bytes: a CD-ROM's in Mode 1.
#define CODEC_VIDEO_SECTOR		2048
/// @brief The bytes of the file's header, of a chunk's and of a frame's.
#define CODEC_VIDEO_HEADER_SIZE		44
/** The bytes of a chunk's header. */
#define CODEC_VIDEO_CHUNK_SIZE		32
/** The bytes of a frame's header. */
#define CODEC_VIDEO_FRAME_SIZE		24
/// @brief What a chunk, a frame and the two frames' addresses must be a multiple of.
#define CODEC_VIDEO_ALIGN		4
/// @brief A block's side, in pixels.
#define CODEC_VIDEO_BLOCK		4
/// @brief The largest frame a video may have, in pixels: the VDP2's widest and tallest screen (vdp2/tvmd.h: 704 dots,
/// and 256 lines doubled by double-density interlace). It bounds the buffers a damaged header can ask a program for.
#define CODEC_VIDEO_WIDTH_MAX		704
/** The tallest frame a video may have, in pixels. */
#define CODEC_VIDEO_HEIGHT_MAX		512
/// @brief The entries each codebook holds.
#define CODEC_VIDEO_ENTRIES		256
/// @brief The halves a frame is decoded in.
#define CODEC_VIDEO_HALVES		2

/// @brief A video, from its file's header.
typedef struct codec_video_info {
	/// The frame's width in pixels.
	uint16_t width;
	/// The frame's height in pixels.
	uint16_t height;
	/** CODEC_VIDEO_PALETTE_256 or CODEC_VIDEO_RGB555. */
	uint16_t format;
	/** Frames a second, numerator. */
	uint16_t rate_num;
	/** Frames a second, denominator. */
	uint16_t rate_den;
	/** The sound's channels, 0 when there is no sound. */
	uint16_t sound_channels;
	/** The sound's rate, in Hz. */
	uint32_t sound_rate;
	/** The sound's samples of each channel. */
	uint32_t sound_samples;
	/** The video's frames. */
	uint32_t frames;
	/** The file's chunks. */
	uint32_t chunks;
	/** The sectors of the first chunk, which follows the header's sector. */
	uint16_t first_sectors;
	/** The sectors of the largest chunk: the room a chunk's read needs. */
	uint16_t sectors_max;
	/** The bytes of the largest frame's data. */
	uint32_t frame_bytes_max;
} codec_video_info_t;

/// @brief A chunk, from its header.
typedef struct codec_video_chunk {
	/// The number of its first frame.
	uint32_t first_frame;
	/** Its frames. */
	uint32_t frames;
	/** CODEC_VIDEO_FLAG_KEY when its first frame is a key frame. */
	uint32_t flags;
	/** The sectors of this chunk. */
	uint32_t sectors;
	/** The sectors of the next one, 0 after the last. */
	uint32_t next_sectors;
	/** The sound: whole QOA frames. */
	const uint8_t *sound;
	/** The sound's bytes. */
	uint32_t sound_size;
	/** The first frame's data. */
	const uint8_t *video;
	/** The bytes of all its frames' data. */
	uint32_t video_size;
} codec_video_chunk_t;

/// @brief The decoder's state: the codebooks and the palette, kept from one frame to the next. Its own.
typedef struct codec_video_decoder {
	/// The 2x2 codebook, its entries' pixels in the file's order.
	uint32_t four[CODEC_VIDEO_ENTRIES][2];
	/** The 4x4 codebook. */
	uint32_t one[CODEC_VIDEO_ENTRIES][8];
	/** The displacement in bytes of each motion byte. */
	int32_t vectors[CODEC_VIDEO_ENTRIES];
	/** The palette, in the VDP2's RGB555: for colour RAM. */
	uint16_t palette[CODEC_VIDEO_ENTRIES];
	/** The data bytes that follow each control byte. */
	uint8_t data_bytes[CODEC_VIDEO_ENTRIES];
	/** The frame's width in pixels, from codec_video_decoder_init(), as the two below. */
	uint16_t width;
	/** Its height in pixels. */
	uint16_t height;
	/** CODEC_VIDEO_PALETTE_256 or CODEC_VIDEO_RGB555. */
	uint16_t format;
} codec_video_decoder_t;

/// @brief A frame being decoded, filled by codec_video_frame_begin().
typedef struct codec_video_frame {
	/// CODEC_VIDEO_FLAG_KEY, CODEC_VIDEO_FLAG_PALETTE: with the latter the decoder's palette changed.
	uint32_t flags;
	/** Each half's blocks. */
	const uint8_t *blocks[CODEC_VIDEO_HALVES];
	/** The bytes of each half's blocks. */
	uint32_t blocks_size[CODEC_VIDEO_HALVES];
	/** Each half's vector, x and y in pixels. */
	int8_t vector[CODEC_VIDEO_HALVES][2];
} codec_video_frame_t;

/// @brief The bytes of a pixel of a format.
#define CODEC_VIDEO_PIXEL_SIZE(format)	(((format) == CODEC_VIDEO_RGB555) ? 2 : 1)
/// @brief The bytes of one frame in work RAM: the program keeps two.
#define CODEC_VIDEO_BUFFER_SIZE(width, height, format) \
	((uint32_t)(width) * (uint32_t)(height) * CODEC_VIDEO_PIXEL_SIZE(format))

/// @brief Reads a file's header, its first sector.
///
/// @param header The file's first bytes.
/// @param size The bytes of memory at header, at least CODEC_VIDEO_HEADER_SIZE.
/// @param info Where the video's figures go.
/// @returns 0, or CODEC_VIDEO_ERROR: not a video, another version, or sizes this decoder can't take: past
/// CODEC_VIDEO_WIDTH_MAX or CODEC_VIDEO_HEIGHT_MAX, or not multiples of 16 and 8.
///
/// Cost: a few hundred cycles, once.
///
/// ### Example
/// @code{.c}
/// static uint32_t sector[CODEC_VIDEO_SECTOR / 4];	// the file's first sector, read from the disc
/// codec_video_info_t info;
/// if (codec_video_info_get(sector, sizeof(sector), &info) != CODEC_VIDEO_ERROR) {
/// 	uint32_t bytes = CODEC_VIDEO_BUFFER_SIZE(info.width, info.height, info.format);	// of each frame
/// }
/// @endcode
int32_t codec_video_info_get(const void *header, uint32_t size, codec_video_info_t *info);

/// @brief Reads a chunk's header.
///
/// @param data The chunk, 4-byte aligned, whole in memory: it starts on a sector of the file.
/// @param size The bytes of memory at data.
/// @param chunk Where the chunk's figures go.
/// @returns 0, or CODEC_VIDEO_ERROR: not a chunk, or one whose parts don't fit in its sectors or in size.
///
/// Cost: a few hundred cycles.
///
/// ### Example
/// @code{.c}
/// extern const uint32_t chunk_data[];	// the chunk's sectors, read from the disc
/// extern const uint32_t chunk_size;
/// codec_video_chunk_t chunk;
/// if (codec_video_chunk_get(chunk_data, chunk_size, &chunk) != CODEC_VIDEO_ERROR) {
/// 	uint32_t next = chunk.next_sectors;	// what to read after this one
/// }
/// @endcode
int32_t codec_video_chunk_get(const void *data, uint32_t size, codec_video_chunk_t *chunk);

/// @brief Sets a decoder up for a video. Before the first frame, which must be a key frame.
///
/// @param decoder The decoder's state.
/// @param info The video, from codec_video_info_get().
///
/// Cost: some 20,000 cycles, once.
///
/// ### Example
/// @code{.c}
/// static codec_video_decoder_t decoder;
/// extern codec_video_info_t info;	// from codec_video_info_get()
/// codec_video_decoder_init(&decoder, &info);
/// @endcode
void codec_video_decoder_init(codec_video_decoder_t *decoder, const codec_video_info_t *info);

/// @brief Reads a frame's header and writes its codebook entries and its palette into the decoder.
///
/// Once for each frame, on one CPU, before either half is decoded and after both halves of the one before.
///
/// @param decoder The decoder.
/// @param data The frame's data, 4-byte aligned: a chunk's first, or where the frame before ends.
/// @param size The bytes from data to the end of the chunk's frames.
/// @param frame Where the frame's figures go.
/// @returns The frame's bytes, how far the next one is, or CODEC_VIDEO_ERROR: a damaged frame.
///
/// Cost: a copy of the entries the frame carries, at most 10 KB (a key frame in RGB555), a few hundred cycles when it
/// carries none.
///
/// ### Example
/// @code{.c}
/// extern codec_video_decoder_t decoder;
/// extern codec_video_chunk_t chunk;	// from codec_video_chunk_get()
/// codec_video_frame_t frame;
/// int32_t bytes = codec_video_frame_begin(&decoder, chunk.video, chunk.video_size, &frame);
/// @endcode
int32_t codec_video_frame_begin(codec_video_decoder_t *decoder, const void *data, uint32_t size,
    codec_video_frame_t *frame);

/// @brief Decodes one half of a frame: half 0 is the top, 1 the bottom.
///
/// The two halves read nothing of each other's, so each SH-2 can take one, and the frame is done when both are.
///
/// @param decoder The decoder, after codec_video_frame_begin().
/// @param frame The frame.
/// @param half 0 or 1.
/// @param current Where the frame goes: the buffer that holds the frame before last.
/// @param previous The last frame decoded. A key frame writes its half here too.
/// @returns 0, or CODEC_VIDEO_ERROR: the half's blocks are damaged. It never writes outside its half of current, nor
/// of previous on a key frame, whatever the data holds.
///
/// Cost: it grows with the blocks that change; a block that is the same, with a vector of 0, 0, costs nothing. At
/// 320x224 a frame's two halves take from 3 ms (a few moving blocks) to 20 ms (the whole picture moving), 25 ms at
/// most (the file's notes, above).
///
/// ### Example
/// @code{.c}
/// extern codec_video_decoder_t decoder;
/// extern codec_video_frame_t frame;	// from codec_video_frame_begin()
/// extern uint8_t buffers[2][320 * 224];
/// extern uint32_t number;		// of the frame
/// codec_video_half_decode(&decoder, &frame, 0, buffers[number & 1], buffers[(number + 1) & 1]);
/// codec_video_half_decode(&decoder, &frame, 1, buffers[number & 1], buffers[(number + 1) & 1]);
/// @endcode
int32_t codec_video_half_decode(const codec_video_decoder_t *decoder, const codec_video_frame_t *frame, uint32_t half,
    void *current, void *previous);

#ifdef __cplusplus
}
#endif

#endif /* !_JANUS_CODEC_VIDEO_H_ */
