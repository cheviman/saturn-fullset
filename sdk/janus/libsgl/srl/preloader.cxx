/**
 *    Name:         preloader.cxx
 *    Description:  What SaturnRingLib needs before a program's constructors, from Janus's start (#932)
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    SaturnRingLib's shared.mk compiles SRC/preloader.cxx of its SGL folder with each program's flags and links it first.
 *    The start is Janus's (sgl.linker's janus-crt0.o and init.o, with libsgl's start.c): the BSS cleared, the work area
 *    in place, the constructors, then main on MasterStack.
 *
 *    What is left for this file is SaturnRingLib's memory. Nothing in saturnringlib/ or in its samples calls
 *    SRL::Memory::Initialize, which its own comment puts before SGL starts, and its operator new needs it: a program's
 *    global objects may allocate, so it runs from Janus's hook before any constructor (user_early_init, sys/init.h).
 */

#include <srl.hpp>

//!wip, 21-12-2026
extern "C" void user_early_init(void)
{
	SRL::Memory::Initialize();
}
