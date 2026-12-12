/**
 *    Name:         profile_zones_test.h
 *    Description:  The profiling zones' sample (#693): what main.c runs and sdk/tests/profile_zones.py checks, in one
 *                  place, so the two can't disagree.
 *    Version:      0.1.0
 *    Created:      12-12-2026
 *    Modified:     12-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef PROFILE_ZONES_TEST_H
#define PROFILE_ZONES_TEST_H

/* The loops are sdk/tests/frt_perf's (loops.sx, #114): their cycles an iteration are the SH7604 hardware manual's
 * execution states (frt_perf_test.h has the tables and pages): NOPS 8, BRANCHES 10, and the last iteration's BF/S
 * doesn't branch, one state less. On the console they measure within 0.16% of the tables, and on the native within
 * 0.05% (docs/decisions.md, #114). */

// The frames whose zones are run, one round each, from the first V-blank in after main starts.
#define PROFILE_ZONES_FRAMES		8
// The first round whose lengths the tables give. Round 0 runs its code from a cold cache: the native measured it
// 30 to 95 cycles over the tables (12-12-2026), the first pass's misses frt_perf found too (#114), which the tables
// don't count. From round 1 the code is in the cache. //? What the misses cost on the console isn't measured here.
#define PROFILE_ZONES_WARM_ROUND	1

// The loops, as frt_perf_test.h numbers them.
#define PROFILE_ZONES_LOOP_NOPS		0
#define PROFILE_ZONES_LOOP_BRANCHES	1

// The three zones, run in this order on each SH-2 in every round, the master's and the slave's at the same time.
// Zone 2 is zone 0 with twice the iterations: the difference of the two is the loop's own cycles, the zone's
// overhead cancelled, as frt_perf's doubling pairs. A round is under 260,000 cycles of the master, past which it
// would run into the next V-blank in (a field is 449,204 cycles in NTSC 320 mode, docs/decisions.md #197).
#define PROFILE_ZONES_COUNT		3
#define PROFILE_ZONES_0_NAME		"nops 8000"
#define PROFILE_ZONES_0_LOOP		PROFILE_ZONES_LOOP_NOPS
#define PROFILE_ZONES_0_ITERATIONS	8000
#define PROFILE_ZONES_1_NAME		"branches 6000"
#define PROFILE_ZONES_1_LOOP		PROFILE_ZONES_LOOP_BRANCHES
#define PROFILE_ZONES_1_ITERATIONS	6000
#define PROFILE_ZONES_2_NAME		"nops 16000"
#define PROFILE_ZONES_2_LOOP		PROFILE_ZONES_LOOP_NOPS
#define PROFILE_ZONES_2_ITERATIONS	16000

#endif /* PROFILE_ZONES_TEST_H */
