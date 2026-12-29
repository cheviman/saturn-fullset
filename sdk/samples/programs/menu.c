/**
 *    Name:         menu.c
 *    Description:  The sample's first program (#1138), the disc's A.BIN and its MENU.PRG: it reads what the level left it, shows
 *                  its screen and starts the level, whose load has this program's picture on screen
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>

#include "programs.h"

#define FIELDS_SHOWN	60

void
main(void)
{
	programs_hand_t hand = { .round = 0, .score = 0 };
	const programs_hand_t * const left = program_message_get(NULL);
	char text[32];

	// None when the console has been turned on: this is the program the BIOS starts.
	if (left == NULL) {
		printf("menu: no message\n");
	} else {
		hand = *left;
		printf("menu: round %lu, score %lu\n", hand.round, hand.score);
	}
	programs_start("menu");

	(void)snprintf(text, sizeof(text), "MENU. SCORE %lu", hand.score);
	programs_screen(RGB1555(1, 0, 0, 16), text);
	programs_wait(FIELDS_SHOWN);

	hand.round++;
	(void)snprintf(text, sizeof(text), "LOADING LEVEL %lu", hand.round);
	programs_screen(RGB1555(1, 12, 0, 16), text);
	printf("menu: loading\n");
	programs_wait(2);
	programs_go("menu", PROGRAMS_LEVEL, &hand, true);
}
