/**
 *    Name:         operator_main.cpp
 *    Description:  The resident code of the overlay test's programs about C++'s operator new and delete (#1219): it
 *                  uses both before it loads its overlay, so an operator defined there would be called with nothing
 *                  loaded.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <mm/overlay.h>

extern int operator_value(void);
#if defined(OPERATOR_OK)
extern int operator_uses(void);
#endif

static int * volatile _block;

int
main(void)
{
	_block = new int(1);
	delete _block;

	if (overlay_load("START") != 0) {
		return 1;
	}

#if defined(OPERATOR_OK)
	return operator_uses();
#else
	return operator_value();
#endif
}
