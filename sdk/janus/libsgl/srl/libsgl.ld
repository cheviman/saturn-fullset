/*
 * Name:         libsgl.ld
 * Description:  LIBSGL.A for SaturnRingLib's link (#932): libsgl and the libraries of ours it calls, as an ld script
 * Version:      0.1.2
 * Created:      21-12-2026
 * Modified:     24-12-2026 (0.1.2: the sound driver, #935; libcodec, for the CPK functions, #936)
 * Author:       Sebastian Toyos
 *
 * SaturnRingLib's shared.mk reads its libraries as COFF (-Wl,-bcoff-sh), as Sega's are. Under that option ld (2.44)
 * opens an ELF archive and takes none of its members, with no message: every symbol is undefined (measured 21-12-2026).
 * A file that is no object and no archive it reads as a script, and TARGET says the format of what the script names.
 *
 * ld searches these names in shared.mk's -L, the folder this file is in. The libraries sit in a folder below it:
 * beside this one, libsgl.a would be the same file as LIBSGL.A where names don't tell case.
 */

TARGET (elf32-sh)

/* A group: libsgl calls our libraries, they call picolibc, and picolibc calls Janus back (sgl-main.specs). */
GROUP (janus/libsgl.a janus/libmic3d.a janus/libcodec.a janus/liblayer2d.a janus/libtask.a janus/libjanus.a janus/sound-driver.a
	-lc -lm -lgcc)

/* The ends of what sgl.linker's crti.o and crtbegin.o open, after every object of the program. */
INPUT (crtend.o crtn.o)
