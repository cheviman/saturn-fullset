/**
 *    Name:         fcntl.h
 *    Description:  What libnet and its programs use of <fcntl.h>, for a PC that has no POSIX one (#47)
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#pragma once

#define O_RDWR		2
#define O_NONBLOCK	0x4000
#define F_GETFL		3
#define F_SETFL		4

int fcntl(int fd, int command, ...);
