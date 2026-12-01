/**
 *    Name:         meter_wrong_count.c
 *    Description:  The performance meter's control with a wrong counter (#29): the library, reading the FRT's FRC
 *                  alone, 16 bits with no wraps, instead of cpu_perf_count_get.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <cpu/frt.h>

#define PERF_METER_COUNT	cpu_frt_count_get

#include "../../janus/libmeter/perf_meter.c"
