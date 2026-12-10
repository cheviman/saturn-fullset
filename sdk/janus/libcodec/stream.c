/**
 *    Name:         stream.c
 *    Description:  Streamed sound (#17): see stream.h. The drive's reads, the window in work RAM, the decoding and
 *                  the feed, from one call a turn of the program's loop; and the other reads while it plays.
 *    Version:      0.3.0
 *    Created:      30-11-2026
 *    Modified:     20-12-2026 (0.3.0: a play is refused while a background read is queued, #682);
 *                  16-12-2026 (0.2.4: the flags HIRQ has before each sector's transfer, #821);
 *                  15-12-2026 (0.2.3: the WAITs that came after the data, and where the first bad header was; 0.2.2: a
 *                  transfer the block answers WAIT is asked again; 0.2.1: read_again counted by its reason, and the
 *                  last failed transfer, #821);
 *                  01-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The file's sectors in the order they are played make a sequence: the file's from its first to its last, then,
 *    with a loop, from the one with loop_start's frame to the last again, over and over. The drive is asked for it
 *    in ranges, each after the one before has all come, and the CD block keeps it in order in one partition; so to
 *    know what any sector is, it's enough to count them. The window is the part of the sequence in work RAM, and the
 *    frames are found in it by the same order.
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

// The sectors an update takes from the CD block at most, about 1 ms each: 44.1 kHz stereo needs 0.9 an update at
// CODEC_STREAM_UPDATES_MIN.
#define UPDATE_SECTORS		2
// The updates between two looks at the partition, while what it's known to hold is enough: a look is a command (0.38
// ms on the native).
#define POLL_UPDATES		4
// How long nothing has come before the drive is asked whether it has stopped, in FRT ticks: 100 ms or more, as Janus
// starts the FRT (phi/8, 3.36 ticks a us at 26.8 MHz). FRC's 16 bits count less than the time between two looks when
// that is over 19.5 ms, so it's never less than that, and some updates more. A drive that is seeking or reading is
// left alone however long it takes: to ask it again would have it begin again.
#define QUIET_TICKS		336000
// The status's code, under its flags (cd-block_cmds.c).
#define STATUS_CODE_MASK	0x0F
// The times a count of the partition's sectors that went down is asked for before it's believed.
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
// The status byte cd_block_transfer_data() returns when the block answered a command with the WAIT flag; Janus's
// CD_STATUS_TIMEOUT (0xAA, cd-block_init.c, DRDY never came) has that bit too, so it's told apart by its value.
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
// A window slot's record (_slot_info, codec_stream_stats_t's bad_slot): the file's sector in its low 16 bits, the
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

static piece_t _piece;
// The window, and room after it for what a frame that reaches its end goes on with at its start.
static uint8_t _window[WINDOW_SIZE + CODEC_QOA_FRAME_SIZE(CHANNELS_MAX)] __aligned(CACHE_LINE);
// Each window slot's record of the transfer that filled it (SLOT_*_SHIFT), for the first bad header (#821).
static uint32_t _slot_info[CODEC_STREAM_WINDOW_SECTORS];

_Static_assert((WINDOW_SIZE & (WINDOW_SIZE - 1)) == 0, "a position in the window is its low bits");
_Static_assert(CODEC_STREAM_SECTORS_AHEAD > CODEC_STREAM_SECTORS_LOW, "a range has at least a sector");
_Static_assert(PIECE_SLICES * CODEC_QOA_SLICE_SAMPLES < BLOCK_SAMPLES, "a piece is less than a block");

static scsp_sound_feed_t _feed;
static codec_stream_config_t _config;
static codec_stream_state_t _state = CODEC_STREAM_STOPPED;
static codec_stream_stats_t _stats;

// What plays: the file's shape, and how it plays.
static struct {
	codec_stream_file_t file;
	scsp_sound_play_t play;
	bool loop;
	uint32_t frames;
	uint32_t sectors;
	uint32_t loop_frame;
	uint32_t loop_skip;
} _sound;

// The drive's side. requested, taken and buffered are counts of the sequence's sectors: those asked of the drive,
// those taken into the window, and those in the partition when it was last looked at. request and take are the
// file's sectors that come next in each. range and range_count are the last range asked for, and ours says that the
// drive was left reading it, and nothing done here has taken it away.
static struct {
	uint32_t requested;
	uint32_t taken;
	uint32_t buffered;
	uint32_t request;
	uint32_t take;
	uint32_t range;
	uint32_t range_count;
	bool ours;
	// FRC at the last look, and the ticks since something came; the updates since that look; and whether a whole range
	// has come since the start, and so there is as much ahead as there will be.
	uint16_t looked;
	uint32_t quiet;
	uint32_t updates;
	bool filled;
} _drive;

// The decoding's side. put and get are positions in the sequence, in bytes, as far as each has got: the window holds
// what is between them. frame is the one at get, and its left samples once it's open. skip are the samples still to
// be decoded and not heard, before a loop's first. done is how many of the piece's are in the feed already.
static struct {
	uint32_t put;
	uint32_t get;
	uint32_t frame;
	uint32_t left;
	uint32_t skip;
	uint32_t tries;
	uint32_t done;
	cpu_job_id_t job;
	bool ended;
} _decoder;

static int _read(fad_t fad, void *output_buffer, uint32_t length);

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
_sector_next(uint32_t sector)
{
	if (sector + 1 < _sound.sectors) {
		return sector + 1;
	}
	return _sound.loop ? _frame_offset(&_sound.file.info, _sound.loop_frame) / SECTOR_SIZE : SECTOR_NONE;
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

// The sectors of the last range that haven't come.
static uint32_t
_range_left(void)
{
	return _drive.requested - _drive.taken - _drive.buffered;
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
// (cd-block_cdda.c) is for data as for audio. A sector still on its way goes to this partition while the drive is
// connected to it, and would be taken for another's, so nothing else is asked of either until the drive says it has
// stopped. //? That no sector comes after that isn't in any manual we have.
static void
_drive_halt(void)
{
	if (_drive.ours && _range_left() != 0) {
		(void)cd_block_cdda_pause();
		for (uint32_t i = 0; i < HALT_TRIES && !_drive_stopped(); i++) {
		}
	}
	_drive.ours = false;
}

// The sequence goes on from what is in the window, and nothing in the CD block counts: it's asked for again.
static void
_partition_drop(void)
{
	_drive_halt();
	(void)cd_block_cmd_selector_reset(0, CODEC_STREAM_PARTITION);
	_drive.requested = _drive.taken;
	_drive.request = _drive.take;
	_drive.buffered = 0;
	_drive.quiet = 0;
	_drive.updates = 0;
}

// What had been read is lost, or can't be trusted.
static void
_read_again(void)
{
	_stats.read_again++;
	_partition_drop();
}

// The sequence begins again at an offset of the file, with nothing in the window.
static void
_sequence_begin(uint32_t offset)
{
	_decoder.put = 0;
	_decoder.get = offset & SECTOR_MASK;
	_drive.take = offset / SECTOR_SIZE;
	_partition_drop();
}

// Looks at how many sectors the partition has. False when something else emptied it.
static bool
_poll(void)
{
	const uint32_t known = _drive.buffered;
	const uint16_t now = cpu_frt_count_get();
	uint32_t count = 0;

	// cd_block_cmd_sector_number_get() gives 0 for a command that failed too: it's asked again before it's believed.
	for (uint32_t i = 0; i < POLL_TRIES; i++) {
		count = (uint32_t)cd_block_cmd_sector_number_get(CODEC_STREAM_PARTITION);
		if (count >= known) {
			break;
		}
	}
	_drive.updates = 0;
	_drive.quiet += (uint16_t)(now - _drive.looked);
	_drive.looked = now;

	// Only this code takes sectors out, and no more come than it asked for.
	const uint32_t asked = _drive.requested - _drive.taken;

	if (count < known || count > asked) {
		if (count < known) {
			_stats.again_fewer++;
			_stats.again_count = (count << COUNT_SHIFT) | (known & COUNT_MASK);
		} else {
			_stats.again_more++;
			_stats.again_count = (count << COUNT_SHIFT) | (asked & COUNT_MASK);
		}
		_read_again();
		return false;
	}
	if (count != known) {
		_drive.quiet = 0;
	}
	_drive.buffered = count;
	return true;
}

// Has the drive read what hasn't come of the last range.
static void
_range_play(void)
{
	const uint32_t left = _range_left();

	_drive.quiet = 0;
	_drive.ours = cd_block_cmd_cd_dev_connection_set(CODEC_STREAM_PARTITION) == 0 &&
	    cd_block_cmd_disk_play(0, _sound.file.fad + _drive.range + _drive.range_count - left, (int32_t)left) == 0;
}

// Looks at the partition, and has the drive read what comes next if it's time to, or go on if it stopped.
static void
_drive_service(void)
{
	if (!_poll()) {
		return;
	}

	if (_range_left() == 0) {
		_drive.ours = false;
		_drive.filled = _drive.filled || _drive.requested != 0;
		if (_drive.request == SECTOR_NONE || _drive.buffered > CODEC_STREAM_SECTORS_LOW) {
			return;
		}

		// To the file's last sector at most: what comes after that one is elsewhere on the disc.
		const uint32_t room = CODEC_STREAM_SECTORS_AHEAD - _drive.buffered;
		const uint32_t to_end = _sound.sectors - _drive.request;

		_drive.range = _drive.request;
		_drive.range_count = (room < to_end) ? room : to_end;
		_drive.requested += _drive.range_count;
		_drive.request = _sector_next(_drive.range + _drive.range_count - 1);
		_range_play();
		return;
	}

	if (!_drive.ours || (_drive.quiet >= QUIET_TICKS && _drive_stopped())) {
		_stats.resumed++;
		_range_play();
	}
}

// Stops the stream's read, if it's under way, so another can begin, and counts what came of it.
static void
_drive_release(void)
{
	if (_poll()) {
		_drive_halt();
		(void)_poll();
	}
}

// Is ret, cd_block_transfer_data()'s return, a status byte with the WAIT flag? On the console (#821) the block
// answered the stream's 0x63 with 0x83 and left HIRQ without DRDY or EHST: the command wasn't carried out and the
// sector is still in the partition, so the same command is asked again.
//? That WAIT means "not carried out, ask again" is read from that HIRQ and the CR2-CR4 status report, not from a
// manual.
static bool
_transfer_waited(int ret)
{
	return (ret > 0) && (ret != CD_STATUS_REJECT) && (ret != STATUS_TIMEOUT) && ((ret & CD_STATUS_WAIT) != 0);
}

// One sector from the partition into the window, asked again while the block answers WAIT, up to TRANSFER_TRIES times
// in a row: cd_block_transfer_data()'s last return. The slot's record is written when it went through.
static int
_sector_take(void)
{
	const uint32_t slot = (_decoder.put / SECTOR_SIZE) % CODEC_STREAM_WINDOW_SECTORS;
	uint32_t waits = 0;
	uint32_t ends = 0;
	int ret;

	// What a transfer's wait could take for its own before the command: music 0.1.5 on the console had a sector 96
	// bytes late at each loop, read before its data was in DTR (#821).
	const uint16_t hirq = CD_REG16(CD_HIRQ);

	if ((hirq & HIRQ_EHST) == 0) {
		_stats.xfer_ehst_down++;
	}
	if ((hirq & HIRQ_DRDY) != 0) {
		_stats.xfer_drdy_up++;
	}
	for (;;) {
		ret = cd_block_transfer_data(0, CODEC_STREAM_PARTITION, &_window[_decoder.put & (WINDOW_SIZE - 1)],
		    SECTOR_SIZE);
		if (!_transfer_waited(ret) || waits == TRANSFER_TRIES) {
			break;
		}
		waits++;
		_stats.xfer_waits++;
		if ((CD_REG16(CD_HIRQ) & HIRQ_DRDY) != 0) {
			ends++;
			_stats.xfer_waits_end++;
		}
	}
	if (waits > _stats.xfer_waits_most) {
		_stats.xfer_waits_most = waits;
	}
	if (ret == 0) {
		_slot_info[slot] = (_drive.take & COUNT_MASK) | (waits << SLOT_WAITS_SHIFT) |
		    ((ends & SLOT_FIELD_MASK) << SLOT_ENDS_SHIFT);
	}
	return ret;
}

// Takes up to sectors sectors from the CD block into the window, one for each Get Then Delete Sector Data: what a
// SAROO needs (docs/research.md).
static void
_sectors_take(uint32_t sectors)
{
	for (; sectors != 0 && _drive.buffered != 0; sectors--) {
		// The window's oldest sector is the one get is in.
		if (_decoder.put - (_decoder.get & ~(uint32_t)SECTOR_MASK) > WINDOW_SIZE - SECTOR_SIZE) {
			return;
		}
		const int ret = _sector_take();

		if (ret != 0) {
			_stats.again_transfer++;
			_stats.xfer_error = (uint32_t)ret;
			_stats.xfer_hirq = CD_REG16(CD_HIRQ);
			_stats.xfer_cr[0] = CD_REG16(CD_CR1);
			_stats.xfer_cr[1] = CD_REG16(CD_CR2);
			_stats.xfer_cr[2] = CD_REG16(CD_CR3);
			_stats.xfer_cr[3] = CD_REG16(CD_CR4);
			_read_again();
			return;
		}
		_decoder.put += SECTOR_SIZE;
		_drive.buffered--;
		_drive.taken++;
		_drive.take = _sector_next(_drive.take);
		_stats.sectors++;
	}
}

// ---------- The decoding ----------

static void
_piece_decode(piece_t *piece)
{
	for (uint32_t c = 0; c < piece->channels; c++) {
		piece->count = codec_qoa_slices_decode(&piece->qoa[c],
		    &piece->samples[c * piece->slices * CODEC_QOA_SLICE_SAMPLES], piece->slices);
	}
}

// The job. The job system purges the piece's own fields from this CPU's cache; the slices, which the master wrote into
// the window, are for the job to purge (cpu/job.h). The channels' are together, the first's first.
static void
_piece_job(void *arg)
{
	piece_t * const piece = arg;

	cpu_cache_area_purge((void *)(uintptr_t)piece->qoa[0].slice, piece->slices * piece->qoa[0].stride);
	_piece_decode(piece);
}

// The frame at get, if all of it is in the window: opens it. One that isn't the frame the file must have there is read
// again some times, since it may have been read wrong, and then the sound fails.
static bool
_frame_open(void)
{
	const codec_qoa_info_t * const info = &_sound.file.info;
	const uint32_t size = _frame_size(info, _decoder.frame);
	const uint32_t samples = _frame_samples(info, _decoder.frame);

	if (_decoder.ended || (int32_t)(_decoder.put - _decoder.get) < (int32_t)size) {
		return false;
	}

	const uint32_t at = _decoder.get & (WINDOW_SIZE - 1);

	if (at + size > WINDOW_SIZE) {
		(void)memcpy(&_window[WINDOW_SIZE], _window, at + size - WINDOW_SIZE);
	}

	// Every offset of a frame is a multiple of 8 (qoa.h's sizes), and the window starts on a cache line.
	const uint32_t * const header = (const uint32_t *)(const void *)&_window[at];
	bool good = header[0] == ((info->channels << HEADER_CHANNELS_SHIFT) | info->rate) &&
	    header[1] == ((samples << HEADER_SAMPLES_SHIFT) | size);

	for (uint32_t c = 0; good && c < info->channels; c++) {
		good = codec_qoa_frame_begin(&_piece.qoa[c], header, size, c) == (int32_t)size;
	}
	if (good) {
		_decoder.tries = 0;
		_decoder.left = samples;
		return true;
	}

	_stats.again_frame++;
	if (_stats.bad_header[0] == 0 && _stats.bad_header[1] == 0) {
		const uint32_t slot = (_decoder.get / SECTOR_SIZE) % CODEC_STREAM_WINDOW_SECTORS;
		const uint32_t * const head = (const uint32_t *)(const void *)&_window[slot * SECTOR_SIZE];

		_stats.bad_header[0] = header[0];
		_stats.bad_header[1] = header[1];
		_stats.bad_where = (_stats.loops << WHERE_LOOPS_SHIFT) | (_decoder.frame & COUNT_MASK);
		_stats.bad_get = _decoder.get;
		_stats.bad_slot = _slot_info[slot];
		_stats.bad_slot_before = _slot_info[(slot + CODEC_STREAM_WINDOW_SECTORS - 1) % CODEC_STREAM_WINDOW_SECTORS];
		_stats.bad_slot_head[0] = head[0];
		_stats.bad_slot_head[1] = head[1];
	}
	_decoder.tries++;
	if (_decoder.tries > FRAME_TRIES) {
		codec_stream_stop();
		_state = CODEC_STREAM_FAILED;
		return false;
	}
	_stats.read_again++;
	_sequence_begin(_frame_offset(info, _decoder.frame));
	return false;
}

// The open frame is all decoded: goes on to the next one, which after the last is the loop's.
static void
_frame_close(void)
{
	_decoder.get += _frame_size(&_sound.file.info, _decoder.frame);
	_decoder.frame++;
	if (_decoder.frame < _sound.frames) {
		return;
	}
	if (!_sound.loop) {
		_decoder.ended = true;
		return;
	}

	// The sequence goes on at the next sector, the one with the loop's frame.
	const uint32_t offset = _frame_offset(&_sound.file.info, _sound.loop_frame);

	_decoder.get = ((_decoder.get + SECTOR_MASK) & ~(uint32_t)SECTOR_MASK) + (offset & SECTOR_MASK);
	_decoder.frame = _sound.loop_frame;
	_decoder.skip = _sound.loop_skip;
	_stats.loops++;
}

// Writes what is left of the decoded piece to the feed. False when there is no room for all of it yet.
static bool
_piece_write(void)
{
	const uint32_t left = _piece.count - _decoder.done;

	if (left == 0) {
		return true;
	}

	const int16_t * const samples[CHANNELS_MAX] = {
		&_piece.samples[_decoder.done],
		&_piece.samples[_piece.slices * CODEC_QOA_SLICE_SAMPLES + _decoder.done]
	};

	_decoder.done += scsp_sound_feed_write(&_feed, samples, left);
	return _decoder.done == _piece.count;
}

// A piece was decoded.
static void
_piece_decoded(void)
{
	// What comes before the loop's first sample isn't heard.
	_decoder.done = (_decoder.skip < _piece.count) ? _decoder.skip : _piece.count;
	_decoder.skip -= _decoder.done;
	_decoder.left -= _piece.count;
	if (_decoder.left == 0) {
		_frame_close();
	}
}

// Decodes up to slices slices of each channel into the feed, or with a job: the piece that was being decoded goes to
// the feed, and another is given out.
static void
_decode(uint32_t slices)
{
	if (_decoder.job != CPU_JOB_NONE) {
		if (!cpu_jobs_done(_decoder.job)) {
			return;
		}
		_decoder.job = CPU_JOB_NONE;
		_piece_decoded();
	}

	while (_piece_write() && slices != 0) {
		const uint32_t room = scsp_sound_feed_room_get(&_feed) / CODEC_QOA_SLICE_SAMPLES;

		if (room == 0 || (_decoder.left == 0 && !_frame_open())) {
			return;
		}

		uint32_t count = (_decoder.left + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;

		count = (slices < count) ? slices : count;
		count = (room < count) ? room : count;
		count = (count < PIECE_SLICES) ? count : PIECE_SLICES;
		slices -= count;
		_piece.channels = _sound.file.info.channels;
		_piece.slices = count;

		if (_config.workers == CPU_JOB_MASTER) {
			_piece_decode(&_piece);
			_piece_decoded();
			continue;
		}

		const uint32_t fields = offsetof(piece_t, samples);
		const cpu_job_t job = {
			.run = _piece_job,
			.arg = &_piece,
			.arg_size = fields,
			.out = &_piece,
			.out_size = fields + _piece.channels * count * CODEC_QOA_SLICE_SAMPLES * sizeof(int16_t),
			.where = _config.workers
		};

		// Nothing of the piece before is left: until this one is done there is nothing to write.
		_piece.count = 0;
		_decoder.done = 0;
		_decoder.job = cpu_jobs_post(&job);
		return;
	}
}

// The slices of each channel to decode now: what the sound plays between two updates, or twice that when it's behind
// or hasn't started. A job isn't the master's time, so it's always the larger.
static uint32_t
_slices_wanted(void)
{
	const uint32_t samples = (_sound.file.info.rate + _config.updates - 1) / _config.updates;
	const uint32_t slices = (samples + CODEC_QOA_SLICE_SAMPLES - 1) / CODEC_QOA_SLICE_SAMPLES;
	const bool more = _state == CODEC_STREAM_STARTING || _config.workers != CPU_JOB_MASTER ||
	    scsp_sound_feed_room_get(&_feed) >= BEHIND_SAMPLES;
	const uint32_t wanted = more ? 2 * slices : slices;

	return (wanted < PIECE_SLICES) ? wanted : PIECE_SLICES;
}

static bool
_active(void)
{
	return _state == CODEC_STREAM_STARTING || _state == CODEC_STREAM_PLAYING;
}

// Whether all of the sound is in the feed.
static bool
_all_written(void)
{
	return _decoder.ended && _decoder.job == CPU_JOB_NONE && _decoder.done == _piece.count;
}

// Keeps the least there was ahead, looked at before more is put there.
static void
_least(void)
{
	if (_state != CODEC_STREAM_PLAYING || _decoder.ended) {
		return;
	}

	const uint32_t ahead = scsp_sound_feed_ahead_get(&_feed);

	if (ahead < _stats.samples_ahead_min) {
		_stats.samples_ahead_min = ahead;
	}
	if (_drive.filled && _drive.request != SECTOR_NONE && _drive.buffered < _stats.sectors_ahead_min) {
		_stats.sectors_ahead_min = _drive.buffered;
	}
}

// The sound goes on while something else has the drive: with what is in the CD block, and no more. Once all of it is
// in the feed, the feed isn't asked for room: it would take the slots' coming to the end for a delay.
static void
_work(void)
{
	if (!_active()) {
		return;
	}
	_least();
	if (!_all_written()) {
		_decode(_slices_wanted());
	}
	_sectors_take(UPDATE_SECTORS);
}

// ---------- The other reads ----------

// Reads ahead for the sound, if it needs it, before something else takes the drive. If the drive can't keep up the
// sound runs out, and the other read goes on.
static void
_ahead_wait(void)
{
	if (!_active()) {
		return;
	}
	(void)_poll();
	if (_drive.buffered >= CODEC_STREAM_SECTORS_LOW) {
		return;
	}

	const uint32_t underruns = _feed.underruns;

	while (_active() && _feed.underruns == underruns) {
		if (_range_left() == 0 && (_drive.request == SECTOR_NONE || _drive.buffered > CODEC_STREAM_SECTORS_LOW)) {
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

// scsp_sound_init() takes the feed's sound RAM back (scsp_sound_init_hook_set(), #409): what plays stops while the
// driver still runs, and codec_stream_play() answers CODEC_STREAM_ERROR_SOUND until codec_stream_init() takes it again.
static void
_sound_lost(void)
{
	codec_stream_stop();
	_feed.address = 0;
}

int32_t
codec_stream_init(const codec_stream_config_t *config)
{
	if (config == NULL || config->channels < 1 || config->channels > CHANNELS_MAX ||
	    config->slot + config->channels > SLOT_COUNT || config->blocks < SCSP_SOUND_FEED_BLOCKS_MIN ||
	    config->blocks > SCSP_SOUND_FEED_BLOCKS_MAX || config->updates < CODEC_STREAM_UPDATES_MIN ||
	    config->updates > CODEC_STREAM_UPDATES_MAX || (config->workers & CPU_JOB_CPUS) == 0 ||
	    (config->workers & ~CPU_JOB_CPUS) != 0) {
		return CODEC_STREAM_ERROR_ARGUMENT;
	}

	codec_stream_stop();
	_state = CODEC_STREAM_STOPPED;
	// The feed taken since the last scsp_sound_init() is used again, as long as it has this shape: sound RAM isn't
	// given back but all at once, by scsp_sound_init(), so each call taking more of it ran out after a few (#409).
	if (_feed.address != 0) {
		if (config->channels != _feed.channels_max || config->blocks != _feed.blocks) {
			return CODEC_STREAM_ERROR_SOUND;
		}
	} else if (scsp_sound_feed_alloc(&_feed, config->channels, config->blocks) != SCSP_SOUND_OK) {
		_feed.address = 0;
		return CODEC_STREAM_ERROR_SOUND;
	}
	scsp_sound_init_hook_set(_sound_lost);
	_config = *config;
	if (config->workers != CPU_JOB_MASTER && !cpu_jobs_started()) {
		cpu_jobs_init();
	}
	return CODEC_STREAM_OK;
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
	if (_feed.address == 0) {
		return CODEC_STREAM_ERROR_SOUND;
	}
	if (file == NULL || play == NULL || file->info.samples == 0 || file->info.channels < 1 ||
	    file->info.channels > _config.channels || file->info.rate < RATE_MIN || file->info.rate > SCSP_RATE ||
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

	codec_stream_stop();

	_sound.file = *file;
	_sound.play = (scsp_sound_play_t) { .level = play->level, .pan = play->pan };
	_pitch(file->info.rate, &_sound.play);
	_sound.loop = play->loop;
	_sound.frames = _frames(&file->info);
	_sound.sectors = (_file_size(&file->info) + SECTOR_MASK) / SECTOR_SIZE;
	_sound.loop_frame = play->loop ? play->loop_start / CODEC_QOA_FRAME_SAMPLES : 0;
	_sound.loop_skip = play->loop ? play->loop_start % CODEC_QOA_FRAME_SAMPLES : 0;

	// The driver takes its commands at once: with the queue full, it's a moment until there is room.
	for (uint32_t i = 0; scsp_sound_feed_open(&_feed, _config.slot, (uint8_t)file->info.channels) != SCSP_SOUND_OK;
	    i++) {
		if (i != 0) {
			return CODEC_STREAM_ERROR_SOUND;
		}
		scsp_sound_sync();
	}

	(void)memset(&_stats, 0, sizeof(_stats));
	(void)memset(_slot_info, 0, sizeof(_slot_info));
	_stats.samples_ahead_min = UINT32_MAX;
	_stats.sectors_ahead_min = UINT32_MAX;
	(void)memset(&_decoder, 0, sizeof(_decoder));
	_decoder.job = CPU_JOB_NONE;
	_piece.count = 0;
	(void)memset(&_drive, 0, sizeof(_drive));
	(void)cd_block_cmd_sector_length_set(SECTOR_LENGTH_2048);
	_sequence_begin(_frame_offset(&file->info, 0));

	cd_block_read_hook_set(_read);
	// What the program does for long with what it read, such as fs_load()'s unpacking, gives the sound its turn (#394).
	cd_block_service_hook_set(codec_stream_update);
	_state = CODEC_STREAM_STARTING;
	_drive_service();
	return CODEC_STREAM_OK;
}

void
codec_stream_stop(void)
{
	if (!_active()) {
		return;
	}

	if (_decoder.job != CPU_JOB_NONE) {
		cpu_jobs_job_wait(_decoder.job);
		_decoder.job = CPU_JOB_NONE;
	}
	// As in codec_stream_play().
	while (scsp_sound_feed_stop(&_feed) == SCSP_SOUND_ERROR_QUEUE_FULL) {
		scsp_sound_sync();
	}
	_drive_release();
	// What is left there would be 64 of the CD block's 200 sectors that the program's reads can't use.
	_partition_drop();
	cd_block_read_hook_set(NULL);
	cd_block_service_hook_set(NULL);
	_state = CODEC_STREAM_STOPPED;
}

void
codec_stream_update(void)
{
	if (!_active()) {
		return;
	}

	_work();
	if (!_active()) {
		// A frame that couldn't be read ended it.
		return;
	}
	_drive.updates++;
	if (_drive.updates >= POLL_UPDATES || (_drive.buffered == 0 && _range_left() != 0)) {
		_drive_service();
	}

	if (_state == CODEC_STREAM_STARTING) {
		const uint32_t half = _config.blocks / 2;
		const uint32_t blocks = (half > START_BLOCKS_MIN) ? half : START_BLOCKS_MIN;

		// Any answer but OK is tried again: the ring isn't clear yet, or the driver's queue is full.
		if ((_all_written() || scsp_sound_feed_ahead_get(&_feed) >= blocks * BLOCK_SAMPLES) &&
		    scsp_sound_feed_start(&_feed, &_sound.play) == SCSP_SOUND_OK) {
			_state = CODEC_STREAM_PLAYING;
		}
	} else if (_all_written() && scsp_sound_feed_played_get(&_feed)) {
		codec_stream_stop();
	}
}

codec_stream_state_t
codec_stream_state_get(void)
{
	return _state;
}

void
codec_stream_stats_get(codec_stream_stats_t *stats)
{
	*stats = _stats;
	stats->underruns = _feed.underruns;
	stats->silent_blocks = _feed.silent_blocks;
	stats->samples_ahead = (_state == CODEC_STREAM_PLAYING) ? scsp_sound_feed_ahead_get(&_feed) : 0;
	stats->sectors_ahead = _drive.buffered;
}

const scsp_sound_feed_t *
codec_stream_feed_get(void)
{
	return &_feed;
}
