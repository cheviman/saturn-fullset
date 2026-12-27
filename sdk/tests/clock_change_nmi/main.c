/*
 *    Name:         main.c
 *    Description:  The SMPC's NMI times around a clock change (cheviman/saturn-chevoz#169): why the console gave no
 *                  NMI for NMIREQ after clock_change's CKCHG352 and CKCHG320 back. The master issues each command
 *                  itself (SF set, COMREG written) and polls for the NMI and for SF to clear, with the FRT at phi/8
 *                  from the write. Round A: NMIREQ with no clock change yet (the control: 181 ticks on the console,
 *                  SF still busy at the NMI), CKCHG352, NMIREQ, CKCHG320, NMIREQ, Janus's slave restart (SSHOFF and
 *                  SSHON), NMIREQ. Round B: the same without the NMIREQ between the two changes. VDP2 VRAM and colour
 *                  RAM are saved in low work RAM and put back after each round. Screen and SCI.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>
#include <mm/lwram.h>

#define VERSION			"CKCHG NMI 0.1.0"

// Janus's own restart of the slave after a clock change (cpu_dual.c), as clock_change calls it.
extern void __cpu_dual_restart(void);

#define SMPC_SF_BUSY		0x01
#define SMPC_CMD_CKCHG352	0x0E
#define SMPC_CMD_CKCHG320	0x0F
#define SMPC_CMD_NMIREQ		0x18
#define CMD_RESTART		0xFF	// not an SMPC command: __cpu_dual_restart

// More than ten times CKCHG's "100 msec +" (ST-169-R1 p. 30) at phi/8.
#define TIMEOUT			0x400000UL
// After the NMI or SF, this much longer for the other, and for a second NMI: ~37 ms.
#define AFTER			0x20000UL
#define NONE			0xFFFFFFFFUL

typedef struct {
	const char *name;
	uint8_t command;
	uint8_t round;
} step_t;

static const step_t _steps[] = {
	{ "NMIREQ (control)", SMPC_CMD_NMIREQ, 0 },
	{ "CKCHG352", SMPC_CMD_CKCHG352, 0 },
	{ "NMIREQ at 352", SMPC_CMD_NMIREQ, 0 },
	{ "CKCHG320", SMPC_CMD_CKCHG320, 0 },
	{ "NMIREQ after", SMPC_CMD_NMIREQ, 0 },
	{ "slave restart", CMD_RESTART, 0 },
	{ "NMIREQ restarted", SMPC_CMD_NMIREQ, 0 },
	{ "CKCHG352", SMPC_CMD_CKCHG352, 1 },
	{ "CKCHG320", SMPC_CMD_CKCHG320, 1 },
	{ "NMIREQ after", SMPC_CMD_NMIREQ, 1 },
	{ "slave restart", CMD_RESTART, 1 },
	{ "NMIREQ restarted", SMPC_CMD_NMIREQ, 1 },
};

#define STEPS			(sizeof(_steps) / sizeof(_steps[0]))

typedef struct {
	uint32_t nmi;		// ticks to the first NMI, NONE without one
	uint32_t sf;		// ticks to SF clear
	uint32_t nmis;
} result_t;

static result_t _results[STEPS];
static volatile uint32_t _nmis;
static volatile uint32_t _nmi_at;
static volatile uint32_t _high;
static uint16_t *_vram_save;
static uint16_t *_cram_save;

static void __interrupt_handler
_nmi_handler(void)
{
	if (_nmis == 0) {
		_nmi_at = _high | cpu_frt_count_get();
	}
	_nmis++;
}

static uint32_t
_now(uint16_t *before)
{
	const uint16_t frc = cpu_frt_count_get();

	if (frc < *before) {
		_high += 0x10000;
	}
	*before = frc;
	return _high | frc;
}

static void
_issue(uint8_t command, result_t *r)
{
	volatile uint8_t * const sf = (volatile uint8_t *)SMPC(SF);
	uint16_t before = 0;
	uint32_t seen = NONE;

	r->nmi = NONE;
	r->sf = NONE;
	r->nmis = 0;
	if (command == CMD_RESTART) {
		__cpu_dual_restart();
		r->sf = 0;
		return;
	}
	while ((*sf & SMPC_SF_BUSY) != 0) {
	}

	_nmis = 0;
	_high = 0;
	cpu_frt_count_set(0);

	*sf = SMPC_SF_BUSY;
	MEMORY_WRITE(8, SMPC(COMREG), command);

	for (;;) {
		const uint32_t now = _now(&before);

		if ((r->sf == NONE) && ((*sf & SMPC_SF_BUSY) == 0)) {
			r->sf = now;
		}
		if ((seen == NONE) && ((_nmis != 0) || (r->sf != NONE))) {
			seen = now;
		}
		if ((_nmis != 0) && (r->sf != NONE) && ((now - seen) >= AFTER)) {
			break;
		}
		if (now >= TIMEOUT) {
			break;
		}
	}
	if (_nmis != 0) {
		r->nmi = _nmi_at;
	}
	r->nmis = _nmis;
}

static void
_save(void)
{
	for (uint32_t i = 0; i < (VDP2_VRAM_SIZE / 2); i++) {
		_vram_save[i] = ((volatile uint16_t *)VDP2_VRAM_ADDR(0, 0))[i];
	}
	for (uint32_t i = 0; i < (VDP2_CRAM_SIZE / 2); i++) {
		_cram_save[i] = ((volatile uint16_t *)VDP2_CRAM_ADDR(0))[i];
	}
}

static void
_restore(void)
{
	// The colour RAM mode first, as the save read it: a clock change puts RAMCTL back.
	vdp2_sync();
	vdp2_sync_wait();
	for (uint32_t i = 0; i < (VDP2_VRAM_SIZE / 2); i++) {
		((volatile uint16_t *)VDP2_VRAM_ADDR(0, 0))[i] = _vram_save[i];
	}
	for (uint32_t i = 0; i < (VDP2_CRAM_SIZE / 2); i++) {
		((volatile uint16_t *)VDP2_CRAM_ADDR(0))[i] = _cram_save[i];
	}
}

static void
_round(uint8_t round)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();
	const cpu_intc_ihr_t previous = cpu_intc_ihr_get(CPU_INTC_INTERRUPT_NMI);

	_save();
	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(15);
	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_NMI, _nmi_handler);

	for (uint32_t i = 0; i < STEPS; i++) {
		if (_steps[i].round == round) {
			_issue(_steps[i].command, &_results[i]);
		}
	}

	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_NMI, previous);
	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);
	_restore();
}

static void
_text_value(char *text, uint32_t v)
{
	if (v == NONE) {
		(void)sprintf(text, "    none");
	} else {
		(void)sprintf(text, "%8lu", (unsigned long)v);
	}
}

static bool
_control_ok(void)
{
	// The command known to give its NMI: NMIREQ before any clock change.
	return (_results[0].nmi != NONE) && (_results[0].nmis == 1) && (_results[0].sf != NONE);
}

static void
_screen(void)
{
	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "  control %s", _control_ok() ? "OK" : "FAIL");
	dbgio_printf("\x1b[3;1Hticks phi/8 from COMREG");
	dbgio_printf("\x1b[4;1H  command            NMI      SF  n");
	for (uint32_t i = 0; i < STEPS; i++) {
		char nmi[12];
		char sf[12];

		_text_value(nmi, _results[i].nmi);
		_text_value(sf, _results[i].sf);
		if (_steps[i].command == CMD_RESTART) {
			dbgio_printf("\x1b[%lu;1H%c %-16s SSHOFF SSHON", (unsigned long)(5 + i + _steps[i].round),
			    'A' + _steps[i].round, _steps[i].name);
		} else {
			dbgio_printf("\x1b[%lu;1H%c %-16s%s%s %lu", (unsigned long)(5 + i + _steps[i].round),
			    'A' + _steps[i].round, _steps[i].name, nmi, sf, (unsigned long)_results[i].nmis);
		}
	}
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "  running");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	_vram_save = lwram_malloc(VDP2_VRAM_SIZE);
	_cram_save = lwram_malloc(VDP2_CRAM_SIZE);
	if ((_vram_save != NULL) && (_cram_save != NULL)) {
		for (uint8_t round = 0; round < 2; round++) {
			_round(round);
		}
	}

	for (uint32_t i = 0; i < STEPS; i++) {
		(void)printf("nmi %c %s: %ld %ld %lu\n", 'A' + _steps[i].round, _steps[i].name, (long)_results[i].nmi,
		    (long)_results[i].sf, (unsigned long)_results[i].nmis);
	}
	(void)printf("nmi done control %s\n", _control_ok() ? "OK" : "FAIL");

	for (;;) {
		_screen();
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
