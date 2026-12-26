/**
 *    Name:         cxx_big.cpp
 *    Description:  An overlay in C++ of a program in C, whose entry is failing.c's big_run() (#1058). As it is it links; with
 *                  CXX_BIG_CONSTRUCTOR, CXX_BIG_DESTRUCTOR or CXX_BIG_ATEXIT it has a static object whose constructor or
 *                  destructor nothing would run at the right time, and the build must stop.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <cstdint>

struct cxx_big_base {
	virtual uint32_t get(uint32_t x) = 0;
};

struct cxx_big_object : cxx_big_base {
	uint32_t get(uint32_t x) override { return x + value; }
	uint32_t value = 3;
};

// A function's static object with no destructor: made at its first call after each load.
static cxx_big_base &
_object(void)
{
	static cxx_big_object object;

	return object;
}

#if defined(CXX_BIG_CONSTRUCTOR)
extern "C" uint32_t overlay_load(const char *name);

// Not known at compile time, so its constructor has to run.
struct cxx_big_static {
	cxx_big_static() : value(overlay_load("NOPE")) {}
	uint32_t value;
};

static cxx_big_static _static;
#define STATIC_VALUE	_static.value
#elif defined(CXX_BIG_DESTRUCTOR) || defined(CXX_BIG_ATEXIT)
extern volatile uint32_t cxx_big_destroyed;
volatile uint32_t cxx_big_destroyed;

struct cxx_big_static {
	constexpr cxx_big_static() : value(1) {}
	~cxx_big_static() { cxx_big_destroyed = value; }
	uint32_t value;
};

#if defined(CXX_BIG_DESTRUCTOR)
static cxx_big_static _static;
#define STATIC_VALUE	_static.value
#else
static cxx_big_static &
_local(void)
{
	static cxx_big_static local;

	return local;
}
#define STATIC_VALUE	_local().value
#endif
#else
#define STATIC_VALUE	0
#endif

extern "C" uint32_t
big_run(uint32_t x)
{
	return _object().get(x) + STATIC_VALUE;
}
