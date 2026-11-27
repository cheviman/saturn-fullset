/**
 *    Name:         sh2c.cpp
 *    Description:  The SH-2 to C++ translator (#56): each program of its input becomes a block whose instructions
 *                  call the interpreter's own handlers (sh2-ops.h) with their codes known, so the translated code
 *                  and the interpreter are one model of the CPU.
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

//? 64 is not measured: a block ends at its program's end or at a branch long before it in the tests; games (#54) will
//? say what length pays.
#define BLOCK_MAX_INSTRUCTIONS	64
// What sh2c's errors exit with: the input or the arguments (2), sh2-ops.def itself (3).
#define EXIT_INPUT		2
#define EXIT_TABLE		3

namespace
{

struct Row
{
	const char* handler;
	const char* code;
	int states;
	const char* mnemonic;
};

const Row ROWS[] = {
#define SH2_OP(handler, code, states, mnemonic) { #handler, code, states, mnemonic },
#include "sh2/sh2-ops.def"
#undef SH2_OP
};
const int ROW_COUNT = static_cast<int>(sizeof ROWS / sizeof ROWS[0]);

// The instructions that leave a block: the delayed branches (their slot runs inside their handler, so it is not an
// instruction of the block) and TRAPA. The conditional ones stay in it: taken, the block's next PC check stops it.
const char* const ENDS_BLOCK[] = { "opBra", "opBsr", "opBraf", "opBsrf", "opJmp", "opJsr", "opRts", "opRte", "opTrapa" };

struct Program
{
	std::string name;
	uint32_t base;
	std::vector<uint16_t> words;
};

// The row of each of the 65,536 codes, or -1 for undefined code. A code that two rows match is a fault of the table.
bool decodeTable(std::vector<int>& row)
{
	row.assign(65536, -1);
	for(int k = 0; k < ROW_COUNT; k++)
		for(uint32_t op = 0; op < 65536; op++)
		{
			bool match = true;
			for(int b = 0; b < 16 && match; b++)
			{
				const char c = ROWS[k].code[b];
				if((c == '0' || c == '1') && static_cast<int>((op >> (15 - b)) & 1) != c - '0')
					match = false;
			}
			if(!match)
				continue;
			if(row[op] != -1)
			{
				std::fprintf(stderr, "sh2c: opcode %04X matches two rows\n", static_cast<unsigned>(op));
				return false;
			}
			row[op] = k;
		}
	return true;
}

bool identifier(const std::string& s)
{
	if(s.empty() || !(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_'))
		return false;
	for(const char c : s)
		if(!(std::isalnum(static_cast<unsigned char>(c)) || c == '_'))
			return false;
	return true;
}

bool hexNumber(const std::string& s, size_t maxDigits, uint32_t& value)
{
	if(s.empty() || s.size() > maxDigits || s.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
		return false;
	value = static_cast<uint32_t>(std::stoul(s, nullptr, 16));
	return true;
}

bool endsBlock(const char* handler)
{
	for(const char* h : ENDS_BLOCK)
		if(std::strcmp(handler, h) == 0)
			return true;
	return false;
}

std::string hex(uint32_t v, const char* format)
{
	char buf[16];
	std::snprintf(buf, sizeof buf, format, static_cast<unsigned>(v));
	return buf;
}

// Reads the programs; on an error says where and returns false, and nothing is written.
bool readPrograms(const char* path, std::vector<Program>& programs)
{
	std::ifstream in(path);
	if(!in)
	{
		std::fprintf(stderr, "sh2c: cannot open %s\n", path);
		return false;
	}
	std::set<std::string> names;
	std::string line;
	for(int number = 1; std::getline(in, line); number++)
	{
		line = line.substr(0, line.find('#'));
		std::istringstream fields(line);
		Program p;
		std::string base, word;
		if(!(fields >> p.name))
			continue;
		const char* what = nullptr;
		if(!identifier(p.name))
			what = "the name is not an identifier";
		else if(names.count(p.name))
			what = "the name is used twice";
		else if(!(fields >> base) || !hexNumber(base, 8, p.base))
			what = "the base is not 1 to 8 hexadecimal digits";
		else if(p.base & 1)
			what = "the base is odd";
		while(!what && fields >> word)
		{
			uint32_t w;
			if(!hexNumber(word, 4, w))
				what = "a word is not 1 to 4 hexadecimal digits";
			else
				p.words.push_back(static_cast<uint16_t>(w));
		}
		if(!what && p.words.empty())
			what = "no words";
		if(what)
		{
			std::fprintf(stderr, "%s:%d: %s\n", path, number, what);
			return false;
		}
		names.insert(p.name);
		programs.push_back(p);
	}
	return true;
}

}

int main(int argc, char** argv)
{
	if(argc < 4)
	{
		std::fprintf(stderr, "Usage: sh2c <programs> <out.cpp> <table>\n");
		return EXIT_INPUT;
	}
	const std::string table = argv[3];
	if(!identifier(table))
	{
		std::fprintf(stderr, "sh2c: bad table name\n");
		return EXIT_INPUT;
	}
	std::vector<int> row;
	if(!decodeTable(row))
		return EXIT_TABLE;
	std::vector<Program> programs;
	if(!readPrograms(argv[1], programs))
		return EXIT_INPUT;

	// The input's file name without its folders: the output is the same wherever it was built.
	std::string source = argv[1];
	source = source.substr(source.find_last_of("/\\") == std::string::npos ? 0 : source.find_last_of("/\\") + 1);
	std::string text = "// Translated by sh2c (#56) from " + source + ": do not edit.\n#include \"sh2/sh2-block.h\"\n\nnamespace\n{\n\n";
	std::string entries;
	for(const Program& p : programs)
	{
		std::string steps;
		uint32_t count = 0, states = 0;
		for(size_t i = 0; i < p.words.size(); i++)
		{
			const uint32_t address = p.base + static_cast<uint32_t>(2 * i);
			const uint16_t op = p.words[i];
			const int k = row[op];
			count++;
			if(k < 0)
			{
				// Undefined code: execute() takes its exception, the block ends. It costs the 1 of the fill (sh2.cpp).
				states += 1;
				steps += "\tSH2_BLOCK_STEP_UNDEFINED(" + hex(address, "0x%08xu") + ", " + hex(op, "0x%04x") + ")   // undefined code\n";
				break;
			}
			states += static_cast<uint32_t>(ROWS[k].states);
			steps += "\tSH2_BLOCK_STEP(" + hex(address, "0x%08xu") + ", " + hex(op, "0x%04x") + ", " + ROWS[k].handler + ")   // " + ROWS[k].mnemonic + "\n";
			if(endsBlock(ROWS[k].handler) || count == BLOCK_MAX_INSTRUCTIONS)
				break;
		}
		const uint32_t last = p.base + 2 * count - 1;
		text += "// " + p.name + ": H'" + hex(p.base, "%08X") + "-H'" + hex(last, "%08X") + ", " + std::to_string(count) +
			(count == 1 ? " instruction, " : " instructions, ") + std::to_string(states) + (states == 1 ? " state" : " states") + "\n";
		text += "int32_t block_" + p.name + "(saturn::Sh2& cpu, int32_t steps)\n{\n\tint32_t done = 0;\n" + steps + "\treturn done;\n}\n\n";
		entries += "\t{ " + hex(p.base, "0x%08xu") + ", " + std::to_string(count) + ", " + std::to_string(states) + ", \"" + p.name + "\", block_" + p.name + " },\n";
	}
	text += "}\n\nextern const saturn::Sh2Block " + table + "[] = {\n" + entries + "};\n";
	text += "extern const size_t " + table + "_count = " + std::to_string(programs.size()) + ";\n";

	// Binary mode: the lines end in \n alone on every platform.
	std::ofstream out(argv[2], std::ios::binary);
	if(!out || !(out << text) || !out.flush())
	{
		std::fprintf(stderr, "sh2c: cannot write %s\n", argv[2]);
		return EXIT_INPUT;
	}
	return 0;
}
