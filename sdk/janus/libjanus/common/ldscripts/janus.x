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

MEMORY {
  ram (Wx) : ORIGIN = 0x06004000, LENGTH = 0x000FC000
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
  }

  .rodata :
  {
     . = ALIGN (16);

     *(.rdata)
     *(.rodata)
     *(.rodata.*)
     *(.gnu.linkonce.r.*)

     /* picolibc's exit runs __libc_fini_array alone, which calls back from __fini_array_end to
      * __fini_array_start, and the atexit functions are one entry there: picolibc puts __call_exitprocs in
      * .fini_array_onexit, which its own picolibc.ld puts in the array (#48). Without the two symbols the array
      * was empty and exit ran no atexit function at all. GCC here keeps constructors and destructors in .ctors
      * and .dtors (janus-c++.x), so this array holds that one entry. */
     . = ALIGN (4);
     PROVIDE_HIDDEN (___fini_array_start = .);
     KEEP (*(.fini_array_onexit))
     PROVIDE_HIDDEN (___fini_array_end = .);

     /* GCC is built with --disable-initfini-array and nothing here runs .init_array or another .fini_array:
      * code from a compiler that uses them would link and its constructors never run. The link stops instead */
     ___janus_initfini_start = .;
     KEEP (*(.preinit_array .init_array .init_array.* .fini_array .fini_array.*))
     ___janus_initfini_end = .;
  }

  ASSERT (___janus_initfini_end == ___janus_initfini_start,
    "janus.x: .init_array or .fini_array in an object: GCC here uses .ctors and .dtors (janus-c++.x), and nothing runs these")

  /* The unwinder's tables, for the throws inside libsupc++ and libstdc++ (nothrow new catches its own
   * bad_alloc), as GNU ld's default script places them (#48). KEEP, as there: nothing points at an FDE, so
   * --gc-sections dropped every one but crtbegin.o's empty start, and the unwinder found no frame. ld still
   * takes out the FDEs of the functions it drops. crtbegin.o's __EH_FRAME_BEGIN__, which frame_dummy registers,
   * comes first and crtend.o's terminating 0 last, in link order (janus-main.specs). Programs compile without
   * unwind tables (-fno-asynchronous-unwind-tables), so these are the libraries'. */
  .eh_frame :
  {
     KEEP (*(.eh_frame))
     *(.eh_frame.*)
  }

  .gcc_except_table :
  {
     *(.gcc_except_table .gcc_except_table.*)
  }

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

     /* crti.o's _init loads r12 from _GLOBAL_OFFSET_TABLE_, as for position-independent code, so ld makes the
      * table (three words) though nothing here is: it goes with the data, not after it as an orphan (#48) */
     *(.got.plt)
     *(.got)
  }

  /* Thread-local storage (#48): the template, .tdata and .tbss, and its symbols; each CPU's block goes in
   * .bss (janus-tls-blocks.x). Fragments, so a program's own script places them as this one does (#188). */
  INCLUDE ldscripts/janus-tls.x

  /* After the template, at an explicit address (#220): with none, ld placed .bss at the region's next free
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
  }

  .uncached (0x20000000 | ___bss_end) : AT (___bss_end)
  {
     *(.uncached)
     *(.uncached.*)

     . = ALIGN (4);
  }

  /* Back to cached addresses */
  ___end = ___bss_end + SIZEOF (.uncached);
}
