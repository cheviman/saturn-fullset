/**
 *    Name:         perf_meter_dbgio.h
 *    Description:  What the performance meter calls to draw its text with dbgio (#1178): through this table, so that a
 *                  program that draws its own text links none of dbgio. Not installed.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _METER_PERF_METER_DBGIO_H_
#define _METER_PERF_METER_DBGIO_H_

#include <stdbool.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

struct perf_meter_dbgio {
	// Starts dbgio with its text hidden, and keeps its colours aside.
	void (*init)(void);
	// Text into dbgio's page.
	void (*puts)(const char *text);
	// The page to VRAM, waited for. At VBLANK-IN.
	void (*flush)(void);
	// dbgio's colours into colour RAM, or the program's back. At VBLANK-IN.
	void (*colours_write)(bool shown);
	// NBG3 on or off, with a vdp2_sync.
	void (*display_set)(bool shown);
};

__END_DECLS

#endif /* !_METER_PERF_METER_DBGIO_H_ */
