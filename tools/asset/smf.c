/**
 *    Name:         smf.c
 *    Description:  Reads a Standard MIDI File into one list of events in time order (#107), for satasset's song
 *                  format (song.c).
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Written from the Standard MIDI File 1.0 specification; no other reader's code was read.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include "smf.h"

#define MTHD_ID "MThd"
// The header chunk's id and length, before its fields.
#define MTHD_HEADER_END 8
#define MTRK_ID "MTrk"
#define MTHD_MIN_LEN 6
#define CHUNK_HEADER_SIZE 8
#define VLQ_MAX_BYTES 4
#define META_TEMPO 0x51
#define META_END_OF_TRACK 0x2F
#define SYSEX_F0 0xF0
#define SYSEX_F7 0xF7
#define STATUS_META 0xFF
#define CHANNEL_STATUS_MIN 0x80
#define CHANNEL_STATUS_MAX 0xEF
#define DATA_BYTE_MAX 0x80
#define CHANNEL_MASK 0x0F

static void
die_memory(void)
{
	fprintf(stderr, "satasset: out of memory\n");
	exit(1);
}

static int
fail_input(const char *path, const char *fmt, ...)
{
	va_list ap;
	fprintf(stderr, "satasset: %s: ", path);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fprintf(stderr, "\n");
	return 1;
}

static int
read_u16(const uint8_t *buf, size_t size, size_t *pos)
{
	if (*pos + 2 > size) {
		return -1;
	}
	uint16_t v = (uint16_t)((buf[*pos] << 8) | buf[*pos + 1]);
	*pos += 2;
	return v;
}

static int
read_u32(const uint8_t *buf, size_t size, size_t *pos)
{
	if (*pos + 4 > size) {
		return -1;
	}
	uint32_t v = (uint32_t)buf[*pos] << 24 | (uint32_t)buf[*pos + 1] << 16 | (uint32_t)buf[*pos + 2] << 8 | (uint32_t)buf[*pos + 3];
	*pos += 4;
	return v;
}

static int
read_vlq(const uint8_t *buf, size_t size, size_t *pos)
{
	uint32_t value = 0;
	int bytes = 0;
	while (bytes < VLQ_MAX_BYTES) {
		if (*pos >= size) {
			return -1;
		}
		uint8_t b = buf[(*pos)++];
		value = (value << 7) | (b & 0x7F);
		bytes++;
		if (!(b & 0x80)) {
			return value;
		}
	}
	return -1;
}

static int
cmp_events(const void *a, const void *b)
{
	const SmfEvent *ea = (const SmfEvent *)a;
	const SmfEvent *eb = (const SmfEvent *)b;
	if (ea->tick < eb->tick) {
		return -1;
	}
	if (ea->tick > eb->tick) {
		return 1;
	}
	if (ea->track < eb->track) {
		return -1;
	}
	if (ea->track > eb->track) {
		return 1;
	}
	return 0;
}

// A bottom-up merge sort by cmp_events: stable, where qsort isn't. Returns 1 when out of memory.
static int
sort_events(SmfEvent *events, size_t count)
{
	SmfEvent *tmp = malloc((count ? count : 1) * sizeof(SmfEvent));
	if (!tmp) {
		return 1;
	}
	for (size_t width = 1; width < count; width *= 2) {
		for (size_t lo = 0; lo < count; lo += 2 * width) {
			size_t mid = lo + width < count ? lo + width : count;
			size_t hi = lo + 2 * width < count ? lo + 2 * width : count;
			size_t i = lo, j = mid, k = lo;
			while (i < mid && j < hi) {
				tmp[k++] = (cmp_events(&events[j], &events[i]) < 0) ? events[j++] : events[i++];
			}
			while (i < mid) {
				tmp[k++] = events[i++];
			}
			while (j < hi) {
				tmp[k++] = events[j++];
			}
		}
		memcpy(events, tmp, count * sizeof(SmfEvent));
	}
	free(tmp);
	return 0;
}


static void
free_smf(Smf *smf)
{
	free(smf->events);
	memset(smf, 0, sizeof(*smf));
}

int
smf_read(const char *path, const uint8_t *buf, size_t size, Smf *smf)
{
	size_t pos = 0;
	uint16_t format;
	uint16_t tracks;
	uint16_t ppq;
	SmfEvent *events = NULL;
	size_t count = 0;
	size_t cap = 0;
	uint32_t skipped_sysex = 0;
	uint32_t skipped_meta = 0;
	uint16_t mtrk_count = 0;
	int ok = 1;

	memset(smf, 0, sizeof(*smf));

	if (size < 12) {
		ok = fail_input(path, "not a Standard MIDI File (no MThd)");
		goto out;
	}
	if (memcmp(buf, MTHD_ID, 4) != 0) {
		ok = fail_input(path, "not a Standard MIDI File (no MThd)");
		goto out;
	}
	pos = 4;
	int len = read_u32(buf, size, &pos);
	if (len < MTHD_MIN_LEN) {
		ok = fail_input(path, "not a Standard MIDI File (no MThd)");
		goto out;
	}
	format = (uint16_t)read_u16(buf, size, &pos);
	tracks = (uint16_t)read_u16(buf, size, &pos);
	ppq = (uint16_t)read_u16(buf, size, &pos);
	// The header's length may hold more than its three words: read past the rest (SMF 1.0).
	pos = MTHD_HEADER_END + (size_t)len;

	if (format > 1) {
		ok = fail_input(path, "format %d: only 0 and 1 are read", (int)format);
		goto out;
	}
	if (ppq & 0x8000) {
		ok = fail_input(path, "SMPTE division: only ticks per quarter note are read");
		goto out;
	}
	if (ppq == 0) {
		ok = fail_input(path, "division 0");
		goto out;
	}

	while (pos < size) {
		if (pos + CHUNK_HEADER_SIZE > size) {
			ok = fail_input(path, "chunk at %zu runs past the file", pos);
			goto out;
		}
		const uint8_t *id = buf + pos;
		pos += 4;
		int chunk_len = read_u32(buf, size, &pos);
		if (chunk_len < 0) {
			ok = fail_input(path, "chunk at %zu runs past the file", pos - CHUNK_HEADER_SIZE);
			goto out;
		}
		size_t chunk_start = pos;
		size_t chunk_end = chunk_start + (size_t)chunk_len;
		if (chunk_end > size) {
			ok = fail_input(path, "chunk at %zu runs past the file", pos - CHUNK_HEADER_SIZE);
			goto out;
		}
		if (memcmp(id, MTRK_ID, 4) != 0) {
			pos = chunk_end;
			continue;
		}

		uint16_t track_idx = mtrk_count;
		mtrk_count++;

		uint32_t tick = 0;
		uint8_t running_status = 0;
		int has_running = 0;
		int ended = 0;

		while (pos < chunk_end && !ended) {
			int delta = read_vlq(buf, size, &pos);
			if (delta < 0) {
				ok = fail_input(path, "track %d: event cut short at tick %u", (int)track_idx, (unsigned)tick);
				goto out;
			}
			tick += (uint32_t)delta;

			if (pos >= chunk_end) {
				ok = fail_input(path, "track %d: event cut short at tick %u", (int)track_idx, (unsigned)tick);
				goto out;
			}

			uint8_t status = buf[pos];

			if (status == STATUS_META) {
				pos++;
				int meta_type = read_vlq(buf, size, &pos);
				if (meta_type < 0) {
					ok = fail_input(path, "track %d: event cut short at tick %u", (int)track_idx, (unsigned)tick);
					goto out;
				}
				int meta_len = read_vlq(buf, size, &pos);
				if (meta_len < 0) {
					ok = fail_input(path, "track %d: event cut short at tick %u", (int)track_idx, (unsigned)tick);
					goto out;
				}
				if (pos + (size_t)meta_len > chunk_end) {
					ok = fail_input(path, "track %d: event cut short at tick %u", (int)track_idx, (unsigned)tick);
					goto out;
				}

				if (meta_type == META_TEMPO && meta_len == 3) {
					if (count == cap) {
						size_t new_cap = cap ? cap * 2 : 64;
						SmfEvent *new_events = realloc(events, new_cap * sizeof(SmfEvent));
						if (!new_events) {
							die_memory();
						}
						events = new_events;
						cap = new_cap;
					}
					SmfEvent *e = &events[count];
					e->tick = tick;
					e->track = track_idx;
					e->kind = SMF_TEMPO;
					e->channel = 0;
					e->data1 = 0;
					e->data2 = 0;
					e->value = (uint32_t)buf[pos] << 16 | (uint32_t)buf[pos + 1] << 8 | (uint32_t)buf[pos + 2];
					count++;
				} else if (meta_type == META_END_OF_TRACK) {
					if (count == cap) {
						size_t new_cap = cap ? cap * 2 : 64;
						SmfEvent *new_events = realloc(events, new_cap * sizeof(SmfEvent));
						if (!new_events) {
							die_memory();
						}
						events = new_events;
						cap = new_cap;
					}
					SmfEvent *e = &events[count];
					e->tick = tick;
					e->track = track_idx;
					e->kind = SMF_END_OF_TRACK;
					e->channel = 0;
					e->data1 = 0;
					e->data2 = 0;
					e->value = 0;
					count++;
					ended = 1;
				} else {
					skipped_meta++;
				}
				pos += (size_t)meta_len;
				has_running = 0;
				running_status = 0;
				continue;
			}

			if (status == SYSEX_F0 || status == SYSEX_F7) {
				pos++;
				int sysex_len = read_vlq(buf, size, &pos);
				if (sysex_len < 0) {
					ok = fail_input(path, "track %d: event cut short at tick %u", (int)track_idx, (unsigned)tick);
					goto out;
				}
				if (pos + (size_t)sysex_len > chunk_end) {
					ok = fail_input(path, "track %d: event cut short at tick %u", (int)track_idx, (unsigned)tick);
					goto out;
				}
				pos += (size_t)sysex_len;
				skipped_sysex++;
				has_running = 0;
				running_status = 0;
				continue;
			}

			if (status >= CHANNEL_STATUS_MIN && status <= CHANNEL_STATUS_MAX) {
				pos++;
				has_running = 1;
				running_status = status;
			} else if (status < DATA_BYTE_MAX) {
				if (!has_running) {
					ok = fail_input(path, "track %d: a data byte at tick %u with no running status", (int)track_idx, (unsigned)tick);
					goto out;
				}
				status = running_status;
			} else {
				ok = fail_input(path, "track %d: status 0x%02X at tick %u", (int)track_idx, (int)status, (unsigned)tick);
				goto out;
			}

			uint8_t cmd = status & 0xF0;
			uint8_t channel = status & CHANNEL_MASK;

			if (cmd == 0x80 || cmd == 0x90) {
				if (pos + 2 > chunk_end) {
					ok = fail_input(path, "track %d: event cut short at tick %u", (int)track_idx, (unsigned)tick);
					goto out;
				}
				uint8_t key = buf[pos];
				uint8_t vel = buf[pos + 1];
				pos += 2;

				if (count == cap) {
					size_t new_cap = cap ? cap * 2 : 64;
					SmfEvent *new_events = realloc(events, new_cap * sizeof(SmfEvent));
					if (!new_events) {
						die_memory();
					}
					events = new_events;
					cap = new_cap;
				}
				SmfEvent *e = &events[count];
				e->tick = tick;
				e->track = track_idx;
				e->channel = channel;
				e->data1 = key;
				e->data2 = vel;
				e->value = 0;

				if (cmd == 0x80) {
					e->kind = SMF_NOTE_OFF;
				} else if (vel == 0) {
					e->kind = SMF_NOTE_OFF;
				} else {
					e->kind = SMF_NOTE_ON;
				}
				count++;
			} else if (cmd == 0xA0 || cmd == 0xB0 || cmd == 0xE0) {
				if (pos + 2 > chunk_end) {
					ok = fail_input(path, "track %d: event cut short at tick %u", (int)track_idx, (unsigned)tick);
					goto out;
				}
				uint8_t d1 = buf[pos];
				uint8_t d2 = buf[pos + 1];
				pos += 2;

				if (count == cap) {
					size_t new_cap = cap ? cap * 2 : 64;
					SmfEvent *new_events = realloc(events, new_cap * sizeof(SmfEvent));
					if (!new_events) {
						die_memory();
					}
					events = new_events;
					cap = new_cap;
				}
				SmfEvent *e = &events[count];
				e->tick = tick;
				e->track = track_idx;
				e->channel = channel;
				e->value = 0;

				if (cmd == 0xA0) {
					e->kind = SMF_OTHER_CHANNEL;
					e->data1 = d1;
					e->data2 = d2;
				} else if (cmd == 0xB0) {
					e->kind = SMF_CONTROL;
					e->data1 = d1;
					e->data2 = d2;
				} else {
					e->kind = SMF_PITCH_BEND;
					e->data1 = 0;
					e->data2 = 0;
					e->value = (uint32_t)d1 | ((uint32_t)d2 << 7);
				}
				count++;
			} else if (cmd == 0xC0 || cmd == 0xD0) {
				if (pos + 1 > chunk_end) {
					ok = fail_input(path, "track %d: event cut short at tick %u", (int)track_idx, (unsigned)tick);
					goto out;
				}
				uint8_t d1 = buf[pos];
				pos += 1;

				if (count == cap) {
					size_t new_cap = cap ? cap * 2 : 64;
					SmfEvent *new_events = realloc(events, new_cap * sizeof(SmfEvent));
					if (!new_events) {
						die_memory();
					}
					events = new_events;
					cap = new_cap;
				}
				SmfEvent *e = &events[count];
				e->tick = tick;
				e->track = track_idx;
				e->channel = channel;
				e->data1 = d1;
				e->value = 0;

				if (cmd == 0xC0) {
					e->kind = SMF_PROGRAM;
					e->data2 = 0;
				} else {
					e->kind = SMF_OTHER_CHANNEL;
					e->data2 = 0;
				}
				count++;
			} else {
				ok = fail_input(path, "track %d: status 0x%02X at tick %u", (int)track_idx, (int)status, (unsigned)tick);
				goto out;
			}
		}

		if (!ended) {
			ok = fail_input(path, "track %d: no end of track", (int)track_idx);
			goto out;
		}
		// Bytes after the end of track are read past (SMF 1.0: it is the track's last event).
		pos = chunk_end;
	}

	if (mtrk_count != tracks) {
		ok = fail_input(path, "track count mismatch");
		goto out;
	}

	// Stable, so events at the same tick of the same track keep the file's order (qsort's order is unspecified).
	if (sort_events(events, count) != 0) {
		die_memory();
	}

	smf->format = format;
	smf->tracks = tracks;
	smf->ppq = ppq;
	smf->events = events;
	smf->count = count;
	smf->skipped_sysex = skipped_sysex;
	smf->skipped_meta = skipped_meta;
	events = NULL;
	ok = 0;

out:
	if (ok) {
		free(events);
		memset(smf, 0, sizeof(*smf));
	}
	return ok;
}

void
smf_free(Smf *smf)
{
	free_smf(smf);
}
