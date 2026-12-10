/**
 *    Name:         first-state-base.c
 *    Description:  Janus's base state (first-state.h, #584): the data gen_first_state_base.py writes from
 *                  spec/sgl/system.md into first-state-base.inc
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Its own object file, so a program that names none of it links none of it. The registers are named by
 *    vdp1/map.h and vdp2/map.h.
 */

#include <stdint.h>

#include <vdp1/map.h>
#include <vdp2/map.h>

#include <sys/first-state.h>

#include "first-state-base.inc"
