/**
 *    Name:         assets_ovl.c
 *    Description:  The overlay test's overlay that includes the headers its program's calls make (#1217):
 *                  saturn_add_asset's, in C and in QOA, saturn_add_button_art's, saturn_add_dsp_program's and
 *                  saturn_asset_file's. A clean build compiles it only if it waits for them, and each one's numbers are
 *                  in its file, where overlay.py reads them after changing the assets. And the headers of the project's
 *                  own add_custom_command (#1232), the same way.
 *    Version:      0.2.0
 *    Created:      29-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include "add.h"
#include "button_art.h"
#include "coin.h"
#include "own_after.h"
#include "own_before.h"
#include "own_folder.h"
#include "own_twice.h"
#include "rock.h"
#include "rockfile.h"

/* overlay.py's ASSETS_MARK: where the numbers start in ASSETS.OVL */
#define ASSETS_MARK 0x41535354

static const uint32_t _values[] = {
	ASSETS_MARK,
	ROCK_POINTS,
	COIN_SAMPLES,
	ADD_WORDS,
	ROCKFILE_POINTS,
	OWN_BEFORE,
	OWN_AFTER,
	OWN_TWICE,
	OWN_FOLDER,
	BUTTON_ART_A
};

uint32_t
assets_value(uint32_t index)
{
	return _values[index % (sizeof(_values) / sizeof(_values[0]))];
}
