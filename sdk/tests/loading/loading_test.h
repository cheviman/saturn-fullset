/**
 *    Name:         loading_test.h
 *    Description:  What the loading screen's discs do (#914): the passes, each a blocking fs_load() with one kind of
 *                  piece moving, read by main.c and by loading.py.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _LOADING_TEST_H_
#define _LOADING_TEST_H_

// X(name, what it moves). The passes run in this order, over and over in the console's disc.
#define LOADING_PASSES(X)                                                                                  \
	X(LT_SCROLL, "NBG0 scrolls")                                                                       \
	X(LT_DOTS, "NBG2 scrolls")                                                                         \
	X(LT_COLOURS, "colours turn")                                                                      \
	X(LT_BLINK, "NBG0 blinks")                                                                         \
	X(LT_SPRITES, "sprites blink")                                                                     \
	X(LT_WORDS, "names change")                                                                        \
	X(LT_COMMITS, "with vdp2_sync")

// The fields the picture stands still before a pass's pieces start and after they stop, at least.
#define LT_STILL_FIELDS		4

// The packed file's bytes unpacked, and where they go: low work RAM, which nothing else of the disc uses.
#define LT_FILE_BYTES		614400

#endif /* !_LOADING_TEST_H_ */
