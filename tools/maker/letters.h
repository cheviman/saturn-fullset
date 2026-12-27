/**
 *    Name:         letters.h
 *    Description:  The disc maker's letters: Kenney Mini (Kenney Fonts, CC0), drawn with SDL (#1099).
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Author:       Sebastian Toyos
 *
 *    From OutRunners' ports/sdl/letters.h, whose author gives it here under this repository's MIT licence.
 *    font.bmp, inside the program: a 16 x 16 cell a character from 20h, each as wide as its lit columns.
 */
#ifndef MAKER_LETTERS_H
#define MAKER_LETTERS_H

#include <SDL3/SDL.h>

#define LETTERS_CELL 16

typedef struct letters
{
	SDL_Texture *sheet;
	int widths[0x7E - 0x20 + 1];
} letters;

/* False when SDL can't read it */
int letters_load(SDL_Renderer *renderer, letters *font);

void letters_free(letters *font);

/* How wide a line of text is, its pixels at 'scale' */
int letters_width(const letters *font, const char *text, int scale);

/* A line of text, its pixels at 'scale', centred across 'width' pixels with its top at y */
void letters_draw(SDL_Renderer *renderer, const letters *font, const char *text, int y, int scale, SDL_Color colour,
	int width);

#endif
