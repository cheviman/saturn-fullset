/**
 *    Name:         results.h
 *    Description:  Where the copy's 68000 program leaves its counts, for the SH-2 (#1136).
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

/* A sound RAM address far above the program and far below its stack, at the top of the 512 KB. */
#define RESULTS_AT		0x070000
/* The words from there. */
#define RESULT_DONE		0	/* RESULTS_DONE when the rest is written */
#define RESULT_CASES		1	/* copies compared */
#define RESULT_WRONG		2	/* copies that differ */
#define RESULT_FIRST		3	/* the first that differs, or 0 */
#define RESULT_CONTROL		4	/* the control's: copies that differ from a wrong rule, which must not be 0 */
#define RESULTS_DONE		0x1136
