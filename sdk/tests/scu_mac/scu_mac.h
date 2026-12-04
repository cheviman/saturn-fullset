/**
 *    Name:         scu_mac.h
 *    Description:  What main.c and scu_mac.py share (#424): the frames the test runs, the interrupts the program
 *                  waits for before it writes its result, and the fewest sums that make the result mean something.
 *    Version:      0.1.0
 *    Created:      03-12-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SCU_MAC_H
#define SCU_MAC_H

// SDK discs are still in the BIOS at 600 frames and start their program around frame 664: 1200 leaves room for the
// interrupts below, one a frame.
#define SCU_MAC_FRAMES		1200
#define SCU_MAC_INTERRUPTS	120
// A sum takes a few hundred cycles and a frame some 447,000: far more than this many run between two interrupts.
#define SCU_MAC_RUNS_MIN	10000

// The products in a sum, and the line SCU timer 0's interrupt comes at, inside the display.
#define SCU_MAC_TERMS		64
#define SCU_MAC_LINE		100

#endif
