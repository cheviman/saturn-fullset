/**
 *    Name:         run.h
 *    Description:  What runs and times a clip's decoder in the codecs disc (#50): the master SH-2 (run_sh2.c), or the
 *                  SCSP's 68000 (run_m68k.c).
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef CODECS_RUN_H
#define CODECS_RUN_H

#include <stdint.h>

// Once, before the clips.
void codecs_run_init(void);
// Decodes the file and leaves its CODECS_C_ words (codecs_test.h), all 0 when it can't.
void codecs_run(const uint8_t *data, uint32_t size, volatile uint32_t *words);

#endif
