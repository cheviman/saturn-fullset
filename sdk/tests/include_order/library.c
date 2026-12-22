/**
 *    Name:         library.c
 *    Description:  A program with no text.h of its own (#669): <text.h> is still liblayer2d's.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>

#include <text.h>

int
main(void)
{
	static const text_font_t * const font = NULL;

	return (font == NULL) ? 0 : 1;
}
