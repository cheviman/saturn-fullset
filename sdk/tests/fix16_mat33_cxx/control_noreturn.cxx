/**
 *    Name:         control_noreturn.cxx
 *    Description:  The control of #353: __noreturn where arp.h and bios.h had it before #353, after a declaration
 *                  and between a function's specifiers, in declarations of the test's own beside janus.h. Under
 *                  C++ picolibc's sys/cdefs.h makes __noreturn [[noreturn]], which goes only before a
 *                  declaration, and GCC warns. fix16_mat33_cxx.py builds it with -Werror and it must not build,
 *                  on both of the warnings the issue names: "'noreturn' attribute does not apply to types" and
 *                  "attribute ignored".
 *    Version:      0.1.0
 *    Created:      01-12-2026
 *    Modified:     01-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

/* arp.h's arp_return as it was. */
extern void control_return(void) __noreturn;

/* bios.h's bios_execute as it was. */
static inline void __noreturn __always_inline
control_execute(void)
{
	while (true) {
	}
}

int
main()
{
	control_execute();

	control_return();
}
