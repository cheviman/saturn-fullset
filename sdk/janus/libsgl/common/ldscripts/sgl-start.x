/*
 *    Name:         sgl-start.x
 *    Description:  libsgl's start's check at link time (#269): the master's thread-local block fits above GBR
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Given to ld as an input file (sgl-main.specs' startfile), so it adds to janus.x rather than replacing it.
 *    start.c puts the master's thread-local block where GBR points at main, 0x060FFC00 (spec/sgl/system.md,
 *    #260), less janus-tls.x's TCB offset: the block, ___tls_size bytes, has to end inside work RAM, which ends
 *    at 0x06100000. 0x060FFC00 is also start.c's and sgl_start.sx's SGL_START_GBR.
 */

ASSERT (0x060FFC00 + ___sh32_tls_tcb_offset + ___tls_size <= 0x06100000,
  "sgl-start.x: the master's thread-local block doesn't fit between GBR (0x060FFC00) and the end of work RAM")
