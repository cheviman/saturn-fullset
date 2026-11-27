/**
 *    Name:         c++-runtime.cxx
 *    Description:  What a C++ program compiled with -fno-exceptions calls of the C++ runtime that, in libsupc++
 *                  and libstdc++, would throw or catch (#193): operator new and delete in every form,
 *                  __cxa_pure_virtual and __cxa_deleted_virtual, std::terminate and its handlers, and
 *                  libstdc++'s std::__throw_* functions. None of them throws, so a program links neither
 *                  __cxa_throw nor the personality routine nor libgcc's unwinder.
 *    Version:      0.1.0
 *    Created:      27-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Why Janus has its own (#193): libsupc++'s are built with exceptions, and each way below brought in about
 *    32 KB a program can't use (libyaul-examples' c++, 86,684 to 119,564 bytes with #48 step 4):
 *    - operator new (new_op.o) throws bad_alloc: __cxa_throw, the exception's allocation and libsupc++'s
 *      emergency pool, and through them unwind-dw2.o and unwind-dw2-fde.o. The nothrow forms (new_opnt.o and
 *      the rest) call it inside a try and catch the bad_alloc, which needs __gxx_personality_v0 too.
 *    - std::terminate (eh_terminate.o) calls the handler inside a try/catch: the personality routine,
 *      __cxa_begin_catch and the unwinder. __cxa_pure_virtual (pure.o) calls std::terminate.
 *    - libstdc++'s std::__throw_* (functexcept.o), which <vector> and <string> call when a size is too
 *      big or an index out of range, throw: __cxa_throw again.
 *
 *    How it gets in before libstdc++: janus-main-c++.specs passes -u ___cxa_pure_virtual, and libjanus comes
 *    before -lstdc++ in its group, so this object, which defines __cxa_pure_virtual, is the first member ld
 *    takes, and every symbol below is defined before ld reads libstdc++. That matters: ld takes the members
 *    of an archive one after another while they resolve something, so a reference made only from inside
 *    libstdc++ (string-inst.o's to operator new and std::__throw_length_error) would take libstdc++'s own if
 *    these weren't defined yet. --gc-sections drops what a program doesn't call (-ffunction-sections).
 *
 *    Each group is all the global symbols of the libsupc++ object it stands for (from sh2eb-elf-nm of GCC
 *    14.3.0's libstdc++.a): if one were left out and something asked for it, ld would take that object
 *    too, and its other symbols would be defined twice.
 *
 *    A program's own operator new and delete replace these ([replacement.functions]): they are weak, so a
 *    program's definition wins. The defaults call each other as the standard says ([new.delete]), so a
 *    program that replaces only the plain forms gets them for the array ones too.
 */

#include <cstddef>
#include <cstdlib>
#include <exception>
#include <new>

#include <malloc.h>

#include <bits/functexcept.h>

// What the standard's default behaviour throws (bad_alloc, or libstdc++'s length_error and the rest): with
// -fno-exceptions nothing in the program can catch it, and an exception with no handler calls std::terminate
// ([except.handle]: "If no matching handler is found, the function std::terminate is invoked"), so that is
// where each throw goes. Whether the stack is unwound before is implementation-defined, and nothing is.
//? libstdc++'s own code that throws one of these and catches it itself now ends the program; which paths do
//  that (if any is reachable from a -fno-exceptions program) was not reviewed.
#define JANUS_UNCAUGHT()	std::terminate()

// operator new(0) returns a distinct non-null pointer each time ([basic.stc.dynamic.allocation]); malloc(0)
// may return null, so a zero size asks for one byte, as libsupc++'s new_op.cc does.
#define NEW_SIZE_ZERO		1

// The terminate and unexpected handlers are libsupc++'s variables (eh_term_handler.o, eh_unex_handler.o),
// which hold only the handler and abort's address: kept, so an exception from code a program compiles with
// exceptions still finds the handler std::set_terminate installed.
namespace __cxxabiv1 {
	extern std::terminate_handler __terminate_handler;
	extern void (*__unexpected_handler)(void);

	[[noreturn]] void __terminate(std::terminate_handler handler) noexcept;
	[[noreturn]] void __unexpected(void (*handler)(void));
}

/*
 * std::terminate (eh_terminate.o's symbols)
 */

// [terminate]: calls the current terminate handler. A handler must not return ([terminate.handler]); if one
// does, the program ends here, with abort, as libsupc++'s __terminate does.
[[noreturn]] void
__cxxabiv1::__terminate(std::terminate_handler handler) noexcept
{
	handler();

	abort();
}

[[noreturn]] void
std::terminate(void) noexcept
{
	__cxxabiv1::__terminate(std::get_terminate());
}

// A null handler installs the default one, abort, as libsupc++'s set_terminate does: the standard leaves it
// unspecified whether null stands for the default ([set.terminate]).
std::terminate_handler
std::set_terminate(std::terminate_handler handler) noexcept
{
	if (handler == nullptr) {
		handler = abort;
	}

	const std::terminate_handler previous = __cxxabiv1::__terminate_handler;

	__cxxabiv1::__terminate_handler = handler;

	return previous;
}

std::terminate_handler
std::get_terminate(void) noexcept
{
	return __cxxabiv1::__terminate_handler;
}

// Dynamic exception specifications are gone since C++17, but libstdc++'s headers still declare these for the
// older standards and eh_terminate.o defines them: kept as libsupc++ has them, the handler and then terminate.
[[noreturn]] void
__cxxabiv1::__unexpected(void (*handler)(void))
{
	handler();

	std::terminate();
}

[[noreturn]] void
std::unexpected(void)
{
	__cxxabiv1::__unexpected(__cxxabiv1::__unexpected_handler);
}

void
(*std::set_unexpected(void (*handler)(void)) noexcept)(void)
{
	if (handler == nullptr) {
		handler = std::terminate;
	}

	void (* const previous)(void) = __cxxabiv1::__unexpected_handler;

	__cxxabiv1::__unexpected_handler = handler;

	return previous;
}

void
(*std::get_unexpected(void) noexcept)(void)
{
	return __cxxabiv1::__unexpected_handler;
}

/*
 * Pure and deleted virtual functions (pure.o's symbols)
 */

// The slot of a pure virtual function in a vtable (the Itanium C++ ABI, 3.2.6): calling it is undefined
// behaviour, and the ABI's runtime ends the program through std::terminate.
extern "C" [[noreturn]] void
__cxa_pure_virtual(void)
{
	std::terminate();
}

// The slot of a deleted virtual function (the Itanium C++ ABI, 3.2.6), the same.
extern "C" [[noreturn]] void
__cxa_deleted_virtual(void)
{
	std::terminate();
}

/*
 * operator new and delete ([new.delete])
 */

// The default behaviour of the allocating forms ([new.delete.single]): a loop that tries to allocate, and if
// it can't calls the current new_handler, or, with none, fails. Failing is a null pointer here; the forms
// that would throw bad_alloc end the program.
static void *
_new_try(std::size_t size, std::size_t alignment)
{
	if (size == 0) {
		size = NEW_SIZE_ZERO;
	}

	while (true) {
		void * const pointer = (alignment == 0) ? malloc(size) : memalign(alignment, size);

		if (pointer != nullptr) {
			return pointer;
		}

		const std::new_handler handler = std::get_new_handler();

		if (handler == nullptr) {
			return nullptr;
		}

		handler();
	}
}

static void *
_new_or_end(std::size_t size, std::size_t alignment)
{
	void * const pointer = _new_try(size, alignment);

	if (pointer == nullptr) {
		JANUS_UNCAUGHT();
	}

	return pointer;
}

// The forms the nothrow ones call. Each is defined once, with C linkage, and operator new is a weak alias of
// it: a program that replaces operator new makes ::operator new another address, and the nothrow form, whose
// default is "calls operator new(size); if it returns normally, returns its result, else a null pointer",
// then calls the program's. A default that can only end the program is not called: the nothrow form
// allocates with _new_try itself and returns null where the throwing form would have thrown.
extern "C" void *
__janus_new(std::size_t size)
{
	return _new_or_end(size, 0);
}

extern "C" void *
__janus_new_array(std::size_t size)
{
	return ::operator new(size);
}

extern "C" void *
__janus_new_aligned(std::size_t size, std::align_val_t alignment)
{
	return _new_or_end(size, static_cast<std::size_t>(alignment));
}

extern "C" void *
__janus_new_array_aligned(std::size_t size, std::align_val_t alignment)
{
	return ::operator new(size, alignment);
}

void *operator new(std::size_t size) __attribute__ ((weak, alias ("__janus_new")));
void *operator new[](std::size_t size) __attribute__ ((weak, alias ("__janus_new_array")));
void *operator new(std::size_t size, std::align_val_t alignment) __attribute__ ((weak, alias ("__janus_new_aligned")));
void *operator new[](std::size_t size, std::align_val_t alignment) __attribute__ ((weak, alias ("__janus_new_array_aligned")));

// Whether ::operator new is the program's: the address of a weak alias is the definition that won the link.
static bool
_new_replaced(void)
{
	return (reinterpret_cast<void *>(static_cast<void *(*)(std::size_t)>(&::operator new)) !=
	    reinterpret_cast<void *>(&__janus_new));
}

static bool
_new_array_replaced(void)
{
	return (reinterpret_cast<void *>(static_cast<void *(*)(std::size_t)>(&::operator new[])) !=
	    reinterpret_cast<void *>(&__janus_new_array));
}

static bool
_new_aligned_replaced(void)
{
	return (reinterpret_cast<void *>(static_cast<void *(*)(std::size_t, std::align_val_t)>(&::operator new)) !=
	    reinterpret_cast<void *>(&__janus_new_aligned));
}

static bool
_new_array_aligned_replaced(void)
{
	return (reinterpret_cast<void *>(static_cast<void *(*)(std::size_t, std::align_val_t)>(&::operator new[])) !=
	    reinterpret_cast<void *>(&__janus_new_array_aligned));
}

void * __attribute__ ((weak))
operator new(std::size_t size, const std::nothrow_t &) noexcept
{
	if (_new_replaced()) {
		return ::operator new(size);
	}

	return _new_try(size, 0);
}

// Calls operator new[](size), whose default calls operator new(size).
void * __attribute__ ((weak))
operator new[](std::size_t size, const std::nothrow_t &) noexcept
{
	if (_new_array_replaced() || _new_replaced()) {
		return ::operator new[](size);
	}

	return _new_try(size, 0);
}

void * __attribute__ ((weak))
operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t &) noexcept
{
	if (_new_aligned_replaced()) {
		return ::operator new(size, alignment);
	}

	return _new_try(size, static_cast<std::size_t>(alignment));
}

void * __attribute__ ((weak))
operator new[](std::size_t size, std::align_val_t alignment, const std::nothrow_t &) noexcept
{
	if (_new_array_aligned_replaced() || _new_aligned_replaced()) {
		return ::operator new[](size, alignment);
	}

	return _new_try(size, static_cast<std::size_t>(alignment));
}

// The deallocating forms ([new.delete.single], [new.delete.array]): the plain and the aligned one give the
// storage back (free takes what memalign gave, Janus's TLSF, libc/stdlib), and every other calls the one the
// standard names, so a program's replacement of those two is reached from all.
void __attribute__ ((weak))
operator delete(void *pointer) noexcept
{
	free(pointer);
}

void __attribute__ ((weak))
operator delete(void *pointer, std::align_val_t) noexcept
{
	free(pointer);
}

void __attribute__ ((weak))
operator delete(void *pointer, std::size_t) noexcept
{
	::operator delete(pointer);
}

void __attribute__ ((weak))
operator delete(void *pointer, const std::nothrow_t &) noexcept
{
	::operator delete(pointer);
}

void __attribute__ ((weak))
operator delete(void *pointer, std::size_t, std::align_val_t alignment) noexcept
{
	::operator delete(pointer, alignment);
}

void __attribute__ ((weak))
operator delete(void *pointer, std::align_val_t alignment, const std::nothrow_t &) noexcept
{
	::operator delete(pointer, alignment);
}

void __attribute__ ((weak))
operator delete[](void *pointer) noexcept
{
	::operator delete(pointer);
}

void __attribute__ ((weak))
operator delete[](void *pointer, std::size_t) noexcept
{
	::operator delete[](pointer);
}

void __attribute__ ((weak))
operator delete[](void *pointer, const std::nothrow_t &) noexcept
{
	::operator delete[](pointer);
}

void __attribute__ ((weak))
operator delete[](void *pointer, std::align_val_t alignment) noexcept
{
	::operator delete(pointer, alignment);
}

void __attribute__ ((weak))
operator delete[](void *pointer, std::size_t, std::align_val_t alignment) noexcept
{
	::operator delete[](pointer, alignment);
}

void __attribute__ ((weak))
operator delete[](void *pointer, std::align_val_t alignment, const std::nothrow_t &) noexcept
{
	::operator delete[](pointer, alignment);
}

/*
 * libstdc++'s throws (functexcept.o's symbols, declared in <bits/functexcept.h>)
 */

// Each would throw the exception its name says, which nothing can catch (JANUS_UNCAUGHT). Weak, as a program
// built with -fno-exceptions may give its own.
namespace std {

void __attribute__ ((weak)) __throw_bad_exception(void) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_bad_alloc(void) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_bad_array_new_length(void) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_bad_cast(void) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_bad_typeid(void) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_logic_error(const char *) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_domain_error(const char *) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_invalid_argument(const char *) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_length_error(const char *) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_out_of_range(const char *) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_out_of_range_fmt(const char *, ...) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_runtime_error(const char *) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_range_error(const char *) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_overflow_error(const char *) { JANUS_UNCAUGHT(); }
void __attribute__ ((weak)) __throw_underflow_error(const char *) { JANUS_UNCAUGHT(); }

}
