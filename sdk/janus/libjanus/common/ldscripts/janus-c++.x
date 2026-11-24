/* Included in .text by janus.x, for every program, C or C++: GCC's start-up (#48). crti.o and crtn.o open and
 * close _init and _fini, and what crtbegin.o and crtend.o put in .init and .fini between them (frame_dummy,
 * the walks of .ctors and .dtors) goes in link order, which janus-main.specs sets (crt0 crti crtbegin ...
 * crtend crtn). */
KEEP (*(SORT_NONE (.init)))
KEEP (*(SORT_NONE (.fini)))

/* The lists as GNU ld's default script lays them out, which crtstuff's walks expect: crtbegin.o's -1 first,
 * then the constructors of default priority (plain .ctors), then those with one, .ctors.N sorted by name, N
 * being 65535 less the priority, and crtend.o's 0 last. crtend's __do_global_ctors_aux walks back from the
 * end to the -1, so a constructor of priority 101 runs before one of 102, and both before the default ones,
 * as GCC's manual says of the constructor attribute and init_priority. __do_global_dtors_aux walks .dtors
 * forward, so the default destructors run first and a priority 101 one last. */
. = ALIGN (4);
KEEP (*crtbegin.o(.ctors))
KEEP (*(EXCLUDE_FILE (*crtend.o) .ctors))
KEEP (*(SORT (.ctors.*)))
KEEP (*(.ctors))

KEEP (*crtbegin.o(.dtors))
KEEP (*(EXCLUDE_FILE (*crtend.o) .dtors))
KEEP (*(SORT (.dtors.*)))
KEEP (*(.dtors))
