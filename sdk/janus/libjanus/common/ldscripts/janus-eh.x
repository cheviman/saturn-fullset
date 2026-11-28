/* The unwinder's tables (#48), INCLUDEd at SECTIONS level after the program's read-only data, by janus.x and by a
 * program's own linker script (#206): two output sections, .eh_frame and .gcc_except_table.
 *
 * As GNU ld's default script places them. KEEP, as there: nothing points at an FDE, so --gc-sections dropped
 * every one but crtbegin.o's empty start, and the unwinder found no frame. ld still takes out the FDEs of the
 * functions it drops. crtbegin.o's __EH_FRAME_BEGIN__, which frame_dummy registers, comes first and crtend.o's
 * terminating 0 last, in link order (janus-main.specs). Programs compile without unwind tables
 * (-fno-asynchronous-unwind-tables), so these are the libraries'.
 *
 * Who still needs them (#193): nothing Janus gives throws any more (c++-runtime.cxx), but libstdc++'s
 * std::string members (string-inst.o) are built with exceptions and catch and rethrow inside, so a program
 * that uses <string> links the unwinder and needs its tables; and so does a program compiled with -fexceptions
 * of its own accord (janus.specs leaves it; sdk/tests/cxx_new's cxx_new_throw catches what it throws). A program without either links no unwinder, and nothing reads these: what is left is the
 * FDEs of the libgcc and libstdc++ objects it calls (200 bytes in hello, libgcc's _udivdi3 and _umoddi3, and
 * 240 in sdk/tests/cxx_new, new_handler.o's added). KEEP can't depend on whether the unwinder is linked, so
 * they stay. */
.eh_frame :
{
   KEEP (*(.eh_frame))
   *(.eh_frame.*)
}

.gcc_except_table :
{
   *(.gcc_except_table .gcc_except_table.*)
}
