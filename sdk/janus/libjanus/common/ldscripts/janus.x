/*
 * Copyright (c)
 * See LICENSE for details.
 *
 * Joe Fenton <jlfenton65@gmail.com>
 * Israel Jacquez <mrkotfw@gmail.com>
 */

OUTPUT_FORMAT ("elf32-sh")
OUTPUT_ARCH (sh)
EXTERN (_start)
ENTRY (_start)
SEARCH_DIR ("$JANUS_INSTALL_ROOT/$JANUS_ARCH_SH_PREFIX/lib");

/* High work RAM, 1 MB at 06000000H (SCU User's Manual, third version, 1.2 "SCU Mapping", figure 1.3, p. 4; map.h's
 * HWRAM and HWRAM_SIZE). A linker script has no macros: these are symbols, which MEMORY's expressions can name
 * when they are assigned before it. */
___janus_hwram_start = 0x06000000;
___janus_hwram_size = 0x00100000;

/* The program from 06004000H, where the IP.BIN's loader puts the first read file (saturn_add_disc's
 * IP_1ST_READ_ADDR): below it are the BIOS's work area, the IP.BIN and the stacks (saturn.cmake, #194). */
___janus_program_start = 0x06004000;

/* Low work RAM, 1 MB at 00200000H (the same figure; map.h's LWRAM and LWRAM_SIZE), for what a program places there
 * (#502, below). Janus itself puts nothing there; lwram_malloc's heap and a stack a disc puts there come after the
 * program's sections, and the link checks the stacks. //? Whether a BIOS call writes low work RAM is not known:
 * nothing in the manuals read says so, and the cJSON, libGimbal and sh4zam discs ran with a stack over all of it on
 * the native emulator (never measured on the console). */
___janus_lwram_start = 0x00200000;
___janus_lwram_size = 0x00100000;

/* lwram has no attributes, so ld puts there only what names it: the sections below and a program's own
 * LOW_WORK_RAM_SECTIONS (saturn.cmake), never a section by its flags.
 *
 * cache_through is the cache-through partition's addresses (below, .uncached), a region only so that its sections
 * don't move on the location counter of the sections in no region: .bss comes after them at a lower address, and with
 * them in none, ld warned "dot moved backwards before `.bss'" at every link (#1112). */
MEMORY {
  ram (Wx) : ORIGIN = ___janus_program_start, LENGTH = ___janus_hwram_start + ___janus_hwram_size - ___janus_program_start
  lwram : ORIGIN = ___janus_lwram_start, LENGTH = ___janus_lwram_size
  cache_through : ORIGIN = 0x20000000, LENGTH = 0x20000000
}

/* The program's segments (#359). With none named, ld made them itself and warned at every link ("LOAD segment
 * with RWX permissions"): .text, .rodata and .data in one LOAD segment, as they share a page of ld's page size,
 * and .uncached, which held both the shared variables (__uncached) and the code that runs from the cache-through
 * address (__uncached_function), in another. The SH-2 has no MMU, so the console protects nothing either way: the
 * segments only describe the ELF, nothing here loads one by its segments (the disc's binary is objcopy -O binary,
 * which follows the sections' load addresses, and satsym reads sections and ___end), and the binary is the same
 * byte for byte (hello and the test discs, 01-12-2026).
 *
 * Code and read-only data in one, the data in another, the cache-through partition's variables and code each in
 * their own, and .bss, which comes after them (#1112), in one of its own, as it can't be in the data's across the
 * partition's. A section with no segment named goes in the one before it: the fragments' sections too
 * (.eh_frame and .gcc_except_table in text, .tdata and .tbss in data), so a program's own script that INCLUDEs
 * them needs no PHDRS. The permissions are those ld works out from each segment's sections, but text's: picolibc
 * marks exit's .fini_array_onexit writable (exit's one entry, which janus-exit.x puts in .rodata), and nothing
 * writes it at run time, so text is read and execute, PF_R | PF_X (4 | 1, the ELF specification's p_flags). */
PHDRS {
  text PT_LOAD FLAGS (4 | 1);
  data PT_LOAD;
  uncached_data PT_LOAD;
  uncached_text PT_LOAD;
  bss PT_LOAD;
  lwram PT_LOAD;
  /* OVERLAY_PHDRS */
}

SECTIONS
{
  /* Where a program's LOW_WORK_RAM_SECTIONS go (#502): saturn.cmake links such a program with its own copy of this
   * script, the comment below replaced by its patterns. First of all sections, so its patterns take their input
   * sections before .text's and .rodata's do (ld gives an input section to the first pattern that names it, in
   * the script's order). Empty here, so ld removes it and it places nothing. Not an INSERT script beside this
   * one: INSERT moves every statement parsed before it, this script's too when it comes after it, and the link
   * spec's -T is always first on ld's line ("not found for insert", 07-12-2026). */
  .lwram.sections :
  {
     /* LOW_WORK_RAM_SECTIONS */
  } > lwram :lwram

  /* What a program places in low work RAM (#502): code, read-only data and data in .lwram, which the build writes
   * as a file of the disc's own, LWRAM.BIN, since the IP.BIN's loader reads one file, the first read file, into
   * high work RAM; and .lwram.bss, which is zeroed. libjanus's loader (kernel/mm/lwram_image.c) reads the file and
   * zeroes .lwram.bss before the program's constructors. Sections a program names with LOW_WORK_RAM_SECTIONS go in
   * .lwram.sections (above), at the region's start; .lwram follows them, so the loaded part runs from the region's
   * start to ___lwram_image_end. cpu/cache.h's partitions hold for these addresses as for high work RAM's.
   *
   * Here, ahead of .text and .bss, and not at the script's end: the .bss sections a program names with
   * LOW_WORK_RAM_SECTIONS go in .lwram.bss (#532), which must take them before .bss's patterns do, and the region
   * places its sections in the script's order, so .lwram, loaded, has to come before it. The addresses are those
   * of the script's end: nothing else goes to lwram. */
  .lwram :
  {
     *(.lwram.text .lwram.text.*)
     *(.lwram.rodata .lwram.rodata.*)
     *(.lwram.data .lwram.data.*)

     . = ALIGN (4);
     ___lwram_image_end = .;
  } > lwram :lwram

  /* NOLOAD, so it is in no file: a .bss pattern among LOW_WORK_RAM_SECTIONS (saturn.cmake sorts them by the name
   * they start with) goes in here and not in .lwram.sections, where its zeros would be part of LWRAM.BIN and read
   * from the disc (#532: sh4zam's memory suite's buffers, 211,456 bytes). The loader zeroes all of it. */
  .lwram.bss (NOLOAD) :
  {
     ___lwram_bss_start = .;

     *(.lwram.bss .lwram.bss.*)
     /* LOW_WORK_RAM_SECTIONS_BSS */

     . = ALIGN (4);
     ___lwram_bss_end = .;
  } > lwram :lwram

  /* Where a program's overlays go when their region is in low work RAM (#905): saturn.cmake's OVERLAY_REGION LOW
   * links the program with its own copy of this script, the comment below replaced by the region and an OVERLAY
   * statement, and ___lwram_end, near the end, moved past the region. */
  /* OVERLAY_REGION_LOW */

  .text :
  {
     *(.text)
     *(.text.*)
     *(.gnu.linkonce.t.*)

     INCLUDE ldscripts/janus-c++.x

     . = ALIGN (4);
  } :text

  .rodata :
  {
     . = ALIGN (16);

     *(.rdata)
     *(.rodata)
     *(.rodata.*)
     *(.gnu.linkonce.r.*)

     /* exit's atexit functions: picolibc's .fini_array_onexit between ___fini_array_start and
      * ___fini_array_end. A fragment, so a program's own script places them as this one does (#206). */
     INCLUDE ldscripts/janus-exit.x

     /* GCC is built with --disable-initfini-array and nothing here runs .init_array or another .fini_array:
      * code from a compiler that uses them would link and its constructors never run. The link stops instead */
     ___janus_initfini_start = .;
     KEEP (*(.preinit_array .init_array .init_array.* .fini_array .fini_array.*))
     ___janus_initfini_end = .;
  } :text

  ASSERT (___janus_initfini_end == ___janus_initfini_start,
    "janus.x: .init_array or .fini_array in an object: GCC here uses .ctors and .dtors (janus-c++.x), and nothing runs these")

  /* A program with overlays (#905) is linked with --build-id: saturn.cmake's copy of this script puts the note here,
   * in the program's read-only data, where the overlay loader compares it with the one each overlay file carries. */
  /* OVERLAY_BUILD_ID */

  /* The unwinder's tables, .eh_frame and .gcc_except_table, for libstdc++'s std::string and a program built
   * with -fexceptions (#48, #193; janus-eh.x says why). A fragment, so a program's own script places them as
   * this one does (#206). */
  INCLUDE ldscripts/janus-eh.x

  .data :
  {
     . = ALIGN (16);

     *(.data)
     *(.data.*)
     *(.gnu.linkonce.d.*)
     SORT (CONSTRUCTORS)
     *(.sdata)
     *(.sdata.*)
     *(.gnu.linkonce.s.*)

     /* crti.o's GOT, which ld makes for _init though nothing here is position-independent (#48). A fragment,
      * so a program's own script places it as this one does (#206). */
     INCLUDE ldscripts/janus-got.x
  } :data

  /* Thread-local storage (#48): the template, .tdata and .tbss, and its symbols; each CPU's block goes in
   * .bss (janus-tls-blocks.x). Fragments, so a program's own script places them as this one does (#188). */
  INCLUDE ldscripts/janus-tls.x

  /* The cache-through partition (SH7604 hardware manual table 8.2, p.216: A31-A29 = 001), loaded after the template
   * and before .bss: its variables, then its functions (cpu/cache.h's __uncached_function), in two output sections so
   * each has its segment (#359), the functions right after the variables, at their own alignment.
   * ___uncached_data_end also makes ld keep .uncached when it holds nothing, which the functions' address needs.
   *
   * Before .bss (#1112): loaded after it, objcopy filled .bss with zeros in the program's file, which the BIOS then
   * read from the disc (379,936 of a game's 968,936 bytes). Every program has functions here, libjanus's own. It
   * starts at 16 bytes, a line of the cache, and so does .bss after it: a line that held both would be written back
   * or read stale through the cached address. */
  .uncached (0x20000000 | ALIGN (ADDR (.tdata) + SIZEOF (.tdata), 16)) : AT (ADDR (.uncached) & ~0x20000000)
  {
     *(.uncached)

     ___uncached_data_end = .;
  } > cache_through :uncached_data

  .uncached.function (___uncached_data_end) : AT (ADDR (.uncached.function) & ~0x20000000)
  {
     *(.uncached.*)

     . = ALIGN (4);
  } > cache_through :uncached_text

  /* In no region: ld checks a section against a region only when it names one or takes its address from it, so
   * .bss, at an explicit address, isn't checked here; the ASSERT on ___end, below, is its check
   * (#501). sh4zam's memory suite had .bss up to 06132840H, past high work RAM's end, and linked with no
   * word; __sys_init's clear then wrote past the end. Not `> ram`: ld checks a region in each of its sizing passes,
   * and stopped sh4zam's XMTRX disc naming .bss at 06105A10H, when the layout it kept, the same with the region and
   * without it, ends .bss at 060FAB10H and the program at 060FAD7CH (07-12-2026). An ASSERT is read on the last.
   *
   * After the cache-through partition's load address, and so after the template, at an explicit address (#220,
   * #1112): with none, when .bss came right after the template, ld placed it at the region's next free
   * address rounded up to .bss's alignment (32), which does not count .tdata, itself at an explicit address.
   * It fell past the template only when the rounding happened to skip it: tests/tls's program had .data end
   * at 0600ED88H, .tdata at 0600ED90H and .bss at 0600EDA0H; 1 KB more of code (#194) put .data's end at
   * 0600F178H and both .tdata and .bss at 0600F180H, and __sys_init's clear of .bss zeroed the template. */
  .bss ALIGN (LOADADDR (.uncached.function) + SIZEOF (.uncached.function), 16) :
  {
     . = ALIGN (16);
     PROVIDE (___bss_start = .);

     *(.bss)
     *(.bss.*)
     *(.gnu.linkonce.b.*)
     *(.sbss)
     *(.sbss.*)
     *(.gnu.linkonce.sb.*)
     *(.scommon)
     *(COMMON)

     /* Each CPU's thread-local block */
     INCLUDE ldscripts/janus-tls-blocks.x

     . = ALIGN (16);
     PROVIDE (___bss_end = .);
  } :bss

  /* The program's end. A program whose overlays' region is in high work RAM (saturn.cmake's OVERLAY_REGION
   * HIGH, #905) has this line replaced in its copy of the script: the region goes here, and ___end after it, so the
   * crash symbols and the heap start past it. */
  ___end = ___bss_end;

  /* The program, loaded, must end in high work RAM (#501): the cache-through partition and .bss, after it,
   * are in no region (the partition's addresses are its own), so this is their check. ld reads an ASSERT on the
   * layout it keeps, not on its earlier sizing passes (.bss says why that matters). */
  ASSERT (___end <= ___janus_hwram_start + ___janus_hwram_size,
    "janus.x: the program runs past high work RAM's end: .bss, or the cache-through partition loaded before it")

  /* Where lwram_malloc's heap starts (kernel/mm/lwram.c); .lwram and .lwram.bss are at the script's start. OVERLAY_REGION
   * LOW (#905) replaces this line in the program's copy: the heap starts after the overlays' region. */
  ___lwram_end = ___lwram_bss_end;

  /* Nothing reads LWRAM.BIN or zeroes .lwram.bss in a program that doesn't link the loader, which
   * saturn_add_disc's LOW_WORK_RAM brings in: without it the sections would be there in the ELF and not in the
   * console's memory. Up to .lwram.bss's end and not ___lwram_end: an overlays' region after it (#905) is
   * overlay_load()'s to fill, not this loader's. */
  ASSERT (___lwram_bss_end == ___janus_lwram_start || DEFINED (___lwram_image_load),
    "janus.x: sections in low work RAM need their loader: give saturn_add_disc or saturn_add_program LOW_WORK_RAM")

  /* A stack in low work RAM (IP_MASTER_STACK_ADDR and IP_SLAVE_STACK_ADDR there, #194) is above the program's
   * sections: from its end, its lowest address, up to its top, it must not hold them. Every program defines the
   * four symbols, its IP.BIN's or its own --defsym (sdk/README.md, #235). Not DEFINED (x) ? ... : 1: a --defsym
   * comes after this script on ld's line, and DEFINED is true only of what is defined before it, so it was false
   * and the check passed a stack over the sections (07-12-2026, tests/lwram_sections.py's over_stack). A stack
   * given in another partition is the same memory (A31-A29, SH7604 hardware manual, table 8.2, p. 216), so the
   * partition is masked. */
  ASSERT ((___master_stack_end & ~0xE0000000) >= ___lwram_end
      || (___master_stack & ~0xE0000000) <= ___janus_lwram_start,
    "janus.x: the master's stack is over the program's sections in low work RAM: its end must be at or above ___lwram_end")
  ASSERT ((___slave_stack_end & ~0xE0000000) >= ___lwram_end
      || (___slave_stack & ~0xE0000000) <= ___janus_lwram_start,
    "janus.x: the slave's stack is over the program's sections in low work RAM: its end must be at or above ___lwram_end")

  /* The same in high work RAM (#1123): a stack whose top is above the program's start is over whatever of the program
   * lies above its end. A program that had one, 40 KB below high work RAM's end, linked with its .bss 22 KB into it,
   * and failed much later as a stack overflow, a plain write reaching the guard (28-12-2026). ___end is past .bss and a
   * high overlays' region. A top at or below the program's start, the
   * defaults' and low work RAM's, is not this check's. Nor is a stack the start's description gives main
   * (sys/init.h): the link can't see it, and the boot stacks named here are still the ones the start runs on while it
   * clears .bss.
   * What is loaded or allocated past ___end is kept under such a stack by what puts it there (#1128): satsym's crash
   * symbols (embed) and malloc's heap (kernel/mm/internal.c). */
  ASSERT ((___master_stack_end & ~0xE0000000) >= ___end
      || (___master_stack & ~0xE0000000) <= ___janus_program_start,
    "janus.x: the master's stack is over the program in high work RAM: its end must be at or above ___end. Give it fewer bytes (IP_MASTER_STACK_SIZE), or place data in low work RAM (LOW_WORK_RAM_SECTIONS)")
  ASSERT ((___slave_stack_end & ~0xE0000000) >= ___end
      || (___slave_stack & ~0xE0000000) <= ___janus_program_start,
    "janus.x: the slave's stack is over the program in high work RAM: its end must be at or above ___end. Give it fewer bytes (IP_SLAVE_STACK_SIZE), or place data in low work RAM (LOW_WORK_RAM_SECTIONS)")
}
