/* The one translation unit that holds qoa.h's implementation (QOA, the "Quite OK Audio" format, MIT, Dominic
 * Szablewski: https://github.com/phoboslab/qoa, commit 93b0680, LICENSE beside this file), built with its own
 * warnings off as a third party's code (tools/CMakeLists.txt). satasset's qoa format (asset/qoa.c) calls its
 * encoder and, to say how far the result is from the source, its decoder. No file reading or writing of its own. */
#define QOA_IMPLEMENTATION
#define QOA_NO_STDIO
#include "qoa.h"
