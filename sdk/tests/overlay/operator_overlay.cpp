/**
 *    Name:         operator_overlay.cpp
 *    Description:  The overlay START of the overlay test's programs about C++'s operator new and delete (#1219). In each
 *                  build but the control it defines one of the replaceable global forms (OPERATOR_<FORM>), which must
 *                  not link. OPERATOR_OK, the control: it uses new and delete in their forms, and has a class with an
 *                  operator new and delete of its own, and it links.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <new>

#include <stddef.h>
#include <stdint.h>

/* What the definitions give: they are linked and never run */
static uint8_t _block[64] __attribute__((aligned(32)));

/* The resident code's call, so the overlay has something of its own in every build */
int
operator_value(void)
{
	return _block[0];
}

#if defined(OPERATOR_NEW)
void *
operator new(size_t size)
{
	(void)size;

	return _block;
}
#elif defined(OPERATOR_NEW_ARRAY)
void *
operator new[](size_t size)
{
	(void)size;

	return _block;
}
#elif defined(OPERATOR_NEW_NOTHROW)
void *
operator new(size_t size, const std::nothrow_t &) noexcept
{
	(void)size;

	return _block;
}
#elif defined(OPERATOR_NEW_ARRAY_NOTHROW)
void *
operator new[](size_t size, const std::nothrow_t &) noexcept
{
	(void)size;

	return _block;
}
#elif defined(OPERATOR_NEW_ALIGNED)
void *
operator new(size_t size, std::align_val_t alignment)
{
	(void)size;
	(void)alignment;

	return _block;
}
#elif defined(OPERATOR_NEW_ARRAY_ALIGNED)
void *
operator new[](size_t size, std::align_val_t alignment)
{
	(void)size;
	(void)alignment;

	return _block;
}
#elif defined(OPERATOR_NEW_ALIGNED_NOTHROW)
void *
operator new(size_t size, std::align_val_t alignment, const std::nothrow_t &) noexcept
{
	(void)size;
	(void)alignment;

	return _block;
}
#elif defined(OPERATOR_NEW_ARRAY_ALIGNED_NOTHROW)
void *
operator new[](size_t size, std::align_val_t alignment, const std::nothrow_t &) noexcept
{
	(void)size;
	(void)alignment;

	return _block;
}
#elif defined(OPERATOR_DELETE)
void
operator delete(void *pointer) noexcept
{
	(void)pointer;
}
#elif defined(OPERATOR_DELETE_ARRAY)
void
operator delete[](void *pointer) noexcept
{
	(void)pointer;
}
#elif defined(OPERATOR_DELETE_SIZED)
void
operator delete(void *pointer, size_t size) noexcept
{
	(void)pointer;
	(void)size;
}
#elif defined(OPERATOR_DELETE_ARRAY_SIZED)
void
operator delete[](void *pointer, size_t size) noexcept
{
	(void)pointer;
	(void)size;
}
#elif defined(OPERATOR_DELETE_NOTHROW)
void
operator delete(void *pointer, const std::nothrow_t &) noexcept
{
	(void)pointer;
}
#elif defined(OPERATOR_DELETE_ARRAY_NOTHROW)
void
operator delete[](void *pointer, const std::nothrow_t &) noexcept
{
	(void)pointer;
}
#elif defined(OPERATOR_DELETE_ALIGNED)
void
operator delete(void *pointer, std::align_val_t alignment) noexcept
{
	(void)pointer;
	(void)alignment;
}
#elif defined(OPERATOR_DELETE_ARRAY_ALIGNED)
void
operator delete[](void *pointer, std::align_val_t alignment) noexcept
{
	(void)pointer;
	(void)alignment;
}
#elif defined(OPERATOR_DELETE_SIZED_ALIGNED)
void
operator delete(void *pointer, size_t size, std::align_val_t alignment) noexcept
{
	(void)pointer;
	(void)size;
	(void)alignment;
}
#elif defined(OPERATOR_DELETE_ARRAY_SIZED_ALIGNED)
void
operator delete[](void *pointer, size_t size, std::align_val_t alignment) noexcept
{
	(void)pointer;
	(void)size;
	(void)alignment;
}
#elif defined(OPERATOR_DELETE_ALIGNED_NOTHROW)
void
operator delete(void *pointer, std::align_val_t alignment, const std::nothrow_t &) noexcept
{
	(void)pointer;
	(void)alignment;
}
#elif defined(OPERATOR_DELETE_ARRAY_ALIGNED_NOTHROW)
void
operator delete[](void *pointer, std::align_val_t alignment, const std::nothrow_t &) noexcept
{
	(void)pointer;
	(void)alignment;
}
#elif defined(OPERATOR_OK)
/* A class's own operators are its members, and replace nothing of the program's */
struct Pooled {
	int value;

	static void *operator new(size_t size);
	static void *operator new[](size_t size);
	static void operator delete(void *pointer);
	static void operator delete[](void *pointer);
};

struct alignas(32) Aligned {
	int value;
};

void *
Pooled::operator new(size_t size)
{
	(void)size;

	return _block;
}

void *
Pooled::operator new[](size_t size)
{
	(void)size;

	return _block;
}

void
Pooled::operator delete(void *pointer)
{
	(void)pointer;
}

void
Pooled::operator delete[](void *pointer)
{
	(void)pointer;
}

/* Through here the compiler can't tell what becomes of a block, and keeps its new and delete */
void * volatile operator_block;

int
operator_uses(void)
{
	Pooled * const pooled = new Pooled;
	Pooled * const pooled_array = new Pooled[2];
	int * const single = new int(1);
	int * const array = new int[4];
	int * const quiet = new (std::nothrow) int;
	Aligned * const aligned = new Aligned;
	Aligned * const aligned_array = new Aligned[2];
	void * const raw = ::operator new(16);

	operator_block = single;
	operator_block = array;
	operator_block = quiet;
	operator_block = aligned;
	operator_block = aligned_array;
	operator_block = raw;

	delete pooled;
	delete[] pooled_array;
	delete single;
	delete[] array;
	delete quiet;
	delete aligned;
	delete[] aligned_array;
	::operator delete(raw);

	return operator_value();
}
#endif
