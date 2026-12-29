/**
 *    Name:         main.c
 *    Description:  cd_block_status_last_get() (#1205): the drive's status as the CD block last said it, with no
 *                  command. CD_LID_IDLE takes the disc out of a program that isn't reading, CD_LID_READ of one with
 *                  a background read always going on (again after each failure, as a game that insists), and
 *                  CD_LID_STAY, the control, leaves it in through both. The tray is opened by the program itself, with
 *                  the CD block's Open Tray (05H), which chevoz carries out as a lid opened by hand. Each look is one a
 *                  field.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines, on the master's SCI (and the screen), numbers decimal:
 *      "answer <n> <of>"   the looks right after a command's answer that said it was one
 *      "report <code> <answer>"  the look some fields after the last command: the status, and whether an answer's
 *      "looks <reports> <answers> <lost> <longest>"  the looks before the tray opened: with a report, with an answer,
 *                  those that said the lid was open or there was no disc, and the longest run of answers
 *      "open <bytes> <state>"  the background read's bytes and state (cd_read_state_t) as the tray opened
 *      "seen <fields> <code>"  the fields from the Open Tray to the first look that said the lid is open or there is no
 *                  disc, and that status; "seen none" if none did in WATCH_FIELDS
 *      "reads <done> <failed>"  the background reads that ended, and those that failed
 *      "done"
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define CD_LID_IDLE	1
#define CD_LID_READ	2
#define CD_LID_STAY	3

#define VERSION		"cd_lid 0.1.0 (#1205)"

// The CD block's registers, as CS2 offsets: HIRQ and the four command and answer registers.
#define CD_HIRQ		CS2(0x00090008UL)
#define CD_CR1		CS2(0x00090018UL)
#define CD_CR2		CS2(0x0009001CUL)
#define CD_CR3		CS2(0x00090020UL)
#define CD_CR4		CS2(0x00090024UL)
#define HIRQ_CMOK	0x0001U
#define OPEN_TRAY	0x0500U

// The fields watched before the tray opens, and after, at 60 Hz 2 s and 10 s. STAY watches both lengths, twice.
#define BEFORE_FIELDS	120U
#define WATCH_FIELDS	600U
// Looks right after an answer, and the fields after it for the report to come back.
#define ANSWERS		5U
#define REPORT_FIELDS	3U
// The background read: 64 sectors of the disc's file, from the disc's 16th on, into low work RAM.
#define READ_FAD	(150U + 16U)
#define READ_BYTES	(64U * CDFS_SECTOR_SIZE)
#define READ_AT		((void *)0x00200000UL)

static volatile uint32_t _fields;
static cd_read_t _read = { .fad = READ_FAD, .length = READ_BYTES, .buffer = READ_AT };
static uint32_t _done, _failed;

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

// One field: the read's update and idle around the wait for the V blank, the read started again once it ends.
static void
_field(bool reading)
{
	const uint32_t at = _fields;

	if (reading) {
		cd_read_update();
		if (_read.state == CD_READ_STATE_DONE) {
			_done++;
		} else if (_read.state == CD_READ_STATE_FAILED) {
			_failed++;
		}
		if (_read.state != CD_READ_STATE_QUEUED && _read.state != CD_READ_STATE_READING) {
			(void)cd_read_start(&_read);
		}
		cd_read_idle();
	}
	while (_fields == at) {
	}
}

static bool
_lost(int status)
{
	return status == CD_STATUS_OPEN || status == CD_STATUS_NO_DISC;
}

#if CD_LID_DISC == CD_LID_IDLE || CD_LID_DISC == CD_LID_READ
// The drive's tray opened, the CD block's answer read. With a background read going on, the command goes when CR1 holds
// a periodic report (the last answer was read) and CMOK says no other command is on its way.
static void
_tray_open(void)
{
	while (true) {
		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);
		if ((MEMORY_READ(16, CD_HIRQ) & HIRQ_CMOK) != 0 && (MEMORY_READ(16, CD_CR1) & 0x2000U) != 0) {
			MEMORY_WRITE(16, CD_HIRQ, (uint16_t)~HIRQ_CMOK);
			MEMORY_WRITE(16, CD_CR1, OPEN_TRAY);
			MEMORY_WRITE(16, CD_CR2, 0);
			MEMORY_WRITE(16, CD_CR3, 0);
			MEMORY_WRITE(16, CD_CR4, 0);
			while ((MEMORY_READ(16, CD_HIRQ) & HIRQ_CMOK) == 0) {
			}
			(void)MEMORY_READ(16, CD_CR1);
			(void)MEMORY_READ(16, CD_CR2);
			(void)MEMORY_READ(16, CD_CR3);
			(void)MEMORY_READ(16, CD_CR4);
			cpu_intc_mask_set(mask);
			return;
		}
		cpu_intc_mask_set(mask);
	}
}
#endif

// The looks of a disc that stays, over fields fields, and the line they make.
static void
_look_before(bool reading, uint32_t fields)
{
	char line[64];
	uint32_t reports = 0, answers = 0, lost = 0, run = 0, longest = 0;

	for (uint32_t i = 0; i < fields; i++) {
		_field(reading);

		bool answer = false;
		const int status = cd_block_status_last_get(&answer);

		if (answer) {
			answers++;
			run++;
			longest = (run > longest) ? run : longest;
		} else {
			run = 0;
			reports++;
		}
		lost += _lost(status) ? 1U : 0U;
	}
	snprintf(line, sizeof(line), "looks %lu %lu %lu %lu\n", (unsigned long)reports, (unsigned long)answers,
	    (unsigned long)lost, (unsigned long)longest);
	_print(line);
}

// The answer of a command and the report after it, as a look tells them apart.
static void
_answers(void)
{
	char line[64];
	uint32_t answers = 0;

	for (uint32_t i = 0; i < ANSWERS; i++) {
		cd_block_status_t status;
		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);
		(void)cd_block_cmd_status_get(&status);
		bool answer = false;

		(void)cd_block_status_last_get(&answer);
		answers += answer ? 1U : 0U;
		cpu_intc_mask_set(mask);
		_field(false);
	}
	snprintf(line, sizeof(line), "answer %lu %u\n", (unsigned long)answers, ANSWERS);
	_print(line);
	for (uint32_t i = 0; i < REPORT_FIELDS; i++) {
		_field(false);
	}
	bool answer = true;
	const int status = cd_block_status_last_get(&answer);

	snprintf(line, sizeof(line), "report %d %u\n", status, answer ? 1U : 0U);
	_print(line);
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

	if (cd_block_init() != 0) {
		_print("no disc\ndone\n");
		while (true) {
		}
	}

	_answers();

	const bool reading = CD_LID_DISC != CD_LID_IDLE;

	_look_before(reading, BEFORE_FIELDS);
#if CD_LID_DISC == CD_LID_STAY
	// The control: the same looks as long as the other discs watch, reading and then not.
	_look_before(true, WATCH_FIELDS);
	_look_before(false, WATCH_FIELDS);
#else
	_tray_open();

	snprintf(line, sizeof(line), "open %lu %u\n", (unsigned long)_read.bytes, (unsigned int)_read.state);

	const uint32_t at = _fields;
	uint32_t seen = 0;
	int code = 0;

	while (_fields - at < WATCH_FIELDS) {
		_field(reading);

		const int status = cd_block_status_last_get(NULL);

		if (_lost(status)) {
			seen = _fields - at;
			code = status;
			break;
		}
	}
	_print(line);
	if (seen == 0) {
		_print("seen none\n");
	} else {
		snprintf(line, sizeof(line), "seen %lu %d\n", (unsigned long)seen, code);
		_print(line);
	}
#endif
	snprintf(line, sizeof(line), "reads %lu %lu\n", (unsigned long)_done, (unsigned long)_failed);
	_print(line);
	_print("done\n");
	cd_read_cancel(&_read);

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
