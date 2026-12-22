/**
 *    Name:         driver_paths_test.h
 *    Description:  driver_paths' record, shared by the disc and sdk/tests/driver_paths.py (#931).
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DRIVER_PATHS_TEST_H
#define DRIVER_PATHS_TEST_H

// The record, longwords in VDP2 VRAM, in bank B0 as the text is in B1: the marker, the number of paths, then
// DRIVER_PATHS_WORDS words a path: its cases, the cases that failed, and the cycles of one call of the code it
// replaced and of the new one.
#define DRIVER_PATHS_RECORD_OFFSET	0x5FE00
#define DRIVER_PATHS_DONE		0x44505448	/* "DPTH", written last */
#define DRIVER_PATHS_WORDS		4

#endif // DRIVER_PATHS_TEST_H
