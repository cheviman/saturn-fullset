/**
 *    Name:         size.h
 *    Description:  satsym size: what each memory of the Saturn holds of a program, by section, function, variable
 *                  and file, with budgets and the difference against another ELF (#692).
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATSYM_SIZE_H
#define SATSYM_SIZE_H

// The command's arguments after "size". 0 when the report was written and every budget holds, 1 on an error or a
// budget passed, 2 for a wrong usage, after writing size_usage's.
int size_command(int argc, char **argv);
void size_usage(void);

#endif
