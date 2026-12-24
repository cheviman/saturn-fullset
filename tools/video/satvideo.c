/**
 *    Name:         satvideo.c
 *    Description:  The Saturn video codec's host tool (#50): encodes a video, any file ffmpeg reads, into the file
 *                  libcodec decodes (codec/video.h), with its sound as QOA; and decodes such a file back, with the
 *                  SH-2's own decoder compiled here.
 *    Version:      0.3.0
 *    Created:      22-12-2026
 *    Modified:     24-12-2026 (0.3.0: 170 KB/s by default, and a warning past what the drive reads, #985; 0.2.0: --jobs,
 *                  #987); 22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    ffmpeg is run as a program: none of its code is in this tool. It gives raw RGB frames, and the sound, which
 *    asset/audio.c reads and resamples as for satasset. The encoder is video/encode.c. QOA's reference encoder
 *    (third_party/qoa, MIT) encodes the sound.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../asset/audio.h"
#include "../third_party/qoa/qoa.h"
#include "encode.h"
#include "jobs.h"
#include "video.h"

#ifdef _WIN32
#define NULL_DEVICE		"NUL"
#else
#define NULL_DEVICE		"/dev/null"
#endif

#define COMMAND_MAX		8192
#define PATH_MAX_LENGTH		2048

// What a video is made with when the command line doesn't say: docs/decisions.md's setting for cutscenes (#50), at the
// rate the console's own drive played with 44,100 Hz stereo sound (#985).
#define DEFAULT_WIDTH		320
#define DEFAULT_HEIGHT		224
#define DEFAULT_FPS		15
#define DEFAULT_KB		170
#define DEFAULT_CHUNK		4
#define DEFAULT_KEY		60
#define DEFAULT_ADAPT		1
#define DEFAULT_SOUND_RATE	44100
#define KB			1024
#define SOUND_RATE_MAX		44100

// What a 2x drive reads in a second, by the console's figures (docs/decisions.md, #34): 113 ms for a seek and 7.7 for a
// sector, 144 sectors from one seek to the next: 117.9. With 170 KB/s of picture and 44,100 Hz stereo sound a video takes
// 102 sectors a second at most, and at 200 KB/s 117.4: all the drive reads. One that takes more stops when what was read
// ahead ends, and one that takes the same never reads ahead again after a pause of the drive, so what must be left over
// is part of the figure. //? The part is ours, not measured: 170 leaves 13 %, 200 none (#985).
#define DRIVE_SECTORS		144
#define DRIVE_SEEK_MS		113.0
#define DRIVE_SECTOR_MS		7.7
#define DRIVE_RATE		(DRIVE_SECTORS * 1000.0 / (DRIVE_SEEK_MS + DRIVE_SECTORS * DRIVE_SECTOR_MS))
#define DRIVE_SPARE		0.05

#define FNV_OFFSET		0x811C9DC5UL
#define FNV_PRIME		0x01000193UL

// The fuzz's guard around each frame buffer, and what it is filled with.
#define GUARD			65536
#define GUARD_BYTE		0xA5

static int
usage(void)
{
	fprintf(stderr,
		"usage: satvideo encode <video> <out.svid> [--size WxH] [--fps N[/D]] [--format p8|rgb555] [--rate KB]\n"
		"           [--chunk FRAMES] [--key FRAMES] [--adapt 0|1] [--sound-rate HZ] [--channels 1|2] [--no-sound]\n"
		"           [--filter FFMPEG_FILTER] [--raw] [--jobs N]\n"
		"       satvideo decode <file.svid> [--rgb <frames.rgb24>] [--hashes <hashes.txt>]\n"
		"       satvideo info <file.svid>\n"
		"       satvideo fuzz <file.svid> <rounds> <seed>\n"
		"Defaults: 320x224, 15 fps, p8, 170 KB, 44100 Hz in 2 channels. --rate is the picture's KB a second. --raw: <video> is RGB24 frames of --size, not for ffmpeg; no sound.\n"
		"--jobs: the threads, one a core by default; the file is the same with any number.\n");
	return 2;
}

// A path as one argument of the shell's command line, or 0 when its characters don't keep whole inside quotes.
static int
shell_quote(const char *path, char *out, size_t size)
{
#ifdef _WIN32
	const char quote = '"';
	const char *refused = "\"%";
#else
	const char quote = '\'';
	const char *refused = "'";
#endif
	if (strpbrk(path, refused) || snprintf(out, size, "%c%s%c", quote, path, quote) >= (int)size) {
		return 0;
	}
	return 1;
}

static uint8_t *
file_read(const char *path, unsigned long *size)
{
	FILE *f = fopen(path, "rb");

	if (!f) {
		return NULL;
	}

	uint8_t *data = NULL;

	if (fseek(f, 0, SEEK_END) == 0) {
		const long length = ftell(f);

		if (length >= 0 && fseek(f, 0, SEEK_SET) == 0) {
			data = malloc((size_t)length + 1);
			if (data && fread(data, 1, (size_t)length, f) != (size_t)length) {
				free(data);
				data = NULL;
			}
			*size = (unsigned long)length;
		}
	}
	fclose(f);
	return data;
}

// Has ffmpeg write the video's frames at the size and rate, its picture fitted into a 4:3 screen of width x height
// pixels, black around it.
static int
frames_decode(const char *input, const char *work, unsigned width, unsigned height, unsigned rate_num,
	unsigned rate_den, const char *filter)
{
	char in[PATH_MAX_LENGTH], out[PATH_MAX_LENGTH], command[COMMAND_MAX];

	if (!shell_quote(input, in, sizeof(in)) || !shell_quote(work, out, sizeof(out)) ||
		(filter && strpbrk(filter, "\"'"))) {
		fprintf(stderr, "satvideo: %s: a name ffmpeg can't be given (a quote in it, or too long)\n", input);
		return 1;
	}
#ifdef _WIN32
	const char *q = "\"";
#else
	const char *q = "'";
#endif
	// The screen is 4:3 whatever its pixels: a picture wider than that fills its width, a narrower one its height.
	if (snprintf(command, sizeof(command), "ffmpeg -v error -nostdin -y -i %s -map 0:v:0 -vf %s%s%sfps=%u/%u,"
		"scale=w=trunc(min(%u\\,%u*dar*3/4)/2)*2:h=trunc(min(%u\\,%u*4/3/dar)/2)*2:flags=lanczos,"
		"pad=%u:%u:(ow-iw)/2:(oh-ih)/2,setsar=1%s -pix_fmt rgb24 -f rawvideo %s",
		in, q, filter ? filter : "", filter ? "," : "", rate_num, rate_den, width, width, height, height, width,
		height, q, out) >= (int)sizeof(command)) {
		fprintf(stderr, "satvideo: the command is too long\n");
		return 1;
	}
	if (system(command) != 0) {
		fprintf(stderr, "satvideo: %s: ffmpeg could not decode its picture\n", input);
		return 1;
	}
	return 0;
}

// The input's sound as QOA frames: NULL with size 0 when it has none. The frames are the caller's to free.
static int
sound_encode(const char *input, const char *work, uint32_t rate_most, unsigned channels_most, VideoSound *sound,
	uint8_t **file)
{
	char in[PATH_MAX_LENGTH], out[PATH_MAX_LENGTH], command[COMMAND_MAX];

	*file = NULL;
	if (!shell_quote(input, in, sizeof(in)) || !shell_quote(work, out, sizeof(out))) {
		return 1;
	}
	snprintf(command, sizeof(command), "ffmpeg -v error -nostdin -y -i %s -map 0:a:0 -c:a pcm_f32le -f wav %s 2> "
		NULL_DEVICE, in, out);
	if (system(command) != 0) {
		printf("satvideo: %s: no sound in it\n", input);
		remove(work);
		return 0;
	}

	Audio audio;

	if (audio_read(work, work, &audio) != 0) {
		remove(work);
		return 1;
	}
	remove(work);
	if (audio.frames == 0) {
		audio_free(&audio);
		return 0;
	}
	if (audio.channels > channels_most) {
		audio_to_mono(&audio);
	}

	const uint32_t rate = (audio.rate > rate_most) ? rate_most : audio.rate;
	unsigned long clipped = 0;
	int16_t *pcm = NULL;

	if (audio_resample(&audio, rate) != 0 || !(pcm = audio_to_pcm16(&audio, &clipped))) {
		fprintf(stderr, "satvideo: out of memory\n");
		audio_free(&audio);
		return 1;
	}

	qoa_desc desc;
	unsigned int size = 0;

	memset(&desc, 0, sizeof(desc));
	desc.channels = audio.channels;
	desc.samplerate = rate;
	desc.samples = (unsigned int)audio.frames;
	*file = qoa_encode(pcm, &desc, &size);
	free(pcm);
	audio_free(&audio);
	if (!*file || size < 8) {
		fprintf(stderr, "satvideo: %s: QOA could not encode it\n", input);
		return 1;
	}
	sound->channels = desc.channels;
	sound->rate = rate;
	sound->samples = desc.samples;
	// Without the file's header: frames are what a chunk carries.
	sound->frames = *file + 8;
	sound->size = size - 8;
	return 0;
}

static int
encode_main(int argc, char **argv)
{
	const char *input = argv[2], *output = argv[3], *filter = NULL;
	VideoSettings s = { DEFAULT_WIDTH, DEFAULT_HEIGHT, CODEC_VIDEO_PALETTE_256, DEFAULT_FPS, 1, DEFAULT_KB * KB,
		DEFAULT_CHUNK, DEFAULT_KEY, DEFAULT_ADAPT };
	uint32_t sound_rate = DEFAULT_SOUND_RATE;
	unsigned channels = 2, threads = jobs_cores();
	int raw = 0, no_sound = 0;

	for (int i = 4; i < argc; i++) {
		const char *a = argv[i];
		const char *v = (i + 1 < argc) ? argv[i + 1] : NULL;

		if (strcmp(a, "--raw") == 0) {
			raw = 1;
			continue;
		}
		if (strcmp(a, "--no-sound") == 0) {
			no_sound = 1;
			continue;
		}
		if (!v) {
			return usage();
		}
		i++;
		if (strcmp(a, "--size") == 0) {
			if (sscanf(v, "%ux%u", &s.width, &s.height) != 2) {
				return usage();
			}
		} else if (strcmp(a, "--fps") == 0) {
			s.rate_den = 1;
			if (sscanf(v, "%u/%u", &s.rate_num, &s.rate_den) < 1) {
				return usage();
			}
		} else if (strcmp(a, "--format") == 0) {
			if (strcmp(v, "p8") == 0) {
				s.format = CODEC_VIDEO_PALETTE_256;
			} else if (strcmp(v, "rgb555") == 0) {
				s.format = CODEC_VIDEO_RGB555;
			} else {
				return usage();
			}
		} else if (strcmp(a, "--rate") == 0) {
			s.bytes_a_second = strtoul(v, NULL, 10) * KB;
		} else if (strcmp(a, "--chunk") == 0) {
			s.chunk_frames = (unsigned)strtoul(v, NULL, 10);
		} else if (strcmp(a, "--key") == 0) {
			s.key_frames = (unsigned)strtoul(v, NULL, 10);
		} else if (strcmp(a, "--adapt") == 0) {
			s.adapt = strtoul(v, NULL, 10) != 0;
		} else if (strcmp(a, "--sound-rate") == 0) {
			sound_rate = (uint32_t)strtoul(v, NULL, 10);
		} else if (strcmp(a, "--channels") == 0) {
			channels = (unsigned)strtoul(v, NULL, 10);
		} else if (strcmp(a, "--jobs") == 0) {
			threads = (unsigned)strtoul(v, NULL, 10);
			if (threads < 1 || threads > JOBS_MAX) {
				fprintf(stderr, "satvideo: --jobs %s: 1 to %d threads\n", v, JOBS_MAX);
				return 2;
			}
		} else if (strcmp(a, "--filter") == 0) {
			filter = v;
		} else {
			return usage();
		}
	}
	if (s.width == 0 || s.width % 16 || s.width > CODEC_VIDEO_WIDTH_MAX || s.height == 0 || s.height % 8 ||
		s.height > CODEC_VIDEO_HEIGHT_MAX ||
		s.rate_num == 0 || s.rate_num > 0xFFFF || s.rate_den == 0 || s.rate_den > 0xFFFF || s.bytes_a_second == 0 ||
		s.chunk_frames == 0 || s.chunk_frames > 255 || s.key_frames == 0 || s.key_frames > 1000 || sound_rate < AUDIO_RATE_MIN || sound_rate > SOUND_RATE_MAX || channels < 1 || channels > 2) {
		fprintf(stderr, "satvideo: a size in multiples of 16x8 up to %dx%d, and every number in its range\n",
			CODEC_VIDEO_WIDTH_MAX, CODEC_VIDEO_HEIGHT_MAX);
		return 2;
	}

	char work[PATH_MAX_LENGTH], wave[PATH_MAX_LENGTH];

	if (snprintf(work, sizeof(work), "%s.frames.tmp", output) >= (int)sizeof(work) ||
		snprintf(wave, sizeof(wave), "%s.sound.tmp", output) >= (int)sizeof(wave)) {
		fprintf(stderr, "satvideo: %s: the path is too long\n", output);
		return 1;
	}

	VideoSound sound = { 0, 0, 0, NULL, 0 };
	uint8_t *qoa = NULL;

	if (!raw && !no_sound && sound_encode(input, wave, sound_rate, channels, &sound, &qoa) != 0) {
		return 1;
	}
	if (!raw && frames_decode(input, work, s.width, s.height, s.rate_num, s.rate_den, filter) != 0) {
		free(qoa);
		return 1;
	}

	unsigned long size = 0;
	uint8_t *rgb = file_read(raw ? input : work, &size);

	if (!raw) {
		remove(work);
	}

	const unsigned long frame_bytes = (unsigned long)s.width * s.height * 3;

	if (!rgb || size < frame_bytes) {
		fprintf(stderr, "satvideo: %s: no frames\n", input);
		free(rgb);
		free(qoa);
		return 1;
	}

	uint8_t *file = NULL;
	unsigned long file_size = 0;
	VideoStats stats;

	jobs_start(threads);

	const int failed = video_encode(rgb, size / frame_bytes, &sound, &s, &file, &file_size, &stats);

	jobs_stop();

	free(rgb);
	free(qoa);
	if (failed) {
		return 1;
	}

	FILE *f = fopen(output, "wb");

	if (!f || fwrite(file, 1, file_size, f) != file_size || fclose(f) != 0) {
		fprintf(stderr, "satvideo: %s: cannot write\n", output);
		free(file);
		return 1;
	}
	free(file);

	const double seconds = (double)stats.frames * s.rate_den / s.rate_num;
	const unsigned long total = stats.blocks[0] + stats.blocks[1] + stats.blocks[2] + stats.blocks[3];

	printf("satvideo: %s: %ux%u %s, %lu frames at %u/%u, %lu chunks, %lu key frames\n", output, s.width, s.height,
		(s.format == CODEC_VIDEO_RGB555) ? "rgb555" : "p8", stats.frames, s.rate_num, s.rate_den, stats.chunks,
		stats.keys);
	printf("satvideo: picture %.1f KB/s (codebooks %.1f), sound %.1f KB/s, largest chunk %lu bytes\n",
		stats.picture_bytes / seconds / KB, stats.book_bytes / seconds / KB, stats.sound_bytes / seconds / KB,
		stats.largest_chunk);
	printf("satvideo: blocks: same %.1f%%, motion %.1f%%, one %.1f%%, four %.1f%%\n",
		100.0 * stats.blocks[0] / total, 100.0 * stats.blocks[1] / total, 100.0 * stats.blocks[2] / total,
		100.0 * stats.blocks[3] / total);

	// The chunks, each padded to whole sectors: all the file but its header's.
	const double sectors = (file_size / CODEC_VIDEO_SECTOR - 1) / seconds;

	if (sectors > DRIVE_RATE * (1 - DRIVE_SPARE)) {
		fprintf(stderr, "satvideo: %s: warning: the picture and the sound take %.1f sectors a second of the disc and a 2x "
			"drive reads %.1f: from the disc it may stop to wait for the drive. A lower --rate (RATE) than %lu KB/s, or "
			"less sound\n", output, sectors, DRIVE_RATE, s.bytes_a_second / KB);
	}
	return 0;
}

// A video read from a file, decoded frame by frame into two buffers of its own size.
typedef struct {
	uint8_t *file;
	unsigned long size;
	codec_video_info_t info;
	codec_video_decoder_t decoder;
} Video;

static int
video_open(const char *path, Video *v)
{
	v->file = file_read(path, &v->size);
	if (!v->file) {
		fprintf(stderr, "satvideo: %s: cannot read\n", path);
		return 1;
	}
	// A header and no chunk is no video, and every offset after the header's sector counts on there being one.
	if (v->size <= CODEC_VIDEO_SECTOR ||
		codec_video_info_get(v->file, (uint32_t)v->size, &v->info) == CODEC_VIDEO_ERROR) {
		fprintf(stderr, "satvideo: %s: not a video satvideo wrote\n", path);
		return 1;
	}
	codec_video_decoder_init(&v->decoder, &v->info);
	return 0;
}

// The frame's bytes as R, G, B.
static void
frame_rgb(const Video *v, const uint8_t *frame, uint8_t *rgb)
{
	const size_t pixels = (size_t)v->info.width * v->info.height;

	for (size_t i = 0; i < pixels; i++) {
		const unsigned code = (v->info.format == CODEC_VIDEO_RGB555) ?
			(unsigned)((frame[2 * i] << 8) | frame[2 * i + 1]) : v->decoder.palette[frame[i]];

		for (unsigned c = 0; c < 3; c++) {
			const unsigned five = (code >> (5 * c)) & 31;

			rgb[3 * i + c] = (uint8_t)((five << 3) | (five >> 2));
		}
	}
}

// Decodes the whole file into the two buffers, calling frame with each. Returns 0, 1 when a chunk or a frame is
// refused. *frames gets the count decoded.
static int
video_decode(Video *v, uint8_t *buffers[2], void (*frame)(void *, const uint8_t *), void *work, unsigned long *frames)
{
	unsigned long at = CODEC_VIDEO_SECTOR;
	unsigned long sectors = v->info.first_sectors;
	unsigned long n = 0;

	*frames = 0;
	for (uint32_t c = 0; c < v->info.chunks; c++) {
		codec_video_chunk_t chunk;

		if (at >= v->size || sectors == 0 ||
			codec_video_chunk_get(v->file + at, (uint32_t)(v->size - at), &chunk) == CODEC_VIDEO_ERROR) {
			return 1;
		}

		unsigned long offset = 0;

		for (uint32_t k = 0; k < chunk.frames; k++, n++) {
			codec_video_frame_t f;
			const int32_t bytes = codec_video_frame_begin(&v->decoder, chunk.video + offset,
				(uint32_t)(chunk.video_size - offset), &f);

			if (bytes == CODEC_VIDEO_ERROR) {
				return 1;
			}
			offset += (unsigned long)bytes;
			for (unsigned half = 0; half < CODEC_VIDEO_HALVES; half++) {
				if (codec_video_half_decode(&v->decoder, &f, half, buffers[n & 1], buffers[(n + 1) & 1]) != 0) {
					return 1;
				}
			}
			*frames = n + 1;
			if (frame) {
				frame(work, buffers[n & 1]);
			}
		}
		at += sectors * CODEC_VIDEO_SECTOR;
		sectors = chunk.next_sectors;
	}
	return 0;
}

typedef struct {
	const Video *v;
	FILE *rgb, *hashes;
	uint8_t *line;
	uint32_t bytes;
} Output;

static void
output_frame(void *work, const uint8_t *frame)
{
	Output * const o = work;

	if (o->hashes) {
		uint32_t hash = FNV_OFFSET;

		for (uint32_t i = 0; i < o->bytes; i++) {
			hash = (hash ^ frame[i]) * FNV_PRIME;
		}
		fprintf(o->hashes, "%08lX\n", (unsigned long)hash);
	}
	if (o->rgb) {
		const size_t bytes = (size_t)o->v->info.width * o->v->info.height * 3;

		frame_rgb(o->v, frame, o->line);
		fwrite(o->line, 1, bytes, o->rgb);
	}
}

static int
decode_main(int argc, char **argv)
{
	static Video v;
	Output o = { &v, NULL, NULL, NULL, 0 };
	const char *rgb_path = NULL, *hash_path = NULL;

	for (int i = 3; i < argc; i++) {
		if (strcmp(argv[i], "--rgb") == 0 && i + 1 < argc) {
			rgb_path = argv[++i];
		} else if (strcmp(argv[i], "--hashes") == 0 && i + 1 < argc) {
			hash_path = argv[++i];
		} else {
			return usage();
		}
	}
	if (video_open(argv[2], &v)) {
		return 1;
	}
	o.bytes = CODEC_VIDEO_BUFFER_SIZE(v.info.width, v.info.height, v.info.format);
	o.line = malloc((size_t)v.info.width * v.info.height * 3);

	uint8_t *buffers[2] = { calloc(1, o.bytes), calloc(1, o.bytes) };

	if (rgb_path) {
		o.rgb = fopen(rgb_path, "wb");
	}
	if (hash_path) {
		o.hashes = fopen(hash_path, "wb");
	}
	if (!buffers[0] || !buffers[1] || !o.line || (rgb_path && !o.rgb) || (hash_path && !o.hashes)) {
		fprintf(stderr, "satvideo: %s: out of memory, or an output can't be written\n", argv[2]);
		return 1;
	}

	unsigned long frames = 0;
	const int failed = video_decode(&v, buffers, output_frame, &o, &frames);

	if (o.rgb && fclose(o.rgb) != 0) {
		return 1;
	}
	if (o.hashes && fclose(o.hashes) != 0) {
		return 1;
	}
	printf("satvideo: %s: %lu of %lu frames decoded%s\n", argv[2], frames, (unsigned long)v.info.frames,
		failed ? ", then refused" : "");
	free(buffers[0]);
	free(buffers[1]);
	free(o.line);
	free(v.file);
	return (failed || frames != v.info.frames) ? 1 : 0;
}

static int
info_main(const char *path)
{
	static Video v;

	if (video_open(path, &v)) {
		return 1;
	}
	printf("width %u\nheight %u\nformat %u\nrate %u/%u\nframes %lu\nchunks %lu\nsectors_max %u\nframe_bytes_max %lu\n"
		"sound_channels %u\nsound_rate %lu\nsound_samples %lu\n", v.info.width, v.info.height, v.info.format,
		v.info.rate_num, v.info.rate_den, (unsigned long)v.info.frames, (unsigned long)v.info.chunks,
		v.info.sectors_max, (unsigned long)v.info.frame_bytes_max, v.info.sound_channels,
		(unsigned long)v.info.sound_rate, (unsigned long)v.info.sound_samples);
	free(v.file);
	return 0;
}

static uint32_t
random_next(uint32_t *state)
{
	// xorshift32 (Marsaglia, 2003): the same rounds on every platform.
	uint32_t x = *state;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*state = x;
	return x;
}

// The control of "a damaged file never writes outside its frame": rounds of a few bytes changed at random in the
// file, each decoded with guards around both frames, which must stay as they were.
static int
fuzz_main(const char *path, unsigned long rounds, uint32_t seed)
{
	static Video v;

	if (video_open(path, &v)) {
		return 1;
	}

	const uint32_t bytes = CODEC_VIDEO_BUFFER_SIZE(v.info.width, v.info.height, v.info.format);
	uint8_t *original = malloc(v.size);
	uint8_t *areas[2] = { malloc(bytes + 2 * GUARD), malloc(bytes + 2 * GUARD) };
	unsigned long refused = 0;
	uint32_t state = seed ? seed : 1;

	if (!original || !areas[0] || !areas[1]) {
		fprintf(stderr, "satvideo: out of memory\n");
		return 1;
	}
	memcpy(original, v.file, v.size);
	for (unsigned long r = 0; r < rounds; r++) {
		memcpy(v.file, original, v.size);

		const unsigned changes = 1 + random_next(&state) % 8;

		for (unsigned c = 0; c < changes; c++) {
			// Past the header, whose sizes are the program's to check before it allocates.
			const unsigned long at = CODEC_VIDEO_SECTOR + random_next(&state) % (v.size - CODEC_VIDEO_SECTOR);

			v.file[at] ^= (uint8_t)(1 + random_next(&state) % 255);
		}
		for (unsigned b = 0; b < 2; b++) {
			memset(areas[b], GUARD_BYTE, bytes + 2 * GUARD);
			memset(areas[b] + GUARD, 0, bytes);
		}
		codec_video_decoder_init(&v.decoder, &v.info);

		uint8_t *buffers[2] = { areas[0] + GUARD, areas[1] + GUARD };
		unsigned long frames;

		refused += video_decode(&v, buffers, NULL, NULL, &frames) != 0;
		for (unsigned b = 0; b < 2; b++) {
			for (unsigned long i = 0; i < GUARD; i++) {
				if (areas[b][i] != GUARD_BYTE || areas[b][GUARD + bytes + i] != GUARD_BYTE) {
					fprintf(stderr, "satvideo: FAIL: round %lu wrote outside a frame\n", r);
					return 1;
				}
			}
		}
	}
	printf("satvideo: %lu damaged files, %lu refused, none wrote outside its frames\n", rounds, refused);
	free(original);
	free(areas[0]);
	free(areas[1]);
	free(v.file);
	return 0;
}

int
main(int argc, char **argv)
{
	if (argc >= 4 && strcmp(argv[1], "encode") == 0) {
		return encode_main(argc, argv);
	}
	if (argc >= 3 && strcmp(argv[1], "decode") == 0) {
		return decode_main(argc, argv);
	}
	if (argc == 3 && strcmp(argv[1], "info") == 0) {
		return info_main(argv[2]);
	}
	if (argc == 5 && strcmp(argv[1], "fuzz") == 0) {
		return fuzz_main(argv[2], strtoul(argv[3], NULL, 10), (uint32_t)strtoul(argv[4], NULL, 10));
	}
	return usage();
}
