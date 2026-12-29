/**
 *    Name:         program.c
 *    Description:  satsym program: a program's binary, the memory from its first address on, as the file program_exec() reads
 *                  (#1138): the header sdk/janus/libjanus/kernel/sys/program/program_file.h lays out, and the binary without its
 *                  longest run of zeros. The ELF says where it loads, where it starts and where its message goes.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include "program.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "elf.h"
#include "functions.h"
#include "program_file.h"

#define EXIT_ERROR		1
#define EXIT_USAGE		2

// The ELF header's e_entry (the ELF specification, the file header of the 32-bit class).
#define ELF_ENTRY_OFFSET	24
// High work RAM, where the BIOS and program_exec() put a program (scu/map.h).
#define HWRAM_START		0x06000000u
#define HWRAM_END		0x06100000u
#define PARTITION_MASK		0xE0000000u
// The loaded address and every part's size are multiples of this, the word the old program's last code moves.
#define PART_ALIGN		4u

// The bytes of the start's code compared with the binary's.
#define START_COMPARED		256u

#define CRC8_POLYNOMIAL		0x07

void program_usage(void)
{
	fprintf(stderr, "       satsym program <elf> <binary> <out.PRG>\n");
}

static int program_fail(const char *what, const char *path)
{
	fprintf(stderr, "satsym: error: program: %s: %s\n", path, what);
	return EXIT_ERROR;
}

static void put_word(uint8_t *p, uint32_t value)
{
	p[0] = (uint8_t)(value >> 24);
	p[1] = (uint8_t)(value >> 16);
	p[2] = (uint8_t)(value >> 8);
	p[3] = (uint8_t)value;
}

// libjanus's crc_calculate: initial 0, not reflected, no final XOR.
static uint8_t crc8(const uint8_t *data, size_t size)
{
	uint8_t crc = 0;
	size_t i;
	int bit;

	for (i = 0; i < size; i++) {
		crc ^= data[i];
		for (bit = 0; bit < 8; bit++)
			crc = (uint8_t)((crc & 0x80) ? ((crc << 1) ^ CRC8_POLYNOMIAL) : (crc << 1));
	}
	return crc;
}

// The binary with its last word filled with zeros, after room for the header; NULL when it can't be read.
static uint8_t *binary_load(const char *path, uint32_t *size)
{
	FILE *f = fopen(path, "rb");
	uint8_t *data = NULL;
	long length;

	if (f == NULL)
		return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (length = ftell(f)) > 0 && (unsigned long)length <= HWRAM_END - HWRAM_START &&
		fseek(f, 0, SEEK_SET) == 0) {
		*size = ((uint32_t)length + (PART_ALIGN - 1u)) & ~(PART_ALIGN - 1u);
		data = calloc(1, PROGRAM_FILE_HEADER_SIZE + (size_t)*size);
		if (data != NULL && fread(&data[PROGRAM_FILE_HEADER_SIZE], 1, (size_t)length, f) != (size_t)length) {
			free(data);
			data = NULL;
		}
	}
	fclose(f);
	return data;
}

// The longest run of words of zeros: its offset and its size, 0 and 0 with none.
static void zeros_find(const uint8_t *data, uint32_t size, uint32_t *start, uint32_t *length)
{
	uint32_t run = 0;
	uint32_t i;

	*start = 0;
	*length = 0;
	for (i = 0; i < size; i += PART_ALIGN) {
		run = (elf_be32(&data[i]) == 0u) ? run + PART_ALIGN : 0u;
		if (run > *length) {
			*length = run;
			*start = i + PART_ALIGN - run;
		}
	}
}

static const elf_symbol_t *symbol_find(const elf_t *elf, const char *name)
{
	uint32_t i;

	for (i = 0; i < elf->symbol_count; i++) {
		if (elf->symbols[i].shndx != ELF_SHN_UNDEF && strcmp(elf->symbols[i].name, name) == 0)
			return &elf->symbols[i];
	}
	return NULL;
}

int program_command(int argc, char **argv)
{
	const char *elf_path;
	const char *out_path;
	const elf_section_t *first_section;
	const elf_symbol_t *message;
	uint8_t *file;
	uint8_t *binary;
	uint32_t size;
	uint32_t first_size;
	uint32_t load;
	uint32_t entry;
	uint32_t zeros_at;
	uint32_t zeros;
	uint32_t second;
	uint32_t file_size;
	elf_t elf;
	char error[256];
	const char *wrong = NULL;
	FILE *f;

	if (argc != 3) {
		fprintf(stderr, "usage:\n");
		program_usage();
		return EXIT_USAGE;
	}
	elf_path = argv[0];
	out_path = argv[2];

	if (!elf_load(&elf, elf_path, error, sizeof(error)))
		return program_fail(error, elf_path);
	file = binary_load(argv[1], &size);
	if (file == NULL) {
		elf_free(&elf);
		return program_fail("can't be read, is empty or is larger than high work RAM", argv[1]);
	}
	binary = &file[PROGRAM_FILE_HEADER_SIZE];

	first_section = functions_origin_section(&elf);
	message = symbol_find(&elf, PROGRAM_FILE_MESSAGE_SYMBOL);
	load = (first_section != NULL) ? first_section->addr : 0u;
	entry = elf_be32(&elf.file[ELF_ENTRY_OFFSET]);

	// The binary has to be this ELF's: it starts with the first section's code, the start's. Not all of it: satsym embed
	// writes in the binary alone.
	first_size = (first_section == NULL || first_section->data == NULL) ? 0u :
		(first_section->size < START_COMPARED) ? first_section->size : START_COMPARED;
	if (first_size == 0u || first_size > size || memcmp(binary, first_section->data, first_size) != 0)
		wrong = "the binary isn't this program's";
	else if (load % PART_ALIGN != 0u || load < HWRAM_START || load >= HWRAM_END || size > HWRAM_END - load)
		wrong = "the program isn't in high work RAM, at a multiple of 4";
	else if (entry < load || entry >= load + size)
		wrong = "the program's entry isn't in it";
	else if (message != NULL && ((message->value & ~PARTITION_MASK) < load || message->size > size ||
		(message->value & ~PARTITION_MASK) - load > size - message->size ||
		message->size <= PROGRAM_FILE_MESSAGE_HEADER_SIZE))
		wrong = "the program's message isn't in it";
	if (wrong != NULL) {
		free(file);
		elf_free(&elf);
		return program_fail(wrong, elf_path);
	}

	zeros_find(binary, size, &zeros_at, &zeros);
	second = size - zeros_at - zeros;
	memmove(&binary[zeros_at], &binary[zeros_at + zeros], second);
	file_size = PROGRAM_FILE_HEADER_SIZE + zeros_at + second;

	put_word(&file[PROGRAM_FILE_OFFSET_MAGIC], PROGRAM_FILE_MAGIC);
	file[PROGRAM_FILE_OFFSET_VERSION] = PROGRAM_FILE_VERSION;
	put_word(&file[PROGRAM_FILE_OFFSET_SIZE], file_size);
	put_word(&file[PROGRAM_FILE_OFFSET_LOAD], load);
	put_word(&file[PROGRAM_FILE_OFFSET_ENTRY], entry);
	put_word(&file[PROGRAM_FILE_OFFSET_FIRST], zeros_at);
	put_word(&file[PROGRAM_FILE_OFFSET_ZEROS], zeros);
	put_word(&file[PROGRAM_FILE_OFFSET_SECOND], second);
	if (message != NULL) {
		put_word(&file[PROGRAM_FILE_OFFSET_MESSAGE], message->value & ~PARTITION_MASK);
		put_word(&file[PROGRAM_FILE_OFFSET_ROOM], message->size - PROGRAM_FILE_MESSAGE_HEADER_SIZE);
	}
	file[PROGRAM_FILE_OFFSET_CRC] = crc8(&file[PROGRAM_FILE_CRC_START], file_size - PROGRAM_FILE_CRC_START);
	elf_free(&elf);

	f = fopen(out_path, "wb");
	if (f == NULL) {
		free(file);
		return program_fail("can't be written", out_path);
	}
	if (fwrite(file, 1, file_size, f) != file_size)
		wrong = "can't be written";
	if (fclose(f) != 0)
		wrong = "can't be written";
	free(file);
	if (wrong != NULL)
		return program_fail(wrong, out_path);

	printf("satsym: %s: %" PRIu32 " bytes of the program's %" PRIu32 ", from 0x%08" PRIX32 "; %" PRIu32 " of zeros left out\n",
		out_path, file_size, size, load, zeros);
	return 0;
}
