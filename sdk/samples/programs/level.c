/**
 *    Name:         level.c
 *    Description:  The sample's second program (#1138), LEVEL.PRG, a saturn_add_program(): it loads with the menu's picture on
 *                  screen, draws its own, and starts the menu again
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>

#include "programs.h"

// What a level's own load would take.
#define FIELDS_LOADING	40
#define FIELDS_SHOWN	60
#define SCORE_ROUND	7

void
main(void)
{
	programs_hand_t hand = { .round = 0, .score = 0 };
	const programs_hand_t * const left = program_message_get(NULL);

	if (left != NULL) {
		hand = *left;
	}
	printf("level: round %lu, score %lu, picture kept %s\n", hand.round, hand.score,
	    program_picture_kept() ? "yes" : "no");
	programs_start("level");

	// No call here writes the VDP2: "LOADING LEVEL" stays.
	programs_wait(FIELDS_LOADING);
	printf("level: loaded\n");
	programs_wait(2);

	programs_screen(RGB1555(1, 0, 16, 0), "THE LEVEL");
	printf("level: drawn\n");
	programs_wait(FIELDS_SHOWN);

	hand.score += hand.round * SCORE_ROUND;
	programs_go("level", PROGRAMS_MENU, &hand, false);
}
