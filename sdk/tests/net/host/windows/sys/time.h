/**
 *    Name:         time.h
 *    Description:  struct timeval, for a PC that has no POSIX <sys/time.h> (#47)
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#pragma once

struct timeval {
	long tv_sec;
	long tv_usec;
};
