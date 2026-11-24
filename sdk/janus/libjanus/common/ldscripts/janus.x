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
