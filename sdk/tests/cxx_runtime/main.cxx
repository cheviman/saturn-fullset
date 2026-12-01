/**
 *    Name:         main.cxx
 *    Description:  The C++ runtime test (#48, step 4): static constructors and their priorities, a function-local
 *                  static, new and delete (plain, sized array, aligned, nothrow), <vector> and <string> with
 *                  -fno-exceptions -fno-rtti, the destructors at the end, and a pure virtual call that ends in
 *                  std::terminate, all against the standard and GCC's manual. The results go out through printf
 *                  over each CPU's SCI (#48, step 3); cxx_runtime.py reads them from --sci-out.
 *    Version:      0.1.1
 *    Created:      24-11-2026
 *    Modified:     27-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The runtime is GCC's: crti, crtbegin, crtend and crtn (janus-main.specs) run .ctors and .dtors and register
 *    the .eh_frame tables; libjanus gives operator new and delete, __cxa_pure_virtual and std::terminate, which
 *    don't throw (#193, c++-runtime.cxx), and libsupc++ and libstdc++ the rest.
 *
 *    Built twice (CMakeLists.txt). The control, CXX_RUNTIME_CONTROL, puts a -1 in .ctors.00000, the first of the
 *    sorted constructor lists: crtend's walk goes back from the end of .ctors and stops at the first -1 (the one
 *    crtbegin puts at the start), so it runs the priority 101 constructor and stops before every one of default
 *    priority. The program is otherwise the same, and the checks of the constructors must fail.
 */

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <new>
#include <string>
#include <vector>

#include <janus.h>

// What is written: cxx_runtime.py expects these same bytes (keep them in step).
//   master: "ok ctor priority", "ok static object", "ok constructor attribute", "ok local static",
//           "ok new delete", "ok sized array delete", "ok aligned new", "ok nothrow new", "ok vector", "ok string",
//           "main returns", "~Global 42", "destructor", a line each
//   slave:  "pure virtual: calling", "terminate"
// The control's master writes "FAIL ctor priority: 1 of 3 ran, first 1", "FAIL static object: value 0" and
// "FAIL constructor attribute" for the first three, and "~Global 0".

// The constructors record the order they ran in.
#define ORDER_EARLY		1	// constructor(101)
#define ORDER_PLAIN		2	// constructor, default priority
#define ORDER_GLOBAL		3	// the global object's
#define ORDER_SLOTS		8

#define GLOBAL_VALUE		42

// The arrays the sized delete[] gives back, each time: if delete[] kept them, 1,000 rounds of 4,000 bytes would
// take 4 MB, past the 1 MB of work RAM that holds the program and its heap, and new would fail.
#define ARRAY_COUNT		1000
#define ARRAY_ROUNDS		1000
#define ARRAY_SMALL		4

// operator new(size_t, align_val_t) for a type aligned past what malloc gives (8 bytes, picolibc's and TLSF's).
#define OVER_ALIGNMENT		64

// More than the address space less the program: malloc can't give it, so the nothrow form must return nullptr
// where operator new would throw bad_alloc ([new.delete.single]). libjanus's doesn't throw (#193); libsupc++'s
// called operator new inside a try (new_opnt.cc) and needed the unwinder to catch the bad_alloc.
#define TOO_BIG			0x7FFFFF00u

#define VECTOR_COUNT		1000
#define VECTOR_SUM		499500	// 0 + 1 + ... + 999

#ifdef CXX_RUNTIME_CONTROL
// The -1 that stops crtend's walk before the default-priority constructors (above).
static void (*_control_stop)(void) __attribute__ ((section (".ctors.00000"), used)) = (void (*)(void))-1;
#endif

static int _order[ORDER_SLOTS];
static int _order_count;

static void
_order_record(int what)
{
	if (_order_count < ORDER_SLOTS) {
		_order[_order_count] = what;
	}

	_order_count++;
}

// GCC's manual (constructor attribute): a constructor with a smaller priority number runs before one with a
// larger, and those without one after both.
__attribute__ ((constructor (101))) static void
_early(void)
{
	_order_record(ORDER_EARLY);
}

static bool _plain_ran;

__attribute__ ((constructor)) static void
_plain(void)
{
	_plain_ran = true;

	_order_record(ORDER_PLAIN);
}

struct Global {
	int value;

	Global() : value(GLOBAL_VALUE)
	{
		_order_record(ORDER_GLOBAL);
	}

	// With -fno-use-cxa-atexit (saturn.cmake) a global object's destructor goes in .dtors, run by _fini.
	~Global()
	{
		printf("~Global %d\n", value);
	}
};

static Global _global;

// The opposite holds for destructors: one with priority 101 runs after those without one, ~Global among them.
__attribute__ ((destructor (101))) static void
_last(void)
{
	printf("destructor\n");
}

static int _counted_made;

struct Counted {
	int id;

	Counted() : id(++_counted_made)
	{
	}
};

// Constructed the first time control passes through its declaration, and only then ([stmt.dcl]).
static int __noinline
_counted_get(void)
{
	static Counted counted;

	return counted.id;
}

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

struct Abstract;

static void _f_call(Abstract *object);

// Abstract's constructor calls f while the object is still an Abstract: the call reaches the slot of
// Abstract's vtable, __cxa_pure_virtual (the Itanium C++ ABI, 3.2.6), which calls std::terminate, and the
// handler main installs.
struct Abstract {
	Abstract()
	{
		_f_call(this);
	}

	virtual ~Abstract()
	{
	}

	virtual void f(void) = 0;
};

// Through a pointer the compiler can't follow: called on an object it knows is an Abstract, f is undefined
// behaviour, and GCC took the pure slot for no function at all (a jsr to address 0, measured), never reaching
// the vtable. The empty asm makes the pointer and the memory it points at unknown, so the call loads the
// vtable as any virtual call does.
static void __noinline
_f_call(Abstract *object)
{
	__asm__ volatile ("" : "+r" (object) : : "memory");

	object->f();
}

struct Concrete : Abstract {
	void
	f(void) override
	{
	}
};

static void
_report(const char *name, bool ok)
{
	printf("%s %s\n", ok ? "ok" : "FAIL", name);
}

static void
_check_constructors(void)
{
	if ((_order_count == 3) && (_order[0] == ORDER_EARLY)) {
		_report("ctor priority", true);
	} else {
		printf("FAIL ctor priority: %d of 3 ran, first %d\n", _order_count, _order[0]);
	}

	if (_global.value == GLOBAL_VALUE) {
		_report("static object", true);
	} else {
		printf("FAIL static object: value %d\n", _global.value);
	}

	_report("constructor attribute", _plain_ran);
}

static void
_check_local_static(void)
{
	const int first = _counted_get();
	const int second = _counted_get();
	const int third = _counted_get();

	_report("local static", (_counted_made == 1) && (first == 1) && (second == 1) && (third == 1));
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

// A class with a destructor: delete[] calls operator delete[](void *, size_t) (sized deallocation, C++14 on),
// with the size from the array's cookie.
static void
_check_sized_array_delete(void)
{
	Tracked * const small = new Tracked[ARRAY_SMALL];
	const bool small_ok = (_tracked_alive == ARRAY_SMALL);

	delete[] small;

	bool rounds_ok = (_tracked_alive == 0) && small_ok;

	for (uint32_t round = 0; round < ARRAY_ROUNDS; round++) {
		Tracked * const array = new Tracked[ARRAY_COUNT];

		rounds_ok = rounds_ok && (_tracked_alive == ARRAY_COUNT);

		delete[] array;
	}

	_report("sized array delete", rounds_ok && (_tracked_alive == 0));
}

static void
_check_aligned_new(void)
{
	Aligned * const aligned = new Aligned;
	const bool ok = ((uintptr_t)aligned % OVER_ALIGNMENT) == 0;

	delete aligned;

	_report("aligned new", ok);
}

static void
_check_nothrow_new(void)
{
	char * const huge = new (std::nothrow) char[TOO_BIG];
	int * const small = new (std::nothrow) int(7);
	const bool ok = (huge == nullptr) && (small != nullptr) && (*small == 7);

	delete small;

	_report("nothrow new", ok);
}

static void
_check_vector(void)
{
	std::vector<int> numbers;

	for (int i = 0; i < VECTOR_COUNT; i++) {
		numbers.push_back(i);
	}

	int sum = 0;

	for (const int n : numbers) {
		sum += n;
	}

	_report("vector", (numbers.size() == VECTOR_COUNT) && (sum == VECTOR_SUM));
}

static void
_check_string(void)
{
	std::string text("janus");

	text += "-saturn";
	text.append(3, '!');

	_report("string", (text == "janus-saturn!!!") && (text.size() == 15) && (std::to_string(-42) == "-42"));
}

static void
_on_terminate(void)
{
	printf("terminate\n");

	// Not abort(): that is a crash, and the slave's stops the master too (#368), which has more to check.
	_Exit(EXIT_FAILURE);
}

static void
_slave_entry(void)
{
	printf("pure virtual: calling\n");

	Concrete concrete;

	printf("FAIL pure virtual returned\n");
}

int
main(void)
{
	// Before the slave starts: the handler is one for the whole program, and the slave's call reaches it.
	std::set_terminate(_on_terminate);

	_check_constructors();
	_check_local_static();
	_check_new_delete();
	_check_sized_array_delete();
	_check_aligned_new();
	_check_nothrow_new();
	_check_vector();
	_check_string();

	// The pure virtual call on the slave, through its own SCI: it ends there, and the master goes on to return
	// from main, which exits (init.c): ~Global from .dtors, then _last.
	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();

	printf("main returns\n");

	return 0;
}
