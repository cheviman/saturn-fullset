/**
 *    Name:         audio.h
 *    Description:  satasset's audio input (#50): any modern audio file into samples, at the rate and the channels
 *                  the Saturn will play them. A WAV is read here; anything else (MP3, Ogg, FLAC, the sound of an
 *                  MP4...) is decoded by ffmpeg, when the machine has one. The resampler is ours.
 *    Version:      0.3.0
 *    Created:      30-11-2026
 *    Modified:     22-12-2026 (AUDIO_RESAMPLE_REACH, #974)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_AUDIO_H
#define SATASSET_AUDIO_H

#include <stdint.h>

// The SCSP's output rate (ST-077-R2 p. 10): what a slot plays a sample at with OCT 0 and FNS 0, and the most a
// source is worth keeping. A 48 kHz source is resampled down to it.
#define AUDIO_SCSP_RATE			44100
// The most channels a sound is kept in: a slot plays one, so stereo is two slots (docs/decisions.md, #84).
#define AUDIO_CHANNELS_MAX		2

// The rates a source may have (#371), in Hz. The least is the lowest a slot plays a sample at its own rate, with OCT
// -8 and FNS 0: the SCSP's rate over 256, rounded up (ST-077-R2 p. 73). The most, eight times 48 kHz, holds what
// the resampler takes: its kernel grows with the source's rate over the output's, so its table of taps is at most
// 2 * AUDIO_RESAMPLE_REACH * 8 bytes * AUDIO_RATE_MAX, 590 MB, and that only for an output of 4096 Hz or less
// whose rate has no common divisor with the source's (384 kHz down to 44.1 kHz takes 2 MB). The 4e9 Hz a header can
// say asked for 61 GB down to 44.1 kHz (441 phases), or for 139 MB and 0.8 s of work for each sample that came out
// where the rates have no common divisor (measured).
#define AUDIO_RATE_MIN			((AUDIO_SCSP_RATE + 255) / 256)
#define AUDIO_RATE_MAX			384000
// The largest sample a float WAV may hold, either side of 0 (#371). Full scale is 1.0, and what is past it is held at
// it; 2^31 is the largest scale a sound is ever written at, 32-bit samples put in floats as they are. From there
// the resampler's sums are far inside a float, where a larger one would overflow it.
#define AUDIO_SAMPLE_MAX		2147483648.0

// How far the resampler looks each side of a sample it makes, in samples of the lower of the two rates: past it, what
// the sound does changes nothing.
#define AUDIO_RESAMPLE_REACH		96

// Samples in memory: frames of channels samples each, one after another, each sample -1.0 to 1.0.
typedef struct {
	uint32_t rate;
	unsigned channels;
	unsigned long frames;
	float *samples;
} Audio;

// Reads path into audio. A WAV of integer or float PCM is read as it is; any other file is given to ffmpeg,
// which writes a WAV at work_path (a file this call may create and removes), then read. Returns 0, or 1 with the
// reason on stderr: the file can't be read, it has more channels than AUDIO_CHANNELS_MAX and no ffmpeg to mix
// them, it is not a WAV and there is no ffmpeg on PATH, its rate is not from AUDIO_RATE_MIN to AUDIO_RATE_MAX, or it
// has a sample that isn't finite or is past AUDIO_SAMPLE_MAX. Every sample read is finite.
int audio_read(const char *path, const char *work_path, Audio *audio);

// Resamples audio to rate, in place (its samples are replaced). Only the two rates' ratio counts. A windowed sinc: the
// band up to 94% of the lower of the two rates' half is kept within a hundredth of a decibel, and what is past that half
// is 90 dB down, so 48 kHz down to 44.1 kHz keeps everything up to 20.7 kHz. Returns 0, or 1 when out of memory.
int audio_resample(Audio *audio, uint32_t rate);

// Mixes audio down to one channel, the mean of its channels, in place.
void audio_to_mono(Audio *audio);

// audio's samples as 16-bit PCM, rounded to the nearest, frames * channels of them: the caller frees it. *clipped
// gets the count of samples past full scale, which are held at it. NULL when out of memory.
int16_t *audio_to_pcm16(const Audio *audio, unsigned long *clipped);

// Writes 16-bit PCM as a WAV. Returns 0, or 1 when the file can't be written.
int audio_wav_write(const char *path, const int16_t *pcm, unsigned long frames, unsigned channels, uint32_t rate);

void audio_free(Audio *audio);

#endif
