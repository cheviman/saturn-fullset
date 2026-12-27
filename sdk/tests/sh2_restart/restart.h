/**
 *    Name:         restart.h
 *    Description:  The two accesses that start the program again on the console (cheviman/saturn-chevoz#325), one disc
 *                  each. A on the pad does the access, so a restart never repeats it by itself. Before it a record goes
 *                  to four memories (both work RAMs, VDP1 VRAM, sound RAM; none of them the backup RAM), and a start
 *                  that finds one shows which survived, with RSTCSR, the SCI's registers, VBR and SR as the program
 *                  finds them after the library's start. Vector 9 and 10 are taken by a handler that records them and
 *                  returns. RESTART_TAS picks the access: TAS.B to the SCI's TDR, or a byte read at H'E0003000.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#if RESTART_TAS
#define TITLE			"sh2_restart_tas 0.1.0 (#325)"
#define ACCESS_NAME		"TAS.B @H'FFFFFE03 (TDR)"
#define ADDRESS			0xFFFFFE03UL
#else
#define TITLE			"sh2_restart_read 0.1.0 (#325)"
#define ACCESS_NAME		"MOV.B @H'E0003000,Rn"
#define ADDRESS			0xE0003000UL
#endif

#define MAGIC			0x32353A00UL
#define PLACES			4

// The stage a record holds.
#define STAGE_DOING		1
#define STAGE_BACK		2

#define REG8(a)			(*(volatile uint8_t *)(a))

typedef struct record {
	uint32_t magic;
	uint32_t stage;
	uint32_t starts;
	uint32_t check;
} record_t;

static const uint32_t _places[PLACES] = { 0x260E0000UL, 0x202FFF00UL, 0x25C7FF00UL, 0x25A7FF00UL };
static const char * const _place_names[PLACES] = { "WRAM-H", "WRAM-L", "VDP1", "SOUND" };

static volatile uint32_t _vector;

static void __interrupt_handler
_vector9(void)
{
	_vector = 9;
}

static void __interrupt_handler
_vector10(void)
{
	_vector = 10;
}

static void
_record_write(uint32_t stage, uint32_t starts)
{
	for (uint32_t i = 0; i < PLACES; i++) {
		volatile record_t * const r = (volatile record_t *)_places[i];

		r->magic = MAGIC;
		r->stage = stage;
		r->starts = starts;
		r->check = ~(MAGIC ^ stage ^ starts);
	}
}

static bool
_record_read(uint32_t place, record_t *out)
{
	const volatile record_t * const r = (const volatile record_t *)_places[place];

	out->magic = r->magic;
	out->stage = r->stage;
	out->starts = r->starts;
	out->check = r->check;

	return (out->magic == MAGIC) && (out->check == ~(MAGIC ^ out->stage ^ out->starts));
}

static void
_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}

int
main(void)
{
	// What the start left, before this program writes any of it.
	const uint8_t rstcsr = REG8(0xFFFFFE83UL);
	uint8_t sci[5];

	for (uint32_t i = 0; i < 5; i++) {
		sci[i] = REG8(0xFFFFFE00UL + i);
	}

	uint32_t vbr;
	uint32_t sr;

	__asm__ volatile ("stc vbr, %0\n\tstc sr, %1" : "=r" (vbr), "=r" (sr));

	record_t record;
	uint32_t starts = 0;
	uint32_t stage = 0;
	bool held[PLACES];

	for (uint32_t i = 0; i < PLACES; i++) {
		held[i] = _record_read(i, &record);
		if (held[i] && (record.starts >= starts)) {
			starts = record.starts;
			stage = record.stage;
		}
	}
	starts++;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	smpc_peripheral_init();
	cpu_intc_ihr_set((cpu_intc_interrupt_t)9, _vector9);
	cpu_intc_ihr_set((cpu_intc_interrupt_t)10, _vector10);

	dbgio_printf("\x1b[2J\x1b[1;1H" TITLE "\n\n" ACCESS_NAME "\n\n");
	dbgio_printf("starts %lu  last stage %s\n", (unsigned long)starts,
	    (stage == STAGE_DOING) ? "IN THE ACCESS" : ((stage == STAGE_BACK) ? "came back" : "none"));
	dbgio_printf("kept:");
	for (uint32_t i = 0; i < PLACES; i++) {
		dbgio_printf(" %s=%s", _place_names[i], held[i] ? "Y" : "n");
		if (i == 1) {
			dbgio_printf("\n     ");
		}
	}
	dbgio_printf("\nRSTCSR %02X  VBR %08lX  SR %08lX\n", rstcsr, (unsigned long)vbr, (unsigned long)sr);
	dbgio_printf("SMR %02X BRR %02X SCR %02X TDR %02X SSR %02X\n\n", sci[0], sci[1], sci[2], sci[3], sci[4]);
	dbgio_printf("press A for the access\n");
	printf("sh2_restart: starts %lu stage %lu rstcsr %02X vbr %08lX sr %08lX\n", (unsigned long)starts,
	    (unsigned long)stage, rstcsr, (unsigned long)vbr, (unsigned long)sr);
	_record_write(stage, starts);
	_show();

	smpc_peripheral_digital_t pad;

	do {
		vdp2_tvmd_vblank_in_next_wait(1);
		smpc_peripheral_intback_issue();
		smpc_peripheral_process();
		smpc_peripheral_digital_port(1, &pad);
	} while ((pad.connected == 0) || (pad.held.button.a == 0));

	dbgio_printf("doing it...\n");
	_show();
	_record_write(STAGE_DOING, starts);

	uint32_t value = 0;

#if RESTART_TAS
	__asm__ volatile ("tas.b @%1\n\tmovt %0\n\tnop\n\tnop" : "=r" (value) : "r" (ADDRESS) : "t", "memory");
#else
	__asm__ volatile ("mov.b @%1, %0\n\tnop\n\tnop" : "=r" (value) : "r" (ADDRESS) : "memory");
#endif

	_record_write(STAGE_BACK, starts);
	dbgio_printf("came back: %s %08lX, vector %lu\n", RESTART_TAS ? "T" : "read", (unsigned long)value,
	    (unsigned long)_vector);
	printf("sh2_restart: back %08lX vector %lu\n", (unsigned long)value, (unsigned long)_vector);
	_show();

	while (true) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}
}
