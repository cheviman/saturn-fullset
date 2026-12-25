/**
 *    Name:         draw_list_work_slave.h
 *    Description:  What draw_list_work.c needs of the two SH-2s to draw records on the slave (#1043, #1044): a job, a
 *                  lock, the cache, and the counts both CPUs read
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 *
 *    Apart from draw_list_work.c for the same reason as draw_list_work_bus.h: a PC's test gives its own, where the job
 *    runs in the call. The counts are in the cache-through partition, so neither CPU's cache holds an old one.
 */

#ifndef _LAYER2D_DRAW_LIST_WORK_SLAVE_H_
#define _LAYER2D_DRAW_LIST_WORK_SLAVE_H_

#include <stdbool.h>
#include <stdint.h>

typedef struct {
	// The records of the frame that may be drawn: the ones before this number. The master writes it, and stamp before it,
	// another number each time: a slave that has seen another one has old lines in its cache.
	uint32_t ready;
	uint32_t stamp;
	// The record whose parts are being given, the next one of them, and the frame's parts given and drawn: with the lock.
	uint32_t next;
	uint32_t part;
	uint32_t given;
	uint32_t drawn;
	// The part, by its place among the frame's, whose commands get their entries now, the entries given from the half's
	// first one up, and how many they were at the start of that part's record: written by the CPU that has that part, or
	// by the master with no record to draw.
	uint32_t turn;
	uint32_t from_first;
	uint32_t record_first;
	// A job that will look at ready is posted and hasn't started.
	bool asked;
	// The slave is drawing records, and it drew something since the master last purged its cache.
	bool slave_in;
	bool slave_drew;
	// draw_list_work_parts_run's: its job posted and not started, what it runs, the next part to take and how many are
	// run: the last two with the lock.
	bool run_asked;
	void (*run)(void *arg, uint32_t part);
	void *run_arg;
	uint32_t run_parts;
	uint32_t run_part;
	uint32_t run_done;
} _draw_list_work_shared_t;

extern volatile _draw_list_work_shared_t _draw_list_work_shared;

// The function to the slave, after the jobs it has: false if it can't be handed now.
bool _draw_list_work_slave_run(void (*run)(void *));

// The lock of the parts' numbers, held for a few reads and writes.
void _draw_list_work_slave_lock(void);
void _draw_list_work_slave_unlock(void);

// A turn of a wait for the other CPU, off the bus it draws through.
void _draw_list_work_slave_wait(void);

// This CPU's cache emptied: what the other one wrote is read from memory after it.
void _draw_list_work_slave_cache_purge(void);

#endif /* !_LAYER2D_DRAW_LIST_WORK_SLAVE_H_ */
