/**
 *    Name:         race_scu_dma.c
 *    Description:  dma_race's scu_dma.c (#838): Janus's own, with race_hold.h's hold between a level's registers and
 *                  its start. Linked instead of the archive's, whose every function it defines.
 *    Version:      0.1.1
 *    Created:      16-12-2026
 *    Modified:     30-12-2026 (0.1.1: built with the asserts, as the library is, #1149)
 *    Author:       Sebastian Toyos
 */

/* The library's build keeps its asserts, and its other files call what scu_dma.c defines only with them
 * (__scu_dma_refused, #1149): without it here the archive's scu_dma.c would be linked too */
#undef NDEBUG

#include "race_hold.h"

#include "libjanus/scu/scu_dma.c"
