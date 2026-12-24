/**
 *    Name:         colors.h
 *    Description:  The colours of a texture in a table of 16 or 256 (#704): the ones it has when they fit, the ones
 *                  nearest to them when they don't (colors.c)
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_COLORS_H
#define SATASSET_COLORS_H

#include <stddef.h>
#include <stdint.h>

// The distinct opaque words of dots (pixel.h's, the transparent one left out), in the order they first come, into found,
// which has room for most. How many there are, or -1 when they are more than most.
int colors_distinct(const uint16_t *dots, size_t count, uint16_t *found, int most);

// The most colours that say the opaque dots with the least squared error this can find, at most `most`, into table. How
// many. -1 with no memory.
int colors_reduce(const uint16_t *dots, size_t count, uint16_t *table, int most);

// The table's entry nearest to a word, by the squared distance of the channels, the first of two as near.
int colors_nearest(const uint16_t *table, int count, uint16_t word);

#endif
