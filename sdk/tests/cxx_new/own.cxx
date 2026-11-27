/**
 *    Name:         own.cxx
 *    Description:  A program's own operator new and delete replace Janus's (#193, [replacement.functions]): it
 *                  defines only the plain forms, and every new and delete below must reach them through the
 *                  defaults the standard gives the other forms. The counts go out through printf over the
 *                  master's SCI; cxx_new.py reads them from --sci-out.
 *    Version:      0.1.0
 *    Created:      27-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 *
 *    [new.delete.single] and [new.delete.array]: operator new[](size) returns operator new(size); the nothrow
 *    forms call the form that would throw and return its result; operator delete(void *, size_t), delete[]
 *    and the nothrow deletes end in operator delete(void *). So four news and four deletes reach the two the
 *    program gives.
 *
 *    Built twice (CMakeLists.txt). The control, CXX_NEW_OWN_CONTROL, doesn't define them: Janus's are linked,
 *    nothing counts, and the check of the counts must fail.
 */

#include <cstdio>
#include <cstdlib>
#include <new>

#include <janus.h>

// What is written: cxx_new.py expects these same bytes (keep them in step).
//   master: "own new 4", "own delete 4", "ok values", a line each
// The control writes "own new 0" and "own delete 0".

#define ARRAY_COUNT		2

static int _own_new_calls;
static int _own_delete_calls;

#ifndef CXX_NEW_OWN_CONTROL
void *
operator new(std::size_t size)
{
	_own_new_calls++;

	void * const pointer = malloc((size == 0) ? 1 : size);

	if (pointer == nullptr) {
		abort();
	}

	return pointer;
}

void
operator delete(void *pointer) noexcept
{
	_own_delete_calls++;

	free(pointer);
}
#endif

struct Tracked {
	int value;

	Tracked() : value(3)
	{
	}

	~Tracked()
	{
	}
};

int
main(void)
{
	// Each through a pointer the compiler can't follow, so no new/delete pair is taken out.
	int *one = new int(1);
	Tracked *array = new Tracked[ARRAY_COUNT];
	int *nothrow_one = new (std::nothrow) int(2);
	int *nothrow_array = new (std::nothrow) int[ARRAY_COUNT];

	__asm__ volatile ("" : "+r" (one), "+r" (array), "+r" (nothrow_one), "+r" (nothrow_array) : : "memory");

	const bool values_ok = (*one == 1) && (array[1].value == 3) && (nothrow_one != nullptr) &&
	    (*nothrow_one == 2) && (nothrow_array != nullptr);

	delete one;		// operator delete(void *, size_t), whose default calls operator delete(void *)
	delete[] array;		// operator delete[](void *, size_t), then delete[](void *), then delete(void *)
	delete nothrow_one;
	delete[] nothrow_array;	// operator delete[](void *)

	printf("own new %d\n", _own_new_calls);
	printf("own delete %d\n", _own_delete_calls);
	printf("%s values\n", values_ok ? "ok" : "FAIL");

	return 0;
}
