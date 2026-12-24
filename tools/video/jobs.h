/**
 *    Name:         jobs.h
 *    Description:  satvideo's threads (#987): a loop shared out between the PC's cores. What each part writes is its own,
 *                  so the result is the same with one thread and with any number.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATVIDEO_JOBS_H
#define SATVIDEO_JOBS_H

// The most threads jobs_start takes.
#define JOBS_MAX	64

// Does the items first to end - 1 of a loop. It writes nothing another part of the same loop reads or writes.
typedef void (*JobsPart)(void *work, unsigned long first, unsigned long end);

// The PC's logical cores, 1 to JOBS_MAX.
unsigned jobs_cores(void);

// Starts threads - 1 threads, which with the caller's make threads. A thread the system refuses is done without.
void jobs_start(unsigned threads);

// The threads there are, the caller's included.
unsigned jobs_count(void);

// Does count items in parts of grain, on every thread, and returns when all are done. From jobs_start's thread only, and
// not from inside a part.
void jobs_run(unsigned long count, unsigned long grain, JobsPart part, void *work);

// Ends the threads.
void jobs_stop(void);

#endif
