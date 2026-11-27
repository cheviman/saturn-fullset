/**
 *    Name:         translated.cpp
 *    Description:  The translated SH-2 blocks (sh2c, #56) against the interpreter: the oracle's cases through them,
 *                  every opcode from seeded random states for one step and two, and 1,024 sequences, the block and
 *                  then the interpreter where it stops against the interpreter alone; the whole CPU and every
 *                  write compared.
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */
#include "bus.h"
#include "sh2/sh2.h"
#include "sh2/sh2-block.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

// The blocks sh2c translated at build time (CMakeLists.txt): opcodes_X holds op_XXXX for the 4096 opcodes of top
// nibble X in order, each its opcode and a NOP at H'1000; sequences, the programs of sequences.txt.
#define TABLE(t) extern const saturn::Sh2Block t[]; extern const size_t t##_count;
TABLE(opcodes_0) TABLE(opcodes_1) TABLE(opcodes_2) TABLE(opcodes_3) TABLE(opcodes_4) TABLE(opcodes_5) TABLE(opcodes_6)
TABLE(opcodes_7) TABLE(opcodes_8) TABLE(opcodes_9) TABLE(opcodes_a) TABLE(opcodes_b) TABLE(opcodes_c) TABLE(opcodes_d)
TABLE(opcodes_e) TABLE(opcodes_f) TABLE(sequences)
#undef TABLE

namespace
{

using saturn::Sh2;
using saturn::Sh2Block;

const Sh2Block* const OPCODE_TABLES[16] = { opcodes_0, opcodes_1, opcodes_2, opcodes_3, opcodes_4, opcodes_5, opcodes_6,
	opcodes_7, opcodes_8, opcodes_9, opcodes_a, opcodes_b, opcodes_c, opcodes_d, opcodes_e, opcodes_f };
const size_t* const OPCODE_COUNTS[16] = { &opcodes_0_count, &opcodes_1_count, &opcodes_2_count, &opcodes_3_count,
	&opcodes_4_count, &opcodes_5_count, &opcodes_6_count, &opcodes_7_count, &opcodes_8_count, &opcodes_9_count,
	&opcodes_a_count, &opcodes_b_count, &opcodes_c_count, &opcodes_d_count, &opcodes_e_count, &opcodes_f_count };

const uint32_t PROGRAM_BASE = 0x1000;	// where every program of the test sits (gen_programs.cpp)
const uint16_t NOP = 0x0009;
const int STATES = 4;					// random states per opcode and per sequence, as differential.cpp
const uint32_t SEED = 1;				// differential.cpp's seed, so the states are the same kind
const int SEQUENCE_STEPS = 16;			// more than a sequence's 12 words: the interpreter goes on past the block
const int FAILURES_SHOWN = 20;

struct Write
{
	uint32_t addr, size, value;
	bool operator==(const Write& o) const { return addr == o.addr && size == o.size && value == o.value; }
};

// 1 MB of flat RAM, mirrored over the whole space, with a write log and an undo stack (differential.cpp's).
class FlatBus : public saturn::Bus
{
public:
	std::array<uint8_t, 0x100000> ram{};
	std::vector<std::pair<uint32_t, uint8_t>> undo;
	std::vector<Write> writes;

	uint8_t readByte(uint32_t a) override { return ram[a & 0xFFFFF]; }
	uint16_t readWord(uint32_t a) override { return static_cast<uint16_t>((ram[a & 0xFFFFF] << 8) | ram[(a + 1) & 0xFFFFF]); }
	uint32_t readLong(uint32_t a) override
	{
		return (static_cast<uint32_t>(ram[a & 0xFFFFF]) << 24) | (ram[(a + 1) & 0xFFFFF] << 16) | (ram[(a + 2) & 0xFFFFF] << 8) | ram[(a + 3) & 0xFFFFF];
	}
	void writeByte(uint32_t a, uint8_t v) override { writes.push_back({a, 1, v}); put(a, v); }
	void writeWord(uint32_t a, uint16_t v) override { writes.push_back({a, 2, v}); put(a, v >> 8); put(a + 1, v); }
	void writeLong(uint32_t a, uint32_t v) override { writes.push_back({a, 4, v}); put(a, v >> 24); put(a + 1, v >> 16); put(a + 2, v >> 8); put(a + 3, v); }
	void put(uint32_t a, uint32_t v)
	{
		undo.push_back({a & 0xFFFFF, ram[a & 0xFFFFF]});
		ram[a & 0xFFFFF] = static_cast<uint8_t>(v);
	}
	// Back to the RAM before the run, newest change first.
	void rewind()
	{
		for(auto it = undo.rbegin(); it != undo.rend(); ++it)
			ram[it->first] = it->second;
		undo.clear();
		writes.clear();
	}
	void program(const std::vector<uint16_t>& words)
	{
		for(size_t i = 0; i < words.size(); i++)
		{
			ram[(PROGRAM_BASE + 2 * i) & 0xFFFFF] = static_cast<uint8_t>(words[i] >> 8);
			ram[(PROGRAM_BASE + 2 * i + 1) & 0xFFFFF] = static_cast<uint8_t>(words[i]);
		}
	}
};

struct Xorshift32
{
	uint32_t s;
	explicit Xorshift32(uint32_t seed) : s(seed ? seed : 1u) {}
	uint32_t next()
	{
		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		return s;
	}
};

// RAM for state n, as differential.cpp fills it.
void fillRam(FlatBus& bus, int n)
{
	Xorshift32 fill((SEED + static_cast<uint32_t>(n)) * 0x9E3779B1u);
	for(auto& b : bus.ram)
		b = static_cast<uint8_t>(fill.next() & 0xFF);
}

// A fresh CPU at the program, the registers from differential.cpp's generator for (key, n), the alerts off: the
// exceptions are taken as the console takes them, only nothing is printed.
std::unique_ptr<Sh2> freshCpu(FlatBus& bus, uint32_t key, int n)
{
	auto cpu = std::make_unique<Sh2>(bus, "test");
	cpu->alertIllegal = Sh2::Alert::Off;
	cpu->alertAddressError = Sh2::Alert::Off;
	Xorshift32 next(((key << 8) ^ static_cast<uint32_t>(n) ^ SEED) * 0x85EBCA6Bu);
	cpu->pc = PROGRAM_BASE;
	for(auto& r : cpu->r)
		r = static_cast<int32_t>((next.next() & 0x000FFFFC) | 0x10000);
	cpu->sr = next.next() & 0x3F3;
	cpu->gbr = (next.next() & 0x000FFFFC) | 0x10000;
	cpu->vbr = (next.next() & 0x000FFFFC) | 0x10000;
	cpu->pr = (next.next() & 0x000FFFFC) | 0x10000;
	cpu->macl = static_cast<int32_t>(next.next());
	cpu->mach = static_cast<int32_t>(next.next());
	return cpu;
}

// `steps` of the CPU's steps: the interpreter alone (no block), or the block and then the interpreter where it stops,
// the steps the block ran in `ran`. Returns "" or what went wrong with the block's count.
std::string runSteps(Sh2& cpu, const Sh2Block* block, int steps, int& ran)
{
	ran = 0;
	if(block)
	{
		ran = block->run(cpu, steps);
		if(ran < 0 || ran > steps)
			return "the block says it ran " + std::to_string(ran) + " of " + std::to_string(steps) + " steps";
	}
	for(int done = ran; done < steps; done++)
		cpu.step();
	return "";
}

std::string differs(const char* field, long long a, long long b)
{
	char buf[160];
	std::snprintf(buf, sizeof buf, "%s interpreter 0x%llx, translated 0x%llx", field, a, b);
	return buf;
}

// The first difference between the CPU the interpreter left and the one the block left, and between their writes.
std::string compare(const Sh2& a, const std::vector<Write>& wa, const Sh2& b, const std::vector<Write>& wb)
{
	std::string why;
	char name[48];
#define SAME(f) if(a.f != b.f) return differs(#f, static_cast<long long>(a.f), static_cast<long long>(b.f));
#define SAME_EACH(f) for(size_t i = 0; i < a.f.size(); i++) if(a.f[i] != b.f[i]) { std::snprintf(name, sizeof name, "%s[%zu]", #f, i); return differs(name, static_cast<long long>(a.f[i]), static_cast<long long>(b.f[i])); }
	SAME_EACH(r) SAME(pc) SAME(pr) SAME(gbr) SAME(vbr) SAME(sr) SAME(mach) SAME(macl) SAME(cycles)
	SAME(halted) SAME(sleeping) SAME(nmiPending) SAME(idle) SAME(idleBackPC) SAME(writeOnWrap) SAME(readInternalReg)
	SAME_EACH(idleSnap) SAME(aeCpu) SAME(aeLate) SAME(executing) SAME(aeDma) SAME(aeMuted) SAME(inSlot) SAME(slotIllegal)
	SAME(irqPending.size())
	for(size_t i = 0; i < a.irqPending.size(); i++)
	{
		SAME(irqPending[i].level) SAME(irqPending[i].vector)
	}
	SAME(irqLevelMax) SAME(cacheOn) SAME(icLastLine) SAME(icLastIdx) SAME_EACH(icTags) SAME_EACH(icWay) SAME_EACH(icData)
	SAME_EACH(cacheData) SAME_EACH(internalRegs)
	SAME(divu.dvsr) SAME(divu.dvdnth) SAME(divu.dvdntl) SAME(divu.dvdntuh) SAME(divu.dvdntul) SAME(divu.dvcr) SAME(divu.vcrdiv)
	for(int c = 0; c < 2; c++)
	{
		SAME(dmac.sar[c]) SAME(dmac.dar[c]) SAME(dmac.tcr[c]) SAME(dmac.chcr[c]) SAME(dmac.vcrdma[c]) SAME(dmac.drcr[c])
	}
	SAME(dmac.dmaor)
	SAME(frt.ocra) SAME(frt.ocrb) SAME(frt.remainder) SAME(frt.shift) SAME(frt.period) SAME(frt.active)
	SAME(wdt.remainder) SAME(wdt.shift) SAME(wdt.period) SAME(wdt.active)
	SAME(sci.tsrUntil) SAME(sci.cyclesChar) SAME(sci.tsr)
#undef SAME
#undef SAME_EACH
	if(wa.size() != wb.size())
		return differs("writes", static_cast<long long>(wa.size()), static_cast<long long>(wb.size()));
	for(size_t i = 0; i < wa.size(); i++)
		if(!(wa[i] == wb[i]))
		{
			std::snprintf(name, sizeof name, "write[%zu] (address)", i);
			return differs(name, wa[i].addr, wb[i].addr) + ", sizes " + std::to_string(wa[i].size) + "/" + std::to_string(wb[i].size) +
				", values " + std::to_string(wa[i].value) + "/" + std::to_string(wb[i].value);
		}
	return why;
}

// What a run left: the steps the block ran, and where the interpreter was after its first step.
struct Run
{
	int ran;
	uint32_t pcAfterFirst;
	bool stoppedAfterFirst;   // halted or sleeping after the first step
};

// One state against both: the interpreter, then the block; RAM rewound after each. "" when they agree.
std::string againstInterpreter(FlatBus& bus, uint32_t key, int n, const Sh2Block& block, int steps, Run& run)
{
	auto interp = freshCpu(bus, key, n);
	int unused;
	runSteps(*interp, nullptr, 1, unused);
	run.pcAfterFirst = interp->pc;
	run.stoppedAfterFirst = interp->halted || interp->sleeping;
	runSteps(*interp, nullptr, steps - 1, unused);
	const std::vector<Write> wi = bus.writes;
	bus.rewind();
	auto translated = freshCpu(bus, key, n);
	const std::string count = runSteps(*translated, &block, steps, run.ran);
	const std::vector<Write> wt = bus.writes;
	bus.rewind();
	return count.empty() ? compare(*interp, wi, *translated, wt) : count;
}

void report(const char* title, int ok, int bad)
{
	std::printf("\n%s\n  passed: %d   FAILED: %d\n", title, ok, bad);
}

// ---- 1. The oracle's cases through the blocks: oracle.cpp's harness with block.run(cpu, 1) for cpu.step() ----

const uint32_t CHECK_T = 1u << 16, CHECK_MACL = 1u << 17, CHECK_MACH = 1u << 18, CHECK_MACH16 = 1u << 19;

bool oracle(const char* path, FlatBus& bus, int& bad)
{
	std::ifstream file(path);
	if(!file)
		return false;
	int ok = 0, shown = 0;
	std::string line;
	while(std::getline(file, line))
	{
		if(line.empty() || line[0] == '#')
			continue;
		std::istringstream in(line);
		std::vector<uint32_t> v;
		std::string tok, caseName;
		for(int i = 0; i < 44 && in >> tok; i++)
			v.push_back(static_cast<uint32_t>(std::stoul(tok, nullptr, 16)));
		if(v.size() != 44 || !(in >> caseName))
			return false;
		// op sr macl mach r0-15 mask e0-15 et emacl emach m1a m1v m2a m2v (export-oracle.mjs)
		const uint32_t op = v[0], mask = v[20], et = v[37], emacl = v[38], emach = v[39];
		if(v[40])
			bus.writeLong(v[40], v[41]);
		if(v[42])
			bus.writeLong(v[42], v[43]);
		Sh2 cpu(bus, "test");
		cpu.pc = PROGRAM_BASE;
		for(int i = 0; i < 16; i++)
			cpu.r[i] = static_cast<int32_t>(v[4 + i]);
		cpu.sr = v[1];
		cpu.macl = static_cast<int32_t>(v[2]);
		cpu.mach = static_cast<int32_t>(v[3]);
		bus.writeWord(PROGRAM_BASE, static_cast<uint16_t>(op));
		bus.writeWord(PROGRAM_BASE + 2, NOP);
		OPCODE_TABLES[op >> 12][op & 0xFFF].run(cpu, 1);
		std::string why;
		for(int i = 0; i < 16 && why.empty(); i++)
			if((mask & (1u << i)) && static_cast<uint32_t>(cpu.r[i]) != v[21 + i])
				why = "r" + std::to_string(i);
		if(why.empty() && (mask & CHECK_T) && (cpu.sr & 1u) != et)
			why = "T";
		if(why.empty() && (mask & CHECK_MACL) && static_cast<uint32_t>(cpu.macl) != emacl)
			why = "macl";
		if(why.empty() && (mask & CHECK_MACH) && static_cast<uint32_t>(cpu.mach) != emach)
			why = "mach";
		if(why.empty() && (mask & CHECK_MACH16) && (static_cast<uint32_t>(cpu.mach) & 0xFFFFu) != emach)
			why = "mach16";
		if(why.empty())
			ok++;
		else if(bad++; shown++ < FAILURES_SHOWN)
			std::printf("  %s: %s differs from the reference\n", caseName.c_str(), why.c_str());
	}
	bus.undo.clear();
	bus.writes.clear();
	report("SH-2 ORACLE through the translated blocks", ok, bad);
	return true;
}

// The words of every program of sequences.txt, by name.
bool readSequences(const char* path, std::map<std::string, std::vector<uint16_t>>& words)
{
	std::ifstream file(path);
	if(!file)
		return false;
	std::string line;
	while(std::getline(file, line))
	{
		std::istringstream in(line.substr(0, line.find('#')));
		std::string name, base, w;
		if(!(in >> name >> base))
			continue;
		auto& list = words[name];
		while(in >> w)
			list.push_back(static_cast<uint16_t>(std::stoul(w, nullptr, 16)));
	}
	return true;
}

}

int main(int argc, char** argv)
{
	if(argc < 3)
	{
		std::fprintf(stderr, "Usage: test_sh2_translated <oracle-cases.txt> <sequences.txt>\n");
		return 2;
	}
	// The tables are what the test assumes they are, or nothing below means anything.
	for(uint32_t x = 0; x < 16; x++)
	{
		if(*OPCODE_COUNTS[x] != 0x1000)
		{
			std::printf("opcodes_%x has %zu blocks, not 4096\n", x, *OPCODE_COUNTS[x]);
			return 1;
		}
		for(uint32_t k = 0; k < 0x1000; k++)
		{
			char want[16];
			std::snprintf(want, sizeof want, "op_%04x", (x << 12) | k);
			const Sh2Block& b = OPCODE_TABLES[x][k];
			if(b.address != PROGRAM_BASE || std::string(b.name) != want)
			{
				std::printf("opcodes_%x[%u] is %s at 0x%08x, not %s at 0x%08x\n", x, k, b.name, b.address, want, PROGRAM_BASE);
				return 1;
			}
		}
	}
	static FlatBus bus;   // static: 1 MB doesn't fit on the default stack of Windows

	int bad1 = 0;
	if(!oracle(argv[1], bus, bad1))
	{
		std::fprintf(stderr, "Can't read %s\n", argv[1]);
		return 2;
	}

	// ---- 2. Every opcode against the interpreter, one step and two (the instruction, then its NOP) ----
	int ok2 = 0, bad2 = 0;
	for(int n = 0; n < STATES; n++)
	{
		fillRam(bus, n);
		for(uint32_t op = 0; op < 0x10000; op++)
		{
			const uint8_t saved[4] = { bus.ram[PROGRAM_BASE], bus.ram[PROGRAM_BASE + 1], bus.ram[PROGRAM_BASE + 2], bus.ram[PROGRAM_BASE + 3] };
			bus.program({ static_cast<uint16_t>(op), NOP });
			for(int steps = 1; steps <= 2; steps++)
			{
				const Sh2Block& block = OPCODE_TABLES[op >> 12][op & 0xFFF];
				Run run;
				std::string why = againstInterpreter(bus, op, n, block, steps, run);
				// A block that stops early still agrees with the interpreter, which goes on where it stops: so where the
				// block holds the next instruction and the CPU is there after the first step, it must have run both.
				if(why.empty() && steps == 2 && block.instructions == 2 && run.pcAfterFirst == PROGRAM_BASE + 2 &&
					!run.stoppedAfterFirst && run.ran != 2)
					why = "the block ran " + std::to_string(run.ran) + " steps where it holds the instruction the CPU was at";
				if(why.empty())
					ok2++;
				else if(bad2++ < FAILURES_SHOWN)
					std::printf("  op=0x%04x n=%d steps=%d: %s\n", op, n, steps, why.c_str());
			}
			std::copy(saved, saved + 4, bus.ram.begin() + PROGRAM_BASE);
		}
	}
	report("every opcode against the interpreter", ok2, bad2);

	// ---- 3. The sequences: the block, then the interpreter where it stops, against the interpreter alone ----
	std::map<std::string, std::vector<uint16_t>> words;
	if(!readSequences(argv[2], words))
	{
		std::fprintf(stderr, "Can't read %s\n", argv[2]);
		return 2;
	}
	int ok3 = 0, bad3 = 0;
	long long blockSteps = 0, straightWhole = 0, straightRuns = 0;
	for(int n = 0; n < STATES; n++)
	{
		fillRam(bus, n);
		for(size_t k = 0; k < sequences_count; k++)
		{
			const Sh2Block& block = sequences[k];
			const auto it = words.find(block.name);
			if(it == words.end())
			{
				std::printf("%s is not in %s\n", block.name, argv[2]);
				return 1;
			}
			std::vector<uint8_t> saved(bus.ram.begin() + PROGRAM_BASE, bus.ram.begin() + PROGRAM_BASE + 2 * it->second.size());
			bus.program(it->second);
			Run run;
			const std::string why = againstInterpreter(bus, static_cast<uint32_t>(k), n, block, SEQUENCE_STEPS, run);
			if(why.empty())
				ok3++;
			else if(bad3++ < FAILURES_SHOWN)
				std::printf("  seq=%s n=%d: %s\n", block.name, n, why.c_str());
			blockSteps += run.ran;
			if(std::string(block.name).rfind("seq_straight_", 0) == 0)
			{
				straightRuns++;
				straightWhole += run.ran == static_cast<int>(block.instructions);
			}
			std::copy(saved.begin(), saved.end(), bus.ram.begin() + PROGRAM_BASE);
		}
	}
	report("1,024 sequences against the interpreter", ok3, bad3);
	// How much of the sequences the blocks ran, the interpreter the rest: what part 3 measures of the blocks themselves.
	std::printf("  steps run by the blocks: %lld of %lld; straight sequences run whole by their block: %lld of %lld\n",
		blockSteps, static_cast<long long>(STATES) * static_cast<long long>(sequences_count) * SEQUENCE_STEPS, straightWhole, straightRuns);
	return (bad1 || bad2 || bad3) ? 1 : 0;
}
