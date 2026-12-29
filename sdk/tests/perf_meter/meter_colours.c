/**
 *    Name:         meter_colours.c
 *    Description:  The performance meter's control of its colours (#29): the library, without giving the program its
 *                  colours back when the text is hidden.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     29-12-2026 (0.2.0: the colours are written by perf_meter_dbgio.c, #1178)
 *    Author:       Sebastian Toyos
 */

#define PERF_METER_COLOURS_RESTORE	0

#include "../../janus/libmeter/perf_meter.c"
#include "../../janus/libmeter/perf_meter_dbgio.c"
