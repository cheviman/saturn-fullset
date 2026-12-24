/**
 *    Name:         order.h
 *    Description:  satsym order: the functions a frame runs, in the order that misses the SH-2's cache least by a trace
 *                  of the frame (#703), as a section ordering file for ld.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATSYM_ORDER_H
#define SATSYM_ORDER_H

// The command's arguments after "order". 0 when the file was written, 1 on an error, 2 for a wrong usage, after
// writing order_usage's.
int order_command(int argc, char **argv);
void order_usage(void);

#endif
