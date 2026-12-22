/**
 *    Name:         sh2_cache_test.h
 *    Description:  The SH-2 cache test disc (#237, #242, #243, #946): its cases, its way read, the values X takes and
 *                  where it leaves what the slave read. The one source for main.c and sdk/tests/sh2_cache.py, which
 *                  reads it.
 *    Version:      0.5.0
 *    Created:      27-11-2026
 *    Modified:     21-12-2026 (0.5.0: the purges with a cache-through address, #946); 29-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SH2_CACHE_TEST_H
#define SH2_CACHE_TEST_H

// What each case does: the master writes SH2_CACHE_OLD to X through the cache-through partition (A31-A29 = 001,
// SH7604 hardware manual p.216), so memory holds it whatever either cache has; the slave purges its whole cache
// and reads X through the cached area, which loads X's line into its cache; the master writes SH2_CACHE_NEW to X
// the same way; the slave does the case's step and reads X again. The SH-2's cache doesn't see the other CPU's
// writes (p.219), so a second read that hits the line the first one loaded gives the old value, and one that
// misses it, the new value.
#define SH2_CACHE_OLD			0x11111111UL
#define SH2_CACHE_NEW			0x22222222UL

// X and the area. Two cache lines of 16 bytes (CPU_CACHE_LINE_SIZE) aligned on a line: the area's line, then X's.
// X is the first word of the second line. The area starts SH2_CACHE_AREA_OFFSET bytes into the first line and is
// SH2_CACHE_AREA_LEN bytes long, so it ends 8 bytes into X's line: it touches both lines, and an associative purge
// clears one line (8.4.7, p.224), so purging it needs two. libyaul's count, uint32_pow2_round(len, 4) / 16, is one.
#define SH2_CACHE_LINE_BYTES		16
#define SH2_CACHE_LINE_WORDS		(SH2_CACHE_LINE_BYTES / 4)
#define SH2_CACHE_LINES			2
#define SH2_CACHE_X_WORD		SH2_CACHE_LINE_WORDS
#define SH2_CACHE_AREA_OFFSET		8
#define SH2_CACHE_AREA_LEN		16

// The cases, in the order they run. The slave's step between its two reads:
//	SH2_CACHE_NONE		nothing: the second read hits the line, the old value. The control that the cache
//				holds X's line at all.
//	SH2_CACHE_LINE		cpu_cache_line_purge of X: the new value.
//	SH2_CACHE_THROUGH	the second read goes through the cache-through partition: the new value. The
//				control that memory holds the new value.
//	SH2_CACHE_OFF_NEXT	CCR's CE cleared by a byte write and X read by the next instruction, in assembly, as
//				sh2_cache 0.1.0's cache off case did in C: the old value. An on-chip module's write
//				is reported done before it lands and a read of the same address waits for it
//				(SH7604 hardware manual 7.11.2, pp.210-211): the read still went through the
//				cache. Measured on the console (SAROO, 28-11-2026): 0.1.0's read and 0.2.0's
//				probe both gave the old value.
//	SH2_CACHE_OFF_NOPS	the same write, SH2_CACHE_NOP_COUNT NOPs, then the read: the new value, measured on
//				the console (0.2.0, 28-11-2026). //? Fewer NOPs are not measured.
//	SH2_CACHE_OFF_READ	the same write, CCR read back, then the read: the new value. The read-back is the
//				manual's (7.11.2; its sequence that clears CE reads CCR back, 3.2.5, p.57), and
//				the console gave the new value with it (0.2.0, 28-11-2026). What the read-back
//				gave goes to SH2_CACHE_W_OFF_CCR: 00 on the console, CE cleared.
//	SH2_CACHE_OFF		cpu_cache_disable, which reads CCR back since #242, then the read: the new value
//				(with CE cleared a read of the cache area doesn't use the cache, 8.3, Table 8.2,
//				p.216), as the console gave it (0.2.0, 28-11-2026).
//	SH2_CACHE_ON_NEXT	the other direction: before the first read the slave's cache is off
//				(cpu_cache_disable), CE is set by a byte write and X read by the next instruction,
//				in assembly; the second read is NONE's. The second read is old if that first read
//				already used the cache (it loaded X's line), new if it didn't. The console gave
//				the new value (0.2.0, 28-11-2026): setting CE isn't in effect for the next load
//				either, which went to memory and left no line. sh2_cache 0.1.0's first reads came
//				two instructions after cpu_cache_purge's write of CE and loaded the line (NONE
//				old on the console).
//	SH2_CACHE_AREA_OLD	libyaul's count over the area, kept in the disc as the control: it purges the area's
//				first line only, so the second read hits X's line, the old value.
//	SH2_CACHE_AREA_PURGE	Janus's cpu_cache_area_purge over the area: both lines, the new value.
//	SH2_CACHE_LINE_THROUGH	cpu_cache_line_purge of X given by its cache-through address: the new value, as LINE's
//				(#946). Before that fix the write went to the address array, to the entry of way 0
//				(8.4.9, p.225; W1/W0 are 0 here), and X's line stayed: after a purge the first line
//				loaded into an entry goes to way 3 (8.4.5, p.222). The old value.
//	SH2_CACHE_AREA_THROUGH	cpu_cache_area_purge of the area given the same way: the new value, as AREA_PURGE's.
// The cache-off cases leave X's line in the cache, purged by the next case's whole purge.
// SH2_CACHE_<case>_WANTS is the value the console must give at the second read. OFF_NEXT, OFF_NOPS, OFF_READ and
// ON_NEXT were probes in 0.2.0, shown and not judged; their wants since 0.3.0 are what the console gave then.
#define SH2_CACHE_NONE			0
#define SH2_CACHE_LINE			1
#define SH2_CACHE_THROUGH		2
#define SH2_CACHE_OFF_NEXT		3
#define SH2_CACHE_OFF_NOPS		4
#define SH2_CACHE_OFF_READ		5
#define SH2_CACHE_OFF			6
#define SH2_CACHE_ON_NEXT		7
#define SH2_CACHE_AREA_OLD		8
#define SH2_CACHE_AREA_PURGE		9
#define SH2_CACHE_LINE_THROUGH		10
#define SH2_CACHE_AREA_THROUGH		11
#define SH2_CACHE_CASES			12
#define SH2_CACHE_NONE_WANTS		SH2_CACHE_OLD
#define SH2_CACHE_LINE_WANTS		SH2_CACHE_NEW
#define SH2_CACHE_THROUGH_WANTS		SH2_CACHE_NEW
#define SH2_CACHE_OFF_NEXT_WANTS	SH2_CACHE_OLD
#define SH2_CACHE_OFF_NOPS_WANTS	SH2_CACHE_NEW
#define SH2_CACHE_OFF_READ_WANTS	SH2_CACHE_NEW
#define SH2_CACHE_OFF_WANTS		SH2_CACHE_NEW
#define SH2_CACHE_ON_NEXT_WANTS		SH2_CACHE_NEW
#define SH2_CACHE_AREA_OLD_WANTS	SH2_CACHE_OLD
#define SH2_CACHE_AREA_PURGE_WANTS	SH2_CACHE_NEW
#define SH2_CACHE_LINE_THROUGH_WANTS	SH2_CACHE_NEW
#define SH2_CACHE_AREA_THROUGH_WANTS	SH2_CACHE_NEW

// OFF_NOPS's count. The manual gives no count for CCR; eight is the one it gives after a write to another on-chip
// register, the frequency modification register ("at least eight consecutive NOP instructions", 3.2.5, p.56).
#define SH2_CACHE_NOP_COUNT		8

// The cases whose old value needs the cache to hold X's line (NONE, OFF_NEXT and AREA_OLD) are judged only when the
// record shows that it did: NONE's second read old and THROUGH's new. Otherwise they are open, not failed.
// htmlsaturn caches instruction fetches only, so a data read always reaches memory and NONE, OFF_NEXT and AREA_OLD
// give the new value there: they are open on it. The native's cache holds data since #116 and gives what the
// console gives.

// The way read (#243), a slave job of its own after the cases (SH2_CACHE_WAY_JOB). The slave purges its cache and
// calls SH2_CACHE_WAY_LINES functions that sit SH2_CACHE_WAY_STRIDE bytes apart, so their instruction fetches load
// four lines into the same entry, entry 0 (the entry is A9-A4: SH7604 hardware manual Figure 8.2, p.213): a fetch
// loads a line on the console and on both emulators (#116). After a purge the ways are replaced in the order 3, 2,
// 1, 0 (8.4.5, p.222), so way w holds line SH2_CACHE_WAY_LAST - w. Then cpu_cache_data_way_read reads each way, in
// the order 1, 2, 3, 0, so each read selects a way other than the one selected before it (W1/W0 start at 0), and its
// entry 0, the first read after the write of W1/W0, is the one a write not yet in effect would give from the way
// before. The read is judged: every way's entry 0 valid and holding its line's tag, by Janus's
// cpu_cache_data_line_t (Figure 8.11, p.226). It is open when no way holds any of the lines: an emulator with no
// address array (the native has it since #116; #311). The probe after it, shown and not judged, writes W1/W0 and reads entry 0 on the next
// instruction, in assembly, with no read-back, in the same order. The control (SH2_CACHE_CONTROL) calls one function
// fewer, so way 0 holds no line and the read must fail.
// On the console (SAROO, 29-11-2026, 0.4.0) the read gave 3, 2, 1, 0 in ways 0-3, and the control's -, 2, 1, 0 (red,
// as it must be). The probe gave the way just selected in sh2_cache (3, 2, 1, 0) and the way selected before it in
// the control (0, -, 2, 1): the same code, aligned differently. In sh2_cache the write of W1/W0 is the second word of
// a longword and the read the first of the next one; in the control both are in one longword (0x2601B794 and
// 0x2601B796), the code running from the cache-through area. So with no fetch between them the write isn't in
// effect for the read on the next instruction, and cpu_cache_data_way_read's read-back is needed (#243). //? That the
// fetch between is what makes the difference is read from the two discs' layouts, not measured on its own.
#define SH2_CACHE_WAY_JOB		SH2_CACHE_CASES
#define SH2_CACHE_WAYS			4
#define SH2_CACHE_WAY_LAST		(SH2_CACHE_WAYS - 1)
#define SH2_CACHE_WAY_LINES		SH2_CACHE_WAYS
#define SH2_CACHE_WAY_STRIDE		1024
// An entry as the address array gives it, for sh2_cache.py (main.c uses Janus's cpu_cache_data_line_t, and checks
// that these are its bits): the tag, A28-A10, in bits 28-10, the valid bit in bit 2 (Figure 8.11, p.226).
#define SH2_CACHE_TAG_SHIFT		10
#define SH2_CACHE_TAG_MASK		0x0007FFFFUL
#define SH2_CACHE_VALID_SHIFT		2
// The line main.c and sh2_cache.py give a way whose entry 0 holds none of the lines (not in the record).
#define SH2_CACHE_WAY_NONE		0xFFFFFFFFUL

// The record, in VDP2 VRAM, which the emulator's --dump writes as vdp2-vram.bin: the last 512 bytes of bank B0, as
// frt_perf's (dbgio's font and map are in bank B1). Offset from the start of VDP2 VRAM, as the dump is. Its 32-bit
// words, big-endian as the SH-2 writes them:
//	SH2_CACHE_W_FIRST + 2n		case n's first read of X
//	SH2_CACHE_W_FIRST + 2n + 1	case n's second read
//	SH2_CACHE_W_SLAVE_CCR		the slave's CCR as the first case found it (CE is bit 0)
//	SH2_CACHE_W_OFF_CCR		the slave's CCR as OFF_READ's read-back gave it, CE cleared when the write landed
//	SH2_CACHE_W_HELD		1 when NONE's second read was old and THROUGH's new, else 0
//	SH2_CACHE_W_DONE		SH2_CACHE_DONE, written last: a record without it is a program that never got there
//	SH2_CACHE_W_WAY_LINE + n	the address of the way read's line n (0.4.0)
//	SH2_CACHE_W_WAY_READ + w	way w's entry 0 as cpu_cache_data_way_read gave it
//	SH2_CACHE_W_WAY_NEXT + w	way w's entry 0 as the probe read it, on the instruction after W1/W0's write
// The way read's words come after SH2_CACHE_W_DONE so that the cases' words stay where 0.3.0 had them.
#define SH2_CACHE_RECORD_OFFSET		0x5FE00
#define SH2_CACHE_W_FIRST		0
#define SH2_CACHE_W_SLAVE_CCR		(SH2_CACHE_W_FIRST + 2 * SH2_CACHE_CASES)
#define SH2_CACHE_W_OFF_CCR		(SH2_CACHE_W_SLAVE_CCR + 1)
#define SH2_CACHE_W_HELD		(SH2_CACHE_W_OFF_CCR + 1)
#define SH2_CACHE_W_DONE		(SH2_CACHE_W_HELD + 1)
#define SH2_CACHE_W_WAY_LINE		(SH2_CACHE_W_DONE + 1)
#define SH2_CACHE_W_WAY_READ		(SH2_CACHE_W_WAY_LINE + SH2_CACHE_WAY_LINES)
#define SH2_CACHE_W_WAY_NEXT		(SH2_CACHE_W_WAY_READ + SH2_CACHE_WAYS)
#define SH2_CACHE_RECORD_WORDS		(SH2_CACHE_W_WAY_NEXT + SH2_CACHE_WAYS)
#define SH2_CACHE_DONE			0x53483243UL	/* "SH2C" */

#endif /* !SH2_CACHE_TEST_H */
