# Playing sounds and music

The sound chip, the SCSP, plays up to 32 samples at once from a memory of its own. A second processor, a 68000, runs
Janus's sound driver there, and the program sends it commands. There are three ways to play music, and they mix:

| what | where it is kept | what it costs |
| --- | --- | --- |
| a song, notes and samples | sound RAM, all of it | no CPU time and no disc |
| a stream (QOA) | the disc, read while it plays | CPU time each frame, and the drive |
| an audio track | the disc, as on a music CD | no CPU time, and the drive can read nothing else |

libgame2d has shorter calls for the same: `loadSound`, `playSound`, `loadMusic`, `playMusic`.

## Starting it

The program carries the driver, so the project asks for it, and `scsp_sound_init` loads it before any other sound
call:

```
saturn_add_disc(mygame SOURCES main.c)
saturn_add_sound_driver(mygame)
saturn_add_asset(mygame sound/jump.wav FORMAT pcm)
saturn_add_asset(mygame music/stage1.mid FORMAT song SOUNDFONT music/stage1.sf2)
```

## A sound effect

The build turns the WAV into an array and a header, `jump.h`, with its length and its rate. Load it once, and play it
on a slot, 0 to 31. A slot plays one sound: a second play on it cuts the first.

```c
#include <stdlib.h>

// jump.h, from the build
extern const uint16_t jump[];
#define JUMP_SAMPLES 8000

#define JUMP_SLOT 16 // the song below takes the first ones

static scsp_sound_sample_t jump_sample;

void
sounds_load(void)
{
	scsp_sound_init();
	if (scsp_sound_sample_load(&jump_sample, jump, JUMP_SAMPLES, false) != SCSP_SOUND_OK) {
		log_error("no room in sound RAM");
	}
}

void
jump_play(uint8_t level, uint8_t pan)
{
	const scsp_sound_play_t play = {
		.oct = -1, // half of 44,100 Hz: JUMP_OCT and JUMP_FNS have the file's own
		.fns = 0,
		.level = level,
		.pan = pan
	};

	(void)scsp_sound_play(JUMP_SLOT, &jump_sample, &play);
}
```

`level` is how much to take away: 0 is the loudest and each step is about 0.4 dB less. `pan` is 0 in the centre,
`0x01` to `0x0F` towards the right and `0x11` to `0x1F` towards the left. `scsp_sound_level_set` changes both while
the sound plays, and `scsp_sound_stop` ends it.

## Many effects, kept as QOA

A game with more effects than sound RAM holds can keep them as QOA, a fifth of their samples, in work RAM or in a RAM
cartridge. libcodec's pool (`codec/qoa_pool.h`) decodes each into sound RAM as it plays. The first 160 samples are
decoded and the slot starts. The call goes on to the first 50 ms, and an update once a frame decodes the rest. A sound that is
still in the pool plays again with nothing to decode.

```
saturn_add_disc(mygame SOURCES main.c LIBRARIES codec)
saturn_add_sound_driver(mygame)
saturn_add_asset(mygame sound/blast.wav FORMAT qoa CHANNELS 1 RATE 22050)
```

```c
#include <janus.h>
#include <codec/qoa_pool.h>

extern const uint32_t blast[]; // blast.h has them
extern const uint32_t blast_size;

// 128 KB of sound RAM for up to 16 sounds; the slave decodes up to 80 slices of 20 samples a frame.
CODEC_QOA_POOL_DEFINE(effects, 64 * 1024, 16, 80, CPU_JOB_SLAVE);

void
effects_start(void)
{
	(void)codec_qoa_pool_init(&effects); // after scsp_sound_init()
}

void
blast_play(void)
{
	scsp_sound_play_t play = { .level = 8 };

	codec_qoa_pool_pitch_get(22050, &play);
	(void)codec_qoa_pool_play(&effects, 17, blast, blast_size, &play);
}

void
frame_sound(void)
{
	codec_qoa_pool_update(&effects); // once a frame
}
```

`codec_qoa_pool_play_together` starts several at the same sample, and `codec_qoa_pool_pitch_set` changes a pitch: the pool has
to know it, to know where the slot is. `codec_qoa_pool_play_from` begins at a sample of the file, as after a pause. A pool with
`config.begins` leaves the beginning to the slave: the play decodes nothing, and the sound starts at the first or second
update after it. Each sound has up to 65,536 samples a channel, 3 s at 22,050 Hz. When what plays
fills the pool, a new sound is refused and none is cut.

**In 8 bits, half the sound RAM.** With `effects.config.pcm8b = true`, set before `codec_qoa_pool_init`, the pool keeps
its sounds as the SCSP's PCM8B: the macro's second number, 64 * 1024 samples, takes 64 KB and not 128. Each sample is its
high byte, cut: that adds noise 50 dB under a full-scale sine, more beside a quiet sound, so encode effects loud and play
them at a lower level. The calls are the same, and so are the slices, which count samples. It costs no more time to the
master: half the bytes go to sound RAM, and a call that plays a new sound is some 17% shorter. The slave's job, which makes
the bytes, is some 12% longer.

**Samples in the pool.** A program whose slave has no time to decode, a 3D scene that takes both SH-2, can keep some
effects as samples in work RAM and play them from the same pool, copied and not decoded:

```c
#include <janus.h>
#include <codec/qoa_pool.h>

extern codec_qoa_pool_t effects; // the pool above, with config.pcm8b true
extern const uint8_t engine_data[]; // 13,000 samples, 8 bits signed
static const codec_qoa_pool_samples_t engine = CODEC_QOA_POOL_SAMPLES(engine_data, NULL, 13000, true);

void
engine_play(void)
{
	scsp_sound_play_t play = { .loop = true };

	codec_qoa_pool_pitch_get(22050, &play);
	(void)codec_qoa_pool_play(&effects, 18, &engine, sizeof(engine), &play);
}
```

Every call takes them where it takes a QOA file. The call that plays one copies its beginning and each
`codec_qoa_pool_update` up to `config.copy_bytes` more, 4,096 by default, all on the CPU that calls, with no job. Their
width is the pool's: 8 bits with `pcm8b`, 16 big-endian without. The second argument is the right channel, or `NULL`.

**Which to use.** PCM (`scsp_sound_sample_load`) for what plays all the time or has to be heard at once, and for all of them
while they fit in sound RAM. The pool for the rest: voices, blasts, the sounds of one level. Measured on the emulator, for
sounds at 22,050 Hz:

| | PCM | from the pool |
| --- | --- | --- |
| kept in | sound RAM, 16 bits a sample | any memory, 3.2 bits a sample, and the pool |
| from the call to the first sample | 0.22 ms | 0.96 ms the first time |
| the call | under 0.2 ms | 6.1 ms the first time, 0.18 ms while it's in the pool |
| the call for four together | under 0.4 ms | 23.6 ms the first time, 0.4 ms while they are in the pool |
| each frame, with nothing to decode | nothing | 0.07 ms |
| each frame, while one is decoded | nothing | 4.7 ms of the master, or 1.1 ms with the slave's jobs |
| each frame, while four are decoded | nothing | 6.3 ms of the master, or 2.3 ms with the slave's jobs |

The first call decodes `start_ms` of the sound, 50 by default, and writes silence up to `hold_ms`, 200 by default. That
silence is what is heard if a frame takes too long, and not what was there before. A game of 60 frames a second can set
`effects.config.start_ms` to 34 and `hold_ms` to 100: 3.9 ms for one and 14.6 ms for four. The most a frame decodes is the
macro's fourth number, and what plays has to fit in it: 80 slices are 1,600 samples, and a sound at 22,050 Hz plays 368 a
frame. `effects.stats.late` counts the frames in which a slot found nothing decoded. None of these times is from a
console yet.

The sample is [`effects`](../../samples/effects/README.md).

## A song

A song comes from a MIDI file with its sound font, or from a tracker's module, and has its samples inside.

```c
extern const uint16_t stage1[]; // the song's image, from the build
extern const uint32_t stage1_bytes;

static scsp_sound_song_t stage1_song;

void
music_start(void)
{
	if (scsp_sound_song_load(&stage1_song, stage1, stage1_bytes) != SCSP_SOUND_OK) {
		return; // not a song, or no room
	}
	(void)scsp_sound_song_play(&stage1_song, 0, true); // from slot 0, and again at its end
}

void
music_stop(void)
{
	(void)scsp_sound_song_stop();
}
```

It takes `stage1_song.voices` slots from the first one you give. Keep the effects off those.

## An audio track

Name the tracks in `saturn_add_disc`, `AUDIO_TRACKS music/title.wav`, and the first is track 2: track 1 is the
program's data.

```c
void
title_music(void)
{
	(void)scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_LEFT, SCSP_SOUND_CDDA_LEVEL_MAX, SCSP_SOUND_CDDA_PAN_LEFT);
	(void)scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_RIGHT, SCSP_SOUND_CDDA_LEVEL_MAX, SCSP_SOUND_CDDA_PAN_RIGHT);

	if (cd_block_cdda_play(2, 2, CD_BLOCK_CDDA_REPEAT_FOREVER) != 0) {
		log_warn("the track doesn't play");
	}
}
```

The two level calls are needed once. Without them the track plays and nothing is heard. The drive has one pickup: a
file read stops the track, and the program has to play it again. `cd_block_cdda_play` starts it over; to go on from
where it was, take the place before the read:

```c
static cd_block_cdda_place_t _place;
static bool _going_on;

void
music_around_read(fad_t fad, void *buffer)
{
	const bool music = (cd_block_cdda_place_get(&_place) == 0);

	(void)cd_block_sector_read(fad, buffer);
	_going_on = music && (cd_block_cdda_place_play(&_place) == 0);
}

void
music_frame(void)
{
	if (_going_on && (cd_block_cdda_place_repeat(&_place, CD_BLOCK_CDDA_REPEAT_FOREVER) != CD_BLOCK_CDDA_WAIT)) {
		_going_on = false;
	}
}
```

`cd_block_cdda_place_play` plays the rest of the track. `cd_block_cdda_place_repeat`, called every frame until it returns
something else than `CD_BLOCK_CDDA_WAIT`, has the whole track repeat after it.

## Music streamed from the disc

libcodec plays a QOA file from the disc while the game reads others: `codec_stream_file_open`, `codec_stream_play` and
`codec_stream_update` once a frame. libcodec's page has the calls and what each rate costs.

## Limits and costs

- Sound RAM is 512 KB, for the driver, the samples and the songs. `scsp_sound_free_get` says what is left.
- A slot reaches 65,536 samples. A longer sample plays too, through a ring the driver keeps filling, on one slot at a
  time.
- A sample is mono, of 8 or 16 bits. Two slots make a stereo sound.
- 15 commands wait at once. One more returns `SCSP_SOUND_ERROR_QUEUE_FULL` and does nothing.
- A song's notes start up to 5.8 ms late, the driver's tick.
