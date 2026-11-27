/* The unwinder's tables (#48), INCLUDEd at SECTIONS level after the program's read-only data, by janus.x and by a
 * program's own linker script (#206): two output sections, .eh_frame and .gcc_except_table.
 *
 * For the throws inside libsupc++ and libstdc++ (nothrow new catches its own bad_alloc), as GNU ld's default
 * script places them. KEEP, as there: nothing points at an FDE, so --gc-sections dropped every one but
 * crtbegin.o's empty start, and the unwinder found no frame. ld still takes out the FDEs of the functions it
 * drops. crtbegin.o's __EH_FRAME_BEGIN__, which frame_dummy registers, comes first and crtend.o's terminating 0
 * last, in link order (janus-main.specs). Programs compile without unwind tables
 * (-fno-asynchronous-unwind-tables), so these are the libraries'. */
.eh_frame :
{
   KEEP (*(.eh_frame))
   *(.eh_frame.*)
}

.gcc_except_table :
{
   *(.gcc_except_table .gcc_except_table.*)
}
