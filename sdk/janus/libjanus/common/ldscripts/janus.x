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

MEMORY {
  ram (Wx) : ORIGIN = ___janus_program_start, LENGTH = ___janus_hwram_start + ___janus_hwram_size - ___janus_program_start
}

/* The program's segments (#359). With none named, ld made them itself and warned at every link ("LOAD segment
 * with RWX permissions"): .text, .rodata and .data in one LOAD segment, as they share a page of ld's page size,
 * and .uncached, which held both the shared variables (__uncached) and the code that runs from the cache-through
 * address (__uncached_function), in another. The SH-2 has no MMU, so the console protects nothing either way: the
 * segments only describe the ELF, nothing here loads one by its segments (the disc's binary is objcopy -O binary,
 * which follows the sections' load addresses, and satsym reads sections and ___end), and the binary is the same
 * byte for byte (hello and the test discs, 01-12-2026).
 *
 * Code and read-only data in one, the data and .bss in another, and the cache-through partition's variables and
 * code each in their own. A section with no segment named goes in the one before it: the fragments' sections too
 * (.eh_frame and .gcc_except_table in text, .tdata and .tbss in data), so a program's own script that INCLUDEs
 * them needs no PHDRS. The permissions are those ld works out from each segment's sections, but text's: picolibc
 * marks exit's .fini_array_onexit writable (exit's one entry, which janus-exit.x puts in .rodata), and nothing
 * writes it at run time, so text is read and execute, PF_R | PF_X (4 | 1, the ELF specification's p_flags). */
PHDRS {
  text PT_LOAD FLAGS (4 | 1);
  data PT_LOAD;
  uncached_data PT_LOAD;
  uncached_text PT_LOAD;
}

SECTIONS
{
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

  /* In no region: ld checks a section against a region only when it names one or takes its address from it, so
   * .bss, at an explicit address, isn't checked here; the ASSERT on ___end, after the cache-through partition, is
   * its check (#501). sh4zam's memory suite had .bss up to 06132840H, past high work RAM's end, and linked with no
   * word; __sys_init's clear then wrote past the end. Not `> ram`: ld checks a region in each of its sizing passes,
   * and stopped sh4zam's XMTRX disc naming .bss at 06105A10H, when the layout it kept, the same with the region and
   * without it, ends .bss at 060FAB10H and the program at 060FAD7CH (07-12-2026). An ASSERT is read on the last.
   *
   * After the template, at an explicit address (#220): with none, ld placed .bss at the region's next free
   * address rounded up to .bss's alignment (32), which does not count .tdata, itself at an explicit address.
   * It fell past the template only when the rounding happened to skip it: tests/tls's program had .data end
   * at 0600ED88H, .tdata at 0600ED90H and .bss at 0600EDA0H; 1 KB more of code (#194) put .data's end at
   * 0600F178H and both .tdata and .bss at 0600F180H, and __sys_init's clear of .bss zeroed the template. */
  .bss ALIGN (ADDR (.tdata) + SIZEOF (.tdata), 16) :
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
  } :data

  /* The cache-through partition (SH7604 hardware manual table 8.2, p.216: A31-A29 = 001), loaded after .bss: its
   * variables, then its functions (cpu/cache.h's __uncached_function), in two output sections so each has its
   * segment (#359). They are where one section put them: the functions right after the variables, at their own
   * alignment. ___uncached_data_end also makes ld keep .uncached when it holds nothing, which the functions'
   * address needs. */
  .uncached (0x20000000 | ___bss_end) : AT (___bss_end)
  {
     *(.uncached)

     ___uncached_data_end = .;
  } :uncached_data

  .uncached.function (___uncached_data_end) : AT (ADDR (.uncached.function) & ~0x20000000)
  {
     *(.uncached.*)

     . = ALIGN (4);
  } :uncached_text

  /* Back to cached addresses */
  ___end = LOADADDR (.uncached.function) + SIZEOF (.uncached.function);

  /* The program, loaded, must end in high work RAM (#501): .bss and the cache-through partition, loaded after it,
   * are in no region (the partition's addresses are its own), so this is their check. ld reads an ASSERT on the
   * layout it keeps, not on its earlier sizing passes (.bss says why that matters). */
  ASSERT (___end <= ___janus_hwram_start + ___janus_hwram_size,
    "janus.x: the program runs past high work RAM's end: .bss, or the cache-through partition loaded after it")
}
