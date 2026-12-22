/**
 *    Name:         stream.c
 *    Description:  Streamed sound (#17): see stream.h. The drive's reads, the windows in work RAM, the decoding and
 *                  the feeds, from one call a turn of the program's loop; and the other reads while a sound plays.
 *    Version:      0.4.0
 *    Created:      30-11-2026
 *    Modified:     22-12-2026 (0.4.0: two sounds at a time, #487; an update sends its CD commands before decoding and
 *                  reads their answers after, #951);
 *                  20-12-2026 (0.3.0: a play is refused while a background read is queued, #682);
 *                  16-12-2026 (0.2.4: the flags HIRQ has before each sector's transfer, #821);
 *                  15-12-2026 (0.2.3: the WAITs that came after the data, and where the first bad header was; 0.2.2: a
 *                  transfer the block answers WAIT is asked again; 0.2.1: read_again counted by its reason, and the
 *                  last failed transfer, #821);
 *                  01-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A sound's sectors in the order they are played make a sequence: the file's from its first to its last, then,
 *    with a loop, from the one with loop_start's frame to the last again, over and over. The drive is asked for it
 *    in ranges, each after the one before has all come, and the CD block keeps it in order in the sound's partition; so
 *    to know what any sector is, it's enough to count them. The window is the part of the sequence in work RAM, and the
 *    frames are found in it by the same order.
 *
 *    With two sounds there is one pickup: the drive reads a range of one of them at a time (_drive.owner), and when it
 *    has all come the sound with the least time left of what it has gets the next (_schedule()).
 *
 *    An update's commands to the CD block (the partition's count, and each sector's Get Then Delete Sector Data and
 *    End Data Transfer) are sent before the decoding, which is done in chunks, and each answer is read between two
 *    chunks (#951): the block's time to answer isn't the master's. What is left is waited for at the update's end, so
 *    no command is out when the update returns.
 */

#include <errno.h>
#include <stddef.h>
#include <string.h>

#include <cpu/cache.h>
#include <cd-block/read.h>
#include <cpu/frt.h>
#include <fs/cd/cdfs.h>

#include "stream.h"

#define SECTOR_SIZE		CDFS_SECTOR_SIZE
#define SECTOR_MASK		(SECTOR_SIZE - 1)
#define WINDOW_SIZE		(CODEC_STREAM_WINDOW_SECTORS * SECTOR_SIZE)
#define CHANNELS_MAX		SCSP_SOUND_FEED_CHANNELS_MAX
#define BLOCK_SAMPLES		SCSP_SOUND_RING_BLOCK

// There is no such sector: the sequence has ended.
#define SECTOR_NONE		UINT32_MAX

// The sectors an update takes from the CD block for a sound at most, about 1 ms each: 44.1 kHz stereo needs 0.9 an
// update at CODEC_STREAM_UPDATES_MIN.
#define UPDATE_SECTORS		2
// The updates between two looks at a partition, while what it's known to hold is enough: a look is a command (0.38 ms
// on the native).
#define POLL_UPDATES		4
// How long nothing has come before the drive is asked whether it has stopped, in FRT ticks: 100 ms or more, as Janus
// starts the FRT (phi/8, 3.36 ticks a us at 26.8 MHz). FRC's 16 bits count less than the time between two looks when
// that is over 19.5 ms, so it's never less than that, and some updates more. A drive that is seeking or reading is
// left alone however long it takes: to ask it again would have it begin again.
#define QUIET_TICKS		336000
// The status's code, under its flags (cd-block_cmds.c).
#define STATUS_CODE_MASK	0x0F
// The times a count of a partition's sectors that went down is asked for before it's believed.
#define POLL_TRIES		3
// The times the drive is asked whether it has stopped, before anything else is asked of it: some 80 ms on the native.
#define HALT_TRIES		200
// The times a frame that isn't the expected one is read again from the disc.
#define FRAME_TRIES		3
// The times in a row one sector's Get Then Delete Sector Data is asked again when the block answers it with the WAIT
// flag, before the sector is read again from the disc. A bound of ours, not a figure of the block's: the console's
// CD-R run (#821) answered 0x63 with 0x83 (WAIT and PLAY) on most of the stream's sectors while the drive played, and
// how long the block keeps answering WAIT isn't known; xfer_waits_most records the most it took.
#define TRANSFER_TRIES		16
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
// A window slot's record (slot_info, codec_stream_stats_t's bad_slot): the file's sector in its low 16 bits, the
// WAITs its transfer had before it went through, and how many of those came after the data.
#define SLOT_WAITS_SHIFT	16
#define SLOT_ENDS_SHIFT		24
#define SLOT_FIELD_MASK		0xFFUL
// bad_where's two halves: the loops so far in the upper 16 bits, the frame in the lower.
#define WHERE_LOOPS_SHIFT	16
// again_count's two counts (codec_stream_stats_t): Get Sector Number's count is CR4's, 16 bits.
#define COUNT_SHIFT		16
#define COUNT_MASK		0xFFFFUL

// The most slices of each channel decoded in one piece: 3,000 samples, less than a block of the feed.
#define PIECE_SLICES		150
// The slices of each channel decoded between two looks for a command's answer, while the master decodes: 160 samples
// of each channel, 0.75 ms for stereo (2.35 us a sample, #50), twice the native's answer time (0.38 ms).
#define ANSWER_SLICES		8
// The feed has had a delay when it has this much room: the next pieces are twice as large.
#define BEHIND_SAMPLES		(2 * BLOCK_SAMPLES)
// What is decoded before the sound starts: half the feed, and at least the two blocks its slots need clear of the
// writer (scsp/sound.h) and one more to write in.
#define START_BLOCKS_MIN	3

// The filter and partition of the other reads: cd_block_sector_read()'s.
#define READ_PARTITION		0

// The frame header's first longword is the channels and the rate, and its second the samples and the bytes (qoa.c).
#define HEADER_CHANNELS_SHIFT	24
#define HEADER_SAMPLES_SHIFT	16

// The SCSP plays a slot at 44.1 kHz times 2^OCT times (1024 + FNS) / 1024, with OCT from -8 to 7 (ST-077-R2 p. 73).
#define SCSP_RATE		44100
#define RATE_MIN		((SCSP_RATE + 255) / 256)
#define FNS_ONE			1024
#define PAN_MAX			31
#define SLOT_COUNT		32

// The SH-2's cache line (SH7604 hardware manual 8.2, p. 212).
#define CACHE_LINE		16

// A piece being decoded, on whichever SH-2: what goes to the other CPU and comes back from it, and nothing else in
// its cache lines. The second channel's samples are after the first's slices * CODEC_QOA_SLICE_SAMPLES.
typedef struct piece {
	codec_qoa_channel_t qoa[CHANNELS_MAX];
	uint32_t channels;
	uint32_t slices;
	uint32_t count;
	int16_t samples[CHANNELS_MAX * PIECE_SLICES * CODEC_QOA_SLICE_SAMPLES];
} __aligned(CACHE_LINE) piece_t;

// A sound: its configuration and feed, what plays, and the drive's and the decoding's sides of it.
typedef struct sound {
	codec_stream_config_t config;
	scsp_sound_feed_t feed;
	codec_stream_state_t state;
	codec_stream_stats_t stats;
	uint8_t partition;

	// What plays: the file's shape, and how it plays.
	codec_stream_file_t file;
	scsp_sound_play_t play;
	bool loop;
	uint32_t frames;
	uint32_t sectors;
	uint32_t loop_frame;
	uint32_t loop_skip;

	// The drive's side. requested, taken and buffered are counts of the sequence's sectors: those asked of the drive,
	// those taken into the window, and those in the partition when it was last looked at. request and take are the
	// file's sectors that come next in each. range and range_count are the last range asked for.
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
		// What the update under way still has to ask of the CD block: a look, and the sectors to take.
		bool count_due;
		uint32_t takes;
	} reads;

	// The decoding's side. put and get are positions in the sequence, in bytes, as far as each has got: the window
	// holds what is between them. frame is the one at get, and its left samples once it's open. skip are the samples
	// still to be decoded and not heard, before a loop's first. done is how many of the piece's are in the feed
	// already.
	struct {
		uint32_t put;
		uint32_t get;
		uint32_t frame;
		uint32_t left;
		uint32_t skip;
		uint32_t tries;
		uint32_t done;
		cpu_job_id_t job;
		bool ended;
	} decoder;

	// The window, and room after it for what a frame that reaches its end goes on with at its start; each window
	// slot's record of the transfer that filled it (SLOT_*_SHIFT), for the first bad header (#821); and the piece.
	uint8_t *window;
	uint32_t *slot_info;
	piece_t *piece;
} sound_t;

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

// Each sound's buffers. The second's are only in a program that calls codec_stream_sound_init(): each is a section of
// its own, and --gc-sections drops what nothing refers to.
static uint8_t _window_0[WINDOW_SIZE + CODEC_QOA_FRAME_SIZE(CHANNELS_MAX)] __aligned(CACHE_LINE);
static uint32_t _slot_info_0[CODEC_STREAM_WINDOW_SECTORS];
static piece_t _piece_0;
static uint8_t _window_1[WINDOW_SIZE + CODEC_QOA_FRAME_SIZE(CHANNELS_MAX)] __aligned(CACHE_LINE);
static uint32_t _slot_info_1[CODEC_STREAM_WINDOW_SECTORS];
static piece_t _piece_1;

_Static_assert((WINDOW_SIZE & (WINDOW_SIZE - 1)) == 0, "a position in the window is its low bits");
_Static_assert(CODEC_STREAM_SECTORS_AHEAD > CODEC_STREAM_SECTORS_LOW, "a range has at least a sector");
_Static_assert(PIECE_SLICES * CODEC_QOA_SLICE_SAMPLES < BLOCK_SAMPLES, "a piece is less than a block");
_Static_assert(CODEC_STREAM_SOUNDS == 2, "a buffer for each sound");
_Static_assert(CODEC_STREAM_SOUNDS * CODEC_STREAM_SECTORS_AHEAD + CODEC_STREAM_READ_SECTORS <= 200,
    "the sounds' sectors and another read's fit the CD block's 200");

static sound_t _sounds[CODEC_STREAM_SOUNDS] = {
	{ .partition = CODEC_STREAM_PARTITION },
	{ .partition = CODEC_STREAM_PARTITION_SECOND }
};

// The drive: the sound whose range it was left reading, and nothing done here has taken it away; FRC at that sound's
// last look, and the ticks since something came.
static struct {
	sound_t *owner;
	uint16_t looked;
	uint32_t quiet;
} _drive;

// The update's command that is out: whose, and the WAITs of the sector being taken, those after its data apart; and
// whether a take may be started now: not once the decoding left is too short for its two answers.
static struct {
	command_t sent;
	sound_t *sound;
	uint32_t waits;
	uint32_t ends;
	bool no_take;
} _cd;

static int _read(fad_t fad, void *output_buffer, uint32_t length);
static void _cd_step(bool wait);
static void _cd_finish(void);

static bool
_active(const sound_t *s)
{
	return s->state == CODEC_STREAM_STARTING || s->state == CODEC_STREAM_PLAYING;
}

static bool
_any_active(void)
{
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		if (_active(&_sounds[i])) {
			return true;
		}
	}
	return false;
}

// ---------- The file's shape ----------

static uint32_t
_frames(const codec_qoa_info_t *info)
{
	return (info->samples - 1) / CODEC_QOA_FRAME_SAMPLES + 1;
}

static uint32_t
_frame_samples(const codec_qoa_info_t *info, uint32_t frame)
{
	const uint32_t left = info->samples - frame * CODEC_QOA_FRAME_SAMPLES;

	return (left < CODEC_QOA_FRAME_SAMPLES) ? left : CODEC_QOA_FRAME_SAMPLES;
}

static uint32_t
_frame_size(const codec_qoa_info_t *info, uint32_t frame)
{
	const uint32_t slices = (_frame_samples(info, frame) + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;

	return CODEC_QOA_FRAME_HEADER_SIZE +
	    info->channels * (CODEC_QOA_PREDICTOR_SIZE + slices * CODEC_QOA_SLICE_SIZE);
}

// Where a frame is in the file, and so where the file ends: where the frame after its last would be.
static uint32_t
_frame_offset(const codec_qoa_info_t *info, uint32_t frame)
{
	return CODEC_QOA_FILE_HEADER_SIZE + frame * CODEC_QOA_FRAME_SIZE(info->channels);
}

static uint32_t
_file_size(const codec_qoa_info_t *info)
{
	const uint32_t last = _frames(info) - 1;

	return _frame_offset(info, last) + _frame_size(info, last);
}

// The sector after this one in the sequence.
static uint32_t
_sector_next(const sound_t *s, uint32_t sector)
{
	if (sector + 1 < s->sectors) {
		return sector + 1;
	}
	return s->loop ? _frame_offset(&s->file.info, s->loop_frame) / SECTOR_SIZE : SECTOR_NONE;
}

// The OCT and FNS that play rate at its own speed, FNS rounded half up, 1024 being the next octave's 0 (ST-077-R2 p.
// 73-74): as satasset works them out (tools/asset/pcm.c).
static void
_pitch(uint32_t rate, scsp_sound_play_t *play)
{
	int32_t oct = 0;

	for (; rate < SCSP_RATE; rate *= 2) {
		oct--;
	}

	uint32_t fns = (FNS_ONE * (rate - SCSP_RATE) * 2 + SCSP_RATE) / (2 * SCSP_RATE);

	if (fns == FNS_ONE) {
		fns = 0;
		oct++;
	}
	play->oct = (int8_t)oct;
	play->fns = (uint16_t)fns;
}

// ---------- The drive ----------

// The sectors of a sound's last range that haven't come.
static uint32_t
_range_left(const sound_t *s)
{
	return s->reads.requested - s->reads.taken - s->reads.buffered;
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

// The sequence goes on from what is in the window, and nothing in the CD block counts: it's asked for again.
static void
_partition_drop(sound_t *s)
{
	if (_drive.owner == s) {
		_drive_halt();
	}
	(void)cd_block_cmd_selector_reset(0, s->partition);
	s->reads.requested = s->reads.taken;
	s->reads.request = s->reads.take;
	s->reads.buffered = 0;
	s->reads.updates = 0;
}

// What had been read is lost, or can't be trusted.
static void
_read_again(sound_t *s)
{
	s->stats.read_again++;
	_partition_drop(s);
}

// The sequence begins again at an offset of the file, with nothing in the window.
static void
_sequence_begin(sound_t *s, uint32_t offset)
{
	s->decoder.put = 0;
	s->decoder.get = offset & SECTOR_MASK;
	s->reads.take = offset / SECTOR_SIZE;
	_partition_drop(s);
}

// A look's count of a sound's partition. False when something else emptied it.
static bool
_counted(sound_t *s, uint32_t count)
{
	const uint32_t known = s->reads.buffered;

	s->reads.updates = 0;
	if (_drive.owner == s) {
		const uint16_t now = cpu_frt_count_get();

		_drive.quiet += (uint16_t)(now - _drive.looked);
		_drive.looked = now;
	}

	// Only this code takes sectors out, and no more come than it asked for.
	const uint32_t asked = s->reads.requested - s->reads.taken;

	if (count < known || count > asked) {
		if (count < known) {
			s->stats.again_fewer++;
			s->stats.again_count = (count << COUNT_SHIFT) | (known & COUNT_MASK);
		} else {
			s->stats.again_more++;
			s->stats.again_count = (count << COUNT_SHIFT) | (asked & COUNT_MASK);
		}
		_read_again(s);
		return false;
	}
	if (count != known && _drive.owner == s) {
		_drive.quiet = 0;
	}
	s->reads.buffered = count;
	return true;
}

// Looks at how many sectors a sound's partition has, and waits for the answer. False when something else emptied it.
static bool
_poll(sound_t *s)
{
	const uint32_t known = s->reads.buffered;
	uint32_t count = 0;

	// cd_block_cmd_sector_number_get() gives 0 for a command that failed too: it's asked again before it's believed.
	for (uint32_t i = 0; i < POLL_TRIES; i++) {
		count = (uint32_t)cd_block_cmd_sector_number_get(s->partition);
		if (count >= known) {
			break;
		}
	}
	return _counted(s, count);
}

// Has the drive read what hasn't come of a sound's last range.
static void
_range_play(sound_t *s)
{
	const uint32_t left = _range_left(s);

	_drive.quiet = 0;
	_drive.looked = cpu_frt_count_get();
	_drive.owner = (cd_block_cmd_cd_dev_connection_set(s->partition) == 0 &&
	    cd_block_cmd_disk_play(0, s->file.fad + s->reads.range + s->reads.range_count - left, (int32_t)left) == 0) ? s : NULL;
}

// What a sound's look says: its range all come, and the drive free, or the drive stopped before it.
static void
_follow(sound_t *s)
{
	if (_range_left(s) == 0) {
		if (_drive.owner == s) {
			_drive.owner = NULL;
		}
		s->reads.filled = s->reads.filled || s->reads.requested != 0;
	} else if (_drive.owner == s && _drive.quiet >= QUIET_TICKS && _drive_stopped()) {
		s->stats.resumed++;
		_range_play(s);
	}
}

// Whether a sound wants the drive: a range of its cut short, or little left and more to ask for.
static bool
_wants_drive(const sound_t *s)
{
	return _active(s) && (_range_left(s) != 0 ||
	    (s->reads.request != SECTOR_NONE && s->reads.buffered <= CODEC_STREAM_SECTORS_LOW));
}

// With the drive free, the sound that wants it with the least time of what it has ahead gets it: the sectors it has
// over the samples it plays a second (channels times rate).
static void
_schedule(void)
{
	sound_t *next = NULL;
	bool others = false;

	if (_drive.owner != NULL) {
		return;
	}
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		if (!_wants_drive(s)) {
			continue;
		}
		if (next == NULL || s->reads.buffered * next->file.info.channels * next->file.info.rate <
		    next->reads.buffered * s->file.info.channels * s->file.info.rate) {
			next = s;
		}
	}
	if (next == NULL) {
		return;
	}
	if (_range_left(next) != 0) {
		next->stats.resumed++;
		_range_play(next);
		return;
	}
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		others = others || (&_sounds[i] != next && _active(&_sounds[i]));
	}

	// To the file's last sector at most: what comes after that one is elsewhere on the disc. With another sound
	// playing, at most CODEC_STREAM_SECTORS_LOW: the other waits for the range to come.
	const uint32_t room = CODEC_STREAM_SECTORS_AHEAD - next->reads.buffered;
	const uint32_t to_end = next->sectors - next->reads.request;
	uint32_t count = (room < to_end) ? room : to_end;

	if (others && count > CODEC_STREAM_SECTORS_LOW) {
		count = CODEC_STREAM_SECTORS_LOW;
	}
	next->reads.range = next->reads.request;
	next->reads.range_count = count;
	next->reads.requested += count;
	next->reads.request = _sector_next(next, next->reads.range + count - 1);
	_range_play(next);
}

// Looks at the partitions, and has the drive read what comes next if it's time to, or go on if it stopped.
static void
_drive_service(void)
{
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		if (_active(s) && _poll(s)) {
			_follow(s);
		}
	}
	_schedule();
}

// Stops the drive's read, if one is under way, so another can begin, and counts what came of it.
static void
_drive_release(void)
{
	sound_t * const s = _drive.owner;

	if (s != NULL && _poll(s)) {
		_drive_halt();
		(void)_poll(s);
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

// Whether a sound's partition has a sector to give and its window room for one.
static bool
_take_able(const sound_t *s)
{
	// The window's oldest sector is the one get is in.
	return s->reads.buffered != 0 &&
	    s->decoder.put - (s->decoder.get & ~(uint32_t)SECTOR_MASK) <= WINDOW_SIZE - SECTOR_SIZE;
}

// Sends a sector's Get Then Delete Sector Data, one sector for each: what a SAROO needs (docs/research.md). Nothing
// is sent while the block is busy, and it's left for the next update.
static void
_take_post(sound_t *s)
{
	if (cd_block_transfer_data_post(0, s->partition) == 0) {
		_cd.sent = COMMAND_TAKE;
		_cd.sound = s;
	}
}

// A sector's first 0x63, with the flags it finds: what a transfer's wait could take for its own before the command
// (music 0.1.5 on the console had a sector 96 bytes late at each loop, read before its data was in DTR, #821).
static void
_take_start(sound_t *s)
{
	const uint16_t hirq = CD_REG16(CD_HIRQ);

	if ((hirq & HIRQ_EHST) == 0) {
		s->stats.xfer_ehst_down++;
	}
	if ((hirq & HIRQ_DRDY) != 0) {
		s->stats.xfer_drdy_up++;
	}
	_cd.waits = 0;
	_cd.ends = 0;
	_take_post(s);
}

// A transfer's 0x63 or 0x06 didn't go through: asked again while it's a WAIT, up to TRANSFER_TRIES times in a row, and
// then the sector is read again from the disc.
static void
_take_failed(sound_t *s, int ret)
{
	if (_transfer_waited(ret) && _cd.waits < TRANSFER_TRIES) {
		_cd.waits++;
		s->stats.xfer_waits++;
		if ((CD_REG16(CD_HIRQ) & HIRQ_DRDY) != 0) {
			_cd.ends++;
			s->stats.xfer_waits_end++;
		}
		_take_post(s);
		return;
	}
	if (_cd.waits > s->stats.xfer_waits_most) {
		s->stats.xfer_waits_most = _cd.waits;
	}
	s->stats.again_transfer++;
	s->stats.xfer_error = (uint32_t)ret;
	s->stats.xfer_hirq = CD_REG16(CD_HIRQ);
	s->stats.xfer_cr[0] = CD_REG16(CD_CR1);
	s->stats.xfer_cr[1] = CD_REG16(CD_CR2);
	s->stats.xfer_cr[2] = CD_REG16(CD_CR3);
	s->stats.xfer_cr[3] = CD_REG16(CD_CR4);
	_read_again(s);
}

// A sector went through: it's the window's.
static void
_sector_taken(sound_t *s)
{
	const uint32_t slot = (s->decoder.put / SECTOR_SIZE) % CODEC_STREAM_WINDOW_SECTORS;

	if (_cd.waits > s->stats.xfer_waits_most) {
		s->stats.xfer_waits_most = _cd.waits;
	}
	s->slot_info[slot] = (s->reads.take & COUNT_MASK) | (_cd.waits << SLOT_WAITS_SHIFT) |
	    ((_cd.ends & SLOT_FIELD_MASK) << SLOT_ENDS_SHIFT);
	s->decoder.put += SECTOR_SIZE;
	s->reads.buffered--;
	s->reads.taken++;
	s->reads.take = _sector_next(s, s->reads.take);
	s->stats.sectors++;
	if (s->reads.takes != 0) {
		s->reads.takes--;
	}
}

// ---------- The update's commands ----------

// Sends the next command the update still has: the looks first, so a sector that came is taken in the same update.
static void
_cd_next(void)
{
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		if (!_active(s) || !s->reads.count_due) {
			continue;
		}
		s->reads.count_due = false;
		if (cd_block_cmd_sector_number_post(s->partition) == 0) {
			_cd.sent = COMMAND_COUNT;
			_cd.sound = s;
			return;
		}
	}
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		if (!_cd.no_take && _active(s) && s->reads.takes != 0 && _take_able(s)) {
			_take_start(s);
			if (_cd.sent != COMMAND_NONE) {
				return;
			}
		}
	}
}

// Reads the answer of the command that is out, if there is one or wait says to wait for it, and sends the next.
static void
_cd_step(bool wait)
{
	if (_cd.sent != COMMAND_NONE) {
		if (!wait && !cd_block_cmd_answered()) {
			return;
		}

		sound_t * const s = _cd.sound;
		const command_t sent = _cd.sent;

		_cd.sent = COMMAND_NONE;
		if (sent == COMMAND_COUNT) {
			const int count = cd_block_cmd_sector_number_collect();

			// A command that failed, or a count that went down, is asked for again before it's believed (_poll()).
			if ((count < 0 || (uint32_t)count < s->reads.buffered) ? _poll(s) : _counted(s, (uint32_t)count)) {
				_follow(s);
			}
			_schedule();
		} else if (sent == COMMAND_TAKE) {
			const int ret = cd_block_transfer_data_take(&s->window[s->decoder.put & (WINDOW_SIZE - 1)], SECTOR_SIZE);

			if (ret == 0) {
				_cd.sent = COMMAND_END;
			} else {
				_take_failed(s, ret);
			}
		} else {
			const int ret = cd_block_transfer_data_end();

			if (ret == 0) {
				_sector_taken(s);
			} else {
				_take_failed(s, ret);
			}
		}
	}
	if (_cd.sent == COMMAND_NONE) {
		_cd_next();
	}
}

// Waits for all the update still has to ask, so nothing is out when it returns.
static void
_cd_finish(void)
{
	do {
		_cd_step(true);
	} while (_cd.sent != COMMAND_NONE);
}

// ---------- The decoding ----------

// With answers, the commands' answers are looked for between two chunks of ANSWER_SLICES while one is out: the
// master's decoding. With none out, the rest is decoded at once: a chunk's calls cost what they save.
static void
_piece_decode(piece_t *piece, bool answers)
{
	uint32_t counts[CHANNELS_MAX] = { 0 };
	uint32_t slices;

	for (uint32_t at = 0; at < piece->slices; at += slices) {
		slices = piece->slices - at;

		if (answers) {
			// A take is two answers, a chunk each; one started later would be waited for at the update's end.
			_cd.no_take = piece->slices - at < 2 * ANSWER_SLICES;
			_cd_step(false);
			if (_cd.sent == COMMAND_NONE) {
				// The piece's last look: a take from now on would be waited for.
				_cd.no_take = true;
			} else if (slices > ANSWER_SLICES) {
				slices = ANSWER_SLICES;
			}
		}
		for (uint32_t c = 0; c < piece->channels; c++) {
			counts[c] += codec_qoa_slices_decode(&piece->qoa[c],
			    &piece->samples[(c * piece->slices + at) * CODEC_QOA_SLICE_SAMPLES], slices);
		}
	}
	piece->count = counts[0];
}

// The job. The job system purges the piece's own fields from this CPU's cache; the slices, which the master wrote into
// the window, are for the job to purge (cpu/job.h). The channels' are together, the first's first.
static void
_piece_job(void *arg)
{
	piece_t * const piece = arg;

	cpu_cache_area_purge((void *)(uintptr_t)piece->qoa[0].slice, piece->slices * piece->qoa[0].stride);
	_piece_decode(piece, false);
}

// The frame at get, if all of it is in the window: opens it. One that isn't the frame the file must have there is read
// again some times, since it may have been read wrong, and then the sound fails.
static bool
_frame_open(sound_t *s)
{
	const codec_qoa_info_t * const info = &s->file.info;
	const uint32_t size = _frame_size(info, s->decoder.frame);
	const uint32_t samples = _frame_samples(info, s->decoder.frame);

	if (s->decoder.ended || (int32_t)(s->decoder.put - s->decoder.get) < (int32_t)size) {
		return false;
	}

	const uint32_t at = s->decoder.get & (WINDOW_SIZE - 1);

	if (at + size > WINDOW_SIZE) {
		(void)memcpy(&s->window[WINDOW_SIZE], s->window, at + size - WINDOW_SIZE);
	}

	// Every offset of a frame is a multiple of 8 (qoa.h's sizes), and the window starts on a cache line.
	const uint32_t * const header = (const uint32_t *)(const void *)&s->window[at];
	bool good = header[0] == ((info->channels << HEADER_CHANNELS_SHIFT) | info->rate) &&
	    header[1] == ((samples << HEADER_SAMPLES_SHIFT) | size);

	for (uint32_t c = 0; good && c < info->channels; c++) {
		good = codec_qoa_frame_begin(&s->piece->qoa[c], header, size, c) == (int32_t)size;
	}
	if (good) {
		s->decoder.tries = 0;
		s->decoder.left = samples;
		return true;
	}

	s->stats.again_frame++;
	if (s->stats.bad_header[0] == 0 && s->stats.bad_header[1] == 0) {
		const uint32_t slot = (s->decoder.get / SECTOR_SIZE) % CODEC_STREAM_WINDOW_SECTORS;
		const uint32_t * const head = (const uint32_t *)(const void *)&s->window[slot * SECTOR_SIZE];

		s->stats.bad_header[0] = header[0];
		s->stats.bad_header[1] = header[1];
		s->stats.bad_where = (s->stats.loops << WHERE_LOOPS_SHIFT) | (s->decoder.frame & COUNT_MASK);
		s->stats.bad_get = s->decoder.get;
		s->stats.bad_slot = s->slot_info[slot];
		s->stats.bad_slot_before = s->slot_info[(slot + CODEC_STREAM_WINDOW_SECTORS - 1) % CODEC_STREAM_WINDOW_SECTORS];
		s->stats.bad_slot_head[0] = head[0];
		s->stats.bad_slot_head[1] = head[1];
	}
	s->decoder.tries++;
	if (s->decoder.tries > FRAME_TRIES) {
		codec_stream_sound_stop((uint32_t)(s - _sounds));
		s->state = CODEC_STREAM_FAILED;
		return false;
	}
	s->stats.read_again++;
	// A sector of the old sequence on its way ends first, and nothing more of it is taken this update.
	s->reads.takes = 0;
	s->reads.count_due = false;
	_cd_finish();
	_sequence_begin(s, _frame_offset(info, s->decoder.frame));
	return false;
}

// The open frame is all decoded: goes on to the next one, which after the last is the loop's.
static void
_frame_close(sound_t *s)
{
	s->decoder.get += _frame_size(&s->file.info, s->decoder.frame);
	s->decoder.frame++;
	if (s->decoder.frame < s->frames) {
		return;
	}
	if (!s->loop) {
		s->decoder.ended = true;
		return;
	}

	// The sequence goes on at the next sector, the one with the loop's frame.
	const uint32_t offset = _frame_offset(&s->file.info, s->loop_frame);

	s->decoder.get = ((s->decoder.get + SECTOR_MASK) & ~(uint32_t)SECTOR_MASK) + (offset & SECTOR_MASK);
	s->decoder.frame = s->loop_frame;
	s->decoder.skip = s->loop_skip;
	s->stats.loops++;
}

// Writes what is left of the decoded piece to the feed. False when there is no room for all of it yet.
static bool
_piece_write(sound_t *s)
{
	const piece_t * const piece = s->piece;
	const uint32_t left = piece->count - s->decoder.done;

	if (left == 0) {
		return true;
	}

	const int16_t * const samples[CHANNELS_MAX] = {
		&piece->samples[s->decoder.done],
		&piece->samples[piece->slices * CODEC_QOA_SLICE_SAMPLES + s->decoder.done]
	};

	s->decoder.done += scsp_sound_feed_write(&s->feed, samples, left);
	return s->decoder.done == piece->count;
}

// A piece was decoded.
static void
_piece_decoded(sound_t *s)
{
	// What comes before the loop's first sample isn't heard.
	s->decoder.done = (s->decoder.skip < s->piece->count) ? s->decoder.skip : s->piece->count;
	s->decoder.skip -= s->decoder.done;
	s->decoder.left -= s->piece->count;
	if (s->decoder.left == 0) {
		_frame_close(s);
	}
}

// Decodes up to slices slices of each channel into the feed, or with a job: the piece that was being decoded goes to
// the feed, and another is given out.
static void
_decode(sound_t *s, uint32_t slices)
{
	piece_t * const piece = s->piece;

	if (s->decoder.job != CPU_JOB_NONE) {
		if (!cpu_jobs_done(s->decoder.job)) {
			return;
		}
		s->decoder.job = CPU_JOB_NONE;
		_piece_decoded(s);
	}

	while (_piece_write(s) && slices != 0) {
		const uint32_t room = scsp_sound_feed_room_get(&s->feed) / CODEC_QOA_SLICE_SAMPLES;

		if (room == 0 || (s->decoder.left == 0 && !_frame_open(s))) {
			return;
		}

		uint32_t count = (s->decoder.left + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;

		count = (slices < count) ? slices : count;
		count = (room < count) ? room : count;
		count = (count < PIECE_SLICES) ? count : PIECE_SLICES;
		slices -= count;
		piece->channels = s->file.info.channels;
		piece->slices = count;

		if (s->config.workers == CPU_JOB_MASTER) {
			_piece_decode(piece, true);
			_piece_decoded(s);
			continue;
		}

		const uint32_t fields = offsetof(piece_t, samples);
		const cpu_job_t job = {
			.run = _piece_job,
			.arg = piece,
			.arg_size = fields,
			.out = piece,
			.out_size = fields + piece->channels * count * CODEC_QOA_SLICE_SAMPLES * sizeof(int16_t),
			.where = s->config.workers
		};

		// Nothing of the piece before is left: until this one is done there is nothing to write.
		piece->count = 0;
		s->decoder.done = 0;
		s->decoder.job = cpu_jobs_post(&job);
		return;
	}
}

// The slices of each channel to decode now: what the sound plays between two updates, or twice that when it's behind
// or hasn't started. A job isn't the master's time, so it's always the larger.
static uint32_t
_slices_wanted(sound_t *s)
{
	const uint32_t samples = (s->file.info.rate + s->config.updates - 1) / s->config.updates;
	const uint32_t slices = (samples + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;
	const bool more = s->state == CODEC_STREAM_STARTING || s->config.workers != CPU_JOB_MASTER ||
	    scsp_sound_feed_room_get(&s->feed) >= BEHIND_SAMPLES;
	const uint32_t wanted = more ? 2 * slices : slices;

	return (wanted < PIECE_SLICES) ? wanted : PIECE_SLICES;
}

// Whether all of the sound is in the feed.
static bool
_all_written(const sound_t *s)
{
	return s->decoder.ended && s->decoder.job == CPU_JOB_NONE && s->decoder.done == s->piece->count;
}

// Keeps the least there was ahead, looked at before more is put there.
static void
_least(sound_t *s)
{
	if (s->state != CODEC_STREAM_PLAYING || s->decoder.ended) {
		return;
	}

	const uint32_t ahead = scsp_sound_feed_ahead_get(&s->feed);

	if (ahead < s->stats.samples_ahead_min) {
		s->stats.samples_ahead_min = ahead;
	}
	if (s->reads.filled && s->reads.request != SECTOR_NONE && s->reads.buffered < s->stats.sectors_ahead_min) {
		s->stats.sectors_ahead_min = s->reads.buffered;
	}
}

// The sounds go on: their commands to the CD block go first, the decoding meanwhile, and the answers after (#951).
// Once all of a sound is in the feed, the feed isn't asked for room: it would take the slots' coming to the end for a
// delay. While something else has the drive, the sounds go on with what is in the CD block, and no more.
static void
_work(void)
{
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		if (_active(s)) {
			_least(s);
			s->reads.takes = UPDATE_SECTORS;
		}
	}
	_cd_step(false);
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		if (_active(s) && !_all_written(s)) {
			_decode(s, _slices_wanted(s));
		}
	}
	_cd_finish();
	_cd.no_take = false;
}

// ---------- The other reads ----------

// Reads ahead for the sounds, if they need it, before something else takes the drive. If the drive can't keep up a
// sound runs out, and the other read goes on.
static void
_ahead_wait(void)
{
	bool low = false;
	uint32_t underruns[CODEC_STREAM_SOUNDS];

	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		underruns[i] = s->feed.underruns;
		if (_active(s)) {
			(void)_poll(s);
			low = low || s->reads.buffered < CODEC_STREAM_SECTORS_LOW;
		}
	}
	if (!low) {
		return;
	}

	for (;;) {
		bool wanted = false;

		for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
			if (_active(&_sounds[i]) && _sounds[i].feed.underruns != underruns[i]) {
				return;
			}
			wanted = wanted || _wants_drive(&_sounds[i]);
		}
		if (!wanted) {
			return;
		}
		_drive_service();
		_work();
	}
}

// A range of sectors for something else, into memory, one for each command.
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

		while (cd_block_cmd_sector_number_get(READ_PARTITION) == 0) {
			_work();
		}
		if ((ret = cd_block_transfer_data(0, READ_PARTITION, out, size)) != 0) {
			return ret;
		}
		out += size;
		length -= size;
	}
	return 0;
}

// cd_block_sector_read()'s and cd_block_sectors_read()'s place while a sound plays (cd_block_read_hook_set()).
static int
_read(fad_t fad, void *output_buffer, uint32_t length)
{
	uint8_t *out = output_buffer;

	while (length != 0) {
		uint32_t sectors = (length + SECTOR_MASK) / SECTOR_SIZE;

		sectors = (sectors < CODEC_STREAM_READ_SECTORS) ? sectors : CODEC_STREAM_READ_SECTORS;

		const uint32_t size = (length < sectors * SECTOR_SIZE) ? length : sectors * SECTOR_SIZE;

		_ahead_wait();
		_drive_release();

		const int ret = _sectors_read(fad, out, size, sectors);

		if (ret != 0) {
			return ret;
		}
		fad += sectors;
		out += size;
		length -= size;
	}
	return 0;
}

// ---------- The calls ----------

// scsp_sound_init() takes the feeds' sound RAM back (scsp_sound_init_hook_set(), #409): what plays stops while the
// driver still runs, and a play answers CODEC_STREAM_ERROR_SOUND until the sound is initialized again.
static void
_sound_lost(void)
{
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		codec_stream_sound_stop(i);
		_sounds[i].feed.address = 0;
	}
}

static int32_t
_init(uint32_t sound, const codec_stream_config_t *config, uint8_t *window, uint32_t *slot_info, piece_t *piece)
{
	sound_t * const s = &_sounds[sound];

	if (config == NULL || config->channels < 1 || config->channels > CHANNELS_MAX ||
	    config->slot + config->channels > SLOT_COUNT || config->blocks < SCSP_SOUND_FEED_BLOCKS_MIN ||
	    config->blocks > SCSP_SOUND_FEED_BLOCKS_MAX || config->updates < CODEC_STREAM_UPDATES_MIN ||
	    config->updates > CODEC_STREAM_UPDATES_MAX || (config->workers & CPU_JOB_CPUS) == 0 ||
	    (config->workers & ~CPU_JOB_CPUS) != 0) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}
	// The other sound's slots are its own.
	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		const sound_t * const other = &_sounds[i];

		if (other != s && other->feed.address != 0 && config->slot < other->config.slot + other->config.channels &&
		    other->config.slot < config->slot + config->channels) {
			return CODEC_STREAM_ERROR_ARGUMENT;
		}
	}

	codec_stream_sound_stop(sound);
	s->state = CODEC_STREAM_STOPPED;
	// The feed taken since the last scsp_sound_init() is used again, as long as it has this shape: sound RAM isn't
	// given back but all at once, by scsp_sound_init(), so each call taking more of it ran out after a few (#409).
	if (s->feed.address != 0) {
		if (config->channels != s->feed.channels_max || config->blocks != s->feed.blocks) {
			return CODEC_STREAM_ERROR_SOUND;
		}
	} else if (scsp_sound_feed_alloc(&s->feed, config->channels, config->blocks) != SCSP_SOUND_OK) {
		s->feed.address = 0;
		return CODEC_STREAM_ERROR_SOUND;
	}
	scsp_sound_init_hook_set(_sound_lost);
	s->config = *config;
	s->window = window;
	s->slot_info = slot_info;
	s->piece = piece;
	if (config->workers != CPU_JOB_MASTER && !cpu_jobs_started()) {
		cpu_jobs_init();
	}
	return CODEC_STREAM_OK;
}

int32_t
codec_stream_init(const codec_stream_config_t *config)
{
	return _init(0, config, _window_0, _slot_info_0, &_piece_0);
}

int32_t
codec_stream_sound_init(uint32_t sound, const codec_stream_config_t *config)
{
	if (sound >= CODEC_STREAM_SOUNDS) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}
	if (sound == 0) {
		return codec_stream_init(config);
	}
	return _init(sound, config, _window_1, _slot_info_1, &_piece_1);
}

int32_t
codec_stream_file_open(const char *path, codec_stream_file_t *file)
{
	// Enough for the file's header and its first frame's; aligned for the transfer and the longwords.
	uint32_t head[(CODEC_QOA_FILE_HEADER_SIZE + CODEC_QOA_FRAME_HEADER_SIZE) / sizeof(uint32_t)];
	cdfs_path_entry_t entry;
	const int found = cdfs_path_find(path, &entry);

	if (found != 0 || entry.type != CDFS_ENTRY_TYPE_FILE) {
		return (found == -EIO) ? CODEC_STREAM_ERROR_READ : CODEC_STREAM_ERROR_NOT_FOUND;
	}
	if (entry.size < sizeof(head)) {
		return CODEC_STREAM_ERROR_FORMAT;
	}
	if (cd_block_sectors_read(entry.starting_fad, head, sizeof(head)) != 0) {
		return CODEC_STREAM_ERROR_READ;
	}
	if (codec_qoa_info_get(head, sizeof(head), &file->info) == CODEC_QOA_ERROR ||
	    file->info.channels > CHANNELS_MAX || file->info.rate < RATE_MIN || file->info.rate > SCSP_RATE ||
	    _file_size(&file->info) > entry.size) {
		return CODEC_STREAM_ERROR_FORMAT;
	}
	file->fad = entry.starting_fad;
	return CODEC_STREAM_OK;
}

int32_t
codec_stream_play(const codec_stream_file_t *file, const codec_stream_play_t *play)
{
	return codec_stream_sound_play(0, file, play);
}

int32_t
codec_stream_sound_play(uint32_t sound, const codec_stream_file_t *file, const codec_stream_play_t *play)
{
	if (sound >= CODEC_STREAM_SOUNDS) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}

	sound_t * const s = &_sounds[sound];

	if (s->feed.address == 0) {
		return CODEC_STREAM_ERROR_SOUND;
	}
	if (file == NULL || play == NULL || file->info.samples == 0 || file->info.channels < 1 ||
	    file->info.channels > s->config.channels || file->info.rate < RATE_MIN || file->info.rate > SCSP_RATE ||
	    play->pan > PAN_MAX) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}
	if (play->loop && (play->loop_start >= file->info.samples ||
	    file->info.samples - play->loop_start < CODEC_QOA_FRAME_SAMPLES)) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}
	// The drive is the background reads' while one is queued (cd-block/read.h, #682): refused, not cut.
	if (cd_read_busy()) {
		return CODEC_STREAM_ERROR_BUSY;
	}

	codec_stream_sound_stop(sound);

	s->file = *file;
	s->play = (scsp_sound_play_t) { .level = play->level, .pan = play->pan };
	_pitch(file->info.rate, &s->play);
	s->loop = play->loop;
	s->frames = _frames(&file->info);
	s->sectors = (_file_size(&file->info) + SECTOR_MASK) / SECTOR_SIZE;
	s->loop_frame = play->loop ? play->loop_start / CODEC_QOA_FRAME_SAMPLES : 0;
	s->loop_skip = play->loop ? play->loop_start % CODEC_QOA_FRAME_SAMPLES : 0;

	// The driver takes its commands at once: with the queue full, it's a moment until there is room.
	for (uint32_t i = 0; scsp_sound_feed_open(&s->feed, s->config.slot, (uint8_t)file->info.channels) != SCSP_SOUND_OK;
	    i++) {
		if (i != 0) {
			return CODEC_STREAM_ERROR_SOUND;
		}
		scsp_sound_sync();
	}

	(void)memset(&s->stats, 0, sizeof(s->stats));
	(void)memset(s->slot_info, 0, CODEC_STREAM_WINDOW_SECTORS * sizeof(s->slot_info[0]));
	s->stats.samples_ahead_min = UINT32_MAX;
	s->stats.sectors_ahead_min = UINT32_MAX;
	(void)memset(&s->decoder, 0, sizeof(s->decoder));
	s->decoder.job = CPU_JOB_NONE;
	s->piece->count = 0;
	(void)memset(&s->reads, 0, sizeof(s->reads));
	(void)cd_block_cmd_sector_length_set(SECTOR_LENGTH_2048);
	_sequence_begin(s, _frame_offset(&file->info, 0));

	cd_block_read_hook_set(_read);
	// What the program does for long with what it read, such as fs_load()'s unpacking, gives the sounds their turn
	// (#394).
	cd_block_service_hook_set(codec_stream_update);
	s->state = CODEC_STREAM_STARTING;
	if (_poll(s)) {
		_follow(s);
	}
	_schedule();
	return CODEC_STREAM_OK;
}

void
codec_stream_stop(void)
{
	codec_stream_sound_stop(0);
}

void
codec_stream_sound_stop(uint32_t sound)
{
	if (sound >= CODEC_STREAM_SOUNDS || !_active(&_sounds[sound])) {
		return;
	}

	sound_t * const s = &_sounds[sound];

	// A sector on its way ends first, and nothing more is asked for this sound.
	s->reads.takes = 0;
	s->reads.count_due = false;
	_cd_finish();
	if (s->decoder.job != CPU_JOB_NONE) {
		cpu_jobs_job_wait(s->decoder.job);
		s->decoder.job = CPU_JOB_NONE;
	}
	// As in codec_stream_sound_play().
	while (scsp_sound_feed_stop(&s->feed) == SCSP_SOUND_ERROR_QUEUE_FULL) {
		scsp_sound_sync();
	}
	if (_drive.owner == s) {
		_drive_release();
	}
	// What is left there would be 64 of the CD block's 200 sectors that the program's reads can't use.
	_partition_drop(s);
	s->state = CODEC_STREAM_STOPPED;
	if (!_any_active()) {
		cd_block_read_hook_set(NULL);
		cd_block_service_hook_set(NULL);
	}
}

void
codec_stream_update(void)
{
	if (!_any_active()) {
		return;
	}

	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		if (_active(s)) {
			s->reads.updates++;
			s->reads.count_due = s->reads.updates >= POLL_UPDATES || (s->reads.buffered == 0 && _range_left(s) != 0);
		}
	}
	_work();

	for (uint32_t i = 0; i < CODEC_STREAM_SOUNDS; i++) {
		sound_t * const s = &_sounds[i];

		// A frame that couldn't be read ends a sound.
		if (s->state == CODEC_STREAM_STARTING) {
			const uint32_t half = s->config.blocks / 2;
			const uint32_t blocks = (half > START_BLOCKS_MIN) ? half : START_BLOCKS_MIN;

			// Any answer but OK is tried again: the ring isn't clear yet, or the driver's queue is full.
			if ((_all_written(s) || scsp_sound_feed_ahead_get(&s->feed) >= blocks * BLOCK_SAMPLES) &&
			    scsp_sound_feed_start(&s->feed, &s->play) == SCSP_SOUND_OK) {
				s->state = CODEC_STREAM_PLAYING;
			}
		} else if (s->state == CODEC_STREAM_PLAYING && _all_written(s) && scsp_sound_feed_played_get(&s->feed)) {
			codec_stream_sound_stop(i);
		}
	}
}

codec_stream_state_t
codec_stream_state_get(void)
{
	return codec_stream_sound_state_get(0);
}

codec_stream_state_t
codec_stream_sound_state_get(uint32_t sound)
{
	return (sound < CODEC_STREAM_SOUNDS) ? _sounds[sound].state : CODEC_STREAM_STOPPED;
}

void
codec_stream_stats_get(codec_stream_stats_t *stats)
{
	codec_stream_sound_stats_get(0, stats);
}

void
codec_stream_sound_stats_get(uint32_t sound, codec_stream_stats_t *stats)
{
	if (sound >= CODEC_STREAM_SOUNDS) {
		(void)memset(stats, 0, sizeof(*stats));
		return;
	}

	const sound_t * const s = &_sounds[sound];

	*stats = s->stats;
	stats->underruns = s->feed.underruns;
	stats->silent_blocks = s->feed.silent_blocks;
	stats->samples_ahead = (s->state == CODEC_STREAM_PLAYING) ? scsp_sound_feed_ahead_get(&s->feed) : 0;
	stats->sectors_ahead = s->reads.buffered;
}

const scsp_sound_feed_t *
codec_stream_feed_get(void)
{
	return &_sounds[0].feed;
}

const scsp_sound_feed_t *
codec_stream_sound_feed_get(uint32_t sound)
{
	return (sound < CODEC_STREAM_SOUNDS) ? &_sounds[sound].feed : NULL;
}
