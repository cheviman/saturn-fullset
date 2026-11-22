/**
 *    Name:         main.c
 *    Description:  The SCI test (#149): the master sends TEXT through its SCI at 9600 and then at 600 bit/s,
 *                  the slave sends SLAVE_TEXT through its own at 9600, both polling TDRE as the SH7604 manual's
 *                  flowchart does; then both stop. The emulator's --sci-out file must hold each text once, in
 *                  order, every character one character time after the one before.
 *    Version:      0.1.0
 *    Created:      22-11-2026
 *    Modified:     22-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Built twice (CMakeLists.txt): with SCI_TEST_TE at 1 the transmitters are enabled; at 0, the control, the same
 *    program with TE never set: TDRE stays at 1 (SH7604 manual, 13.2.6, TE) and nothing may leave TxD.
 *
 *    The registers are written here directly and not through libjanus's cpu_sci.c: this program tests the
 *    emulator's SCI, and the SDK's serial driver is what #26 will test on top of it.
 */

#include <janus.h>

#ifndef SCI_TEST_TE
#error "SCI_TEST_TE is set by CMakeLists.txt: 1 enables the transmitters, 0 is the control"
#endif

// What is sent: sci_out.py expects these same texts and settings (keep them in step).
#define TEXT			"SCI #149 ok\r\n"
#define SLAVE_TEXT		"slave\r\n"

// SMR: asynchronous, 8-bit data, no parity, one stop bit, clock n in bits 1-0 (SH7604 manual, 13.2.5, p. 336).
// BRR: N. Both pairs are table 13.3's for a 28.7 MHz operating frequency (p. 348), the SH-2's on the Saturn.
#define SMR_ASYNC_8N1(n)	(n)
#define RATE_9600_N		0
#define RATE_9600_BRR		22
#define RATE_600_N		1
#define RATE_600_BRR		92

// The bits the program uses: SCR TE (13.2.6, p. 339), SSR TDRE and TEND (13.2.7, p. 342).
#define SCR_TE			0x20
#define SSR_TDRE		0x80
#define SSR_TEND		0x04

// The manual's initialization (13.3.2, figure 13.4, step 4) waits at least one bit time after setting BRR
// before setting TE. A bit at 600 bit/s is 128 x 4 x 93 = 47,616 cycles: 30,000 passes of a loop of a few
// instructions (each at least two cycles) cover it.
#define BIT_WAIT_PASSES		30000

static void
sci_setup(uint8_t n, uint8_t brr)
{
	MEMORY_WRITE(8, CPU(SCR), 0x00);	// TE and RE off while the format and the rate change
	MEMORY_WRITE(8, CPU(SMR), SMR_ASYNC_8N1(n));
	MEMORY_WRITE(8, CPU(BRR), brr);

	for (volatile uint32_t i = 0; i < BIT_WAIT_PASSES; i++) {
	}

#if SCI_TEST_TE
	MEMORY_WRITE(8, CPU(SCR), SCR_TE);
#endif
}

// Figure 13.5's transmit loop: wait for TDRE, write TDR, clear TDRE (read SSR, write it back with TDRE at 0).
// The next character goes into TDR while this one shifts out, so the SCI sends them back to back.
static void
sci_send(const char *text)
{
	for (const char *c = text; *c != '\0'; c++) {
		while ((MEMORY_READ(8, CPU(SSR)) & SSR_TDRE) == 0) {
		}

		MEMORY_WRITE(8, CPU(TDR), (uint8_t)*c);
		MEMORY_WRITE(8, CPU(SSR), MEMORY_READ(8, CPU(SSR)) & ~SSR_TDRE);
	}
}

// Waits for TEND: the last character has left TxD. In the control TE is off and TEND is 1 from the start.
static void
sci_wait_end(void)
{
	while ((MEMORY_READ(8, CPU(SSR)) & SSR_TEND) == 0) {
	}
}

static void
slave_entry(void)
{
	sci_setup(RATE_9600_N, RATE_9600_BRR);
	sci_send(SLAVE_TEXT);
	sci_wait_end();
}

void
main(void)
{
	// The slave sends its text through its own SCI while the master sends the first one through its own.
	cpu_dual_slave_set(slave_entry);
	cpu_dual_slave_notify();

	sci_setup(RATE_9600_N, RATE_9600_BRR);
	sci_send(TEXT);
	sci_wait_end();

	sci_setup(RATE_600_N, RATE_600_BRR);
	sci_send(TEXT);
	sci_wait_end();

	while (true) {
	}
}
