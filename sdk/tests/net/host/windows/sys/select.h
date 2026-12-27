/**
 *    Name:         select.h
 *    Description:  select()'s, for a PC that has no POSIX one (#47)
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#pragma once

#include <string.h>
#include <sys/time.h>

#define FD_SETSIZE	64

typedef struct fd_set {
	unsigned char bits[FD_SETSIZE];
} fd_set;

#define FD_ZERO(set)		((void)memset((set), 0, sizeof(*(set))))
#define FD_SET(fd, set)		((void)((set)->bits[fd] = 1))
#define FD_CLR(fd, set)		((void)((set)->bits[fd] = 0))
#define FD_ISSET(fd, set)	((set)->bits[fd] != 0)

int select(int count, fd_set *reads, fd_set *writes, fd_set *exceptions, struct timeval *timeout);
