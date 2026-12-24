/**
 *    Name:         po.h
 *    Description:  satasset's strings format (#38): a game's strings, one gettext PO file per language, into
 *                  one table of UTF-8 strings, refused when a string has a character its font lacks (po.c).
 *    Version:      0.1.0
 *    Created:      25-11-2026
 *    Modified:     25-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_PO_H
#define SATASSET_PO_H

// The format's name on satasset's command line and in saturn_add_asset's FORMAT.
#define PO_FORMAT "strings"
// The command that writes the characters a game's PO files use as a characters file (#696).
#define CHARACTERS_COMMAND "characters"

// satasset's main for the strings format, with satasset's own arguments (argv[1] is PO_FORMAT):
// satasset strings <chars.txt> <output.c> <output.h> <symbol> <language.po>... [--cache <glyphs>] [--encoding <name>]
// Returns the process's exit code, 0 written, 1 the input could not be converted, 2 a usage error.
int po_main(int argc, char **argv);

// The characters command: satasset characters <output.txt> <language.po>... [--with <chars.txt>] [--encoding <name>]
// Returns the exit code, as po_main.
int characters_main(int argc, char **argv);

#endif
