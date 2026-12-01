/**
 *    Name:         new.cxx
 *    Description:  The C++ runtime without exceptions (#193): new and delete in the forms cxx_runtime checks
 *                  (plain, sized array, aligned, nothrow), a class with a pure virtual function, and a plain
 *                  new that fails, which must go through the new_handler and end in std::terminate's handler,
 *                  all against the standard. The results go out through printf over the master's SCI;
 *                  cxx_new.py reads them from --sci-out and checks the program's map for the exception runtime.
 *    Version:      0.1.0
 *    Created:      27-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 *
 *    No <string> and no <vector>: libstdc++'s std::string members (string-inst.o) are built with exceptions
 *    and bring the personality routine and the unwinder on their own (#193), which is not what this program
 *    checks. Built twice (CMakeLists.txt). The control, CXX_NEW_CONTROL, asks the last new for a size that
 *    fits: new returns, so "FAIL new returned" is written and the program returns from main, and the check
 *    of the failing new must fail.
 */

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <new>

#include <janus.h>

// What is written: cxx_new.py expects these same bytes (keep them in step).
//   master: "ok new delete", "ok sized array delete", "ok aligned new", "ok nothrow new", "ok pure virtual",
//           "new: calling", "new handler 1", "terminate", a line each
// The control writes "new: calling", "FAIL new returned" and "main returns" after the first five.

#define ARRAY_SMALL		4

// operator new(size_t, align_val_t) for a type aligned past what malloc gives (8 bytes, TLSF's).
#define OVER_ALIGNMENT		64
#define ALIGNED_COUNT		3

// More than the address space less the program: malloc can't give it ([new.delete.single]: new then calls
// the new_handler, and with none it would throw bad_alloc, which nothing can catch: std::terminate).
#define TOO_BIG			0x7FFFFF00u

// The control's last new: one that fits in the heap.
#define FITS			16

#define CONCRETE_VALUE		23

static int _tracked_alive;

struct Tracked {
	int value;

	Tracked() : value(1)
	{
		_tracked_alive++;
	}

	~Tracked()
	{
		_tracked_alive--;
	}
};

struct alignas(OVER_ALIGNMENT) Aligned {
	char bytes[OVER_ALIGNMENT];
};

// A class with a pure virtual function: its vtable's slot for f is __cxa_pure_virtual (the Itanium C++ ABI,
// 3.2.6), which janus-main-c++.specs' -u takes into the link from libjanus.
struct Abstract {
	virtual ~Abstract()
	{
	}

	virtual int f(void) = 0;
};

struct Concrete : Abstract {
	int
	f(void) override
	{
		return CONCRETE_VALUE;
	}
};

// Through a pointer the compiler can't follow, so the call goes through the vtable.
static int __noinline
_f_call(Abstract *object)
{
	__asm__ volatile ("" : "+r" (object) : : "memory");

	return object->f();
}

static void
_report(const char *name, bool ok)
{
	printf("%s %s\n", ok ? "ok" : "FAIL", name);
}

static void
_check_new_delete(void)
{
	int * const number = new int(5);
	const bool number_ok = (*number == 5);

	delete number;

	Tracked * const one = new Tracked;
	const bool one_ok = (_tracked_alive == 1) && (one->value == 1);

	delete one;

	_report("new delete", number_ok && one_ok && (_tracked_alive == 0));
}

// A class with a destructor: delete[] calls operator delete[](void *, size_t) (sized deallocation, C++14 on).
static void
_check_sized_array_delete(void)
{
	Tracked * const small = new Tracked[ARRAY_SMALL];
	const bool small_ok = (_tracked_alive == ARRAY_SMALL);

	delete[] small;

	_report("sized array delete", small_ok && (_tracked_alive == 0));
}

static void
_check_aligned_new(void)
{
	Aligned * const one = new Aligned;
	Aligned * const array = new Aligned[ALIGNED_COUNT];
	const bool ok = (((uintptr_t)one % OVER_ALIGNMENT) == 0) && (((uintptr_t)array % OVER_ALIGNMENT) == 0);

	delete[] array;
	delete one;

	_report("aligned new", ok);
}

// The nothrow forms return a null pointer where the others would throw ([new.delete.single]).
static void
_check_nothrow_new(void)
{
	char * const huge = new (std::nothrow) char[TOO_BIG];
	void * const huge_plain = ::operator new(TOO_BIG, std::nothrow);
	void * const huge_aligned = ::operator new(TOO_BIG, std::align_val_t(OVER_ALIGNMENT), std::nothrow);
	int * const small = new (std::nothrow) int(7);
	const bool ok = (huge == nullptr) && (huge_plain == nullptr) && (huge_aligned == nullptr) &&
	    (small != nullptr) && (*small == 7);

	delete small;

	_report("nothrow new", ok);
}

static void
_check_pure_virtual(void)
{
	Concrete * const concrete = new Concrete;
	const int value = _f_call(concrete);

	delete concrete;

	_report("pure virtual", value == CONCRETE_VALUE);
}

static int _new_handler_calls;

// [new.handler]: a new_handler makes more storage available, or ends the program, or throws bad_alloc. This
// one takes itself out, so the next try of new finds no handler and fails.
static void
_on_new_handler(void)
{
	_new_handler_calls++;

	printf("new handler %d\n", _new_handler_calls);

	std::set_new_handler(nullptr);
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

	_check_new_delete();
	_check_sized_array_delete();
	_check_aligned_new();
	_check_nothrow_new();
	_check_pure_virtual();

	std::set_new_handler(_on_new_handler);

#ifdef CXX_NEW_CONTROL
	const std::size_t size = FITS;
#else
	const std::size_t size = TOO_BIG;
#endif

	printf("new: calling\n");

	void * const pointer = ::operator new(size);

	printf("FAIL new returned\n");

	::operator delete(pointer);

	printf("main returns\n");

	return 0;
}
