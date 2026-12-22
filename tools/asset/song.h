/**
 *    Name:         song.h
 *    Description:  satasset's song format (#107): a .mid and its .sf2 into a song image for Janus's 68000 sound
 *                  driver (scsp/song.h), as a C array a program loads with scsp_sound_song_load() (song.c).
 *    Version:      0.2.0
 *    Created:      25-11-2026
 *    Modified:     22-12-2026 (--rate, --loss and --silence, #974)
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_SONG_H
#define SATASSET_SONG_H

#include <stdint.h>

#include "song_build.h"

// The format's name on satasset's command line and in saturn_add_asset's FORMAT.
#define SONG_FORMAT "song"

// satasset's main for the song format, with satasset's own arguments (argv[1] is SONG_FORMAT): returns the process's
// exit code, 0 written (warnings or not), 1 an input could not be converted, 2 a usage error.
int song_main(int argc, char **argv);

// Lays song out as the song image (scsp/song.h), its zones' points their own (song_lower's) or taken from sf2. Returns 0
// with *image (malloc'd) and *size set, or 1 when out of memory.
int song_image(const Song *song, const Sf2 *sf2, uint8_t **image, uint32_t *size);

#endif
