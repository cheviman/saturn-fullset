/**
 *    Name:         console.h
 *    Description:  janus run --mcp --port (#900), called by janus.c
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef JANUS_CONSOLE_H
#define JANUS_CONSOLE_H

/* An MCP server on stdin and stdout for the console at port (port.h's names), until stdin ends. The files its caller names
   are read and written inside files only; NULL: it takes none. */
int console_mcp(const char *port, unsigned long speed, unsigned long wait_s, const char *files);

#endif
