/* Thread-local storage's template (#48), INCLUDEd at SECTIONS level after the program's data and before
 * the output section that holds .bss, by janus.x and by a program's own linker script (#188), which then
 * INCLUDEs janus-tls-blocks.x inside that section.
 *
 * picolibc keeps its state thread-local (errno among it, picolibc.h's __THREAD_LOCAL_STORAGE), and the SH-2
 * reaches it through GBR: each CPU needs a block of its own. .tdata and .tbss are the template, which the
 * BIOS loads with the program and nothing writes: each CPU's block is a copy (janus-tls-blocks.x) that
 * __sys_init and cpu_dual.c fill from it with picolibc's _init_tls before pointing GBR at it with _set_tls.
 * A slave started late gets the template's values, not what the master's variables hold by then. The
 * symbols are picolibc's, as its picolibc.ld names them. 16 bytes as .data and .bss start: a block copied
 * keeps the alignment of what it holds.
 *
 * .tdata goes at the location counter, 16-aligned, as an explicit address: a section with none takes the
 * next free address of its memory region, and a script that places its sections at explicit addresses (as
 * libyaul-examples' overlay does) leaves its region's start free, where .tdata then landed, over the program
 * (measured, #188). The same rule put a non-empty template 8-aligned after .data in janus.x before the
 * fragments, though a `. = ALIGN (16)` came before it (tests/tls: 0600ED88H): it is 16-aligned now, as that
 * line meant. It loads where it runs (ADDR: `.` inside AT is not the location counter, and gave the template
 * the load address 0, measured), unless the including script sets ___janus_tdata_load before the INCLUDE: a
 * script whose program loads elsewhere than it runs (its sections have AT) sets it to where the template
 * loads, after the data before it. The script's .bss goes at an explicit address after .tdata
 * (ADDR (.tdata) + SIZEOF (.tdata); .tbss takes no room): one with no address is placed by ld at the
 * region's next free address, which does not count .tdata, and can land on the template (#220). */
.tdata ALIGN (., 16) : AT (DEFINED (___janus_tdata_load) ? ___janus_tdata_load : ADDR (.tdata))
{
   ___tdata_start = .;
   *(.tdata .tdata.* .gnu.linkonce.td.*)
   ___tdata_end = .;
}

/* ld doesn't move the location counter past .tbss, a TLS section: the template's zeroes take no room
 * in the program, and .bss may start where .tbss does. An explicit address for the reason .tdata has one:
 * without it, linked with janus.x, an empty .tbss landed at .eh_frame's address (measured, #188). */
.tbss ALIGN (., ALIGNOF (.tbss)) :
{
   ___tbss_start = .;
   *(.tbss .tbss.* .gnu.linkonce.tb.*)
   *(.tcommon)
   ___tbss_end = .;
}

___tls_start = SIZEOF (.tdata) ? ADDR (.tdata) : ADDR (.tbss);
___tls_align = MAX (ALIGNOF (.tdata), ALIGNOF (.tbss));
/* Where _init_tls copies the template from: where it is while the program runs. Nothing in Janus copies a
 * section from where it loads to where it runs (crt0 jumps to __sys_init, which only clears .bss), so a
 * program runs with every section at its own address, .data read there as well: ADDR. picolibc.ld's
 * LOADADDR is the same address in janus.x, and in a script with AT it would be the file's layout, not
 * where the template is (#188). */
___tdata_source = ADDR (.tdata);
___tdata_size = SIZEOF (.tdata);
___tbss_offset = ADDR (.tbss) - ___tls_start;
___tbss_size = SIZEOF (.tbss);
___tls_size = ___tbss_offset + ___tbss_size;
/* GBR is the block less this: ld places a variable at its offset in the block plus 8 (the SH's thread
 * control block, two words) rounded up to the block's alignment (bfd's elf32-sh.c, tpoff). */
___sh32_tls_tcb_offset = MAX (8, ___tls_align);
ASSERT (___tls_align <= 16, "janus-tls.x: a thread-local variable is aligned past the 16 bytes its block keeps")
