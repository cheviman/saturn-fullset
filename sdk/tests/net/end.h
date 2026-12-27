/**
 *    Name:         end.h
 *    Description:  One machine of the check of libnet (#47): the library and a program over it, in a module of its own, so
 *                  that the check loads two of them and each has its own lwIP
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef END_H
#define END_H

#include <stdint.h>

#ifdef _WIN32
#define END_EXPORT __declspec(dllexport)
#else
#define END_EXPORT __attribute__((visibility("default")))
#endif

// What the machine has: the clock, the line, and a call that lets the rest of the world go on.
typedef struct end_host {
	uint32_t (*ms)(void *work);
	uint32_t (*read)(void *work, uint8_t *bytes, uint32_t size);
	uint32_t (*write)(void *work, const uint8_t *bytes, uint32_t size);
	void (*wait)(void *work);
	void (*failed)(void *work, const char *text, const char *file, int line);
	void *work;
	uint32_t seed;
	// net_link_end_t
	int end;
} end_host_t;

typedef struct end_counts {
	uint32_t sent;
	uint32_t received;
	uint32_t damaged;
	uint32_t waits;
} end_counts_t;

// Runs a part by its name, in the machine's own thread. 0 when all of it is right.
typedef int (*end_run_t)(const end_host_t *host, const char *part, end_counts_t *counts);
#define END_RUN_NAME "end_run"

#endif /* !END_H */
