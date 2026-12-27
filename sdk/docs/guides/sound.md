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
