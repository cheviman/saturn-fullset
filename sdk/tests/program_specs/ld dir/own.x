/*
 * Name:         own.x
 * Description:  sdk/tests/program_specs.py's linker script: .text at 0x06010000 and, through an INCLUDE of
 *               a file beside it, .marker at 0x06018000. In a folder with a space in its name, which the
 *               build has to keep as one argument. Neither address is Janus's (janus.x: 0x06004000).
 * Version:      0.1.0
 * Created:      21-11-2026
 * Modified:     21-11-2026
 * Author:       Sebastian Toyos
 */

OUTPUT_FORMAT ("elf32-sh")
OUTPUT_ARCH (sh)
ENTRY (_start)

MEMORY {
  ram (Wx) : ORIGIN = 0x06010000, LENGTH = 0x00010000
}

SECTIONS
{
  .text ORIGIN (ram) :
  {
     KEEP (*(.text.start))
     *(.text .text.*)
  }

  INCLUDE own-marker.x
}
