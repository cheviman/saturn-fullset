/**
 *    Name:         poll.h
 *    Description:  poll()'s for a PC that has no POSIX (Windows), with picolibc's values (#47)
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#pragma once

struct pollfd {
	int fd;
	short events;
	short revents;
};

typedef unsigned int nfds_t;

#define POLLIN		0x0001
#define POLLPRI		0x0002
#define POLLOUT		0x0004
#define POLLERR		0x0008
#define POLLHUP		0x0010
#define POLLNVAL	0x0020

int poll(struct pollfd *polls, nfds_t count, int timeout);
