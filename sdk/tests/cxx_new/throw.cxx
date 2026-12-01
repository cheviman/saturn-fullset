/**
 *    Name:         throw.cxx
 *    Description:  A program built with -fexceptions on Janus (#193): an int thrown two frames down and caught
 *                  in main, with a local's destructor run on the way out, against the standard. The unwinder
 *                  finds the frames through the .eh_frame tables janus-eh.x keeps and crtbegin's frame_dummy
 *                  registers (janus-main.specs), which nothing of Janus's own throws to use any more (#193).
 *                  The results go out through printf over the master's SCI; cxx_new.py reads them.
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Built twice (CMakeLists.txt). The control, CXX_NEW_THROW_CONTROL, throws with no handler: [except.handle]
 *    says std::terminate is called, so the program ends in the std::set_terminate handler without "caught",
 *    the answer known in advance. The program's own throw and catch would end the same way if the unwinder
 *    found no frame (_Unwind_RaiseException returns and __cxa_throw calls std::terminate), so the control
 *    shows the check can see that.
 */

#include <cstdio>
#include <cstdlib>
#include <exception>

#include <janus.h>

// What is written: cxx_new.py expects these same bytes (keep them in step).
//   master: "throw: calling", "ok cleanup", "ok caught", "main returns", a line each
// The control writes "throw: calling" and "terminate". With no handler, whether the stack is unwound before
// std::terminate is implementation-defined ([except.handle]), so its destructor counts nothing it checks.

// The value thrown, and what a catch(int) must see.
#define THROWN_VALUE		7

static int _cleanups;

// A local with a destructor in the frame the exception leaves: [except.ctor] runs it on the way out.
struct Cleanup {
	~Cleanup()
	{
		_cleanups++;
	}
};

static void __noinline
_throw_it(int value)
{
	__asm__ volatile ("" : "+r" (value) : : "memory");

	throw value;
}

// One frame between the throw and the catch, with a cleanup in it: the unwinder must go through it.
static void __noinline
_middle(int value)
{
	const Cleanup cleanup;

	_throw_it(value);

	printf("FAIL throw returned\n");
}

static void
_on_terminate(void)
{
	printf("terminate\n");

	// Not abort(), which writes the crash's text after this one (#25).
	_Exit(EXIT_FAILURE);
}

int
main(void)
{
	std::set_terminate(_on_terminate);

	printf("throw: calling\n");

#ifdef CXX_NEW_THROW_CONTROL
	_middle(THROWN_VALUE);
#else
	try {
		_middle(THROWN_VALUE);
	} catch (const int caught) {
		printf("%s cleanup\n", (_cleanups == 1) ? "ok" : "FAIL");
		printf("%s caught\n", (caught == THROWN_VALUE) ? "ok" : "FAIL");
	}
#endif

	printf("main returns\n");

	return 0;
}
