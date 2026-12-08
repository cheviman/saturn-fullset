/**
 *    Name:         cache.h
 *    Description:  Stands in for Janus's cpu/cache.h when the SMPC peripheral parser is built on the PC
 *                  (smpc_test): __smpc_rtc_latest_get (#498) reads its state through the SH-2's cache-through
 *                  partition, and the PC has one memory and no SH-2 cache, so the partition is the address
 *                  itself.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SMPC_TEST_CPU_CACHE_H
#define SMPC_TEST_CPU_CACHE_H

// Janus's value is 0x20000000 (cpu/cache.h, the SH7604's cache-through area, hardware manual 8.5.3, p.227); OR-ing
// it into a PC pointer would point outside the test's memory, so the host's partition adds nothing
#define CPU_CACHE_THROUGH 0x00000000UL

#endif
