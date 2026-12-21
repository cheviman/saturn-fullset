/**
 *    Name:         maker.c
 *    Description:  sdk/tests/disc_kit's maker (#918): a disc kit, with the player's files in its disc folder, made
 *                  into the image, its tracks and its cue by satdisc_kit_image(), as a game's disc maker does.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    disc_kit_maker <kit> <out folder> <name>     the disc folder is <kit>/cd
 */

#include "satdisc_iso.h"

#include <stdio.h>
#include <time.h>

int
main(int argc, char **argv)
{
	if (argc != 4) {
		fprintf(stderr, "usage: disc_kit_maker <kit> <out folder> <name>\n");
		return 2;
	}
	char error[SATDISC_ERROR_MAX];
	time_t date;
	/* SOURCE_DATE_EPOCH when it is set, as the build's satdisc dates the image; now otherwise. */
	if (satdisc_iso_date(time(NULL), &date, error, sizeof error) != 0 ||
		satdisc_kit_image(argv[1], NULL, date, argv[2], argv[3], error, sizeof error) != 0) {
		fprintf(stderr, "disc_kit_maker: %s\n", error);
		return 1;
	}
	return 0;
}
