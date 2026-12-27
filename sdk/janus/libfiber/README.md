# libfiber

Fibers: pieces of a program that each have their own stack and take turns on one SH-2. A fiber runs until it calls
`fiber_yield`, which saves where it is and resumes another fiber (or the program itself) exactly where that one left
off. Nothing switches on its own: there is no timer and no scheduler, so a fiber is a way to write a long job (a
loader, a script, an animation in steps) as straight code that gives the CPU back at the points it chooses, instead
of a state machine.

A program takes it with `LIBRARIES fiber` in `saturn_add_disc`, or `janus add fiber`, and `#include <fiber.h>`.

## The example

[`sdk/samples/fiber`](../../samples/fiber/main.c): the program and two fibers take turns, and each paints the next
band of the back screen in its own colour when its turn comes, so the frame shows the order they ran in: red, blue,
green, red, blue, green.

```c
#include <fiber.h>

#define COLOUR_RED RGB1555(1, 31, 0, 0)
#define COLOUR_GREEN RGB1555(1, 0, 31, 0)
#define COLOUR_BLUE RGB1555(1, 0, 0, 31)

extern void _band_paint(rgb1555_t colour); // the sample's: the next band of the back screen

static fiber_t _fiber_red;
static fiber_t _fiber_blue;

static void
_red_entry(void)
{
	while (true) {
		_band_paint(COLOUR_RED);
		fiber_yield(&_fiber_blue);
	}
}

static void
_blue_entry(void)
{
	while (true) {
		_band_paint(COLOUR_BLUE);
		fiber_yield(NULL);	// back to the program
	}
}

void
main(void)
{
	fiber_init();
	fiber_fiber_init(&_fiber_red, 512, _red_entry);
	fiber_fiber_init(&_fiber_blue, 512, _blue_entry);

	for (uint32_t round = 0; round < 2; round++) {
		fiber_yield(&_fiber_red);
		_band_paint(COLOUR_GREEN);
	}
	while (true) {
	}
}
```

`fiber_init` makes the running program the fiber `NULL` names, so it is called once before any yield.
`fiber_fiber_init` gives a fiber its stack and its entry; the first `fiber_yield` to it starts the entry, and every
later one resumes it just after its last `fiber_yield`. An entry must not return (there is nothing to return to): one
that has finished yields for good.

The check builds the disc and its control, `fiber_control`, which never yields, so only the program's green bands are
painted and the red and blue ones fail:

```
py sdk/tests/framecheck.py build/sdk/samples/fiber/fiber.cue sdk/samples/fiber/expected.json
py sdk/tests/framecheck.py build/sdk/samples/fiber/fiber_control.cue sdk/samples/fiber/expected.json
```

## What to know

- **The stack.** `fiber_fiber_init` rounds the size up to a power of two and keeps it between 16 and 4096 bytes, and
  takes it from the heap with `memalign` (`fiber_stack_allocator_set` gives it other functions). An interrupt that
  comes while a fiber runs is handled on that fiber's stack, as the SH-2 pushes onto whatever R15 holds, so the size
  covers the fiber's own calls plus the deepest interrupt handler. `fiber_fiber_deinit` gives the stack back.
- **What a switch keeps.** `fiber_yield` saves R0 to R15, PR and SR, with interrupts masked while it switches, and
  each fiber gets back the interrupt mask it had when it yielded. MACH and MACL are not saved: GCC's SH calling
  convention leaves them to the caller of any function, so C code holds nothing in them across `fiber_yield`;
  `fiber_context_mac_save` and `fiber_context_mac_restore` are for code that does. GBR is not switched either, so
  every fiber sees its CPU's thread-local block.
- **What a fiber starts with.** `fiber_fiber_init` sets every register the first `fiber_yield` to the fiber loads:
  R0 to R14 at 0, the stack pointer, PR, and an SR with the interrupt mask and the multiply's saturation bit of the
  code that called it (T, Q and M clear). So the entry runs at the program's interrupt level whether the `fiber_t` is
  static, on the stack or in memory used before (#767). The example's are static because its entries name each
  other's fiber.
- **One CPU.** The library keeps one current fiber, and `fiber_init` saves the master SH-2's stack as the program's:
  fibers are for the master's program.

The functions, one by one: the reference, [`fiber.h`](fiber.h).
