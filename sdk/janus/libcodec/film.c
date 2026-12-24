/**
 *    Name:         film.c
 *    Description:  The player of movies in the FILM format (film.h, #936)
 *    Version:      0.2.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026 (0.2.0: another read's trips fit in what is ahead, and the pictures are decoded
 *                  meanwhile, #1024);
 *                  24-12-2026 (0.1.1: the next range is asked for with 72 sectors left, #1022); 24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The format is the one FFmpeg's segafilm.c and segafilmenc.c read and write: a header, its table of entries, and
 *    the entries' bytes. The drive's side is drive.h's, as in video_play.c. Two places of the file are read at once, the
 *    next picture's and the next sound's: the ring keeps from the oldest of the two on.
 */

#include <stddef.h>
#include <string.h>

#include <cd-block.h>
#include <cd-block/read.h>
#include <scsp.h>
#include <vdp.h>

#include "cinepak.h"
#include "drive.h"
#include "film.h"
#include "qoa_feed.h"
#include "stream.h"

#define SECTOR_SIZE		CODEC_FILM_SECTOR_SIZE
#define BLOCK_SAMPLES		SCSP_SOUND_RING_BLOCK
#define CHANNELS_MAX		SCSP_SOUND_FEED_CHANNELS_MAX

_Static_assert(CODEC_FILM_SOUND_RAM == CHANNELS_MAX * SCSP_SOUND_FEED_PART_SIZE(CODEC_FILM_SOUND_BLOCKS),
    "the sound RAM a movie takes");
_Static_assert(sizeof(codec_film_header_t) == 64 && sizeof(codec_film_entry_t) == 16, "the header as it is in the file");

/* The header's marks: "FILM", "STAB" and the codec "cvid". */
#define MAGIC_FILM		0x46494C4DU
#define MAGIC_TABLE		0x53544142U
#define CODEC_CINEPAK		0x63766964U

/* The CD block's sectors: as many ahead as video_play.h's video, and the next range asked for below as many
 * (video_play.c has why). With 24, a movie of 125 sectors a second for 12 s had 11 to 24 left at each Play of a
 * console's drive, whose 131 ms take 16, and its sound stopped once the ring had given what was missing (#1022). */
#define SECTORS_AHEAD		168
#define SECTORS_LOW		72
/* The sectors taken in an update (video_play.c has why): 2 are 240 KB/s at 60 updates a second, 4 with the ring under
 * half full, 16 before the first picture. */
#define UPDATE_SECTORS		2
#define REFILL_SECTORS		4
#define START_SECTORS		16
/* The blocks of the sound's ring written before it starts, as in video_play.c and stream.c. */
#define SOUND_START_BLOCKS	3
/* The rates a slot plays (video_play.c). */
#define SCSP_RATE		44100
#define SCSP_RATE_MIN		((SCSP_RATE + 255) / 256)
/* The samples' position of the feed, as scsp.h counts it: blocks modulo 65,536. */
#define POSITION_MASK		0x0FFFFFFFU

/* The samples of each channel copied to the sound driver at once: the file's may be on an odd address, or 8 bits. */
#define COPY_SAMPLES		256

/* How late, in pictures, a key picture is for the one before it to be left out: one is what a picture whose decoding
 * goes past a vertical blank is late by at a picture a field, and it catches up. */
#define LATE_PICTURES		2

/* The time of a field, NTSC's and PAL's, in microseconds (ST-058-R2 p. 15; video_play.c). */
#define FIELD_US_NTSC		16683
#define FIELD_US_PAL		20000
#define SECOND_US		1000000U
#define SECOND_MS		1000U

/* A sector's room in the ring besides the largest entry: what is before it in its first sector, and the sector being
 * written. */
#define RING_SPARE		(2 * SECTOR_SIZE)
#define RING_ALIGN		16U
#define ALIGN(x)		(((x) + (RING_ALIGN - 1)) & ~(RING_ALIGN - 1))

#define NO_PLACE		UINT32_MAX
/* The largest file: places in it, rounded up to a sector, stay in 32 bits. A CD's is far below. */
#define FILE_SIZE_MAX		((uint32_t)INT32_MAX)

/* What plays: the drive's client and the sound's ring in sound RAM are one for all the movies. */
static struct {
	codec_film_t *film;
	drive_client_t drive;
	scsp_sound_feed_t feed;
	/* The times a picture whose time had come wasn't read. */
	uint32_t waits;
} _player;

static volatile uint32_t _vblanks;
static int16_t _samples[CHANNELS_MAX][COPY_SAMPLES];

static void _work(void);
static bool _sound_written(const codec_film_t *film);

static const drive_owner_t _owner = { .work = _work, .service = _work };

static const codec_film_entry_t *
_entries(const codec_film_t *film)
{
	return (const codec_film_entry_t *)(const void *)(film->header + 1);
}

static bool
_is_sound(const codec_film_entry_t *entry)
{
	return entry->time == CODEC_FILM_ENTRY_SOUND;
}

static bool
_is_key(const codec_film_entry_t *entry)
{
	return (entry->time & CODEC_FILM_ENTRY_INTER) == 0;
}

static uint32_t
_time(const codec_film_entry_t *entry)
{
	return entry->time & ~CODEC_FILM_ENTRY_INTER;
}

/* The first entry of a kind from one on, or the table's count. */
static uint32_t
_next(const codec_film_t *film, uint32_t from, bool sound)
{
	const codec_film_entry_t * const entries = _entries(film);

	while (from < film->header->count && _is_sound(&entries[from]) != sound) {
		from++;
	}
	return from;
}

/* The bytes of a sample, all its channels. */
static uint32_t
_sample_size(const codec_film_t *film)
{
	return (film->header->channels * (uint32_t)film->header->sample_bits) / 8;
}

/* ---------- The ring ---------- */

/* An entry's place in the file. */
static uint32_t
_place(const codec_film_t *film, uint32_t entry)
{
	return film->header->size + _entries(film)[entry].offset;
}

static bool
_have(const codec_film_t *film, uint32_t place, uint32_t size)
{
	const uint32_t at = place - film->origin;

	return place >= film->origin && at <= film->put && size <= film->put - at;
}

/* size bytes of the file in one piece: what crosses the ring's end goes on after it, copied there. */
static const uint8_t *
_bytes(const codec_film_t *film, uint32_t place, uint32_t size)
{
	const uint32_t at = (place - film->origin) % film->ring_size;

	if (at + size > film->ring_size) {
		(void)memcpy(&film->ring[film->ring_size], film->ring, at + size - film->ring_size);
	}
	return &film->ring[at];
}

/* The oldest byte of the file still needed. */
static uint32_t
_oldest(const codec_film_t *film)
{
	const uint32_t count = film->header->count;
	uint32_t oldest = (film->picture < count) ? _place(film, film->picture) : NO_PLACE;

	if (film->sounding && film->sound < count) {
		const uint32_t place = _place(film, film->sound);

		oldest = (place < oldest) ? place : oldest;
	}
	return oldest;
}

/* ---------- The drive's client ---------- */

static uint32_t
_client_next(const drive_client_t *client, uint32_t sector)
{
	return (sector + 1 < client->file_sectors) ? sector + 1 : DRIVE_SECTOR_NONE;
}

static uint8_t *
_client_room(const drive_client_t *client)
{
	const codec_film_t * const film = client->owner;
	const uint32_t oldest = _oldest(film);

	if (oldest == NO_PLACE) {
		return NULL;
	}

	/* Signed: a place past what is read leaves the whole ring free. */
	const uint32_t from = (oldest - film->origin) & ~(SECTOR_SIZE - 1);

	if ((int32_t)(film->put + SECTOR_SIZE - from) > (int32_t)film->ring_size) {
		return NULL;
	}
	return &film->ring[film->put % film->ring_size];
}

static void
_client_taken(drive_client_t *client, uint32_t sector __unused, uint32_t waits __unused, uint32_t ends __unused)
{
	codec_film_t * const film = client->owner;

	film->put += SECTOR_SIZE;
}

/* What another read waits for goes on until the sound runs out, or, with no sound to come, a picture isn't there. */
static uint32_t
_client_underruns(const drive_client_t *client)
{
	const codec_film_t * const film = client->owner;

	return (film->sounding ? _player.feed.underruns : 0) +
	    ((film->sounding && !_sound_written(film)) ? 0 : _player.waits);
}

/* The milliseconds the pictures' time takes, in the header's units, at the movie's speed. */
static uint32_t
_time_ms(const codec_film_t *film, uint32_t time)
{
	return (uint32_t)(((uint64_t)time * SECOND_MS * CODEC_FILM_SPEED_NORMAL) /
	    ((uint64_t)film->header->time_scale * film->speed));
}

/* How long the movie plays with what is read, if the drive leaves now: the sound in the feed and of the entries that
 * are whole, by the table, or with no sound the pictures'. The next entry needs the drive back and the rest of it read,
 * and that time and DRIVE_RESERVE_MS are left out. A movie that isn't playing has nothing to stop. */
static uint32_t
_client_ahead(const drive_client_t *client)
{
	const codec_film_t * const film = client->owner;
	const codec_film_entry_t * const entries = _entries(film);
	const uint32_t count = film->header->count;
	const uint32_t read = film->origin + film->put + (client->reads.buffered * SECTOR_SIZE);
	const bool sound = film->sounding && !_sound_written(film);
	uint32_t next = sound ? film->sound : film->picture;
	uint32_t samples = 0;
	uint32_t end = film->ready ? film->ready_end : film->time;

	if (film->state != CODEC_FILM_PLAYING) {
		return UINT32_MAX;
	}
	while (next < count && _place(film, next) + entries[next].size <= read) {
		if (sound) {
			samples += entries[next].size / _sample_size(film);
		} else {
			end = _time(&entries[next]) + entries[next].duration;
		}
		next = _next(film, next + 1, sound);
	}
	if (next >= count) {
		return UINT32_MAX;
	}

	uint32_t ahead;

	if (sound) {
		samples += scsp_sound_feed_ahead_get(&_player.feed);
		ahead = ((samples > film->sound_done) ? samples - film->sound_done : 0) * SECOND_MS / film->header->sample_rate;
	} else {
		ahead = (end > film->time) ? _time_ms(film, end - film->time) : 0;
	}

	const uint32_t rest = (_place(film, next) + entries[next].size - read + (SECTOR_SIZE - 1)) / SECTOR_SIZE;
	const uint32_t cut = (rest * DRIVE_SECTOR_US / SECOND_MS) + DRIVE_RESERVE_MS;

	return (ahead > cut) ? ahead - cut : 0;
}

/* The most _client_ahead() gives, about: what the CD block and the ring hold, at the file's mean rate. */
static uint32_t
_ahead_full(const codec_film_t *film)
{
	uint32_t last = film->header->count;

	while (last != 0 && _is_sound(&_entries(film)[last - 1])) {
		last--;
	}
	if (last == 0) {
		return 0;
	}

	const codec_film_entry_t * const entry = &_entries(film)[last - 1];
	const uint32_t ms = (uint32_t)(((uint64_t)_time_ms(film, _time(entry) + entry->duration) *
	    ((SECTORS_AHEAD * SECTOR_SIZE) + film->ring_size)) / film->size);

	return (ms > DRIVE_RESERVE_MS) ? ms - DRIVE_RESERVE_MS : 0;
}

/* The sectors an update takes. */
static uint32_t
_takes(const codec_film_t *film)
{
	if (film->state == CODEC_FILM_READING) {
		return START_SECTORS;
	}

	const uint32_t oldest = _oldest(film);

	if (oldest != NO_PLACE && (int32_t)(film->origin + film->put - oldest) < (int32_t)(film->ring_size / 2)) {
		return REFILL_SECTORS;
	}
	return UPDATE_SECTORS;
}

/* The drive's sequence from the oldest byte needed: the ring begins there. */
static void
_read_from_here(codec_film_t *film)
{
	const uint32_t oldest = _oldest(film);
	const uint32_t sector = ((oldest != NO_PLACE) ? oldest : film->header->size) / SECTOR_SIZE;

	film->origin = sector * SECTOR_SIZE;
	film->put = 0;
	if (_player.drive.active) {
		__drive_client_hold(&_player.drive);
		__drive_client_seek(&_player.drive, sector);
		return;
	}
	_player.drive.owner = film;
	_player.drive.partition = CODEC_STREAM_PARTITION;
	_player.drive.ahead_max = SECTORS_AHEAD;
	_player.drive.low = SECTORS_LOW;
	_player.drive.fad = film->fad;
	_player.drive.file_sectors = (film->size + (SECTOR_SIZE - 1)) / SECTOR_SIZE;
	_player.drive.weight = 1;
	_player.drive.next = _client_next;
	_player.drive.room = _client_room;
	_player.drive.taken = _client_taken;
	_player.drive.underruns = _client_underruns;
	_player.drive.ahead = _client_ahead;
	_player.drive.ahead_full = _ahead_full(film);
	__drive_client_start(&_player.drive, sector);
}

/* ---------- The sound ---------- */

static bool
_sound_written(const codec_film_t *film)
{
	return film->sound >= film->header->count;
}

/* The program calls scsp_sound_init() again: the ring's sound RAM isn't ours any more, and the movie goes on silent. */
static void
_sound_lost(void)
{
	if (_player.film != NULL && _player.film->sounding) {
		codec_film_t * const film = _player.film;

		(void)scsp_sound_feed_stop(&_player.feed);
		film->sounding = false;
	}
	_player.feed.address = 0;
}

static void
_sound_stop(void)
{
	/* The driver takes its commands at once: with the queue full, it's a moment until there is room. */
	while (scsp_sound_feed_stop(&_player.feed) == SCSP_SOUND_ERROR_QUEUE_FULL) {
		scsp_sound_sync();
	}
}

/* Opens the sound's ring for a play. False when the movie has no sound this plays, or there is nothing to play it. */
static bool
_sound_open(const codec_film_t *film)
{
	const codec_film_header_t * const header = film->header;

	if (header->channels == 0 || header->channels > CHANNELS_MAX || header->compression != 0 ||
	    (header->sample_bits != 8 && header->sample_bits != 16) || header->sample_rate < SCSP_RATE_MIN ||
	    header->sample_rate > SCSP_RATE || film->speed != CODEC_FILM_SPEED_NORMAL || !scsp_sound_loaded()) {
		return false;
	}
	if (_player.feed.address == 0) {
		if (scsp_sound_feed_alloc(&_player.feed, CHANNELS_MAX, CODEC_FILM_SOUND_BLOCKS) != SCSP_SOUND_OK) {
			_player.feed.address = 0;
			return false;
		}
		__drive_sound_lost_add(_sound_lost);
	}
	for (uint32_t i = 0; scsp_sound_feed_open(&_player.feed, film->slot, header->channels) != SCSP_SOUND_OK; i++) {
		if (i != 0) {
			return false;
		}
		scsp_sound_sync();
	}
	return true;
}

/* A copy of a channel's samples, big-endian and signed in both widths, from bytes of any alignment. */
static void
_samples_copy(int16_t *to, const uint8_t *from, uint32_t count, bool wide)
{
	for (uint32_t i = 0; i < count; i++) {
		to[i] = (int16_t)(wide ? (((uint32_t)from[2 * i] << 8) | from[(2 * i) + 1]) : ((uint32_t)from[i] << 8));
	}
}

/* What is read of the sound, to the driver, as much as there is room for. An entry has the first channel's samples and
 * then the second's. */
static void
_sound_write(codec_film_t *film)
{
	const codec_film_header_t * const header = film->header;
	const bool wide = header->sample_bits == 16;
	const uint32_t bytes = header->sample_bits / 8;
	const int16_t * const samples[CHANNELS_MAX] = { _samples[0], _samples[1] };

	while (!_sound_written(film)) {
		const codec_film_entry_t * const entry = &_entries(film)[film->sound];
		const uint32_t count = entry->size / _sample_size(film);
		const uint32_t place = _place(film, film->sound);

		if (film->sound_done >= count) {
			film->sound = _next(film, film->sound + 1, true);
			film->sound_done = 0;
			continue;
		}
		if (!_have(film, place, entry->size)) {
			return;
		}

		uint32_t some = scsp_sound_feed_room_get(&_player.feed);

		some = (some < COPY_SAMPLES) ? some : COPY_SAMPLES;
		some = (some < count - film->sound_done) ? some : count - film->sound_done;
		if (some == 0) {
			return;
		}
		for (uint32_t c = 0; c < header->channels; c++) {
			const uint32_t from = place + (((c * count) + film->sound_done) * bytes);

			_samples_copy(_samples[c], _bytes(film, from, some * bytes), some, wide);
		}
		some = scsp_sound_feed_write(&_player.feed, samples, some);
		if (some == 0) {
			return;
		}
		film->sound_done += some;
		film->written += some;
	}
}

/* The place in the movie of a sample: its entry and what is before it there. */
static void
_sound_seek(codec_film_t *film, uint32_t sample)
{
	film->written_first = sample;
	film->sound = _next(film, 0, true);
	while (!_sound_written(film)) {
		const uint32_t count = _entries(film)[film->sound].size / _sample_size(film);

		if (sample < count) {
			break;
		}
		sample -= count;
		film->sound = _next(film, film->sound + 1, true);
	}
	film->sound_done = _sound_written(film) ? 0 : sample;
}

/* ---------- The clock ---------- */

static uint32_t
_field_us(void)
{
	return (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) ? FIELD_US_PAL : FIELD_US_NTSC;
}

/* The slot's position: the driver says which block it is in, and the vertical blanks place it in it. */
static void
_sound_clock(codec_film_t *film)
{
	const uint32_t rate = film->header->sample_rate;
	const uint16_t entered = scsp_sound_feed_entered_get(&_player.feed);

	film->blocks += (uint16_t)(entered - film->entered);
	film->entered = entered;

	const uint32_t low = film->blocks * BLOCK_SAMPLES;
	uint32_t slot = (uint32_t)((film->us * rate) / SECOND_US);

	if (slot < low || slot >= low + BLOCK_SAMPLES) {
		slot = (slot < low) ? low : (low + BLOCK_SAMPLES - 1);
		film->us = ((uint64_t)slot * SECOND_US) / rate;
	}

	/* What the ring had of silence after running dry isn't the movie's. */
	const uint32_t silence = (((uint32_t)_player.feed.block * BLOCK_SAMPLES) + _player.feed.offset - film->written) &
	    POSITION_MASK;
	uint32_t position = (slot > silence) ? slot - silence : 0;

	/* Past what is written there is nothing to hear, and the movie waits; past the sound's end it goes on. */
	if (position > film->written && !_sound_written(film)) {
		position = film->written;
	}
	if (position > film->position) {
		film->position = position;
	}
	film->time = (uint32_t)(((uint64_t)(film->written_first + film->position) * film->header->time_scale) / rate);
}

static void
_clock(codec_film_t *film)
{
	const uint32_t vblanks = _vblanks;
	const uint32_t passed = vblanks - film->vblanks;

	film->vblanks = vblanks;
	if (film->state != CODEC_FILM_PLAYING) {
		return;
	}
	if (film->sounding) {
		film->us += (uint64_t)passed * _field_us();
		_sound_clock(film);
		return;
	}
	film->us += ((uint64_t)passed * _field_us() * film->speed) / CODEC_FILM_SPEED_NORMAL;
	film->time = (uint32_t)((film->us * film->header->time_scale) / SECOND_US);
}

/* ---------- The picture ---------- */

static void
_picture(codec_film_t *film)
{
	const codec_film_entry_t * const entries = _entries(film);
	const uint32_t count = film->header->count;

	if (film->ready || film->picture >= count) {
		return;
	}

	/* Late, and the next picture is a key one that is late too, by LATE_PICTURES: this one is left out. SGL's player
	 * does so at a speed of 65536 (spec/sgl/records/cpk.txt: pictures 11 and 23 of a movie with a key one every 12), and
	 * not at 4096, where the key one's time has only begun. //? How late SGL's must be isn't measured. */
	const uint32_t after = _next(film, film->picture + 1, false);

	if (film->state == CODEC_FILM_PLAYING && after < count && _is_key(&entries[after]) &&
	    film->time >= _time(&entries[after]) + (LATE_PICTURES * entries[after].duration)) {
		film->picture = after;
	}

	const codec_film_entry_t * const entry = &entries[film->picture];
	const uint32_t place = _place(film, film->picture);

	if (!_have(film, place, entry->size)) {
		if (film->state == CODEC_FILM_PLAYING && film->time >= _time(entry)) {
			_player.waits++;
		}
		return;
	}

	/* A picture this doesn't decode is shown as it is: the movie's time goes on. */
	if (film->to != NULL) {
		(void)codec_cinepak_decode(&film->decoder, _bytes(film, place, entry->size), entry->size, film->to,
		    film->line_bytes, film->header->width, film->header->height);
	}
	film->ready = true;
	film->ready_time = _time(entry);
	film->ready_end = film->ready_time + entry->duration;
	film->ready_key = _is_key(entry);
	film->picture = _next(film, film->picture + 1, false);
}

/* The pictures while the program is in another read, where it shows none: one whose time has passed gives its place to
 * the next, so the ring moves and the one that is ready when the read returns is in time. With the pictures still, the
 * ring stayed full of theirs, and the sound ran out with sectors in the CD block (#1024, as video_play.c's in #1022).
 * The key picture a pause waits for stays: the program must show it. */
static void
_picture_follow(codec_film_t *film)
{
	if (film->ready && film->picture < film->header->count && film->time >= film->ready_end &&
	    !(film->pause_key && film->ready_key)) {
		film->ready = false;
	}
	_picture(film);
}

/* ---------- The calls ---------- */

/* What plays stops: the sound and the drive are given back. */
static void
_end(codec_film_t *film, codec_film_state_t state)
{
	if (_player.film == film) {
		if (_player.drive.active) {
			__drive_client_hold(&_player.drive);
		}
		if (film->sounding) {
			_sound_stop();
			film->sounding = false;
		}
		if (_player.drive.active) {
			__drive_client_stop(&_player.drive);
		}
		_player.film = NULL;
	}
	film->state = (uint8_t)state;
}

/* Another read of the program's, or its long work, while the movie plays: the drive, the sound and the pictures go
 * on. */
static void
_work(void)
{
	codec_film_t * const film = _player.film;

	if (film == NULL || !_player.drive.active) {
		return;
	}
	_clock(film);
	_player.drive.reads.takes = _takes(film);
	__drive_step(false);
	if (film->sounding) {
		_sound_write(film);
	}
	if (film->state == CODEC_FILM_PLAYING) {
		_picture_follow(film);
	}
	__drive_take_allow(true);
	__drive_finish();
}

/* The header, in place at the buffer's start: what this plays, with its entries one after another in the file. */
static bool
_header_good(const codec_film_t *film, const codec_film_header_t *header, uint32_t *largest)
{
	const codec_film_entry_t * const entries = (const codec_film_entry_t *)(const void *)(header + 1);
	const uint32_t room = film->size - header->size;
	uint32_t end = 0;

	*largest = 0;
	for (uint32_t i = 0; i < header->count; i++) {
		if (entries[i].offset < end || entries[i].size > room || entries[i].offset > room - entries[i].size) {
			return false;
		}
		end = entries[i].offset + entries[i].size;
		*largest = (entries[i].size > *largest) ? entries[i].size : *largest;
	}
	return true;
}

void
codec_film_open(codec_film_t *film, fad_t fad, uint32_t size, void *buffer, uint32_t buffer_size, void *codebooks,
    uint8_t strips)
{
	(void)memset(film, 0, sizeof(*film));
	film->fad = fad;
	film->size = size;
	film->buffer = buffer;
	film->buffer_size = buffer_size;
	film->codebooks = codebooks;
	film->strips = strips;
	film->pixels = CODEC_CINEPAK_RGB555;
	film->speed = CODEC_FILM_SPEED_NORMAL;
}

uint32_t
codec_film_header_read(codec_film_t *film)
{
	if (_player.film == film || film->size < sizeof(codec_film_header_t) || film->size > FILE_SIZE_MAX ||
	    film->buffer_size < SECTOR_SIZE) {
		return 0;
	}

	const codec_film_header_t * const header = (const codec_film_header_t *)(const void *)film->buffer;

	film->header = NULL;
	if (cd_block_sectors_read(film->fad, film->buffer, SECTOR_SIZE) != 0) {
		return 0;
	}
	if (header->magic != MAGIC_FILM || header->table_id[0] != MAGIC_TABLE || header->codec != CODEC_CINEPAK ||
	    header->time_scale == 0 || header->size < sizeof(*header) || header->size >= film->size ||
	    header->size > film->buffer_size ||
	    header->count > (header->size - sizeof(*header)) / sizeof(codec_film_entry_t)) {
		return 0;
	}

	const uint32_t read = (header->size + (SECTOR_SIZE - 1)) & ~(SECTOR_SIZE - 1);

	if (read > film->buffer_size) {
		return 0;
	}
	if (read > SECTOR_SIZE && cd_block_sectors_read(film->fad + 1, &film->buffer[SECTOR_SIZE], read - SECTOR_SIZE) != 0) {
		return 0;
	}

	uint32_t largest;

	if (!_header_good(film, header, &largest)) {
		return 0;
	}

	/* After the header, the ring, whole sectors, and what a picture that crosses its end needs. */
	const uint32_t kept = ALIGN(header->size);
	const uint32_t tail = ALIGN(largest);

	if (kept > film->buffer_size) {
		return 0;
	}

	const uint32_t room = film->buffer_size - kept;

	if (room < tail || ((room - tail) & ~(SECTOR_SIZE - 1)) < tail + RING_SPARE) {
		return 0;
	}
	film->ring = &film->buffer[kept];
	film->ring_size = (room - tail) & ~(SECTOR_SIZE - 1);
	film->header = header;
	return read;
}

void
codec_film_pixels_set(codec_film_t *film, codec_cinepak_pixels_t pixels)
{
	film->pixels = (uint8_t)pixels;
}

/* The movie's pictures in an output. The height goes as it is, not rounded up to whole blocks: the decoder writes
 * nothing past the header's size. */
static bool
_fits(const codec_film_t *film, uint32_t line_bytes, uint32_t lines)
{
	return film->header->height <= lines && film->header->width <= line_bytes / film->pixels;
}

bool
codec_film_output_set(codec_film_t *film, void *to, uint32_t line_bytes, uint32_t lines)
{
	if (to != NULL && film->header != NULL && !_fits(film, line_bytes, lines)) {
		return false;
	}
	film->to = to;
	film->line_bytes = line_bytes;
	film->lines = lines;
	return true;
}

void
codec_film_level_set(codec_film_t *film, uint8_t level, uint8_t pan)
{
	film->level = level;
	film->pan = pan;
	if (_player.film != film || !film->sounding || film->state != CODEC_FILM_PLAYING) {
		return;
	}
	if (film->header->channels == 1) {
		(void)scsp_sound_level_set(film->slot, level, pan);
		return;
	}
	(void)scsp_sound_level_set(film->slot, level, SCSP_SOUND_FEED_PAN_LEFT);
	(void)scsp_sound_level_set((uint8_t)(film->slot + 1), level, SCSP_SOUND_FEED_PAN_RIGHT);
}

bool
codec_film_speed_set(codec_film_t *film, uint32_t speed)
{
	speed = (speed == 0) ? CODEC_FILM_SPEED_NORMAL : speed;
	if (film->sounding && speed != film->speed) {
		return false;
	}
	film->speed = speed;
	return true;
}

void
codec_film_start(codec_film_t *film)
{
	if (_player.film != NULL) {
		_end(_player.film, CODEC_FILM_ENDED);
	}
	film->time = 0;
	film->us = 0;
	film->ready = false;
	film->ready_time = 0;
	film->ready_end = 0;
	film->pause_key = false;
	film->state = CODEC_FILM_STARTING;
}

void
codec_film_stop(codec_film_t *film)
{
	film->time = codec_film_time_get(film);
	_end(film, CODEC_FILM_ENDED);
}

/* A play's start, or its first update after a pause with sound: from the picture and the sample it goes on with. */
static void
_begin(codec_film_t *film, uint32_t sample)
{
	film->written = 0;
	film->position = 0;
	film->blocks = 0;
	film->entered = 0;
	film->sounding = _sound_open(film);
	if (film->sounding) {
		/* The slot's own time, from 0. */
		film->us = 0;
		_sound_seek(film, sample);
	}
	_read_from_here(film);
	film->state = CODEC_FILM_READING;
}

static void
_start(codec_film_t *film)
{
	/* The header may have come after the output was set, or the pixels' kind have changed. */
	if ((film->header == NULL && codec_film_header_read(film) == 0) ||
	    (film->to != NULL && !_fits(film, film->line_bytes, film->lines)) || cd_read_busy() ||
	    !__drive_client_set(&_owner, 0, &_player.drive)) {
		_end(film, CODEC_FILM_FAILED);
		return;
	}
	_player.film = film;
	codec_cinepak_init(&film->decoder, film->codebooks, film->strips, (codec_cinepak_pixels_t)film->pixels);
	film->picture = _next(film, 0, false);
	_begin(film, 0);
}

/* The first picture decoded and enough read after it: the sound and the clock start. */
static void
_play(codec_film_t *film)
{
	const bool room = _client_room(&_player.drive) != NULL;
	const bool more = room && (film->origin + film->put) < film->size;

	if (!film->ready && film->picture < film->header->count) {
		return;
	}
	if (more && film->put < START_SECTORS * SECTOR_SIZE) {
		return;
	}
	if (film->sounding) {
		if (more && !_sound_written(film) &&
		    scsp_sound_feed_ahead_get(&_player.feed) < SOUND_START_BLOCKS * BLOCK_SAMPLES) {
			return;
		}

		scsp_sound_play_t play = { .level = film->level, .pan = film->pan };

		__qoa_feed_pitch(film->header->sample_rate, &play);
		/* A ring not yet clear, or the driver's queue full, is tried at the next update. */
		if (scsp_sound_feed_start(&_player.feed, &play) != SCSP_SOUND_OK) {
			return;
		}
		scsp_sound_sync();
	}
	film->state = CODEC_FILM_PLAYING;
}

bool
codec_film_pause(codec_film_t *film, codec_film_pause_t pause)
{
	if (_player.film != film) {
		return false;
	}
	switch (pause) {
	case CODEC_FILM_PAUSE_KEY:
		film->pause_key = true;
		return true;
	case CODEC_FILM_PAUSE_NOW:
		if (film->state == CODEC_FILM_PLAYING) {
			_clock(film);
			if (film->sounding) {
				__drive_client_hold(&_player.drive);
				_sound_stop();
			}
			film->state = CODEC_FILM_PAUSED;
		} else if (film->state != CODEC_FILM_PAUSED) {
			/* Before the first picture there is nothing to pause: after it. */
			film->pause_key = true;
		}
		return true;
	case CODEC_FILM_PAUSE_OFF:
	default:
		film->pause_key = false;
		if (film->state == CODEC_FILM_PAUSED) {
			film->vblanks = _vblanks;
			if (film->sounding) {
				_begin(film, film->written_first + film->position);
			} else {
				film->state = CODEC_FILM_PLAYING;
			}
		}
		return true;
	}
}

void
codec_film_update(codec_film_t *film)
{
	if (film->state == CODEC_FILM_STARTING) {
		film->vblanks = _vblanks;
		_start(film);
		return;
	}
	if (_player.film != film || (film->state == CODEC_FILM_PAUSED && film->sounding)) {
		return;
	}

	_clock(film);
	__drive_client_tick(&_player.drive);
	_player.drive.reads.takes = _takes(film);
	__drive_step(false);
	if (film->sounding) {
		_sound_write(film);
	}
	_picture(film);
	__drive_take_allow(true);
	__drive_finish();

	if (film->state == CODEC_FILM_READING) {
		_play(film);
		return;
	}

	/* The end: every picture shown and its time passed, and the sound with them. */
	if (film->state == CODEC_FILM_PLAYING && !film->ready && film->picture >= film->header->count &&
	    film->time >= film->ready_end &&
	    (!film->sounding || (_sound_written(film) && film->position >= film->written))) {
		film->time = film->ready_end;
		_end(film, CODEC_FILM_ENDED);
	}
}

void
codec_film_vblank_in(void)
{
	_vblanks++;
}

bool
codec_film_picture_due(const codec_film_t *film)
{
	/* Not in the update the play starts in: from the clock's first vertical blank on. */
	return film->state == CODEC_FILM_PLAYING && film->ready && film->us != 0 && film->time >= film->ready_time;
}

void
codec_film_picture_done(codec_film_t *film)
{
	if (!film->ready) {
		return;
	}
	film->ready = false;
	if (film->pause_key && film->ready_key) {
		film->pause_key = false;
		(void)codec_film_pause(film, CODEC_FILM_PAUSE_NOW);
	}
}

uint32_t
codec_film_time_get(const codec_film_t *film)
{
	return (film->state == CODEC_FILM_ENDED || film->time < film->ready_end) ? film->time : film->ready_end;
}

codec_film_state_t
codec_film_state_get(const codec_film_t *film)
{
	return (codec_film_state_t)film->state;
}
