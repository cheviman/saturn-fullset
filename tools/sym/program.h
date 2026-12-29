/**
 *    Name:         program.h
 *    Description:  satsym program: a program as another one of its disc reads it (#1138), <NAME>.PRG, from its ELF and its
 *                  binary.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATSYM_PROGRAM_H
#define SATSYM_PROGRAM_H

// The command's arguments after "program". 0 when the file was written, 1 on an error, 2 for a wrong usage, after
// writing program_usage's.
int program_command(int argc, char **argv);
void program_usage(void);

#endif
