/**
 *    Name:         sine.c
 *    Description:  gamemath's table of the sine, the console's own file, for view.cpp (#1049). C, because the table's
 *                  negative entries are written as unsigned words, which C++ doesn't take in a list.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Author:       Sebastian Toyos
 */

#include "sine.h"

#include "fix16_sin.inc"

int32_t
satmodel_sine(unsigned entry)
{
	return _lut_brads_sin[entry % FIX16_LUT_SIN_TABLE_COUNT];
}
