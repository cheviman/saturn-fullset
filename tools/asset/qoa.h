/**
 *    Name:         qoa.h
 *    Description:  satasset's qoa format (#50): any audio file into a QOA file the Saturn decodes (qoa.c).
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_QOA_H
#define SATASSET_QOA_H

// The format's name on satasset's command line and in saturn_add_asset's FORMAT.
#define QOA_FORMAT "qoa"

// satasset's main for the qoa format, with satasset's own arguments (argv[1] is QOA_FORMAT): returns the
// process's exit code, 0 written, 1 the input could not be converted, 2 a usage error.
int qoa_main(int argc, char **argv);

#endif
