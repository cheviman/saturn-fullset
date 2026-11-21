/**
 *    Name:         counter.h
 *    Description:  Where the 68000 test program counts in sound RAM: the program writes it, and
 *                  m68k_counter.py reads it from the emulator's sound RAM dump.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef COUNTER_H
#define COUNTER_H

// A longword (big endian, as the 68000 writes it) well past the program's image, which is about 1 KB:
// m68k_counter.py fails if the image ever reaches it. Under 128 KB, so it is the same byte with the SCSP's
// MEM4MB at 0, where sound RAM is 128 KB mirrored. m68k_counter.py reads this line: keep it one number.
#define M68K_COUNTER_ADDR	0x010000

#endif /* COUNTER_H */
