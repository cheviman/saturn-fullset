/**
 *    Name:         scsp_attack.h
 *    Description:  The attack probe (cheviman/saturn-chevoz#220): where its results are in sound RAM.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SCSP_ATTACK_H
#define SCSP_ATTACK_H

#define SA_RESULTS		0x60000
#define SA_W_MAGIC		0
#define SA_W_STATE		1
// The reads made in SA_RATE_TICKS ticks of timer A: a read's time.
#define SA_W_RATE		2
#define SA_W_RUNS		8
#define SA_MAGIC		0xA220
#define SA_STATE_DONE		0x00D0
#define SA_RATE_TICKS		8

// The attack rates, in run order: AR 10H, the control, then 19H to 1FH.
#define SA_RUNS			8
#define SA_CHANGES_MAX		40
// A run's words: the changes kept, those not kept, then two words a change: the read's number after the key on (65535
// for any later) and $408's low 7 bits (SGC, EG).
#define SA_R_COUNT		0
#define SA_R_LOST		1
#define SA_R_CHANGE		2
#define SA_RUN_WORDS		(SA_R_CHANGE + 2 * SA_CHANGES_MAX)
// The rate's loop writes a run of its own after the last.
#define SA_WORD(run, w)		(SA_W_RUNS + (run) * SA_RUN_WORDS + (w))

#endif /* !SCSP_ATTACK_H */
