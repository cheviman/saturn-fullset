/**
 *    Name:         symbol.h
 *    Description:  An asset's symbol, the C name satasset gives what it writes: whether it can be one
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SATASSET_SYMBOL_H
#define SATASSET_SYMBOL_H

// 1 when s is a C identifier: letters, digits and '_', not starting with a digit.
int symbol_is_c_ident(const char *s);

// 0 when the symbol can name an asset. Otherwise 1, with the reason on stderr: it isn't a C identifier, or it is a
// name of the C library (#856).
int symbol_refused(const char *symbol);

#endif
