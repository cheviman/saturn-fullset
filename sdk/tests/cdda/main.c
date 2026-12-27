/**
 *    Name:         main.c
 *    Description:  The CD-DA test (#108): initializes the CD block and Janus's 68000 sound driver, sends
 *                  the CD-DA commands (level, play, pause, stop, a data read) at given frames, and records
 *                  what they returned and the CD block's status and FAD after each and on every frame, in
 *                  VDP2 VRAM, for sdk/tests/cdda.py.
 *    Version:      0.4.0
 *    Created:      23-11-2026
 *    Modified:     27-12-2026 (0.4.0: the track taken up where a read left it, #1092);
 *                  24-12-2026 (0.3.0: the field each loop frame starts in, #1032); 27-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Built ten times (CMakeLists.txt), CDDA_TEST 1 to 10: 1 plays the audio track once; 2 plays it with
 *    one repeat and takes the level a step down during the first pass; 3 plays, pauses, plays again (from
 *    the start) and stops; 4 plays and reads a data sector while it plays; 5 the
 *    control, the play with no level set (the CD plays, the SCSP lets nothing through); 6 the control, the
 *    levels set and no play; 7 plays it with two repeats and, in the third pass, when the CD block's reports
 *    carry the repeat count 2 in CR1's low byte, resets a selector (a command whose reply goes through
 *    cd-block_cmds.c's status check, which took that byte for FATAL, #236) and pauses;
 *    8 plays it without end, takes its place, reads a sector, goes on from the place and has the whole track
 *    repeated once; 9 the control, the same with cd_block_cdda_play() after the read, which starts over; 10 is 8
 *    with the repeat asked for only after the track's rest has ended.
 */

#include <janus.h>

#ifndef CDDA_TEST
#error "CDDA_TEST must be defined to 1 to 10"
#elif (CDDA_TEST < 1) || (CDDA_TEST > 10)
#error "CDDA_TEST must be 1 to 10"
#endif

// The back screen, which shows through everything: the frame is this colour, so a frame that is it means
// the program ran.
#define BACK_COLOR RGB1555(1, 0, 0, 16)

// The back screen's colour word: the last word of VDP2 VRAM.
#define BACK_SCREEN_ADDR VDP2_VRAM_ADDR(3, 0x01FFFE)

// The results, in VDP2 VRAM at VDP2_VRAM_ADDR(2, 0), where the analysis scripts read them from the
// emulator's vdp2-vram.bin: the program shows nothing from VRAM, so they disturb nothing.
#define RESULTS_ADDR VDP2_VRAM_ADDR(2, 0)

// The results' indices.
#define RES_MAGIC 0
#define RES_TEST 1
#define RES_PHASE 2
#define RES_FRAME_NOW 3
#define RES_DONE_AT_END 4
#define RES_INIT 5
#define RES_READ_RET 6
#define RES_READ_FNV 7
#define RES_READ_HEAD0 8
#define RES_READ_HEAD1 9
#define RES_EVENTS 10
#define RES_SENT 11
#define RES_FAILED 12
#define RES_FLAGS_BEFORE_RESET 13	// the CD block's report's low byte (flags and repeat count) just before the reset
#define RES_FIELD_NOW 14	// the field the loop frame RES_FRAME_NOW started in, from loop frame 0's
#define RES_REPEAT_FRAME 15	// the loop frame cd_block_cdda_place_repeat() was done in
#define RES_EVENT_BASE 16
#define RES_EVENT_COUNT 8
#define RES_EVENT_WORDS 4
#define RES_FRAMES_BASE 48
#define FRAMES_MAX 640
// The field each loop frame started in, from loop frame 0's: a command that blocks past a field makes a loop frame last
// several. cd_block_sector_read() from a play waits for its sector, 10 fields with the console's seek (#1032).
#define RES_FIELDS_BASE (RES_FRAMES_BASE + FRAMES_MAX)
#define RESULTS_SIZE (RES_FIELDS_BASE + FRAMES_MAX)
#define RESULTS ((volatile uint32_t *)RESULTS_ADDR)

// The results' values.
#define MAGIC 0x43444131 // "CDA1"
#define PHASE_DONE 0x00D0D0D0
#define EVENT_NONE 0xFFFFFFFF
#define FRAME_NONE 0xFFFFFFFF

// The disc's audio track and the data sector to read.
#define TRACK_AUDIO 2
#define READ_FAD 166

// EFSDL (ST-077-R2 p. 86, Table 4.29): 7 is 0 dB, a step down 6 dB, half the amplitude.
#define LEVEL_FULL SCSP_SOUND_CDDA_LEVEL_MAX
#define LEVEL_HALF (LEVEL_FULL - 1)
#define PAN_LEFT SCSP_SOUND_CDDA_PAN_LEFT
#define PAN_RIGHT SCSP_SOUND_CDDA_PAN_RIGHT

// The frames of the commands (frames of the loop): the levels first, so the play is heard from its first sample;
// a level change, a pause, a read and a stop well inside the track's 4 seconds (240 frames).
#define FRAME_LEVEL 5
#define FRAME_PLAY 10
#define FRAME_LEVEL_CHANGE 130
#define FRAME_PAUSE 100
#define FRAME_PLAY_AGAIN 160
#define FRAME_STOP 250
#define FRAME_READ 100
// Test 7's reset and pause: in the third pass, the track's 239.76 frames twice after FRAME_PLAY and 100 more.
#define FRAME_PAUSE_THIRD 590
// Test 10 asks for the repeat from here on: the track's 239.76 frames after FRAME_PLAY, and 50 more for the read and
// the drive's two seeks, so the rest has ended.
#define FRAME_REPEAT_LATE 300

// Test 7's Reset Selector: no flags, so it clears only that partition's buffers (cd-block/cmd.h), which a playing
// audio track doesn't use.
#define SELECTOR_RESET_PARTITION_ONLY 0
#define SELECTOR_FIRST 0

// The repeats: none, and one (the track twice).
#define REPEAT_NONE 0
#define REPEAT_ONCE 1
#define REPEAT_TWICE 2
#define REPEAT_FOREVER CD_BLOCK_CDDA_REPEAT_FOREVER

// The status words: the CD block's status in the high byte, the FAD (24 bits) below it, as cdda.py reads them.
#define STATUS_SHIFT 24
#define FAD_MASK 0xFFFFFF
#define TRACK_SHIFT 8

// A data sector's user data (Mode 1), and FNV-1a's 32-bit offset basis and prime, for the read's checksum.
#define SECTOR_SIZE 2048
#define FNV_OFFSET 0x811C9DC5
#define FNV_PRIME 0x01000193
#define BYTE_SHIFT 8

// The done frame per test.
#if CDDA_TEST == 1
#define DONE_FRAME 330
#elif CDDA_TEST == 2
#define DONE_FRAME 570
#elif CDDA_TEST == 3
#define DONE_FRAME 330
#elif CDDA_TEST == 4
#define DONE_FRAME 330
#elif CDDA_TEST == 5
#define DONE_FRAME 330
#elif CDDA_TEST == 6
#define DONE_FRAME 330
#elif CDDA_TEST == 7
#define DONE_FRAME 620
#else
#define DONE_FRAME 620
#endif

enum command_op {
	COMMAND_LEVEL,
	COMMAND_PLAY,
	COMMAND_PAUSE,
	COMMAND_STOP,
	COMMAND_READ,
	COMMAND_SELECTOR_RESET,
	COMMAND_PLACE_GET,
	COMMAND_PLACE_PLAY
};

struct command {
	uint32_t frame;
	enum command_op op;
	uint8_t a;
	uint8_t b;
	uint8_t c;
};

// Each test's commands, in the order they are sent.
static const struct command _commands[] = {
#if CDDA_TEST == 1
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_LEFT, LEVEL_FULL, PAN_LEFT },
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_RIGHT, LEVEL_FULL, PAN_RIGHT },
	{ FRAME_PLAY, COMMAND_PLAY, TRACK_AUDIO, TRACK_AUDIO, REPEAT_NONE },
#elif CDDA_TEST == 2
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_LEFT, LEVEL_FULL, PAN_LEFT },
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_RIGHT, LEVEL_FULL, PAN_RIGHT },
	{ FRAME_PLAY, COMMAND_PLAY, TRACK_AUDIO, TRACK_AUDIO, REPEAT_ONCE },
	{ FRAME_LEVEL_CHANGE, COMMAND_LEVEL, SCSP_SOUND_CDDA_LEFT, LEVEL_HALF, PAN_LEFT },
	{ FRAME_LEVEL_CHANGE, COMMAND_LEVEL, SCSP_SOUND_CDDA_RIGHT, LEVEL_HALF, PAN_RIGHT },
#elif CDDA_TEST == 3
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_LEFT, LEVEL_FULL, PAN_LEFT },
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_RIGHT, LEVEL_FULL, PAN_RIGHT },
	{ FRAME_PLAY, COMMAND_PLAY, TRACK_AUDIO, TRACK_AUDIO, REPEAT_NONE },
	{ FRAME_PAUSE, COMMAND_PAUSE, 0, 0, 0 },
	{ FRAME_PLAY_AGAIN, COMMAND_PLAY, TRACK_AUDIO, TRACK_AUDIO, REPEAT_NONE },
	{ FRAME_STOP, COMMAND_STOP, 0, 0, 0 },
#elif CDDA_TEST == 4
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_LEFT, LEVEL_FULL, PAN_LEFT },
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_RIGHT, LEVEL_FULL, PAN_RIGHT },
	{ FRAME_PLAY, COMMAND_PLAY, TRACK_AUDIO, TRACK_AUDIO, REPEAT_NONE },
	{ FRAME_READ, COMMAND_READ, 0, 0, 0 },
#elif CDDA_TEST == 5
	{ FRAME_PLAY, COMMAND_PLAY, TRACK_AUDIO, TRACK_AUDIO, REPEAT_NONE },
#elif CDDA_TEST == 6
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_LEFT, LEVEL_FULL, PAN_LEFT },
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_RIGHT, LEVEL_FULL, PAN_RIGHT },
#elif CDDA_TEST == 7
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_LEFT, LEVEL_FULL, PAN_LEFT },
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_RIGHT, LEVEL_FULL, PAN_RIGHT },
	{ FRAME_PLAY, COMMAND_PLAY, TRACK_AUDIO, TRACK_AUDIO, REPEAT_TWICE },
	{ FRAME_PAUSE_THIRD, COMMAND_SELECTOR_RESET, 0, 0, 0 },
	{ FRAME_PAUSE_THIRD, COMMAND_PAUSE, 0, 0, 0 },
#elif (CDDA_TEST == 8) || (CDDA_TEST == 10)
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_LEFT, LEVEL_FULL, PAN_LEFT },
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_RIGHT, LEVEL_FULL, PAN_RIGHT },
	{ FRAME_PLAY, COMMAND_PLAY, TRACK_AUDIO, TRACK_AUDIO, REPEAT_FOREVER },
	{ FRAME_READ, COMMAND_PLACE_GET, 0, 0, 0 },
	{ FRAME_READ, COMMAND_READ, 0, 0, 0 },
	{ FRAME_READ, COMMAND_PLACE_PLAY, 0, 0, 0 },
#elif CDDA_TEST == 9
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_LEFT, LEVEL_FULL, PAN_LEFT },
	{ FRAME_LEVEL, COMMAND_LEVEL, SCSP_SOUND_CDDA_RIGHT, LEVEL_FULL, PAN_RIGHT },
	{ FRAME_PLAY, COMMAND_PLAY, TRACK_AUDIO, TRACK_AUDIO, REPEAT_FOREVER },
	{ FRAME_READ, COMMAND_PLACE_GET, 0, 0, 0 },
	{ FRAME_READ, COMMAND_READ, 0, 0, 0 },
	{ FRAME_READ, COMMAND_PLAY, TRACK_AUDIO, TRACK_AUDIO, REPEAT_ONCE },
#endif
};

#define COMMAND_COUNT (sizeof(_commands) / sizeof(_commands[0]))

// The data read's buffer, a sector, aligned to 4 for the sector read.
static uint8_t _read_buffer[SECTOR_SIZE] __attribute__((aligned(4)));

// Where the track was when the read took the pickup, and whether its repeat is still to be asked for (tests 8 and 10).
static cd_block_cdda_place_t _place;
static bool _repeat_wanted;

// The first loop frame that asks for it.
#if CDDA_TEST == 10
#define FRAME_REPEAT_FIRST FRAME_REPEAT_LATE
#else
#define FRAME_REPEAT_FIRST 0
#endif

// The V-blank-ins so far.
static volatile uint32_t _fields;

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

void
user_init(void)
{
	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A,
	    VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_SCREEN_ADDR, BACK_COLOR);
	vdp2_tvmd_display_set();
}

static int32_t
_command_send(const struct command *command)
{
	switch (command->op) {
	case COMMAND_LEVEL:
		return scsp_sound_cdda_level_set(command->a, command->b, command->c);
	case COMMAND_PLAY:
		return cd_block_cdda_play(command->a, command->b, command->c);
	case COMMAND_PAUSE:
		return cd_block_cdda_pause();
	case COMMAND_STOP:
		return cd_block_cdda_stop();
	case COMMAND_READ:
		return cd_block_sector_read(READ_FAD, _read_buffer);
	case COMMAND_SELECTOR_RESET:
		return cd_block_cmd_selector_reset(SELECTOR_RESET_PARTITION_ONLY, SELECTOR_FIRST);
	case COMMAND_PLACE_GET:
		return cd_block_cdda_place_get(&_place);
	case COMMAND_PLACE_PLAY:
		_repeat_wanted = true;
		return cd_block_cdda_place_play(&_place);
	}

	return CD_BLOCK_CDDA_ERROR_ARGUMENT;
}

static uint32_t
_fnv1a(const uint8_t *data, uint32_t length)
{
	uint32_t h = FNV_OFFSET;

	for (uint32_t i = 0; i < length; i++) {
		h ^= data[i];
		h *= FNV_PRIME;
	}

	return h;
}

// A big-endian long from four bytes.
static uint32_t
_long(const uint8_t *p)
{
	uint32_t v = 0;

	for (uint32_t i = 0; i < sizeof(uint32_t); i++) {
		v = (v << BYTE_SHIFT) | p[i];
	}

	return v;
}

static void
_read_record(int32_t ret)
{
	volatile uint32_t *const results = RESULTS;

	results[RES_READ_RET] = (uint32_t)ret;
	results[RES_READ_FNV] = _fnv1a(_read_buffer, SECTOR_SIZE);
	results[RES_READ_HEAD0] = _long(&_read_buffer[0]);
	results[RES_READ_HEAD1] = _long(&_read_buffer[sizeof(uint32_t)]);
}

// The CD block's status as cdda.py reads it: the status code over the FAD; FRAME_NONE if it couldn't be read.
static uint32_t
_status_word(cd_block_status_t *status)
{
	if (cd_block_cmd_status_get(status) != 0) {
		return FRAME_NONE;
	}

	return ((uint32_t)status->cd_status << STATUS_SHIFT) | (status->fad & FAD_MASK);
}

void
main(void)
{
	volatile uint32_t *const results = RESULTS;

	// cd_block_init() first: the results are cleared below, so its return waits in a local.
	const int init = cd_block_init();

	scsp_sound_init();

	for (uint32_t i = 0; i < RESULTS_SIZE; i++) {
		results[i] = 0;
	}
	for (uint32_t i = 0; i < RES_EVENT_COUNT; i++) {
		for (uint32_t j = 0; j < RES_EVENT_WORDS; j++) {
			results[RES_EVENT_BASE + i * RES_EVENT_WORDS + j] = EVENT_NONE;
		}
	}
	for (uint32_t i = 0; i < FRAMES_MAX; i++) {
		results[RES_FRAMES_BASE + i] = FRAME_NONE;
		results[RES_FIELDS_BASE + i] = FRAME_NONE;
	}
	results[RES_MAGIC] = MAGIC;
	results[RES_TEST] = CDDA_TEST;
	results[RES_EVENTS] = COMMAND_COUNT;
	results[RES_READ_RET] = EVENT_NONE;
	results[RES_INIT] = (uint32_t)init;
	results[RES_REPEAT_FRAME] = FRAME_NONE;

	uint32_t next = 0;
	uint32_t field_first = 0;

	for (uint32_t frame = 0; ; frame++) {
		vdp2_sync();
		vdp2_sync_wait();

		if (frame == 0) {
			field_first = _fields;
		}

		const uint32_t field = _fields - field_first;

		if (frame < FRAMES_MAX) {
			results[RES_FIELDS_BASE + frame] = field;
		}

		while ((next < COMMAND_COUNT) && (_commands[next].frame == frame)) {
			// What the reset's reply will carry below its status: the report's low byte as it stands (#236).
			if (_commands[next].op == COMMAND_SELECTOR_RESET) {
				cd_block_status_t before;

				results[RES_FLAGS_BEFORE_RESET] = (_status_word(&before) == FRAME_NONE) ? EVENT_NONE :
				    before.flag_and_repeat_count;
			}

			const int32_t ret = _command_send(&_commands[next]);

			if (ret == 0) {
				results[RES_SENT]++;
			} else {
				results[RES_FAILED]++;
			}

			if (_commands[next].op == COMMAND_READ) {
				_read_record(ret);
			}

			cd_block_status_t status;
			const uint32_t status_word = _status_word(&status);
			const uint32_t track_index_word = (status_word == FRAME_NONE) ? EVENT_NONE :
			    (((uint32_t)status.track_number << TRACK_SHIFT) | (uint32_t)status.index_number);

			results[RES_EVENT_BASE + next * RES_EVENT_WORDS + 0] = frame;
			results[RES_EVENT_BASE + next * RES_EVENT_WORDS + 1] = (uint32_t)ret;
			results[RES_EVENT_BASE + next * RES_EVENT_WORDS + 2] = status_word;
			results[RES_EVENT_BASE + next * RES_EVENT_WORDS + 3] = track_index_word;

			next++;
		}

		if (_repeat_wanted && (frame >= FRAME_REPEAT_FIRST)) {
			const int ret = cd_block_cdda_place_repeat(&_place, REPEAT_ONCE);

			if (ret != CD_BLOCK_CDDA_WAIT) {
				_repeat_wanted = false;
				results[RES_REPEAT_FRAME] = (ret == 0) ? frame : FRAME_NONE;
			}
		}

		if (frame < FRAMES_MAX) {
			cd_block_status_t status;

			results[RES_FRAMES_BASE + frame] = _status_word(&status);
		}

		if (frame == DONE_FRAME) {
			results[RES_DONE_AT_END] = scsp_sound_done_get();
			results[RES_PHASE] = PHASE_DONE;
		}
		results[RES_FRAME_NOW] = frame;
		results[RES_FIELD_NOW] = field;
	}
}
