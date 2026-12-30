/**
 *    Name:         drive.h
 *    Description:  libcodec's own, not installed: a file's sectors read ahead from the disc while the program runs, for
 *                  what plays from it (stream.c, video_play.c, film.c). The CD block's partition, the drive's ranges,
 *                  the update's posted commands, the other reads meanwhile, and the sound driver's one init hook.
 *    Version:      0.3.0
 *    Created:      22-12-2026 (taken out of stream.c, which had it since #17, #487 and #951)
 *    Modified:     29-12-2026 (0.3.0: __drive_shared_set(), #1224);
 *                  24-12-2026 (0.2.1: what film.c's ahead() shares with video_play.c's, #1024);
 *                  24-12-2026 (0.2.0: what a client has ahead, in time, for another read's trips, #1022); 22-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_CODEC_DRIVE_H_
#define _JANUS_CODEC_DRIVE_H_

#include <stdbool.h>
#include <stdint.h>

#include <cd-block.h>

// There is no such sector: the sequence has ended.
#define DRIVE_SECTOR_NONE	UINT32_MAX

// The clients there may be at once: the stream's two sounds (#487), or the video alone.
#define DRIVE_CLIENTS		2

// A sector's time in a read of the console's own drive, its transfer in it: 7.7 ms (#34), where 2x is 6.67.
#define DRIVE_SECTOR_US		7700

// What another read leaves the program for its own work, before the next update, of what a client has ahead: ours, 12
// fields. ahead() leaves it out.
#define DRIVE_RESERVE_MS	200

// What the drive counted for a client, by the names of codec_stream_stats_t's fields, which have the meaning of each.
typedef struct drive_stats {
	uint32_t sectors;
	uint32_t resumed;
	uint32_t read_again;
	uint32_t again_fewer;
	uint32_t again_more;
	uint32_t again_transfer;
	uint32_t again_count;
	uint32_t xfer_error;
	uint32_t xfer_hirq;
	uint32_t xfer_cr[4];
	uint32_t xfer_waits;
	uint32_t xfer_waits_most;
	uint32_t xfer_waits_end;
	uint32_t xfer_ehst_down;
	uint32_t xfer_drdy_up;
} drive_stats_t;

struct drive_client;

// What plays from the disc, a sequence of its file's sectors. The fields down to active are the client's, set before
// drive_client_start(); the rest are the drive's, which the client reads.
typedef struct drive_client {
	// The client's own.
	void *owner;
	// The CD block's filter and partition it is read into, and the sectors there at most and when it asks again.
	uint8_t partition;
	uint32_t ahead_max;
	uint32_t low;
	// The file: its first sector, and how many it has.
	fad_t fad;
	uint32_t file_sectors;
	// How fast it plays, for which of two gets the drive first: the one with the fewer sectors for its weight.
	uint32_t weight;
	// The sector of the sequence after this one (the file's), or DRIVE_SECTOR_NONE.
	uint32_t (*next)(const struct drive_client *client, uint32_t sector);
	// Where the next sector goes, a sector's room, or NULL when there is none.
	uint8_t *(*room)(const struct drive_client *client);
	// A sector went where room() said: the file's sector it was, the WAITs its transfer had and how many came after
	// its data (#821).
	void (*taken)(struct drive_client *client, uint32_t sector, uint32_t waits, uint32_t ends);
	// The times it ran out, for another read that waits for it: it stops waiting when this grows.
	uint32_t (*underruns)(const struct drive_client *client);
	// The milliseconds it plays with what is read, if the drive leaves now and is back reading for it by then, or
	// UINT32_MAX with nothing left to read; and the most ahead() can be. Another read goes to the drive when its trip
	// fits in them (#1022). With ahead NULL it goes when the CD block has low sectors at least.
	uint32_t (*ahead)(const struct drive_client *client);
	uint32_t ahead_full;
	// Whether it is playing: the drive reads for no other.
	bool active;

	// The drive's side. requested, taken and buffered are counts of the sequence's sectors: those asked of the drive,
	// those taken by the client, and those in the partition when it was last looked at. request and take are the file's
	// sectors that come next in each. range and range_count are the last range asked for.
	struct {
		uint32_t requested;
		uint32_t taken;
		uint32_t buffered;
		uint32_t request;
		uint32_t take;
		uint32_t range;
		uint32_t range_count;
		// The updates since the last look, and whether a whole range has come since the start, and so there is as much
		// ahead as there will be.
		uint32_t updates;
		bool filled;
		// What the update under way still has to ask of the CD block: a look, and the sectors to take, which the client
		// sets.
		bool count_due;
		uint32_t takes;
	} reads;

	drive_stats_t stats;
} drive_client_t;

// Who plays: the stream or the video, one of them at a time. work does one turn of its work (its commands and its
// decoding), for another read while it plays; service is its update, the CD block's service hook.
typedef struct drive_owner {
	void (*work)(void);
	void (*service)(void);
} drive_owner_t;

// Takes the drive for owner, with client at index. False when another owner has a client active: nothing changes.
bool __drive_client_set(const drive_owner_t *owner, uint32_t index, drive_client_t *client);

// Whether another owner than this one has a client active, or plays by cd-block/read.h's reads.
bool __drive_busy(const drive_owner_t *owner);

// owner plays by cd-block/read.h's reads, with no client here (#1224), and no other may take the drive; NULL, no more.
void __drive_shared_set(const drive_owner_t *owner);

// The client's sequence begins at first, a sector of its file, with nothing in the CD block: the drive is asked for it,
// and the program's other reads go through the drive from now on. The client is active.
void __drive_client_start(drive_client_t *client, uint32_t first);

// The client's sequence goes on from sector: what is in the CD block is dropped, and asked for again.
void __drive_client_seek(drive_client_t *client, uint32_t sector);

// A sector on its way ends first, and nothing more is asked for the client until drive_client_tick() again.
void __drive_client_hold(drive_client_t *client);

// The client stops: the drive with it, and what it had in the CD block is given back. The client is not active.
void __drive_client_stop(drive_client_t *client);

// Whether any client is active.
bool __drive_active(void);

// At the start of an update: a look at the client's partition is due now and then.
void __drive_client_tick(drive_client_t *client);

// Reads the answer of the posted command that is out, if there is one or wait says to wait for it, and sends the next.
void __drive_step(bool wait);

// Waits for all the update still has to ask, so nothing is out when it returns.
void __drive_finish(void);

// Between two pieces of decoding on this CPU: whether a take started now would be answered before the update ends, and
// whether a command is out.
void __drive_take_allow(bool allow);
bool __drive_pending(void);

// The sound driver's one init hook (scsp_sound_init_hook_set()), for both players: lost is called too from then on.
void __drive_sound_lost_add(void (*lost)(void));

#endif /* !_JANUS_CODEC_DRIVE_H_ */
