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

     /* exit's atexit functions: picolibc's .fini_array_onexit between ___fini_array_start and
      * ___fini_array_end. A fragment, so a program's own script places them as this one does (#206). */
     INCLUDE ldscripts/janus-exit.x

     /* GCC is built with --disable-initfini-array and nothing here runs .init_array or another .fini_array:
      * code from a compiler that uses them would link and its constructors never run. The link stops instead */
     ___janus_initfini_start = .;
     KEEP (*(.preinit_array .init_array .init_array.* .fini_array .fini_array.*))
     ___janus_initfini_end = .;
  }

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

  /* The heap runs from ___end to here (kernel/mm/internal.c): the end of work RAM, unless the program's start
   * defines it lower (libsgl's sgl-crt0, below SGL's system area, #269) */
  PROVIDE (___heap_end = ORIGIN (ram) + LENGTH (ram));
}
