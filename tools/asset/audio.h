/**
 *    Name:         audio.h
 *    Description:  satasset's audio input (#50): any modern audio file into samples, at the rate and the channels
 *                  the Saturn will play them. A WAV is read here; anything else (MP3, Ogg, FLAC, the sound of an
 *                  MP4...) is decoded by ffmpeg, when the machine has one. The resampler is ours.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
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
// them, or it is not a WAV and there is no ffmpeg on PATH.
int audio_read(const char *path, const char *work_path, Audio *audio);

// Resamples audio to rate, in place (its samples are replaced). A windowed sinc: the band up to 94% of the lower
// of the two rates' half is kept within a hundredth of a decibel, and what is past that half is 90 dB down, so
// 48 kHz down to 44.1 kHz keeps everything up to 20.7 kHz. Returns 0, or 1 when out of memory.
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
