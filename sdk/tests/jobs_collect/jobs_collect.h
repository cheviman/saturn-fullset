/**
 *    Name:         jobs_collect.h
 *    Description:  jobs_collect's record, shared by the disc and sdk/tests/jobs_collect.py (#949).
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef JOBS_COLLECT_H
#define JOBS_COLLECT_H

// The record, longwords in VDP2 VRAM, in bank B0 as the text is in B1: the marker, the number of cases, then
// JOBS_COLLECT_WORDS words a case: each job's result, a bit a job the system says is done, the collects run and the
// jobs the DSP is counted for.
#define JOBS_COLLECT_RECORD_OFFSET	0x5FE00
#define JOBS_COLLECT_DONE		0x4A434F4C	/* "JCOL", written last */
#define JOBS_COLLECT_JOBS		3
#define JOBS_COLLECT_WORDS		(JOBS_COLLECT_JOBS + 3)
// A job's parameter is its number and this; the DSP's program adds ADDED (add.dsp).
#define JOBS_COLLECT_PARAM		1000
#define JOBS_COLLECT_ADDED		100

#endif // JOBS_COLLECT_H
