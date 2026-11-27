/* crti.o's GOT (#48), INCLUDEd inside the output section that holds the program's data, after its input sections,
 * by janus.x and by a program's own linker script (#206).
 *
 * crti.o's _init loads r12 from _GLOBAL_OFFSET_TABLE_, as for position-independent code, so ld makes the table
 * (three words) though nothing here is: it goes with the data. A script that doesn't place it gets it as an
 * orphan at its memory region's start (overlay's port, #188). */
*(.got.plt)
*(.got)
