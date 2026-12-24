/**
 *    Name:         meter_walks_all.c
 *    Description:  The control of the performance meter's walks (#605): the library, whose memory rows each walk every
 *                  heap, as all of them did until #605 through mm_stats_walk.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#include <mm/mm_stats.h>

#define mm_stats_type_walk(type, walker, work)	((void)(type), mm_stats_walk(walker, work))

#include "../../janus/libmeter/perf_meter.c"
