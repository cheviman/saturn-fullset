/**
 *    Name:         main.c
 *    Description:  A sound looping as the program fails (#1213): the crash screen and an assert's must be silent.
 *                  sdk/tests/crash_sound.py runs the discs.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    One disc each, by CASE: an address error or an assert, on the master from main, on the slave in a job, or on
 *    the master from the V-blank-in's handler.
 */

#include <assert.h>
#include <stdint.h>

#include <janus.h>

#include <cpu/job.h>

#define CASE_MASTER_ADDRESS	0
#define CASE_MASTER_ASSERT	1
#define CASE_SLAVE_ADDRESS	2
#define CASE_SLAVE_ASSERT	3
#define CASE_HANDLER_ADDRESS	4
#define CASE_HANDLER_ASSERT	5

#if !defined(CASE)
#error "CASE is set by CMakeLists.txt"
#endif

#define SOUND_RAM		0x25A00000UL
#define SOUND_WAVE		0x1000
#define SOUND_WAVE_SAMPLES	100
// The field of the program's at which it fails: the sound has been looping for some time.
#define FAIL_FIELD		90
// A misaligned address: a longword there is a CPU address error (SH7604 hardware manual, table 4.6, p. 71).
#define MISALIGNED_ADDRESS	0x06004002

static volatile uint32_t _fields;
static volatile uint32_t _address = MISALIGNED_ADDRESS;
static volatile uint32_t _zero;
static volatile uint32_t _sink;

// A square wave looping in slot 0, with the sound CPU off (scsp_init).
static void
_sound_play(void)
{
	volatile uint16_t * const wave = (volatile uint16_t *)(SOUND_RAM + SOUND_WAVE);

	scsp_init();
	for (uint32_t i = 0; i <= SOUND_WAVE_SAMPLES; i++) {
		wave[i] = (i < (SOUND_WAVE_SAMPLES / 2)) ? 0x3000 : 0xD000;
	}
	scsp_mvol_set(scsp_mvol_pack(true, false, 15));

	volatile uint16_t * const slot = (volatile uint16_t *)0x25B00000UL;

	slot[1] = SOUND_WAVE;
	slot[2] = 0;				// LSA
	slot[3] = SOUND_WAVE_SAMPLES;		// LEA
	slot[4] = 0x001F;			// AR 31
	slot[5] = 0x001F;			// RR 31
	slot[6] = 0;				// TL
	slot[8] = 0;				// OCT and FNS 0: 44.1 kHz
	slot[11] = 0xE000;			// DISDL 7
	slot[0] = 0x1820;			// KYONEX, KYONB, normal loop
}

static void __noinline
_fail(void)
{
#if (CASE % 2) == 0
	_sink = *(volatile uint32_t *)_address;
#else
	assert(_zero == 1);
#endif
}

static void
_vblank_in(void *work __unused)
{
	_fields++;
#if CASE >= CASE_HANDLER_ADDRESS
	if (_fields == FAIL_FIELD) {
		_fail();
	}
#endif
}

#if (CASE == CASE_SLAVE_ADDRESS) || (CASE == CASE_SLAVE_ASSERT)
static void
_job_run(void *arg __unused)
{
	_fail();
}
#endif

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 7));
	vdp2_tvmd_display_set();
}

int
main(void)
{
	_sound_play();
	vdp2_sync();
	vdp2_sync_wait();
	vdp_sync_vblank_in_set(_vblank_in, NULL);

	while (_fields < FAIL_FIELD) {
	}

#if (CASE == CASE_SLAVE_ADDRESS) || (CASE == CASE_SLAVE_ASSERT)
	cpu_jobs_init();

	const cpu_job_t job = {
		.run = _job_run,
		.where = CPU_JOB_SLAVE
	};

	(void)cpu_jobs_post(&job);
	cpu_jobs_wait();
#elif CASE < CASE_HANDLER_ADDRESS
	_fail();
#endif

	while (true) {
	}
}
