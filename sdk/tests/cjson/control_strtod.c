/**
 *    Name:         control_strtod.c
 *    Description:  The cJSON test's control (#48, step 5): strtod, wrapped by the linker (--wrap=strtod), gives
 *                  back one more than the number it read, so every number cJSON parses is altered and
 *                  parse_number's checks of the value must fail, as the same control fails them on the host.
 *    Version:      0.1.0
 *    Created:      24-11-2026
 *    Modified:     24-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdlib.h>

double __real_strtod(const char *string, char **end);
double __wrap_strtod(const char *string, char **end);

double
__wrap_strtod(const char *string, char **end)
{
	return __real_strtod(string, end) + 1.0;
}
