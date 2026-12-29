/**
 *    Name:         vdp1_late_test.h
 *    Description:  What the VDP1 late disc (main.c) and its script (sdk/tests/vdp1_late.py) share: the sweep, the
 *                  runs of heavy lists and the record the disc leaves in VDP2 VRAM.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef VDP1_LATE_TEST_H
#define VDP1_LATE_TEST_H

/* The record, in VDP2 VRAM bank B0, past what dbgio uses */
#define LT_RECORD_OFFSET     0x0005C000
#define LT_MAGIC             0x4C415445
#define LT_DONE              0x444F4E45

/* The phases of the sweep: DRAWN with the option off (the control of the others) and on, and the two changes held for a
 * commit, with it on */
#define LT_PHASE_OFF         0
#define LT_PHASE_ON          1
#define LT_PHASE_COMMIT      2
#define LT_PHASE_TOGETHER    3
#define LT_PHASE_COUNT       4

/* The list's end swept, in lines from the V-blank-in: from LT_OFFSET_FIRST, a step at a time, to LT_OFFSET_PAST lines
 * after the V blank's last */
#define LT_OFFSET_FIRST      (-12)
#define LT_OFFSET_STEP       2
#define LT_OFFSET_PAST       6
#define LT_TRIALS_MAX        64

/* The runs of heavy lists back to back: the list's drawing, in lines past the screen's, and the lists of a run. Off and
 * on each */
#define LT_RUNS              3
#define LT_RUN_EXTRA_0       2
#define LT_RUN_EXTRA_1       14
#define LT_RUN_EXTRA_2       30
#define LT_RUN_LISTS         40

/* A trial's words */
#define LT_T_END             0 /* The draw end, in FRC ticks from the V-blank-in of its blank, signed */
#define LT_T_FIELDS          1 /* The fields from the V-blank-in before the draw to the change */
#define LT_T_BLANK           2 /* The changes taken in the blank, vdp1_sync_change_blank_get()'s */
#define LT_T_COMMIT          3 /* The fields from the V-blank-in before the draw to the commit, LT_NONE with none */
#define LT_T_WORDS           4
#define LT_NONE              0xFFFFFFFF

/* The record's words */
#define LT_W_MAGIC           0
#define LT_W_LINES           1 /* The screen's */
#define LT_W_PAL             2
#define LT_W_FIELD_TICKS     3
#define LT_W_FIELD_LINES     4
#define LT_W_TRIALS          5 /* A phase's */
#define LT_W_LINE_DONE       6 /* The fields' count of the disc, for a console: unused by the script */
#define LT_W_RUNS            8 /* Per run: fields off, fields on, changes in the blank on, the draw in ticks */
#define LT_RUN_WORDS         4
#define LT_W_TRIAL           (LT_W_RUNS + (LT_RUNS * LT_RUN_WORDS))
#define LT_W_END             (LT_W_TRIAL + (LT_PHASE_COUNT * LT_TRIALS_MAX * LT_T_WORDS))
#define LT_RECORD_WORDS      (LT_W_END + 1)

#endif /* VDP1_LATE_TEST_H */
