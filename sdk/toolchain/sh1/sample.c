/**
 *    Name:         sample.c
 *    Description:  The freestanding program check.py builds for the SH-1: multiplications (32 by 32), signed and
 *                  unsigned divisions and a remainder, and counted loops, up and down, with no header and no libc,
 *                  so only the compiler and its libgcc take part. With -m2 it has mul.l and dt, which the SH-1
 *                  doesn't have.
 *    Version:      0.1.0
 *    Created:      05-12-2026
 *    Modified:     05-12-2026
 *    Author:       Sebastian Toyos
 */

/* Volatile, so nothing is worked out at compile time. */
volatile int sink;
volatile unsigned usink;
unsigned table[64];

int mix(int a, int b, int n)
{
	int s = 0;

	for (int i = 0; i < n; i++)
		s += a * b + i;

	sink = s / (b | 1);
	usink = (unsigned)s / 7u + (unsigned)a % (unsigned)(b | 3);
	sink = s % 100000;

	/* The constant's low half, 0x002F, after 0x0007: in the literal pool objdump shows it as mul.l, and
	 * check.py has to know it is data. */
	for (int i = 63; i >= 0; i--)
		table[i] = table[i] * 0x12345679u + 0x0007002Fu;

	return s * 0x41C64E6D + 12345;
}

void _start(void)
{
	for (;;)
		sink = mix(sink, sink, sink);
}
