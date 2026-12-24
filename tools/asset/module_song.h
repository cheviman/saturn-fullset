/**
 *    Name:         module_song.h
 *    Description:  satasset's song format from a tracker's module (#707): a module read by module.c played tick by tick
 *                  into the key ons, key offs, pitches and levels Janus's 68000 driver plays (module_song.c).
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_MODULE_SONG_H
#define SATASSET_MODULE_SONG_H

#include "module.h"
#include "sf2.h"
#include "song_build.h"

// Plays module into song, its events' voices at most voices_max, and its samples' points into bank (their loops
// ready for a slot), a SoundFont of samples alone, which song_image and song_lower read as the .sf2's. Returns 0, or 1
// after printing "satasset: <path>: <why>" on stderr: an effect the song format doesn't carry (each with its pattern,
// row and channel), more channels at once than voices_max, or a sample longer than a slot reaches.
int module_song_build(const char *path, const Module *module, unsigned voices_max, Sf2 *bank, Song *song);

#endif
