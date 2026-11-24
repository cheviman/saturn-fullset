/**
 *    Name:         main.c
 *    Description:  The stdout test (#48, step 3): the master writes known texts with printf, fprintf to stderr and
 *                  puts, the slave one with printf, all through libjanus's streams, which send them through the
 *                  SCI of the CPU that writes them. The emulator's --sci-out file must hold each CPU's texts
 *                  once, in order, at 9600 bit/s.
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Built twice (CMakeLists.txt): with STDIO_TEST_TE at 1 the SCIs are as the SDK left them; at 0, the control,
 *    each CPU clears its SCI's TE before it writes anything: TDRE stays at 1 (SH7604 manual, 13.2.6, TE), the
 *    streams don't wait, and nothing may leave TxD.
 *
 *    picolibc's printf takes a double for %f (libyaul's took a fix16). -12.375 and 0.5 are exact in binary, so
 *    their six digits don't depend on rounding; 3.14159 isn't, but to two places it is far from a rounding
 *    edge (3.145).
 */

#include <stdio.h>

#include <janus.h>

#ifndef STDIO_TEST_TE
#error "STDIO_TEST_TE is set by CMakeLists.txt: 1 leaves the SCIs as the SDK set them, 0 is the control"
#endif

// SCR's TE (SH7604 manual, 13.2.6, p. 339).
#define SCR_TE			0x20

// What is written: stdio.py expects these same bytes (keep them in step).
//   master: "stdout -42 janus -12.375000\n" "3.14     7|ab   |z\n" "stderr 4000000000 beef\n" "puts\n"
//   slave:  "slave 2 0.500000\n"

static void
te_clear(void)
{
#if !STDIO_TEST_TE
	MEMORY_WRITE(8, CPU(SCR), MEMORY_READ(8, CPU(SCR)) & ~SCR_TE);
#endif
}

static void
slave_entry(void)
{
	te_clear();

	printf("slave %d %f\n", 2, 0.5);
}

void
main(void)
{
	// The slave writes through its own SCI while the master writes through its own.
	cpu_dual_slave_set(slave_entry);
	cpu_dual_slave_notify();

	te_clear();

	printf("stdout %d %s %f\n", -42, "janus", -12.375);
	printf("%.2f %5d|%-5s|%c\n", 3.14159, 7, "ab", 'z');
	fprintf(stderr, "stderr %u %x\n", 4000000000u, 0xbeefu);
	puts("puts");

	while (true) {
	}
}
