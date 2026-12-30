/**
 *    Name:         drive.c
 *    Description:  A file's sectors read ahead from the disc for what plays from it (drive.h): the drive's ranges, the
 *                  update's posted commands to the CD block, the other reads while it plays, and the sound driver's
 *                  init hook. It was stream.c's (#17, #487, #951), and video_play.c (#400) reads the disc with it too.
 *    Version:      0.3.0
 *    Created:      22-12-2026 (taken out of stream.c)
 *    Modified:     29-12-2026 (0.3.0: a stream that reads by cd-block/read.h keeps the drive from the others,
 *                  __drive_shared_set(), #1224);
 *                  25-12-2026 (0.2.2: the waits' ticks by the FRT's divisor, #1055);
 *                  24-12-2026 (0.2.1: a read isn't cut some sectors before its end, #1024);
 *                  24-12-2026 (0.2.0: another read goes to the drive when its trip fits in what the client has ahead,
 *                  and a range cut short goes on to a whole one, #1022);
 *                  24-12-2026 (0.1.3: a third player's hook on the sound driver's init, film.c's, #936);
 *                  23-12-2026 (0.1.2: a read for something else asks again what the block answers WAIT, and its waits
 *                  end, #997);
 *                  23-12-2026 (0.1.1: the sounds go on in a read whose sectors never keep it waiting, #995)
 *    Author:       Sebastian Toyos
 *
 *    A client's sectors in the order they are played make a sequence, which its next() gives. The drive is asked for it
 *    in ranges, each after the one before has all come, and the CD block keeps it in order in the client's partition; so
 *    to know what any sector is, it's enough to count them.
 *
 *    With two clients there is one pickup: the drive reads a range of one of them at a time (_drive.owner), and when it
 *    has all come the client with the least time left of what it has gets the next (_schedule()).
 *
 *    An update's commands to the CD block (the partition's count, and each sector's Get Then Delete Sector Data and
 *    End Data Transfer) are sent before the decoding, which is done in chunks, and each answer is read between two
 *    chunks (#951): the block's time to answer isn't the master's. What is left is waited for at the update's end, so
 *    no command is out when the update returns.
 */

#include <stddef.h>
#include <string.h>

#include <cd-block/read.h>
#include <cpu/frt.h>
#include <fs/cd/cdfs.h>
#include <scsp.h>

#include "drive.h"
#include "stream.h"

#define SECTOR_SIZE		CDFS_SECTOR_SIZE
#define SECTOR_MASK		(SECTOR_SIZE - 1)

// The updates between two looks at a partition, while what it's known to hold is enough: a look is a command (0.38 ms
// on the native).
#define POLL_UPDATES		4
// How long nothing has come before the drive is asked whether it has stopped, in FRT ticks: 100 ms or more, at the
// phi/8 Janus starts the FRT with (3.36 ticks a us at 26.8 MHz); _ticks() makes them fewer at another divisor, as
// libsgl's phi/128 (#1055). FRC's 16 bits count less than the time between two looks when that is over 19.5 ms (312 at
// phi/128), so it's never less than that, and some updates more. A drive that is seeking or reading is left alone however
// long it takes: to ask it again would have it begin again.
#define QUIET_TICKS		336000
// The status's code, under its flags (cd-block_cmds.c).
#define STATUS_CODE_MASK	0x0F
// The times a count of a partition's sectors that went down is asked for before it's believed.
#define POLL_TRIES		3
// The times the drive is asked whether it has stopped, before anything else is asked of it: some 80 ms on the native.
#define HALT_TRIES		200
// The times in a row one sector's Get Then Delete Sector Data is asked again when the block answers it with the WAIT
// flag, before the sector is read again from the disc. A bound of ours, not a figure of the block's: the console's
// CD-R run (#821) answered 0x63 with 0x83 (WAIT and PLAY) on most of the stream's sectors while the drive played, and
// how long the block keeps answering WAIT isn't known; xfer_waits_most records the most it took.
#define TRANSFER_TRIES		16
// How long a read for something else waits for one sector, in FRT ticks: 15 s, cd-block_init.c's SECTOR_FIELDS_MAX. A
// guard against a drive that never gives it, not a time of the hardware. Counted as QUIET_TICKS, so never less.
#define SECTOR_TICKS_MAX	50400000
// The status byte a transfer returns when the block answered a command with the WAIT flag; Janus's CD_STATUS_TIMEOUT
// (0xAA, cd-block_init.c, DRDY never came) has that bit too, so it's told apart by its value.
//? A real status 0xAA (WAIT, PERI and FATAL at once) would read as the timeout; none has been seen.
#define STATUS_TIMEOUT		0xAA
// The CD block's registers read after a failed transfer (xfer_hirq, xfer_cr), offsets from CD_BLOCK() (scu/map.h), as
// cd-block-internal.h has them, which isn't a public header.
#define CD_REG16(off)		(*(volatile uint16_t *)CD_BLOCK(off))
#define CD_HIRQ			0x0008UL
#define CD_CR1			0x0018UL
#define CD_CR2			0x001CUL
#define CD_CR3			0x0020UL
#define CD_CR4			0x0024UL
// HIRQ's DRDY (cd-block-internal.h): up while a transfer's data waits in DTR. A WAIT with it up answered End Data
// Transfer, after the sector's words were read; one with it down answered Get Then Delete Sector Data, before them.
#define HIRQ_DRDY		0x0002U
// HIRQ's EHST (cd-block-internal.h): End Data Transfer sets it once the sector is out of the partition. Down before a
// sector's Get Then Delete Sector Data, the last one's is still to come (xfer_ehst_down, #821).
#define HIRQ_EHST		0x0080U
// again_count's two counts (codec_stream_stats_t): Get Sector Number's count is CR4's, 16 bits.
#define COUNT_SHIFT		16
#define COUNT_MASK		0xFFFFUL

// What another read's trip takes of the console's own drive, for a client that says how long it has (ahead()). The time
// from a Play to its first sector by the distance in sectors: the medians of cd_play 0.1.2 and cd_seek 0.3.0 on a
// pressed disc up to 2,813 (131 to 185 ms) and of cd_play 0.1.0 on a CD-R past that (372 ms at 15,000, 360 at 50,000,
// 702 at 225,011), 16 and 22-12-2026 (cheviman/saturn-chevoz#284). Between two of them, the longer: what is there
// wasn't measured.
#define SEEK_NONE_MS		131
#define SEEK_NEAR_SECTORS	2813
#define SEEK_NEAR_MS		185
#define SEEK_FAR_SECTORS	50000
#define SEEK_FAR_MS		372
#define SEEK_MOST_MS		702
// The times at one distance differ by up to this much (the same runs).
#define SEEK_SPREAD_MS		70
// The sectors read in that time: a read isn't cut for its last ones when they are no more than these. A trip counts
// the spread twice, and when they come the CD block's room has the read's first ones back, already taken. 128 sectors
// beside a movie's 73 went as 127 and, a trip after, 1 (#1024).
#define SPREAD_SECTORS		(SEEK_SPREAD_MS * 1000 / DRIVE_SECTOR_US)
// The sectors the CD block's RAM holds, in all its partitions (stream.h).
#define BLOCK_SECTORS		200
// The room in a client's partition for which it's worth asking for more while another read waits: a Play for less would
// spend its time on the way.
#define FILL_SECTORS		32

// The filter and partition of the other reads: cd_block_sector_read()'s.
#define READ_PARTITION		0

// The players that may add a hook on the sound driver's init.
#define LOST_HOOKS		3

// The command the update has out, or none.
typedef enum command {
	COMMAND_NONE,
	// Get Sector Number.
	COMMAND_COUNT,
	// Get Then Delete Sector Data.
	COMMAND_TAKE,
	// End Data Transfer.
	COMMAND_END
} command_t;

static drive_client_t *_clients[DRIVE_CLIENTS];
static const drive_owner_t *_owner;
// Who plays by cd-block/read.h's reads, with no client here (#1224), or NULL.
static const drive_owner_t *_shared;

// The drive: the client whose range it was left reading, and nothing done here has taken it away; FRC at that
// client's last look, and the ticks since something came.
static struct {
	drive_client_t *owner;
	uint16_t looked;
	uint32_t quiet;
} _drive;

// The update's command that is out: whose, and the WAITs of the sector being taken, those after its data apart; and
// whether a take may be started now: not once the work left is too short for its two answers.
static struct {
	command_t sent;
	drive_client_t *client;
	uint32_t waits;
	uint32_t ends;
	bool no_take;
} _cd;

// Whether another read waits for the clients to have more ahead: those with ahead() ask for all they have room for.
static bool _filling;

// Where the last sector of another read left the drive, or 0 since it read for a client: a read that goes on from there
// has no way to go.
static fad_t _left_at;

static void (*_lost[LOST_HOOKS])(void);

static int _read(fad_t fad, void *output_buffer, uint32_t length);

bool
__drive_active(void)
{
	for (uint32_t i = 0; i < DRIVE_CLIENTS; i++) {
		if (_clients[i] != NULL && _clients[i]->active) {
			return true;
		}
	}
	return false;
}

bool
__drive_busy(const drive_owner_t *owner)
{
	return (_owner != owner && __drive_active()) || (_shared != NULL && _shared != owner);
}

void
__drive_shared_set(const drive_owner_t *owner)
{
	_shared = owner;
}

bool
__drive_client_set(const drive_owner_t *owner, uint32_t index, drive_client_t *client)
{
	if (__drive_busy(owner)) {
		return false;
	}
	if (_owner != owner) {
		for (uint32_t i = 0; i < DRIVE_CLIENTS; i++) {
			_clients[i] = NULL;
		}
		_owner = owner;
	}
	_clients[index] = client;
	return true;
}

// ---------- The drive ----------

// The sectors of a client's last range that haven't come.
static uint32_t
_range_left(const drive_client_t *c)
{
	return c->reads.requested - c->reads.taken - c->reads.buffered;
}

// Whether the drive says that it has stopped, or isn't reading.
static bool
_drive_stopped(void)
{
	cd_block_status_t status;

	if (cd_block_cmd_status_get(&status) != 0) {
		return false;
	}

	switch (status.cd_status & STATUS_CODE_MASK) {
	case CD_STATUS_BUSY:
	case CD_STATUS_PLAY:
	case CD_STATUS_SEEK:
	case CD_STATUS_SCAN:
	case CD_STATUS_RETRY:
		return false;
	default:
		return true;
	}
}

// Stops the drive, if it was left reading a range that hasn't all come. Seek Disc's "hold the pickup where it is"
// (cd-block_cdda.c) is for data as for audio. A sector still on its way goes to the range's partition while the drive
// is connected to it, and would be taken for another's, so nothing else is asked of either until the drive says it has
// stopped. //? That no sector comes after that isn't in any manual we have.
static void
_drive_halt(void)
{
	if (_drive.owner != NULL && _range_left(_drive.owner) != 0) {
		(void)cd_block_cdda_pause();
		for (uint32_t i = 0; i < HALT_TRIES && !_drive_stopped(); i++) {
		}
	}
	_drive.owner = NULL;
}

// The sequence goes on from what the client has, and nothing in the CD block counts: it's asked for again.
static void
_partition_drop(drive_client_t *c)
{
	if (_drive.owner == c) {
		_drive_halt();
	}
	(void)cd_block_cmd_selector_reset(0, c->partition);
	c->reads.requested = c->reads.taken;
	c->reads.request = c->reads.take;
	c->reads.buffered = 0;
	c->reads.updates = 0;
}

// What had been read is lost, or can't be trusted.
static void
_read_again(drive_client_t *c)
{
	c->stats.read_again++;
	_partition_drop(c);
}

// A look's count of a client's partition. False when something else emptied it.
static bool
_counted(drive_client_t *c, uint32_t count)
{
	const uint32_t known = c->reads.buffered;

	c->reads.updates = 0;
	if (_drive.owner == c) {
		const uint16_t now = cpu_frt_count_get();

		_drive.quiet += (uint16_t)(now - _drive.looked);
		_drive.looked = now;
	}

	// Only this code takes sectors out, and no more come than it asked for.
	const uint32_t asked = c->reads.requested - c->reads.taken;

	if (count < known || count > asked) {
		if (count < known) {
			c->stats.again_fewer++;
			c->stats.again_count = (count << COUNT_SHIFT) | (known & COUNT_MASK);
		} else {
			c->stats.again_more++;
			c->stats.again_count = (count << COUNT_SHIFT) | (asked & COUNT_MASK);
		}
		_read_again(c);
		return false;
	}
	if (count != known && _drive.owner == c) {
		_drive.quiet = 0;
	}
	c->reads.buffered = count;
	return true;
}

// Ticks at phi/8 in the FRT's own (cpu/frt.h).
static uint32_t
_ticks(uint32_t at_div_8)
{
	return at_div_8 >> (2 * cpu_frt_clock_div_get());
}

// Looks at how many sectors a client's partition has, and waits for the answer. False when something else emptied it.
static bool
_poll(drive_client_t *c)
{
	const uint32_t known = c->reads.buffered;
	uint32_t count = 0;

	// cd_block_cmd_sector_number_get() gives 0 for a command that failed too: it's asked again before it's believed.
	for (uint32_t i = 0; i < POLL_TRIES; i++) {
		count = (uint32_t)cd_block_cmd_sector_number_get(c->partition);
		if (count >= known) {
			break;
		}
	}
	return _counted(c, count);
}

// Has the drive read what hasn't come of a client's last range.
static void
_range_play(drive_client_t *c)
{
	const uint32_t left = _range_left(c);

	_left_at = 0;
	_drive.quiet = 0;
	_drive.looked = cpu_frt_count_get();
	_drive.owner = (cd_block_cmd_cd_dev_connection_set(c->partition) == 0 &&
	    cd_block_cmd_disk_play(0, c->fad + c->reads.range + c->reads.range_count - left, (int32_t)left) == 0) ? c : NULL;
}

// What a client's look says: its range all come, and the drive free, or the drive stopped before it.
static void
_follow(drive_client_t *c)
{
	if (_range_left(c) == 0) {
		if (_drive.owner == c) {
			_drive.owner = NULL;
		}
		c->reads.filled = c->reads.filled || c->reads.requested != 0;
	} else if (_drive.owner == c && _drive.quiet >= _ticks(QUIET_TICKS) && _drive_stopped()) {
		c->stats.resumed++;
		_range_play(c);
	}
}

// Whether a client wants the drive: a range of its cut short, or little left and more to ask for.
static bool
_wants_drive(const drive_client_t *c)
{
	return c != NULL && c->active && (_range_left(c) != 0 ||
	    (c->reads.request != DRIVE_SECTOR_NONE && (c->reads.buffered <= c->low ||
	    (_filling && c->ahead != NULL && c->ahead_max - c->reads.buffered >= FILL_SECTORS))));
}

// With the drive free, the client that wants it with the least time of what it has ahead gets it: the sectors it has
// over how fast it plays.
static void
_schedule(void)
{
	drive_client_t *next = NULL;
	bool others = false;

	if (_drive.owner != NULL) {
		return;
	}
	for (uint32_t i = 0; i < DRIVE_CLIENTS; i++) {
		drive_client_t * const c = _clients[i];

		if (!_wants_drive(c)) {
			continue;
		}
		if (next == NULL || c->reads.buffered * next->weight < next->reads.buffered * c->weight) {
			next = c;
		}
	}
	if (next == NULL) {
		return;
	}
	for (uint32_t i = 0; i < DRIVE_CLIENTS; i++) {
		others = others || (_clients[i] != NULL && _clients[i] != next && _clients[i]->active);
	}
	if (_range_left(next) != 0) {
		// Another read cut it short. It goes on with what comes after it in the file too, up to a whole range: what
		// was left alone was a seek for some sectors, and another Play right after (#1022).
		const uint32_t after = next->reads.range + next->reads.range_count;

		if (!others && next->reads.request == after) {
			const uint32_t room = next->ahead_max - next->reads.buffered - _range_left(next);
			const uint32_t to_end = next->file_sectors - after;
			const uint32_t more = (room < to_end) ? room : to_end;

			if (more != 0) {
				next->reads.range_count += more;
				next->reads.requested += more;
				next->reads.request = next->next(next, after + more - 1);
			}
		}
		next->stats.resumed++;
		_range_play(next);
		return;
	}

	// To the file's last sector at most: what comes after that one is elsewhere on the disc. With another client
	// playing, at most low sectors: the other waits for the range to come.
	const uint32_t room = next->ahead_max - next->reads.buffered;
	const uint32_t to_end = next->file_sectors - next->reads.request;
	uint32_t count = (room < to_end) ? room : to_end;

	if (others && count > next->low) {
		count = next->low;
	}
	next->reads.range = next->reads.request;
	next->reads.range_count = count;
	next->reads.requested += count;
	next->reads.request = next->next(next, next->reads.range + count - 1);
	_range_play(next);
}

// Looks at the partitions, and has the drive read what comes next if it's time to, or go on if it stopped.
static void
_drive_service(void)
{
	for (uint32_t i = 0; i < DRIVE_CLIENTS; i++) {
		drive_client_t * const c = _clients[i];

		if (c != NULL && c->active && _poll(c)) {
			_follow(c);
		}
	}
	_schedule();
}

// Stops the drive's read, if one is under way, so another can begin, and counts what came of it.
static void
_drive_release(void)
{
	drive_client_t * const c = _drive.owner;

	if (c != NULL && _poll(c)) {
		_drive_halt();
		(void)_poll(c);
	}
}

// ---------- The sectors ----------

// Is ret, a transfer's return, a status byte with the WAIT flag? On the console (#821) the block answered the stream's
// 0x63 with 0x83 and left HIRQ without DRDY or EHST: the command wasn't carried out and the sector is still in the
// partition, so the same command is asked again.
//? That WAIT means "not carried out, ask again" is read from that HIRQ and the CR2-CR4 status report, not from a
// manual.
static bool
_transfer_waited(int ret)
{
	return (ret > 0) && (ret != CD_STATUS_REJECT) && (ret != STATUS_TIMEOUT) && ((ret & CD_STATUS_WAIT) != 0);
}

// Whether a client's partition has a sector to give and the client room for one.
static bool
_take_able(const drive_client_t *c)
{
	return c->reads.buffered != 0 && c->room(c) != NULL;
}

// Sends a sector's Get Then Delete Sector Data, one sector for each: what a SAROO needs (docs/research.md). Nothing
// is sent while the block is busy, and it's left for the next update.
static void
_take_post(drive_client_t *c)
{
	if (cd_block_transfer_data_post(0, c->partition) == 0) {
		_cd.sent = COMMAND_TAKE;
		_cd.client = c;
	}
}

// A sector's first 0x63, with the flags it finds: what a transfer's wait could take for its own before the command
// (music 0.1.5 on the console had a sector 96 bytes late at each loop, read before its data was in DTR, #821).
static void
_take_start(drive_client_t *c)
{
	const uint16_t hirq = CD_REG16(CD_HIRQ);

	if ((hirq & HIRQ_EHST) == 0) {
		c->stats.xfer_ehst_down++;
	}
	if ((hirq & HIRQ_DRDY) != 0) {
		c->stats.xfer_drdy_up++;
	}
	_cd.waits = 0;
	_cd.ends = 0;
	_take_post(c);
}

// A transfer's 0x63 or 0x06 didn't go through: asked again while it's a WAIT, up to TRANSFER_TRIES times in a row, and
// then the sector is read again from the disc.
static void
_take_failed(drive_client_t *c, int ret)
{
	if (_transfer_waited(ret) && _cd.waits < TRANSFER_TRIES) {
		_cd.waits++;
		c->stats.xfer_waits++;
		if ((CD_REG16(CD_HIRQ) & HIRQ_DRDY) != 0) {
			_cd.ends++;
			c->stats.xfer_waits_end++;
		}
		_take_post(c);
		return;
	}
	if (_cd.waits > c->stats.xfer_waits_most) {
		c->stats.xfer_waits_most = _cd.waits;
	}
	c->stats.again_transfer++;
	c->stats.xfer_error = (uint32_t)ret;
	c->stats.xfer_hirq = CD_REG16(CD_HIRQ);
	c->stats.xfer_cr[0] = CD_REG16(CD_CR1);
	c->stats.xfer_cr[1] = CD_REG16(CD_CR2);
	c->stats.xfer_cr[2] = CD_REG16(CD_CR3);
	c->stats.xfer_cr[3] = CD_REG16(CD_CR4);
	_read_again(c);
}

// A sector went through: it's the client's.
static void
_sector_taken(drive_client_t *c)
{
	if (_cd.waits > c->stats.xfer_waits_most) {
		c->stats.xfer_waits_most = _cd.waits;
	}
	c->taken(c, c->reads.take, _cd.waits, _cd.ends);
	c->reads.buffered--;
	c->reads.taken++;
	c->reads.take = c->next(c, c->reads.take);
	c->stats.sectors++;
	if (c->reads.takes != 0) {
		c->reads.takes--;
	}
}

// ---------- The update's commands ----------

// Sends the next command the update still has: the looks first, so a sector that came is taken in the same update.
static void
_cd_next(void)
{
	for (uint32_t i = 0; i < DRIVE_CLIENTS; i++) {
		drive_client_t * const c = _clients[i];

		if (c == NULL || !c->active || !c->reads.count_due) {
			continue;
		}
		c->reads.count_due = false;
		if (cd_block_cmd_sector_number_post(c->partition) == 0) {
			_cd.sent = COMMAND_COUNT;
			_cd.client = c;
			return;
		}
	}
	for (uint32_t i = 0; i < DRIVE_CLIENTS; i++) {
		drive_client_t * const c = _clients[i];

		if (!_cd.no_take && c != NULL && c->active && c->reads.takes != 0 && _take_able(c)) {
			_take_start(c);
			if (_cd.sent != COMMAND_NONE) {
				return;
			}
		}
	}
}

// Reads the answer of the command that is out, if there is one or wait says to wait for it, and sends the next.
void
__drive_step(bool wait)
{
	if (_cd.sent != COMMAND_NONE) {
		if (!wait && !cd_block_cmd_answered()) {
			return;
		}

		drive_client_t * const c = _cd.client;
		const command_t sent = _cd.sent;

		_cd.sent = COMMAND_NONE;
		if (sent == COMMAND_COUNT) {
			const int count = cd_block_cmd_sector_number_collect();

			// A command that failed, or a count that went down, is asked for again before it's believed (_poll()).
			if ((count < 0 || (uint32_t)count < c->reads.buffered) ? _poll(c) : _counted(c, (uint32_t)count)) {
				_follow(c);
			}
			_schedule();
		} else if (sent == COMMAND_TAKE) {
			const int ret = cd_block_transfer_data_take(c->room(c), SECTOR_SIZE);

			if (ret == 0) {
				_cd.sent = COMMAND_END;
			} else {
				_take_failed(c, ret);
			}
		} else {
			const int ret = cd_block_transfer_data_end();

			if (ret == 0) {
				_sector_taken(c);
			} else {
				_take_failed(c, ret);
			}
		}
	}
	if (_cd.sent == COMMAND_NONE) {
		_cd_next();
	}
}

// Waits for all the update still has to ask, so nothing is out when it returns.
void
__drive_finish(void)
{
	do {
		__drive_step(true);
	} while (_cd.sent != COMMAND_NONE);
}

void
__drive_take_allow(bool allow)
{
	_cd.no_take = !allow;
}

bool
__drive_pending(void)
{
	return _cd.sent != COMMAND_NONE;
}

// ---------- The other reads ----------

// The most a Play over that many sectors takes to give its first one.
static uint32_t
_seek_ms(fad_t from, fad_t to)
{
	const uint32_t distance = (to > from) ? to - from : from - to;
	const uint32_t ms = (distance <= SEEK_NEAR_SECTORS) ? SEEK_NEAR_MS :
	    ((distance <= SEEK_FAR_SECTORS) ? SEEK_FAR_MS : SEEK_MOST_MS);

	return ms + SEEK_SPREAD_MS;
}

// The time a read for something else keeps the drive from a client: there, its sectors, and back. A drive that is there
// already pauses at the end of a Play unless the next one comes at once, and takes a seek's time to go on.
static uint32_t
_trip_ms(const drive_client_t *c, fad_t fad, uint32_t sectors, bool there)
{
	const uint32_t seek = _seek_ms(c->fad + c->reads.range + c->reads.range_count, fad);

	return (there ? SEEK_NONE_MS : seek) + sectors * DRIVE_SECTOR_US / 1000 + seek;
}

// Whether a client has enough ahead for another read to take the drive now. For one with ahead(), when the whole read
// fits in the most it can have, that much, so that it's one trip there and one back; when it doesn't, half of the most,
// and with the drive there, or here to fill (_filling), what the next sectors take, or all there is room for.
static bool
_ahead_enough(const drive_client_t *c, fad_t fad, uint32_t sectors, bool there)
{
	if (c == NULL || !c->active) {
		return true;
	}
	if (c->ahead == NULL) {
		return _filling ? !_wants_drive(c) : (c->reads.buffered >= c->low);
	}

	const uint32_t ahead = c->ahead(c);
	const uint32_t piece = (sectors < CODEC_STREAM_READ_SECTORS) ? sectors : CODEC_STREAM_READ_SECTORS;

	if (there && !_filling) {
		return ahead >= _trip_ms(c, fad, piece, true);
	}

	const uint32_t trip = _trip_ms(c, fad, sectors, false);
	const uint32_t half = c->ahead_full / 2;

	if (_filling) {
		return ahead >= ((trip > half) ? trip : half) || !_wants_drive(c);
	}
	if (trip <= c->ahead_full) {
		return ahead >= trip;
	}

	const uint32_t least = _trip_ms(c, fad, piece, false);

	return ahead >= ((least > half) ? least : half);
}

static bool
_all_enough(fad_t fad, uint32_t sectors)
{
	const bool there = _left_at == fad;
	bool enough = true;

	for (uint32_t i = 0; i < DRIVE_CLIENTS; i++) {
		enough = _ahead_enough(_clients[i], fad, sectors, there) && enough;
	}
	return enough;
}

// The sectors the next Play of another read asks for, of those it has left: what the clients have ahead allows, and
// what fits the CD block beside what they have there, since none comes for them meanwhile. A Play for each 32 paused
// the drive between them, 0.13 s each time (#1022). Beside a client without ahead(), CODEC_STREAM_READ_SECTORS.
static uint32_t
_play_sectors(fad_t fad, uint32_t left)
{
	uint32_t most = BLOCK_SECTORS;

	for (uint32_t i = 0; i < DRIVE_CLIENTS; i++) {
		const drive_client_t * const c = _clients[i];

		if (c == NULL || !c->active) {
			continue;
		}
		if (c->ahead == NULL) {
			return (left < CODEC_STREAM_READ_SECTORS) ? left : CODEC_STREAM_READ_SECTORS;
		}
		most -= c->reads.buffered;

		const uint32_t ahead = c->ahead(c);
		const uint32_t way = _trip_ms(c, fad, 0, _left_at == fad);

		if (ahead != UINT32_MAX) {
			const uint32_t time = (ahead > way) ? (ahead - way) * 1000 / DRIVE_SECTOR_US : 0;

			most = (time < most) ? time : most;
		}
	}
	if (most < CODEC_STREAM_READ_SECTORS) {
		most = CODEC_STREAM_READ_SECTORS;
	}
	return (left <= most + SPREAD_SECTORS) ? left : most;
}

// Reads ahead for the clients, if they need it, before something else takes the drive for so many sectors from fad. If
// the drive can't keep up one runs out, and the other read goes on.
static void
_ahead_wait(fad_t fad, uint32_t sectors)
{
	uint32_t underruns[DRIVE_CLIENTS] = { 0 };
	bool ran_out = false;

	for (uint32_t i = 0; i < DRIVE_CLIENTS; i++) {
		drive_client_t * const c = _clients[i];

		if (c == NULL) {
			continue;
		}
		underruns[i] = c->underruns(c);
		if (c->active) {
			(void)_poll(c);
		}
	}
	if (_all_enough(fad, sectors)) {
		return;
	}

	_filling = true;
	while (!ran_out && !_all_enough(fad, sectors)) {
		_drive_service();
		_owner->work();
		for (uint32_t i = 0; i < DRIVE_CLIENTS; i++) {
			const drive_client_t * const c = _clients[i];

			ran_out = ran_out || (c != NULL && c->active && c->underruns(c) != underruns[i]);
		}
	}
	_filling = false;
}

// A range of sectors for something else, into memory, one for each command. The clients' work is done while a sector is
// waited for, or once for a sector that was already there: a SAROO has them there before they are asked for (1 MB in
// 867 ms, where a 2x drive takes 3.3 s), and with the waits alone nothing was decoded in that read and a sound ran out
// (#995, on the console).
//
// A transfer the block answers WAIT is asked again, as the clients' and cd-block_init.c's _sector_take(): it was taken
// for an error, and on the console's own drive a file of 1 MB read while two sounds played came back cut (#997). A
// SAROO and the native never answer it.
static int
_sectors_read(fad_t fad, uint8_t *out, uint32_t length, uint32_t sectors)
{
	int ret;

	if ((ret = cd_block_cmd_selector_reset(0, READ_PARTITION)) != 0 ||
	    (ret = cd_block_cmd_cd_dev_connection_set(READ_PARTITION)) != 0 ||
	    (ret = cd_block_cmd_disk_play(0, fad, (int32_t)sectors)) != 0) {
		return ret;
	}
	while (length != 0) {
		const uint32_t size = (length < SECTOR_SIZE) ? length : SECTOR_SIZE;

		bool worked = false;
		uint32_t waited = 0;
		uint16_t looked = cpu_frt_count_get();

		while (cd_block_cmd_sector_number_get(READ_PARTITION) == 0 ||
		    _transfer_waited(ret = cd_block_transfer_data(0, READ_PARTITION, out, size))) {
			_owner->work();
			worked = true;

			const uint16_t now = cpu_frt_count_get();

			waited += (uint16_t)(now - looked);
			looked = now;
			if (waited >= _ticks(SECTOR_TICKS_MAX)) {
				return CD_BLOCK_ERROR_TIMEOUT;
			}
		}
		if (ret != 0) {
			return ret;
		}
		out += size;
		length -= size;
		if (!worked) {
			_owner->work();
		}
	}
	return 0;
}

// cd_block_sector_read()'s and cd_block_sectors_read()'s place while a client plays (cd_block_read_hook_set()).
static int
_read(fad_t fad, void *output_buffer, uint32_t length)
{
	uint8_t *out = output_buffer;

	while (length != 0) {
		const uint32_t left = (length + SECTOR_MASK) / SECTOR_SIZE;

		_ahead_wait(fad, left);
		_drive_release();

		const uint32_t sectors = _play_sectors(fad, left);
		const uint32_t size = (length < sectors * SECTOR_SIZE) ? length : sectors * SECTOR_SIZE;
		const int ret = _sectors_read(fad, out, size, sectors);

		if (ret != 0) {
			return ret;
		}
		fad += sectors;
		out += size;
		length -= size;
		_left_at = fad;
	}
	// The drive goes back now for a client that couldn't wait for another read from here: the program may take its time
	// before the next update.
	for (uint32_t i = 0; i < DRIVE_CLIENTS; i++) {
		const drive_client_t * const c = _clients[i];

		if (c != NULL && c->ahead != NULL && !_ahead_enough(c, fad, CODEC_STREAM_READ_SECTORS, true)) {
			_drive_service();
		}
	}
	return 0;
}

// ---------- The clients ----------

void
__drive_client_start(drive_client_t *client, uint32_t first)
{
	(void)memset(&client->reads, 0, sizeof(client->reads));
	(void)memset(&client->stats, 0, sizeof(client->stats));
	(void)cd_block_cmd_sector_length_set(SECTOR_LENGTH_2048);
	client->reads.take = first;
	_partition_drop(client);

	cd_block_read_hook_set(_read);
	// What the program does for long with what it read, such as fs_load()'s unpacking, gives the player its turn
	// (#394).
	cd_block_service_hook_set(_owner->service);
	client->active = true;
	if (_poll(client)) {
		_follow(client);
	}
	_schedule();
}

void
__drive_client_seek(drive_client_t *client, uint32_t sector)
{
	client->reads.take = sector;
	_partition_drop(client);
}

void
__drive_client_hold(drive_client_t *client)
{
	client->reads.takes = 0;
	client->reads.count_due = false;
	__drive_finish();
}

void
__drive_client_stop(drive_client_t *client)
{
	if (_drive.owner == client) {
		_drive_release();
	}
	// What is left there would be up to ahead_max of the CD block's 200 sectors that the program's reads can't use.
	_partition_drop(client);
	client->active = false;
	if (!__drive_active()) {
		cd_block_read_hook_set(NULL);
		cd_block_service_hook_set(NULL);
	}
}

void
__drive_client_tick(drive_client_t *client)
{
	client->reads.updates++;
	client->reads.count_due = client->reads.updates >= POLL_UPDATES ||
	    (client->reads.buffered == 0 && _range_left(client) != 0);
}

// ---------- The sound driver's init ----------

// scsp_sound_init() takes the sound RAM back (scsp_sound_init_hook_set(), #409), while the driver still runs.
static void
_sound_lost(void)
{
	for (uint32_t i = 0; i < LOST_HOOKS; i++) {
		if (_lost[i] != NULL) {
			_lost[i]();
		}
	}
}

void
__drive_sound_lost_add(void (*lost)(void))
{
	for (uint32_t i = 0; i < LOST_HOOKS; i++) {
		if (_lost[i] == lost) {
			break;
		}
		if (_lost[i] == NULL) {
			_lost[i] = lost;
			break;
		}
	}
	scsp_sound_init_hook_set(_sound_lost);
}
