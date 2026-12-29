/**
 *    Name:         fade_test.h
 *    Description:  What the loading screen's fade discs do (#1187), read by fade.c and by loading.py.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _FADE_TEST_H_
#define _FADE_TEST_H_

// The fields of a whole fade between no offset and an end of it, and the offset of each: 255 = 15 * 17.
#define FT_FIELDS		15
#define FT_STEP			17

// The fields of the second pass's fade out of white when it is sent back, and of its way back.
#define FT_TURN_STEPS		7

// The passes: two loads with a fade in and a fade out (offset A), and a fade that turns (offset B).
#define FT_LOAD			0
#define FT_TURN			1

#endif /* !_FADE_TEST_H_ */
