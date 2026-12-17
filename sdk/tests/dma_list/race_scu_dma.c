/**
 *    Name:         race_scu_dma.c
 *    Description:  dma_race's scu_dma.c (#838): Janus's own, with race_hold.h's hold between a level's registers and
 *                  its start. Linked instead of the archive's, whose every function it defines.
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#include "race_hold.h"

#include "libjanus/scu/scu_dma.c"
