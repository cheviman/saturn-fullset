/**
 *    Name:         scu_mac.h
 *    Description:  What main.c and scu_mac.py share (#424, #425): the frames the test runs, the interrupts each phase
 *                  waits for before it writes its result, the fewest sums that make the result mean something, and
 *                  how long an IST sample waits for its rise (#284).
 *    Version:      0.3.1
 *    Created:      03-12-2026
 *    Modified:     16-12-2026 (0.3.1: frames counted from power on with the console drive's boot, #832),
 *                  04-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SCU_MAC_H
#define SCU_MAC_H

// SDK discs are still in the BIOS at 600 frames and start their program near frame 855: 1380 leaves room for both
// phases' interrupts below and as many IST samples after them, the timer's one a frame and the CD block's Q subcode updates, 75 a second at audio speed
// or slower.
#define SCU_MAC_FRAMES		1380
#define SCU_MAC_INTERRUPTS	120
// An IST sample gives up after this many V-BLANK-INs: Q subcode updates come 75 a second at audio speed, more than one
// a field, so a few fields cover a slower drive and a rise item 07 lost (#457).
#define SCU_MAC_IST_WAIT_FIELDS	8
// A sum takes a few hundred cycles and a frame some 447,000: far more than this many run between two interrupts.
#define SCU_MAC_RUNS_MIN	10000

// The products in a sum, and the line SCU timer 0's interrupt comes at, inside the display.
#define SCU_MAC_TERMS		64
#define SCU_MAC_LINE		100

#endif
