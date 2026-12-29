/**
 *    Name:         main.c
 *    Description:  A background read whose struct is on a function's stack (#994): the function returns, its stack is
 *                  written over, and cd_read_update() must have nothing to do with it. Each case waits for the read
 *                  or lets it go with cd_read_wait() and cd_read_release(). Built with CD_READ_WAIT_OLD they do what
 *                  programs did without them, the control: the read's end comes between the last update and the test.
 *                  It reads the disc's own first sectors, so it needs no file.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines, on the master's SCI (and the screen), numbers decimal:
 *      "case <name> <state> <right> <told> <after>"  the read's state when the function returned (cd_read_state_t),
 *                  whether its bytes are right, how many times it was told by then, and how many calls came from
 *                  the stack that had been written over
 *      "fields <wait> <limit>"  how long the wait of the case "wait" took, and that of "limit", in fields
 *      "done"
 */

#include <janus.h>

#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef CD_READ_WAIT_OLD
#define VERSION		"cd_read_wait old 0.1.0 (#994)"
#else
#define VERSION		"cd_read_wait 0.1.0 (#994)"
#endif

// The volume descriptor's sector, which every disc of the SDK has: 150 sectors of pregap and ISO 9660's 16.
#define READ_FAD	(150U + 16U)
#define READ_SECTORS	32U
#define READ_BYTES	(READ_SECTORS * CDFS_SECTOR_SIZE)
// A read that has not ended yet when it is let go, or when a wait of LIMIT_FIELDS gives up: the drive needs over a
// second for it at double speed. The disc's sectors from its 16th on, which FILL.BIN makes sure it has.
#define LONG_SECTORS	200U
#define LONG_BYTES	(LONG_SECTORS * CDFS_SECTOR_SIZE)
#define LIMIT_FIELDS	10U
// The stack written over: more than the frames of the functions that had the read.
#define STACK_WORDS	512U
// The updates after it, one a field: the engine's next commands are among them.
#define AFTER_UPDATES	30U

// How a case lets its read go.
typedef enum let_go {
	// Ended and not told yet, then the wait for one read.
	LET_WAIT_ENDED,
	// The wait from the start.
	LET_WAIT,
	// The wait gives up.
	LET_LIMIT,
	// Its done starts it once more.
	LET_AGAIN,
	// Taken back in the middle, and let go untold.
	LET_RELEASE,
	// Taken back in the middle and told at once, before the engine's next command.
	LET_TOLD
} let_go_t;

static uint8_t _right[READ_BYTES] __aligned(4);
static uint8_t _buffer[LONG_BYTES] __aligned(4);

static volatile uint32_t _fields;
static volatile uint32_t _told;
static volatile uint32_t _after;
static jmp_buf _out;

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_print(const char *line)
{
	printf("%s", line);
	dbgio_puts(line);
	dbgio_flush();
}

static void
_done(cd_read_t *read, void *work)
{
	_told++;
	if (work != NULL && _told == 1) {
		(void)cd_read_start(read);
	}
}

// What a call through the dead struct's done comes to: every word of the stack has this address.
static void
_dead_call(void)
{
	_after++;
	longjmp(_out, 1);
}

static bool
_live(const cd_read_t *read)
{
	return read->state == CD_READ_STATE_QUEUED || read->state == CD_READ_STATE_READING;
}

static void
_field_wait(void)
{
	const uint32_t field = _fields;

	while (_fields == field) {
	}
}

static cd_read_state_t __noinline
_case_read(let_go_t let_go, uint32_t *took)
{
	const bool cut_short = let_go == LET_LIMIT || let_go == LET_RELEASE || let_go == LET_TOLD;
	cd_read_t read = {
		.fad = READ_FAD, .length = cut_short ? LONG_BYTES : READ_BYTES, .buffer = _buffer, .done = _done,
		.work = (let_go == LET_AGAIN) ? _buffer : NULL
	};
	const uint32_t from = _fields;

	*took = 0;
	if (cd_read_start(&read) != CD_READ_OK) {
		return CD_READ_STATE_IDLE;
	}

	switch (let_go) {
	case LET_WAIT_ENDED:
		// A program's own wait, whose read ends after its last update: a tick may end it anywhere from there to the
		// test, and here it always does.
		while (_live(&read)) {
			cd_read_update();
			cd_read_idle();
			for (uint32_t field = _fields; _live(&read) && _fields == field; ) {
			}
		}
		break;

	case LET_RELEASE:
	case LET_TOLD:
		while (read.bytes == 0 && _live(&read)) {
			_field_wait();
			cd_read_update();
			cd_read_idle();
		}
		break;

	default:
		break;
	}

	switch (let_go) {
	case LET_RELEASE:
#ifdef CD_READ_WAIT_OLD
		cd_read_cancel(&read);
#else
		cd_read_release(&read);
#endif
		break;

	case LET_TOLD:
		cd_read_cancel(&read);
		cd_read_update();
		break;

	default:
#ifdef CD_READ_WAIT_OLD
		if (let_go == LET_LIMIT) {
			for (uint32_t i = 0; i < LIMIT_FIELDS && _live(&read); i++) {
				cd_read_idle();
				_field_wait();
				cd_read_update();
			}
			cd_read_cancel(&read);
			cd_read_update();
		} else {
			while (_live(&read)) {
				cd_read_idle();
				_field_wait();
				cd_read_update();
			}
		}
#else
		(void)cd_read_wait(&read, (let_go == LET_LIMIT) ? LIMIT_FIELDS : 0);
#endif
		break;
	}

	*took = _fields - from;
	return read.state;
}

// The stack below this function's frame, where _case_read()'s was, written over.
static void __noinline
_stack_write(uint32_t word)
{
	volatile uint32_t words[STACK_WORDS];

	for (uint32_t i = 0; i < STACK_WORDS; i++) {
		words[i] = word;
	}
	(void)words[0];
}

static uint32_t __noinline
_case(const char *name, let_go_t let_go)
{
	char line[80];
	uint32_t took;

	_told = 0;
	_after = 0;
	memset(_buffer, 0xA5, sizeof(_buffer));

	const cd_read_state_t state = _case_read(let_go, &took);
	const uint32_t told = _told;
	const bool right = memcmp(_buffer, _right, READ_BYTES) == 0;

	if (setjmp(_out) == 0) {
		// The one told and let go in the middle has no done left to call: a state READING is what would bring it back.
		_stack_write((let_go == LET_TOLD) ? (uint32_t)CD_READ_STATE_READING : (uint32_t)(uintptr_t)_dead_call);

		for (uint32_t i = 0; i < AFTER_UPDATES; i++) {
			cd_read_update();
			cd_read_idle();
			_field_wait();
		}
	}

	snprintf(line, sizeof(line), "case %s %u %u %lu %lu\n", name, (unsigned int)state, right ? 1U : 0U,
	    (unsigned long)told, (unsigned long)_after);
	_print(line);
	return took;
}

int
main(void)
{
	char line[64];

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	_print(VERSION "\n");
	vdp_sync_vblank_in_set(_vblank_in, NULL);

	if (cd_block_init() != 0 || cd_block_sectors_read(READ_FAD, _right, READ_BYTES) != 0) {
		_print("no disc\ndone\n");
		while (true) {
		}
	}

	const uint32_t wait = _case("wait", LET_WAIT);
	const uint32_t limit = _case("limit", LET_LIMIT);

	snprintf(line, sizeof(line), "fields %lu %lu\n", (unsigned long)wait, (unsigned long)limit);
	_print(line);

	(void)_case("again", LET_AGAIN);
	(void)_case("ended", LET_WAIT_ENDED);
	(void)_case("release", LET_RELEASE);
	(void)_case("told", LET_TOLD);
	// The drive and the engine are right after all of them.
	(void)_case("last", LET_WAIT);

	_print("done\n");

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 3, 7));
}
