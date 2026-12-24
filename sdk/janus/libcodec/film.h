/**
 *    Name:         film.h
 *    Description:  A movie in the FILM format (.cpk), Cinepak pictures and PCM sound, played from the disc into the
 *                  program's own buffer (#936): the format of the Saturn's own movies, for programs that already have
 *                  them. SGL's CPK functions go through it (libsgl). For a new video, codec/video_play.h (#50).
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: another file read while a movie plays, #1024); 24-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief A movie in the FILM format, Cinepak pictures and PCM sound, played from the disc into the program's buffer.
 */

#ifndef _JANUS_CODEC_FILM_H_
#define _JANUS_CODEC_FILM_H_

#include <stdbool.h>
#include <stdint.h>

#include <cd-block.h>

#include "cinepak.h"

#ifdef __cplusplus
extern "C" {
#endif

// How it works. The file is a header, whose table says where each picture and each piece of sound is and when a picture
// is shown, and then their bytes, mixed in the order they are needed. The header stays at the start of the program's
// ring buffer; the rest of the buffer is a ring the drive's sectors go through, read ahead while the program does its
// work (the CD block's partition CODEC_STREAM_PARTITION of codec/stream.h, so no stream or video of libcodec plays at
// the same time).
//
// The program calls codec_film_vblank_in() at each vertical blank and codec_film_update() once a frame. The update
// decodes the next picture into the program's buffer and, once codec_film_picture_due() says so, the program shows it,
// by a copy or by drawing from it, and calls codec_film_picture_done(): the next one is decoded over it.
//
// The time is the sound's, what the SCSP has played of it, and with no sound the vertical blanks'. A picture that is
// late is shown late; one is left out only when the picture after it is a key one, which needs none before it, and is late
// by two pictures too.
//
// Another file read while a movie plays (a cd-block/read.h call, cdfs) works as during a video (codec/video_play.h
// has how, and why such a read is slow): the movie goes first, its sound without a gap, and the drive goes to the
// other file when the trip fits in what the movie has ahead. The pictures are decoded meanwhile, one over another,
// into the program's buffer, and codec_film_picture_due() is asked again when the read returns: those in between
// aren't shown. A program that draws from the buffer itself may see them change there. On the native with the
// console's drive (#1024), a movie of 185 KB a second with a buffer of 200 KB (the header in it), 78 % of what a 2x
// drive gives:
//
// | the read | the file | time |
// |---|---|---|
// | 4 sectors | next to the movie | 0.55 s |
// | 128 sectors (256 KB) | next to the movie | 2.2 s |
// | 128 sectors | 15,000 sectors away | 4.7 s |
//
// A movie of 211 KB a second, 250 in its fullest 12 s, took 3.5 s for the second and 10.9 s for the third. So load
// what follows a movie before it, from files next to it on the disc (saturn_add_disc()'s DISC_ORDER). A movie the
// drive only just gives leaves nothing to read ahead with, and a read may still stop its sound.
//
// The sound needs the sound driver (scsp_sound_init()), and takes CODEC_FILM_SOUND_RAM bytes of sound RAM the first time
// a movie with sound plays. Without the driver, or without that room, the movie plays silent, by the vertical blanks.

/// @brief A sector of the disc: the header is read in whole ones.
#define CODEC_FILM_SECTOR_SIZE		2048U

/// @brief The blocks of 4,096 samples of the sound's ring in sound RAM, for each channel.
#define CODEC_FILM_SOUND_BLOCKS		6

/// @brief The sound RAM a movie's sound takes, for two channels: 8,192 bytes a block and 12 more for each channel.
#define CODEC_FILM_SOUND_RAM		(2U * ((CODEC_FILM_SOUND_BLOCKS * 8192U) + 12U))

/// @brief The normal speed, for codec_film_speed_set(): speeds are in 1024ths.
#define CODEC_FILM_SPEED_NORMAL		1024U

/// @brief What a movie is doing.
typedef enum codec_film_state {
	/// @brief Nothing, since codec_film_open().
	CODEC_FILM_STOPPED,
	/// @brief codec_film_start() was called, and no update after it yet.
	CODEC_FILM_STARTING,
	/// @brief The header or the first sectors are being read.
	CODEC_FILM_READING,
	/// @brief It plays.
	CODEC_FILM_PLAYING,
	/// @brief codec_film_pause() stopped its time.
	CODEC_FILM_PAUSED,
	/// @brief Its last picture's time has passed, or codec_film_stop() was called.
	CODEC_FILM_ENDED,
	/// @brief The disc wasn't read, the file isn't a movie this plays, or its pictures are larger than the output.
	CODEC_FILM_FAILED
} codec_film_state_t;

/// @brief For codec_film_output_set(): the program has looked at the header's height itself, and nothing checks it.
#define CODEC_FILM_LINES_UNKNOWN	UINT32_MAX

/// @brief What codec_film_pause() does.
typedef enum codec_film_pause {
	/// @brief Pauses now.
	CODEC_FILM_PAUSE_NOW,
	/// @brief Pauses after the next key picture is shown.
	CODEC_FILM_PAUSE_KEY,
	/// @brief Goes on.
	CODEC_FILM_PAUSE_OFF
} codec_film_pause_t;

/// @brief What the header says, as it is in the file: big-endian, as the SH-2 is, so read in place.
typedef struct codec_film_header {
	/// @brief "FILM".
	uint32_t magic;
	/// @brief The header's bytes: the first picture's or sound's come after them.
	uint32_t size;
	/// @brief The version, four characters.
	uint32_t version;
	/// @brief 0.
	uint32_t reserved;
	/// @brief "FDSC", and its size, 32.
	uint32_t format[2];
	/// @brief The pictures' codec, "cvid" for Cinepak.
	uint32_t codec;
	/// @brief The pictures' height, in lines.
	uint32_t height;
	/// @brief The pictures' width, in pixels.
	uint32_t width;
	/// @brief 24: the bits of a colour.
	uint8_t color_bits;
	/// @brief The sound's channels, 0 for no sound.
	uint8_t channels;
	/// @brief The bits of a sample of the sound, 8 or 16.
	uint8_t sample_bits;
	/// @brief The sound's compression, 0 for none.
	uint8_t compression;
	/// @brief The sound's samples a second.
	uint16_t sample_rate;
	/// @brief 0.
	uint16_t reserved_sound[3];
	/// @brief "STAB", and its size with the table.
	uint32_t table_id[2];
	/// @brief The units of the pictures' time in a second.
	uint32_t time_scale;
	/// @brief The entries of the table.
	uint32_t count;
} codec_film_header_t;

/// @brief An entry of the table: a picture, or a piece of sound.
typedef struct codec_film_entry {
	/// @brief Where its bytes are, from the header's end.
	uint32_t offset;
	/// @brief How many there are.
	uint32_t size;
	/// @brief A picture's time, with the top bit set when it needs the pictures before it; CODEC_FILM_ENTRY_SOUND for
	/// sound.
	uint32_t time;
	/// @brief A picture's duration.
	uint32_t duration;
} codec_film_entry_t;

/// @brief codec_film_entry_t's time for a piece of sound.
#define CODEC_FILM_ENTRY_SOUND		0xFFFFFFFFU

/// @brief The bit of codec_film_entry_t's time that is set in a picture that isn't a key one.
#define CODEC_FILM_ENTRY_INTER		0x80000000U

/// @brief A movie. Its fields are codec_film_open()'s, and the calls': the program reads none.
typedef struct codec_film {
	/// @brief The file's first sector on the disc.
	fad_t fad;
	/// @brief The file's bytes.
	uint32_t size;
	/// @brief The program's ring buffer: the header first, then the ring and room for what crosses its end.
	uint8_t *buffer;
	/// @brief The ring buffer's bytes.
	uint32_t buffer_size;
	/// @brief The header, or NULL before it is read.
	const codec_film_header_t *header;
	/// @brief The ring of sectors.
	uint8_t *ring;
	/// @brief The ring's bytes.
	uint32_t ring_size;
	/// @brief The file's place of the ring's first byte.
	uint32_t origin;
	/// @brief The bytes read into the ring since it began.
	uint32_t put;
	/// @brief The pictures' decoder.
	codec_cinepak_t decoder;
	/// @brief The codebooks' memory.
	void *codebooks;
	/// @brief Where the pictures go.
	void *to;
	/// @brief The bytes from a line of it to the next.
	uint32_t line_bytes;
	/// @brief The lines there is room for there.
	uint32_t lines;
	/// @brief The next picture's entry.
	uint32_t picture;
	/// @brief The next sound's entry.
	uint32_t sound;
	/// @brief The samples of the next sound's entry already given to the sound driver.
	uint32_t sound_done;
	/// @brief The samples of each channel given to the sound driver since the play or its last pause.
	uint32_t written;
	/// @brief The number in the movie of the first sample given.
	uint32_t written_first;
	/// @brief The time of the last picture decoded.
	uint32_t ready_time;
	/// @brief The end time of the last picture decoded.
	uint32_t ready_end;
	/// @brief The time in microseconds: the movie's with no sound, the slot's with it.
	uint64_t us;
	/// @brief The time in the header's units.
	uint32_t time;
	/// @brief The samples given that have been heard.
	uint32_t position;
	/// @brief The slot's blocks counted.
	uint32_t blocks;
	/// @brief The driver's count of blocks when they were last counted.
	uint16_t entered;
	/// @brief The speed, in 1024ths.
	uint32_t speed;
	/// @brief The vertical blanks counted up to the last update.
	uint32_t vblanks;
	/// @brief A codec_film_state_t.
	uint8_t state;
	/// @brief The strips there are codebooks for.
	uint8_t strips;
	/// @brief A codec_cinepak_pixels_t.
	uint8_t pixels;
	/// @brief The sound's level, 0 the loudest.
	uint8_t level;
	/// @brief The sound's pan.
	uint8_t pan;
	/// @brief The first slot the sound plays on.
	uint8_t slot;
	/// @brief Whether a picture is decoded and not done with.
	bool ready;
	/// @brief Whether the last picture decoded is a key one.
	bool ready_key;
	/// @brief Whether the sound plays.
	bool sounding;
	/// @brief Whether it pauses after the next key picture.
	bool pause_key;
} codec_film_t;

/// @brief Gives a movie its file and its memory. Nothing is read.
/// @param film Receives the movie.
/// @param fad The file's first sector on the disc.
/// @param size The file's bytes.
/// @param buffer The program's ring buffer, on a boundary of 4: work RAM. The header stays in it while the movie is
/// used, 64 bytes and 16 for each entry, and what is left is the ring: 0.25 s of the movie or more.
/// @param buffer_size Its bytes.
/// @param codebooks The decoder's memory, codec_cinepak_init()'s, for the pixels codec_film_pixels_set() gives.
/// @param strips The most strips a picture has.
///
/// ### Example
/// @code{.c}
/// extern fad_t fad;     // the file's, from codec/video.h's or fs/cd/cdfs.h's calls
/// extern uint32_t size;
/// static uint32_t ring[(128 * 1024) / sizeof(uint32_t)];
/// static uint32_t codebooks[CODEC_CINEPAK_MEMORY_SIZE(2, CODEC_CINEPAK_RGB555) / sizeof(uint32_t)];
/// static codec_film_t film;
///
/// codec_film_open(&film, fad, size, ring, sizeof(ring), codebooks, 2);
/// @endcode
extern void codec_film_open(codec_film_t *film, fad_t fad, uint32_t size, void *buffer, uint32_t buffer_size,
    void *codebooks, uint8_t strips);

/// @brief Reads the movie's header, waiting for the disc.
/// @param film The movie, not playing.
/// @return The bytes read, whole sectors, or 0 when the disc wasn't read, the file isn't a FILM movie with Cinepak
/// pictures, or its header leaves no ring in the buffer.
/// @details codec_film_start() needs none of it: the first update reads the header if nothing has.
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
///
/// if (codec_film_header_read(&film) != 0) {
/// 	uint32_t width = film.header->width;
/// }
/// @endcode
extern uint32_t codec_film_header_read(codec_film_t *film);

/// @brief Says what the pictures are decoded into, before the movie starts.
/// @param film The movie.
/// @param pixels A codec_cinepak_pixels_t. The codebooks' memory given to codec_film_open() must be enough for it.
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
/// codec_film_pixels_set(&film, CODEC_CINEPAK_RGB888);
/// @endcode
extern void codec_film_pixels_set(codec_film_t *film, codec_cinepak_pixels_t pixels);

/// @brief Says where the pictures are decoded. Each is decoded over the one before.
/// @param film The movie.
/// @param to The first pixel's place, on a boundary of 4: work RAM or VRAM, or NULL to decode nothing.
/// @param line_bytes The bytes from a line to the next, a multiple of 4.
/// @param lines The lines there is room for, or CODEC_FILM_LINES_UNKNOWN.
/// @return false, and the output stays the one it was, when the header has been read and its pictures are longer than
/// line_bytes or have more lines than lines.
/// @details With the header not read yet the size is looked at when the movie starts, and one that doesn't fit doesn't
/// play: its state is CODEC_FILM_FAILED. The size is the file's own word, so nothing past the header's width by height is
/// written either: a picture that says it is larger is left out.
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
/// static uint32_t pixels[(320 * 224 * 2) / sizeof(uint32_t)];
/// if (!codec_film_output_set(&film, pixels, 320 * 2, 224)) {
/// 	// The movie is larger than 320x224
/// }
/// @endcode
extern bool codec_film_output_set(codec_film_t *film, void *to, uint32_t line_bytes, uint32_t lines);

/// @brief Sets the sound's level and pan, now if it plays.
/// @param film The movie.
/// @param level 0 the loudest, each step about 0.4 dB down (scsp_sound_play_t's).
/// @param pan 0 the centre, 0x01-0x0F the right, 0x11-0x1F the left; a movie in stereo has none.
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
/// codec_film_level_set(&film, 0, 0);
/// @endcode
extern void codec_film_level_set(codec_film_t *film, uint8_t level, uint8_t pan);

/// @brief Sets how fast the movie plays.
/// @param film The movie.
/// @param speed In 1024ths: CODEC_FILM_SPEED_NORMAL is the normal one, and so is 0.
/// @return false for a movie whose sound plays, which has its own time: nothing changes. Set before its sound starts,
/// at another speed than the normal one, the movie plays silent.
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
/// bool half = codec_film_speed_set(&film, CODEC_FILM_SPEED_NORMAL / 2);
/// @endcode
extern bool codec_film_speed_set(codec_film_t *film, uint32_t speed);

/// @brief Starts the movie from its first picture. The updates after it read and play.
/// @param film The movie. One plays at a time: another that plays is stopped.
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
/// codec_film_start(&film);
/// @endcode
extern void codec_film_start(codec_film_t *film);

/// @brief Stops the movie: its time stays, and the drive and the sound are free.
/// @param film The movie, playing or not.
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
/// codec_film_stop(&film);
/// @endcode
extern void codec_film_stop(codec_film_t *film);

/// @brief Pauses the movie, or goes on with it.
/// @param film The movie.
/// @param pause A codec_film_pause_t.
/// @return false for a movie that hasn't started or has ended: nothing changes.
/// @details The sound goes on from the sample it was paused at: its bytes are read from the disc again, some 0.3 s.
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
/// bool paused = codec_film_pause(&film, CODEC_FILM_PAUSE_NOW);
/// @endcode
extern bool codec_film_pause(codec_film_t *film, codec_film_pause_t pause);

/// @brief Does the movie's work: the disc's sectors, the sound and the next picture's decoding. Once a frame, or more.
/// @param film The movie.
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
///
/// codec_film_update(&film);
/// if (codec_film_picture_due(&film)) {
/// 	// show the picture, and then
/// 	codec_film_picture_done(&film);
/// }
/// @endcode
extern void codec_film_update(codec_film_t *film);

/// @brief Counts a vertical blank: the time of a movie with no sound. From the program's vertical blank handler.
///
/// ### Example
/// @code{.c}
/// // In the program's V-blank-in work:
/// codec_film_vblank_in();
/// @endcode
extern void codec_film_vblank_in(void);

/// @brief Whether a decoded picture's time has come, and the program must show it.
/// @param film The movie.
/// @return true when the program must show the picture and then call codec_film_picture_done().
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
/// bool show = codec_film_picture_due(&film);
/// @endcode
extern bool codec_film_picture_due(const codec_film_t *film);

/// @brief Says that the picture has been shown: the next update decodes the next one over it.
/// @param film The movie.
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
/// codec_film_picture_done(&film);
/// @endcode
extern void codec_film_picture_done(codec_film_t *film);

/// @brief The movie's time, in the header's units (time_scale of them in a second).
/// @param film The movie.
/// @return Up to the end of the last picture decoded; at the end, the movie's duration; after codec_film_stop(), the
/// time it had.
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
/// uint32_t time = codec_film_time_get(&film);
/// @endcode
extern uint32_t codec_film_time_get(const codec_film_t *film);

/// @brief What the movie is doing.
/// @param film The movie.
/// @return A codec_film_state_t.
///
/// ### Example
/// @code{.c}
/// extern codec_film_t film; // from codec_film_open
/// bool over = codec_film_state_get(&film) == CODEC_FILM_ENDED;
/// @endcode
extern codec_film_state_t codec_film_state_get(const codec_film_t *film);

#ifdef __cplusplus
}
#endif

#endif /* !_JANUS_CODEC_FILM_H_ */
