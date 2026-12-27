/**
 *    Name:         port.h
 *    Description:  The line to a console for janus reload (#28): a serial port at any rate, or the emulator's serial port
 *                  on this PC (tcp:<port>, chevoz's --sci-port).
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef JANUS_PORT_H
#define JANUS_PORT_H

#include <stddef.h>

/* One line at a time. 0, or -1 with the reason said. */
int port_open(const char *name, unsigned long speed);
void port_close(void);
/* All of it, or -1. */
int port_write(const void *data, size_t size);
/* Up to size bytes: fewer when wait_ms pass with none coming, -1 when the line is gone. */
int port_read(void *data, size_t size, unsigned wait_ms);
/* Throws away what has come and hasn't been read. */
void port_drain(void);

void sleep_ms(unsigned ms);

#endif
