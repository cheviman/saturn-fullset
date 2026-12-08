/*
 * Name:         sgl.x
 * Description:  The link check of a program on the SGL face (#533): its end below SGL's system area
 * Version:      0.1.0
 * Created:      08-12-2026
 * Modified:     08-12-2026
 * Author:       Sebastian Toyos
 *
 * Not a script of its own: sgl-main.specs puts this file on ld's line as an input, and ld reads a file that is no
 * object or archive as a script that adds to the one -T gives (janus.x, or a program's own), so the program keeps
 * janus.x's layout and gets this check too.
 */

/* SGL's system area, 060FB800H to 060FFC00H: TransList at its start and the master's stack below its end, the heap
 * from the .bss's end up to its start. The value is spec/sgl/system.md's, "The memory map" (SYSTEM_START, the same
 * in both link maps measured there); libsgl's sgl_layout.h has it as SGL_SYSTEM_START. */
___janus_sgl_system_start = 0x060FB800;

/* janus.x stops a program past high work RAM's end (#501), which an SGL program's .bss passes into the system area
 * long before: it linked, and TransList and the master's stack would be over the .bss's end. ___end is
 * the program's end as loaded, the cache-through partition included (janus.x). Read on the layout ld keeps, as
 * janus.x's own ASSERT is. */
ASSERT (___end <= ___janus_sgl_system_start,
  "sgl.x: the program runs into SGL's system area at 060FB800H (TransList, the master's stack): its .bss, or the cache-through partition loaded after it")
