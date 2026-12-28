/**
 *    Name:         stopped.c
 *    Description:  What stdout does with an SCI that doesn't free TDR (#1117): one character waits, not for long, the rest
 *                  of what is printed is lost with no wait, and once the SCI sends again so does stdout
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The SCI is kept busy with two characters at the slowest rate there is, one in TSR and one in TDR: TDRE stays at 0
 *    until the first has gone, 10 bits of 128 x 64 x 256 cycles (SH7604 manual, 13.2.8), 0.73 s. Then the rate is put
 *    back, so that stdout's limit is the one it always has, two characters at 9600 bit/s.
 *
 *    It is a test for the native emulator, which gives a character the rate it started at. //? On the console the two
 *    would go on at the new rate, and nothing would be stopped. An SCI that never sends is Mednafen's: a program that
 *    prints must go on there.
 */

#include <stdio.h>

#include <janus.h>

#define SMR_CKS_SLOWEST		0x03
#define BRR_SLOWEST		0xFF
// Both slow characters have gone: 1.46 s.
#define SETTLE_FIELDS		120
// One wait: longer than the two characters it is for (20 bits at 9600 bit/s), and far from the 730 ms TDR is taken for.
#define WAIT_US_MIN		2000
#define WAIT_US_MAX		50000

static uint32_t
_print_us(const char *text)
{
	cpu_perf_t time;

	cpu_perf_clear(&time);
	cpu_perf_start(&time);
	printf("%s", text);
	cpu_perf_stop(&time);

	return cpu_perf_us_get(&time);
}

void
main(void)
{
	cpu_perf_init();

	const uint8_t smr = MEMORY_READ(8, CPU(SMR));
	const uint8_t brr = MEMORY_READ(8, CPU(BRR));

	MEMORY_WRITE(8, CPU(SMR), smr | SMR_CKS_SLOWEST);
	MEMORY_WRITE(8, CPU(BRR), BRR_SLOWEST);
	printf("ab");
	MEMORY_WRITE(8, CPU(SMR), smr);
	MEMORY_WRITE(8, CPU(BRR), brr);

	const uint32_t first = _print_us("c");
	const uint32_t rest = _print_us("a line of text that nothing takes, and that nobody waits for\n");

	vdp2_tvmd_vblank_in_next_wait(SETTLE_FIELDS);

	// stdio.py expects this line.
	printf("one wait %d, the rest none %d\n", (first > WAIT_US_MIN) && (first < WAIT_US_MAX), rest < WAIT_US_MIN);

	while (true) {
	}
}
