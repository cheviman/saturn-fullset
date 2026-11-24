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

  /* Thread-local storage (#48). picolibc keeps its state thread-local (errno among it, picolibc.h's
   * __THREAD_LOCAL_STORAGE), and the SH-2 reaches it through GBR: each CPU needs a block of its own.
   * .tdata and .tbss are the template, which the BIOS loads with the program and nothing writes: each
   * CPU's block is a copy in .bss (___master_tls, ___slave_tls) that __sys_init and cpu_dual.c fill
   * from it with picolibc's _init_tls before pointing GBR at it with _set_tls. A slave started late
   * gets the template's values, not what the master's variables hold by then. The symbols are
   * picolibc's, as its picolibc.ld names them. 16 bytes as .data and .bss start: a block copied keeps
   * the alignment of what it holds. */
  . = ALIGN (16);

  .tdata :
  {
     ___tdata_start = .;
     *(.tdata .tdata.* .gnu.linkonce.td.*)
     ___tdata_end = .;
  }

  /* ld doesn't move the location counter past .tbss, a TLS section: the template's zeroes take no room
   * in the program, and .bss may start where .tbss does. */
  .tbss :
  {
     ___tbss_start = .;
     *(.tbss .tbss.* .gnu.linkonce.tb.*)
     *(.tcommon)
     ___tbss_end = .;
  }

  ___tls_start = SIZEOF (.tdata) ? ADDR (.tdata) : ADDR (.tbss);
  ___tls_align = MAX (ALIGNOF (.tdata), ALIGNOF (.tbss));
  ___tdata_source = LOADADDR (.tdata);
  ___tdata_size = SIZEOF (.tdata);
  ___tbss_offset = ADDR (.tbss) - ___tls_start;
  ___tbss_size = SIZEOF (.tbss);
  ___tls_size = ___tbss_offset + ___tbss_size;
  /* GBR is the block less this: ld places a variable at its offset in the block plus 8 (the SH's thread
   * control block, two words) rounded up to the block's alignment (bfd's elf32-sh.c, tpoff). */
  ___sh32_tls_tcb_offset = MAX (8, ___tls_align);
  ASSERT (___tls_align <= 16, "janus.x: a thread-local variable is aligned past the 16 bytes its block keeps")

  .bss :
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

     /* Each CPU's thread-local block (above) */
     . = ALIGN (16);
     ___master_tls = .;
     . = . + ___tls_size;
     . = ALIGN (16);
     ___slave_tls = .;
     . = . + ___tls_size;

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
