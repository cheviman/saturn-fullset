/**
 *    Name:         header_only.c
 *    Description:  fiber.h on its own (#733): the only line of this file includes it, so the disc builds only if the
 *                  header includes what its own declarations use (ssize_t, size_t, the CPU's register file).
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *    Author:       Sebastian Toyos
 */

#include <fiber.h>
