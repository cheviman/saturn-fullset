/**
 *    Name:         save.c
 *    Description:  A high score kept in the console's backup memory, by the lines game2d.h gives (#858): read before the
 *                  first frame, written when this run's score passes it. Each run scores SCORE_MORE over the one before,
 *                  so save_game.py, which runs the disc again on the memory it left, sees it go up run by run. The lines
 *                  go out over the SCI and the score is on the screen.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdio.h>

#include <game2d.h>
#include <save.h>

#define SCORE_MORE	1250U

static save_work_t save_work;
static uint32_t high_score;

void
main(void)
{
	initGame();

	printf("save start\n");

	const save_status_t started = save_init(&save_work);
	const save_status_t read = save_read(SAVE_DEVICE_INTERNAL, "MYGAME_HI", &high_score, sizeof(high_score), NULL);

	if (read != SAVE_OK) {
		high_score = 0;
	}
	printf("save init %d read %d high %lu\n", (int)started, (int)read, (unsigned long)high_score);

	const uint32_t score = high_score + SCORE_MORE;
	int frames = 0;

	for (;;) {
		char text[24];

		snprintf(text, sizeof(text), "HIGH SCORE %lu", (unsigned long)high_score);
		drawText(text, 8, 8, COLOR_WHITE);
		endFrame();
		if ((++frames == 30) && (score > high_score)) {
			high_score = score;
			const save_status_t wrote = save_write(SAVE_DEVICE_INTERNAL, "MYGAME_HI", "HIGH SCORE", BUP_LANG_ENGLISH,
			    &high_score, sizeof(high_score), true);

			printf("save write %d high %lu\n", (int)wrote, (unsigned long)high_score);
		}
	}
}
