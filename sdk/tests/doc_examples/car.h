/**
 *    Name:         car.h
 *    Description:  game2d.h's example of a sprite sheet of 16 colours.
 *                  The names satasset gives such an asset, for doc_examples.py (#41): never linked, so no data.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

extern const uint8_t car[];
extern const uint16_t car_palette[];
#define CAR_FRAME_SIZE		128
#define CAR_FRAME_WIDTH		16
#define CAR_FRAME_HEIGHT	16
#define CAR_FRAMES		4
#define CAR_BPP			4
