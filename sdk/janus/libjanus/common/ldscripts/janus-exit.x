/* exit's atexit functions (#48), INCLUDEd inside an output section that loads with the program (janus.x has it
 * in .rodata), by janus.x and by a program's own linker script (#206).
 *
 * picolibc's exit runs __libc_fini_array alone, which calls back from __fini_array_end to __fini_array_start,
 * and the atexit functions are one entry there: picolibc puts __call_exitprocs in .fini_array_onexit, which its
 * own picolibc.ld puts in the array (#48). Without the two symbols the array was empty and exit ran no atexit
 * function at all. KEEP: nothing points at the entry, and --gc-sections drops .fini_array_onexit and
 * __call_exitprocs with it, so exit runs no atexit function, _fini included (__sys_init registers it), and the
 * link says nothing (measured in netlink-template's port with a script of its own, 26-11-2026). GCC here keeps
 * constructors and destructors in .ctors and .dtors (janus-c++.x), so this array holds that one entry. */
. = ALIGN (4);
PROVIDE_HIDDEN (___fini_array_start = .);
KEEP (*(.fini_array_onexit))
PROVIDE_HIDDEN (___fini_array_end = .);
