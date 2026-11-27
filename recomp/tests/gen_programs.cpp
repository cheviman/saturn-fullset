/**
 *    Name:         gen_programs.cpp
 *    Description:  Writes the programs the translator's test translates (#56): every opcode with a NOP behind it,
 *                  and SH-2 sequences, random and of defined codes that don't branch, from a fixed seed.
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>

// The sequences' generator: one xorshift32 for the whole file, so it is the same on every machine.
#define SEQ_SEED		0x5EED1234u
#define SEQ_RANDOM		512	// programs of random words: undefined code, branches and exceptions mixed in
#define SEQ_STRAIGHT	512	// programs of defined codes that don't branch: blocks that run to their end
#define SEQ_WORDS		12

namespace
{

struct Row
{
	const char* handler;
	const char* code;
};

const Row ROWS[] = {
#define SH2_OP(handler, code, states, mnemonic) { #handler, code },
#include "sh2/sh2-ops.def"
#undef SH2_OP
};

// What a straight sequence leaves out: the codes that move the PC (they would end its block early) and SLEEP.
const char* const NOT_STRAIGHT[] = {
	"opBt", "opBf", "opBtS", "opBfS", "opBra", "opBsr", "opBraf", "opBsrf", "opJmp", "opJsr", "opRts", "opRte",
	"opTrapa", "opSleep",
};

uint32_t xorshift32(uint32_t& s)
{
	s ^= s << 13;
	s ^= s >> 17;
	s ^= s << 5;
	return s;
}

// The handler of the row whose code matches `word` ('0' and '1' fixed, the first character bit 15), or nullptr for
// undefined code.
const char* handlerOf(uint16_t word)
{
	for(const Row& row : ROWS)
	{
		bool ok = true;
		for(int b = 0; b < 16 && ok; b++)
		{
			const char c = row.code[b];
			if((c == '0' || c == '1') && ((word >> (15 - b)) & 1) != (c - '0'))
				ok = false;
		}
		if(ok)
			return row.handler;
	}
	return nullptr;
}

bool straight(const char* handler)
{
	if(!handler)
		return false;
	for(const char* h : NOT_STRAIGHT)
		if(std::strcmp(handler, h) == 0)
			return false;
	return true;
}

// Binary mode: the files are the same bytes on every platform.
bool writeFile(const std::string& path, const std::string& text)
{
	std::ofstream out(path, std::ios::binary);
	out << text;
	return static_cast<bool>(out.flush());
}

std::string hex(uint32_t v, int digits)
{
	char buf[16];
	std::snprintf(buf, sizeof buf, "%0*x", digits, static_cast<unsigned>(v));
	return buf;
}

}

int main(int argc, char** argv)
{
	if(argc != 2)
	{
		std::fprintf(stderr, "Usage: gen_programs <directory>\n");
		return 2;
	}
	const std::string dir = argv[1];

	for(uint32_t nibble = 0; nibble < 16; nibble++)
	{
		std::string text = "# every opcode with top nibble " + hex(nibble, 1) + ": the opcode at H'1000, a NOP behind it (#56)\n";
		for(uint32_t low = 0; low < 0x1000; low++)
		{
			const uint32_t op = (nibble << 12) | low;
			text += "op_" + hex(op, 4) + " 00001000 " + hex(op, 4) + " 0009\n";
		}
		const std::string path = dir + "/opcodes_" + hex(nibble, 1) + ".txt";
		if(!writeFile(path, text))
		{
			std::fprintf(stderr, "Cannot write %s\n", path.c_str());
			return 2;
		}
	}

	std::string text = "# SH-2 sequences for the translator's test: 512 of random words and 512 of defined codes that don't branch (#56)\n";
	uint32_t s = SEQ_SEED;
	char name[32];
	for(int i = 0; i < SEQ_RANDOM; i++)
	{
		std::snprintf(name, sizeof name, "seq_rand_%03d", i);
		text += std::string(name) + " 00001000";
		for(int w = 0; w < SEQ_WORDS; w++)
			text += " " + hex(xorshift32(s) & 0xFFFF, 4);
		text += "\n";
	}
	for(int i = 0; i < SEQ_STRAIGHT; i++)
	{
		std::snprintf(name, sizeof name, "seq_straight_%03d", i);
		text += std::string(name) + " 00001000";
		for(int w = 0; w < SEQ_WORDS; w++)
		{
			uint16_t word;
			do
				word = static_cast<uint16_t>(xorshift32(s) & 0xFFFF);
			while(!straight(handlerOf(word)));
			text += " " + hex(word, 4);
		}
		text += "\n";
	}
	const std::string path = dir + "/sequences.txt";
	if(!writeFile(path, text))
	{
		std::fprintf(stderr, "Cannot write %s\n", path.c_str());
		return 2;
	}
	return 0;
}
