/**
 *    Name:         clock_vector.c
 *    Description:  Whether the boot ROM's clock change routine writes the master's vector table (#25): the crash's
 *                  NMI entry is vector 11, and a slave's crash after a clock change must still reach it
 *    Version:      0.1.0
 *    Created:      05-12-2026
 *    Modified:     05-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The routine ends the change with the SMPC's NMI to the master (ST-169-R1, CKCHG352 p. 30, CKCHG320 p. 31), and
 *    nothing says where it takes it: the routine's own handler in vector 11, put there for the change, would be left
 *    there after it. The routine is the console's ROM, which the native runs as it is, so the native answers what
 *    the ROM does; the console answers it with this same disc.
 *
 *    The clock is changed as a program changes it, by vdp2_tvmd_display_res_set (the ROM's routine, then cpu_dual's
 *    restart), from 320 dots to 352 and back, in user_init, where slave.c's CASE_CLOCK changes it. The whole table at
 *    VBR is read past the cache before and after each change: the table the CPU takes an exception from (SH7604
 *    hardware manual, 4.1.3 and table 4.3, p. 69: the vector's address is VBR + its number times 4). BIOS calls are
 *    not used to read it, as they could keep a table of their own. A line for each vector that changed goes on the
 *    screen and on the master's SCI, and then the control: the program's own write of vector 11, read back.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>


// The master's table at VBR: vector numbers 0 to 255, of 4 bytes each (SH7604 hardware manual, table 4.3, p. 69).
#define VECTORS			256
#define VECTOR_NMI		11	// table 4.3: NMI
// The cache-through partition, A31-A29 = 001 (SH7604 hardware manual, table 8.2, p. 216): a read there is the memory's.
#define CACHE_THROUGH		0x20000000UL

// What the control writes in vector 11 and reads back: an odd address, which nothing would put there.
#define CONTROL_WORD		0x0600FFFFUL

// The text, kept until main can show it: a line for the start, one for each changed vector (a handful) and one for
// each change.
#define TEXT_SIZE		2048

static uint32_t _before[VECTORS];
static char _text[TEXT_SIZE];
static size_t _length;

static volatile uint32_t *
table_get(void)
{
	uint32_t vbr;

	__asm__ volatile ("stc vbr, %0" : "=r" (vbr));

	return (volatile uint32_t *)(vbr | CACHE_THROUGH);
}

static void
text_add(const char *format, unsigned long a, unsigned long b, unsigned long c)
{
	if (_length < TEXT_SIZE) {
		const int n = snprintf(&_text[_length], TEXT_SIZE - _length, format, a, b, c);

		_length += (n > 0) ? (size_t)n : 0;
	}
}

static void
change(vdp2_tvmd_horz_t horz, unsigned long dots)
{
	volatile uint32_t * const table = table_get();
	uint32_t changed = 0;

	for (uint32_t i = 0; i < VECTORS; i++) {
		_before[i] = table[i];
	}

	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, horz, VDP2_TVMD_VERT_224);

	for (uint32_t i = 0; i < VECTORS; i++) {
		if (table[i] != _before[i]) {
			text_add("%lu: vector %lu %08lX\n", dots, (unsigned long)i, (unsigned long)table[i]);
			changed++;
		}
	}

	text_add("%lu: %lu changed, 11 is %08lX\n", dots, (unsigned long)changed, (unsigned long)table[VECTOR_NMI]);
}

void
user_init(void)
{
	extern void __exception_nmi(void);

	volatile uint32_t * const table = table_get();

	text_add("nmi entry %08lX, 11 is %08lX\n", (unsigned long)(uintptr_t)__exception_nmi,
	    (unsigned long)table[VECTOR_NMI], 0);

	change(VDP2_TVMD_HORZ_NORMAL_B, 352);
	change(VDP2_TVMD_HORZ_NORMAL_A, 320);

	// The control: a write of the table is read back, and the vector is put back as it was.
	const uint32_t was = table[VECTOR_NMI];

	table[VECTOR_NMI] = CONTROL_WORD;
	text_add("control: 11 written %08lX, read %08lX\n", CONTROL_WORD, (unsigned long)table[VECTOR_NMI], 0);
	table[VECTOR_NMI] = was;

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 7));
	vdp2_tvmd_display_set();
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_puts(_text);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	printf("%s", _text);

	while (true) {
	}
}
