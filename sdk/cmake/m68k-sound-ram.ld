/**
 *    Name:         m68k-sound-ram.ld
 *    Description:  Link script for a 68000 program in the SCSP's sound RAM: the vector table at address 0,
 *                  then the code and its data, as one flat image the SH-2 copies to the start of sound RAM.
 *    Version:      0.1.0
 *    Created:      21-11-2026
 *    Modified:     21-11-2026
 *    Author:       Sebastian Toyos
 *
 *    The 68000 reads its first two vectors at reset, when SMPC's SNDON lets it go: the stack pointer from
 *    address 0 and the program counter from address 4. Its address 0 is sound RAM's first byte (the
 *    emulator's 68k memory map, emu/src/m68k/m68k.cpp: sound RAM from 0, the SCSP's registers at 0x100000),
 *    so the image's first bytes are the vector table, whatever the order of the objects on the link line.
 */

OUTPUT_FORMAT("elf32-m68k")
OUTPUT_ARCH(m68k)

/* 512 KB: the size the emulator gives sound RAM (its mask 0x7FFFF, emu/src/m68k/m68k.cpp and the SH-2's
 * window at 0x05A00000, emu/src/system_bus/system_bus.cpp), with the SCSP's MEM4MB at 1, as the BIOS
 * leaves it (emu/src/scsp/scsp.cpp: with MEM4MB at 0 it would be 128 KB, mirrored). */
MEMORY
{
	sound_ram (rwx) : ORIGIN = 0x000000, LENGTH = 512K
}

/* The top of sound RAM: a program's initial stack pointer, its vector 0, if it has no better place. The
 * 68000 decrements before it pushes, so the first push lands in the last longword. */
__sound_ram_end = ORIGIN(sound_ram) + LENGTH(sound_ram);

SECTIONS
{
	.vectors 0x000000 :
	{
		KEEP(*(.vectors))
	} > sound_ram

	.text :
	{
		*(.text .text.*)
	} > sound_ram

	.rodata :
	{
		*(.rodata .rodata.*)
	} > sound_ram

	/* In place: the image is copied whole, so there is nothing to copy from ROM to RAM. */
	.data :
	{
		*(.data .data.*)
		/* The image ends on a word: the 68000's bus to sound RAM is 16 bits, and an SH-2 that copies it in
		 * words would leave out an odd last byte (a byte-sized .rodata or .data last in the image). */
		. = ALIGN(2);
	} > sound_ram

	/* Not in the flat image (objcopy -O binary writes only what is loaded): a program that has a .bss
	 * clears __bss_start to __bss_end itself before it uses it. */
	.bss (NOLOAD) :
	{
		__bss_start = .;
		*(.bss .bss.* COMMON)
		__bss_end = .;
	} > sound_ram

	ASSERT(SIZEOF(.vectors) >= 8, "no vector table: a source must define the .vectors section, with the stack pointer and the program counter the 68000 reads at reset")
}
