/**
 *    Name:         unistd.h
 *    Description:  What libnet and its programs use of <unistd.h>, for a PC that has none (#47)
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#pragma once

#include <sys/types.h>

int close(int fd);
ssize_t read(int fd, void *buffer, size_t size);
ssize_t write(int fd, const void *buffer, size_t size);
