/**
 *    Name:         main.c
 *    Description:  The disc region test (#39): a program that only says it ran, by a word in VDP2 VRAM that
 *                  sdk/tests/region.py reads. What is tested is whether the BIOS starts it, from the IP.BIN's areas
 *                  field and area codes, which the build writes from IP_AREAS.
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>

#include "region_test.h"

#define RECORD ((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + REGION_RECORD_OFFSET))

void
main(void)
{
	RECORD[0] = REGION_RAN;

	while (true) {
	}
}
