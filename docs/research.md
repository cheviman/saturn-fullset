# What already exists (survey, 16-11-2026)

What is out there for each step of the circle, what we have, and the gaps. Collected from web
searches and from reading libyaul's source; **the SGL/SBL lists are from memory** and get confirmed
against Sega's manuals by the spec side of the clean room (see `cleanroom.md`).

## What we have

- **htmlsaturn** (`D:\vs-cheviman\htmlsaturn`): Saturn emulator in plain JS. Every chip (both SH-2,
  SCU with its DSP, VDP1, VDP2, SCSP + 68EC000, CD block, SMPC, cartridges). The ten test games
  boot, a headless Node harness (`headless.mjs`), a 6,770-case oracle for the SH-2 and the probes in
  `diag/`. Runs the real BIOS. The CD block is emulated at the command level (64 commands), not as
  the SH-1 running its firmware.
- **htmlsaturn/saturn-recomp**: the idea of recompiling Saturn games to native, notes only; moved to
  [`recomp.md`](https://github.com/cheviman/saturn-recomp/blob/main/docs/recomp.md) (saturn-recomp since #656) on 17-11-2026.
- **The decompilation kit** from SegaSonic, TMNT and OutRunners, and the experience of the ports.
- **Hardware:** a US Saturn Model 2 (MK-80000A) and a SAROO with firmware 0.9 (bought, not arrived
  yet).

## SDK and toolchain

| what | state | note |
|---|---|---|
| **libyaul** | Open, MIT, branch `develop`, last change 23-10-2025 | The only one open end to end. Low level |
| **libyaul-examples** | 48 examples, branch `develop`, last change 05-03-2025; **no LICENSE file**, though its sources point to one | Janus's compile test (#88). 16 need builtin assets (#89), 2 their own specs (#90) |
| **libyaul-gdbstub** | MIT, last change 22-10-2022 | gdb stub for the SH-2, transport left to the program; software breakpoints only, UBC not done (#91). The `janus` branch of our fork builds on Janus (#321) |
| **libgimbal** | MIT, C17, last change 25-10-2026 | Extended standard library for consoles (Dreamcast, GameCube, PSP): containers, strings, allocators, a GObject-style type system and a unit-test framework. Janus's GCC 14.3 defines `__sh__` and no `__DREAMCAST__`, so it lands on the bare SuperH path with no platform; its core takes threads (tinycthread) in the type registry, the quarks and the logger, and the Saturn has no OS: it needs a Saturn platform, threadless or on libfiber. RAM it takes, measured on Janus (#95, 05-12-2026, -O2 with LTO, `tests/libgimbal/ram.c`: a program that registers its types against the same program without the call): **.text +337,288 bytes, .rodata +25,116, .data +1,968, .bss +960**, and the type registry's init **55 heap blocks, 15,244 bytes** (TLSF's used blocks, `mm_stats_walk`) for 19 types; out of the 1 MB of high work RAM a program lives in. Its own GimbalTests are 2.2 MB of suites and do not fit one program: 13 discs, one per range of suites. The fork's Saturn platform is threadless (Janus's libfiber is cooperative, with no scheduler or mutex) |
| **sh4zam** | MIT, last change 20-11-2026 | Float linear algebra built on the Dreamcast SH-4's FPU (`fsca`, `fsrra`, `fipr`, `ftrv`, the XMTRX back bank). **The SH-2 has no FPU**: Janus's GCC defines `__sh__`, which sh4zam reads as SH4, and without `__SH4_SINGLE__` it falls to its C backend on `float`, that is libgcc soft float. What carries over is the API shape and its tests, on libgimbal's test framework with cglm as the reference; a Saturn backend is fixed point, over gamemath (fix16 vec, mat33, mat43, quat) and the DIVU (#96). On Janus (05-12-2026): the fork's `SHZ_SH2` target compiles the float API on the C back end, and its C++23 tests build (GCC 14.3, `-std=gnu++23`) as a disc per suite; the XMTRX suite's disc overflows high work RAM by 180,112 bytes even at -Os |
| **Jo Engine** | MIT, very active (v2026.13, 21-12-2026: textures subdivided on their own near the eye, baked and moving point lights, levels drawn by both SH-2s) | Links no Sega library (#81), so its sources can be read and measured from the implementation side |
| **SaturnRingLib** | Public since 04-2025, modern C++ | Runs on top of SGL |
| **SaturnSDK** | Build scripts for GCC sh2-elf | Used by the others |
| Iapetus, Pseudo Saturn | Abandoned | Worth reading |

**Gap:** no open SDK ships with a debugging emulator, MCP or modern asset tools, and the most used
ones depend on SGL.

## Decompilation and recompilation

- SH-2 → C++ recompilers, read for #53 on 26-11-2026 (the commits read: saturn-recomp a7dfd03, satrecomp
  94d5784, SaturnRecomp 26c9715):
  - **callumjenkins/saturn-recomp** (MIT; Virtual Hydlide, Deep Fear, X JAPAN Virtual Shock 001, Saturn
    Bomberman). Python tools: functions found by static recursive descent from seeds, with constant propagation
    for register calls and four switch forms (`recomp/discover.py`); one C++ function per entry
    (`recomp/emit.py`), the delay slot emitted inside its branch, literal pools read at translation time as
    constants unless marked volatile (`emit.py`, `_literal`). **No cycle counts**: interrupts are taken at safe
    points (back edges, calls, `ldc ...,sr`; README, "Sound"). No interpreter behind it: a call to an address
    that isn't an entry stops and is logged. Its runtime is its own, high level where it can be: HLE boot and
    BIOS services, the slave SH-2 as a coroutine, VDP1/VDP2 drawn in software; runs compared with Beetle Saturn
    (Mednafen). Its `sh2emu` interpreter is only the recompiler's oracle for isolated functions
    (`recomp/selftest.py`).
  - **tmcleroy/satrecomp** (GPL-3.0-only; no public port yet, shaped by one game). Blocks of up to 48
    instructions from a database recorded while the game runs (`tools/recomp.py`); code not recorded falls back
    to the interpreter, and every fallback is counted. Two ways to emit a block: **"exact", where every
    instruction is a call to the interpreter's own handler with the opcode as a constant** (Ymir's `sh2.cpp`
    included with `SATRECOMP_OPS_ONLY`; `runtime/block_ops.h`), followed by the run loop's checks (time slice
    used up, the PC not the next instruction's, an interrupt due), so a block stops exactly where the
    interpreter would and the machine stays cycle for cycle the interpreter's (`docs/VERIFYING.md`: `recomp`
    against Ymir untouched, a hash of work RAM, registers and picture every frame); and "native", where
    instructions become C statements (`tools/sh2emit.py`), literal pools read at run time, with nominal cycles
    and blocks run to their end, checked against the interpreter in the same free-running timing. Its own
    machine (`machine/`) models only what its games need, with the BIOS's services rewritten in C++.
  - **sonsegajp/SaturnRecomp** (no license file: all rights reserved). Runs games through an SH-2 interpreter
    with a fast path; the decoder and module analysis for ahead-of-time translation exist, "a complete public
    AOT emitter is not" (README). Real BIOS, LLE chips (VDP1, VDP2, SCSP, 68000, CD block).
- Decompilations: sotn-decomp (matching, covers the Saturn build), Sega Rally (names and notes, not
  rebuildable), Die Hard Arcade on ST-V (functional, port in progress), TGM2+ (another SH-2 board,
  matching, built with Hitachi SHC 5.0).
- **Gap:** every runtime is written by hand for the games it runs (HLE BIOS, a machine of its own, the
  slave as a coroutine), and the closest to a reference is a comparison with an emulator that isn't
  hardware-checked (Mednafen, Ymir). None runs on an LLE emulator checked against the console, with the
  real BIOS, which is what `emu/` is for: since 07-12-2026 as one of the references a port is measured
  against (#529), no longer its runtime (#55, closed).
- **zeranemesis/ctrnative** (MIT; Nintendo 3DS, read on 07-12-2026 at its README, `docs/PLAN-ZERO-EMULATION.md`
  and one of `tools/engine_overrides/`): 3DS games as native executables. **fearkov/3dsrecomp** translates the
  ARM code to C ahead of time, built into a DLL; the kernel and the system services are rewritten in C++ (HLE,
  no cycle count, fastmem); **zeranemesis/picanative** draws the PICA200 on WebGPU. 63 games in its regression
  suite (fixed step, screens compared with its own references). What it gives the recompiler out of the Saturn
  (taken as ideas in #54, #56-#60 and #528-#530; its code is for another CPU and GPU):
  - **The graphics library replaced natively:** 28 functions of Nintendo's `nn::gx` and `nw::lyt`, recognized
    by one signature per generation of the SDK, never an address of one game. What SGL is to #59.
  - **What is still emulated is counted, never hidden:** `PN_REG_STATS` counts the GPU command words the
    game's own code still writes; a game is done when only its markers are left.
  - **A/B with and without the native functions** (`tools/ab_natives.py`, byte for byte at a fixed step), and
    `CTRN_NO_NATIVES=n,m` to give them back to the game's code one by one and find the one that draws wrong.
  - **Scripted input** per span of frames (`CTRN_INPUT_SCRIPT`) and a fixed step where the game's time only
    advances when no thread can run.
  - **The user's ROM translated on the user's machine**, in the background, cached by title and code hash;
    shader pipelines built in the same pass, and at exit the count of those built during play (target zero).
    It asks for LLVM and Python installed.
  - **What the launcher finds that the translator can't see:** C++ constructors, jump tables, hand-written
    assembly calls.
  - **Per-game code where the generic layer stops:** `tools/engine_overrides/`, a C file per title with the
    game's addresses, for its 120/144 Hz mode.
  - Its references are its own earlier screens, which keep whatever bug they had: here the reference is the
    one the port's user chooses (#529).

## Emulation

- **Ymir** (C++, active, very accurate): debugger in progress (SH-2, stack analysis, VDP2
  priorities, memory dump). It may have a low-level CD block mode: to confirm.
- **Mednafen** (basic debugger), **Kronos / Yabause** (older, limited debugger).
- **Gap:** none can be driven from outside: no API, no MCP, no time travel, no automatic probes.
- **YabaSanshiro's VDP1 on compute shaders** (blog, 09-05-2026): for each HD pixel it works out the
  Saturn coordinate and tests whether it falls inside the VDP1's drawing cell. Another reading of how
  the VDP1 rasterises; like every emulator, a reference to compare against, not the judge.

## FPGA reimplementations (added 02-12-2026)

What they are good for here: a second reading of a chip where the manuals fall short, and **demos and
test programs** to check the native emulator's fidelity. They are other implementations, not the
console: what they show is measured against the hardware before it is believed.

- **Saturn_MiSTer** (srg320, Sergiy Dvodnenko): the MiSTer core, playable since 2022; in 05-2026 it was
  optimised because it barely fitted the DE10-Nano (98-99 % of its logic). Its HDL for the VDP1 and VDP2 is a
  cycle-level reading to compare with ours when ST-013-R3 or ST-058-R2 leave a behaviour open. Read
  05-12-2026: the work moved from srg320's repo (last push 10-2023) to MiSTer-devel's (last push 04-11-2026,
  also an ST-V build). **No licence** in either: no LICENSE and no notice in its own files, so it is read for
  facts and nothing of it is copied. **Its timings** were refined against "sstests", Celeriyacon's test
  programs, which are not public (Ymir uses them too), and srg320 himself denies the "100 % accurate" claim;
  but he also **measured the console with a logic analyser** (`Saturn_hw`, below). So a wait of the core is
  another emulator's number, and what moves the native is the capture it came from, read again here.
  - **Its CD block is low level**, which is what #9 needs: `rtl/Saturn/CD/` runs an SH-1 (`rtl/SH/SH7034`,
    SCI0 on, the other units off) on the CD block's own ROM, with the board around it. **The ROM is in the
    repo** (`rtl/cdb105.mif`, `cdb105m.mif`, `cdb106.mif`, `cdb106m.mif`, and `sh7034.mif` beside `CD.sv`:
    16384 words of 32 bits, the SH7034's 64 KB): Sega's code shipped without a licence, the same case as the
    ROM Ymir asks its user for: it never enters this repo, and the implementation side never reads it.
  - **`YGR019.sv` is a reading of the gate array between the SH-1, the host and the drive**, the part of the
    board no Sega manual describes from the SH-1's side. The host's command registers and the SH-1's reply
    registers are separate (the host writes CR1-CR4 and reads RR1-RR4; the SH-1 the other way round), HIRQ
    bits are set by the SH-1 writing ones and cleared by the host writing zeros, the data port goes through a
    six-word FIFO fed by the SH-1's DMA channel 1, the drive's sectors reach DMA channel 0 one 16-bit word at
    a time and raise an SH-1 interrupt after the sync and header, and the A-bus waits are fixed counts. Two
    registers answer constants with no explanation (one SH-1 register reads 0x0016, the MPEG card 0x006C) and
    the A-bus RQT pin is a TODO. A second reading to compare with what the spec side measures, not a source.
  - **The drive is emulated in software on the ARM side** (`Main_MiSTer`, `support/saturn/saturncdd.cpp`): the
    SH-1 and the drive swap 12-byte command and status frames over the SH-1's serial port with two handshake
    lines, and `saturn.h` names the command codes (seek, security-ring seek, TOC, stop, read, pause, scans) and
    the status codes (seek, data, audio, idle, open, no disc, security ring). Its seek delays are a formula
    tuned by games (more time on a track change, a hack for Road Rash), not a measurement.
- **Saturn_hw** (srg320, no licence, 2021-2026): his notes and **logic analyser captures of a console**, as
  screenshots with the sample count of every edge. `SCU/logs` (85 MHz, 2022): the SCU's accesses to the CD
  block's registers and data port, the SCSP's RAM and registers, the VDP1's and VDP2's VRAM and registers, the
  SCU's indirect and A-bus to B-bus DMA, with every bus strobe and wait. `DCC/logs` (85 MHz): LWRAM, ROM and
  SRAM reads, the slave SH-2's IRL at VBLANK in and out. `CDB/logs 40MHz` (2022): the CD block's side, the
  A-bus read by the CPU and by DMA with AWAIT, the data port and HIRQ registers word and long, DREQ0, IRQH,
  REG1A turning DREQ0 off, a data transfer to the host word by word, and the A-bus during Get TOC, Get File
  Info, Get Hardware Info and Get Then Delete Sector Data. Also `CDB/YGR.xlsx`, his map of the gate array from
  the SH-1's side (data port with a FIFO "depth 6-8 words", TRCTL, CDIRQL/U and masks, RR1-RR4, REG1A's data
  write enable, HIRQ set by ones, several bits `???`), and `SCU/B-Bus.xlsx`, `SCU/SCU DSP.xlsx`. They are
  someone else's measurements of the hardware: they can time the native once a capture of ours, or a
  probe on our console, agrees with one of them (the control). **`CDB/cdb105.asm` and `cdb105.inc` are the
  disassembly of Sega's firmware: spec side only; the implementation side never opens them.**
- **INRESET** (@tellmit611, a small Japanese electronics company): its product is **Mark 16**, a Mega
  Drive compatible console on a Tang Primer 25K (Gowin GW5A-25) with an RP2350 for the menu, SD and
  USB, cores taken from MDTang, Genesis_MiSTer, fx68k and jotego's; crowdfunding planned for the first
  half of 2027, source promised under the GPL. **Mark S**, "a console compatible with SEGA SATURN",
  is only in its future plans (read 02-12-2026): no chips, no status, no repository. Its posts carry
  Saturn test scenes (the high-resolution, high-load one with translucent sprites is #417); on what
  they ran is not stated. To watch: if Mark S comes out with its source, it is another VDP1/VDP2 in
  HDL, and its demos are test material.

## The CD block's SH-1 (added 05-12-2026, #9)

- **Sega-Saturn-CDB-Emulator** (LysergicWarp, BSD-3-Clause, created 03-11-2026, last change 30-11-2026): a
  C++20 library with a C API and no outside dependencies that runs the CD block's firmware on an emulated
  SH-1 board: the SH7034 from Renesas' manuals with all its on-chip modules (four DMA channels, five ITU
  channels, both SCIs, exceptions, illegal instructions), the interface chip, the buffer DRAM, the MPEG card,
  the drive link and a disc drive, state save and load, a Python harness and about 830 KB of sources and
  tests. Ships no firmware. Its instruction handlers come from MAME's SH core (BSD-3, `MAME-NOTICE.txt`). Its
  README says it is not cycle accurate (DRAM refresh and DMA transfers take no cycles, the drive's timing is
  a guess); its last commits count instruction cycles from the pipeline and the bus state controller. It is
  what #464 and #465 would build: reused, not redone, unless it falls short of the native's LLE.
- **Sega-Saturn-CDblock-Reverse-Engineering-Documentation** (same author, BSD-3-Clause, 27-09-2026 to
  27-11-2026): guides to Sega's CD block firmware and the MPEG card's SH-1 code keyed by ROM address, with
  Ghidra annotations. It describes Sega's code: **spec side only**, like the ROM itself. Read there, it can
  give `spec/` the CD block's behaviour, and our firmware (#466) is then written from `spec/` as SGL is.
- **The dumps**: four revisions are known, each a 64 KB mask ROM (CDB104, CDB105, CDB106 and YGR022, one chip
  with the interface chip, the SH-1 and a variant of the firmware, from board VA6 on); CDB104 was still
  undumped in 05-2021. jhl dumped CDB105 in 2016 with the SH-1 off the board; Waterfuell repeated it in
  08-2020 (`CDBdumper`): the daughterboard's test pads reach one of the SH-1's serial ports, the SH-1 is
  started without its ROM, a dumper is loaded into its RAM over the serial line and the ROM is switched back
  on. Hecato wrote a Windows SH-1 debugger for the dumps in 2020. No software-only dump from the SH-2's side
  is known; the only known way to run code on the SH-1 without touching the board is the MPEG card's.
  (SegaXtreme, "Saturn CD Block ROM dumped again", 2020-2021.)
- **A block diagram of the CD block's gate array** (Sebas, 05-12-2026; //? the document it comes from is not
  named yet, and #465 cites it only once it is): the host's command registers 0-3 and response registers 0-3
  are separate, as MiSTer's reading has them; the host IRQ is HIRQREQ and HIRQMSK; the SH-1 gets two IRQs,
  IRQ1 from the upper CD IRQ request and mask and IRQ2 from the lower; a 4 Mbit DRAM (512 KB) on the SH-1's
  bus; the drive's signal processor is a Hitachi HD49232, whose CD-ROM data passes through the chip's sync
  detection, descrambler, EDC check and subcode separation, and its CD-DA through a multiplexer to the host's
  audio; one FIFO between the SH data bus and the A-bus, with a counter for each side; the MPEG card hangs off
  a buffered copy of the SH data bus.

## Hardware

- **ODEs:** Rhea/Phoebe (2015), Fenrir, MODE and Satiator (2020), **SAROO** (2023). SAROO is the
  only open one (tpunix, fork deadpahn/SAROO-FW) and the cheapest, but with the worst compatibility,
  and each firmware breaks games because it has no regression tests.
- **SAROO, the whole of it** (tpunix/SAROO, read 23-11-2026): GPL-3.0 (the notice is from 08-11-2026),
  last change 08-11-2026, releases up to v0.9 (12-02-2026). It holds everything: the board (`HW/`,
  Altium Designer 14: schematics, PCB and PDFs; v1.2, v1.1 in `old/`), the FPGA (`FPGA/`, Quartus 14,
  an EP4CE6 that is the CD block's bus interface), the MCU firmware (`Firm_MCU/`, Keil MDK5, an
  STM32H750 at 400 MHz that answers the CD block's commands from the SD card), the SH-2 side's menu
  and loader (`Firm_Saturn/`) and tools. It sits in the cartridge slot, replaces the console's CD
  block and is also a 1 MB / 4 MB RAM cart. `doc/SAROO技术点滴.txt` has the card's registers (ID
  0x5253 "SR" at 0x25807000, the STM32 side at 0x60000000), the A-bus timing it measured and the SDRAM
  map. **`Firm_Saturn/sega/` holds Sega's IP.BIN pieces** (`sys_sec.bin`, the area codes,
  `sys_init.bin`): Sega material, which never enters this repo; the rest is tpunix's own.
  - **Multi-sector reads, checked in the code** (the claim came from a tweet, 21-11-2026): the
    FPGA's FIFO is 2048 words of 16 bits (`FPGA/cdcfifo.v`, two 2048-byte sectors, underflow
    checking on); `trans_start` loads one sector and `trans_handle`, on the FIFO's interrupt, the
    next (`Firm_MCU/Saturn/saturn_cdc.c`), so a Get Then Delete Sector Data (0x63) of N sectors
    depends on the MCU keeping ahead of the SH-2's reads; End Data Transfer (0x06) deletes all N
    sectors asked for, read or not. SAROO's own `cdc_read_sector` (`Firm_Saturn/cdblock.c`) asks
    0x63 for one sector at a time. That the SH-2 outruns the MCU is not measured: it waits for the
    board.
- **Wi-Fi:** the **Fenrir carries an ESP32** and, in beta, boots games from a network share (2.4 GHz
  only, connection problems).
- **Dev carts:** Antime's USB cart (open, andersm/usbcart, unchanged since 2020) and the Pseudo
  Saturn Kai one (discontinued). **None with Wi-Fi.** libyaul has a USB cart driver.
- **The PC side of the carts:** **libssusb** (MIT, last change 16-03-2023) drives the USB cart and
  the DataLink (two revisions, red at 375000 baud and green at 288000), both FTDI 0403:6001 through
  libftdi1; **ssshell** (MIT, 12-11-2023) is a shell on top: upload, download, exec. Built with
  meson, which reads the version with `cat`. Where the DataLink plugs into the console: not found
  yet. Reused for our link (#92).
- **NetLink:** played online today with the **original modem** plus a tunnel on a PC or DreamPi.
  SAROO can't be used with it because both need the cartridge port.
- **Link cable over the network:** found nothing.
- **Rear communication port:** used by the Japanese Taisen Cable (HSS-0107) and the third-party
  Saturn System Link. Jo Engine added serial link cable support in 10-2025, including Saturn ↔ PC.
  No published pinout found.
- **Gap:** an open cartridge that combines ODE + Wi-Fi dev link + **NetLink modem emulation**
  (without the scarce modem), and the link cable over the network.
- The Saturn is a 5 V system and the ESP32 is not 5 V tolerant: level shifters.

### The cartridge connector (added 25-12-2026, #1061)

Read from other people's schematics, none of it measured on a console. 67 rows, A towards the console's rear (so says
ConsoleMods' pinout, https://consolemods.org/wiki/Saturn:Connector_Pinouts, seen only through a search engine's summary):

| Row | A (rear) | B (front) | Row | A | B | Row | A | B |
|---|---|---|---|---|---|---|---|---|
| 1 | VCC | VCC | 24 | EXON | MPEGON | 47 | ACS0 | ARD |
| 2 | VCC | VCC | 25 | EXLAT | EXSL | 48 | ACS2 | ACS1 |
| 3 | SYSRES | SSEL | 26 | HSYNC | VSYNC | 49 | AWR0 | AWR1 |
| 4 | ISD | DSD | 27 | VCC | VCC | 50 | AFC0 | AFC1 |
| 5 | IBCK | DBCK | 28 | DOTCLK | EXSYNC | 51 | ATIM0 | ATIM1 |
| 6 | ILRCK | DLRCLK | 29 | GND | GND | 52 | ATIM2 | AWAIT |
| 7 | SCSPCLK | GND | 30 | CRTG0 | CRTG1 | 53 | AAS | AIRQ |
| 8 | GND | GND | 31 | AA25 | AA24 | 54 | GND | GND |
| 9 | EXBG0 | EXBG1 | 32 | AA23 | AA22 | 55 | AD0 | AD7 |
| 10 | EXBG2 | EXBG3 | 33 | AA21 | AA20 | 56 | AD1 | AD6 |
| 11 | EXBG4 | EXBG5 | 34 | AA19 | AA18 | 57 | AD2 | AD5 |
| 12 | EXBG6 | EXBG7 | 35 | AA17 | AA16 | 58 | AD3 | AD4 |
| 13 | GND | GND | 36 | GND | GND | 59 | GND | GND |
| 14 | EXBG8 | EXBG9 | 37 | AA15 | AA14 | 60 | AD8 | AD15 |
| 15 | EXBG10 | EXBG11 | 38 | AA12 | AA7 | 61 | AD9 | AD14 |
| 16 | EXBG12 | EXBG13 | 39 | AA13 | AA6 | 62 | AD10 | AD13 |
| 17 | EXBG14 | EXBG15 | 40 | AA8 | AA5 | 63 | AD11 | AD12 |
| 18 | GND | GND | 41 | GND | GND | 64 | GND | GND |
| 19 | EXBG16 | EXBG17 | 42 | AA9 | AA4 | 65 | GND | GND |
| 20 | EXBG18 | EXBG19 | 43 | AA11 | AA3 | 66 | COPRES | MCLK |
| 21 | EXBG20 | EXBG21 | 44 | AA10 | AA2 | 67 | VCC | VCC |
| 22 | EXBG22 | EXBG23 | 45 | AA1 | AA0 |  |  |  |
| 23 | GND | GND | 46 | GND | GND |  |  |  |

- **Sources:** the connector of two open cartridges, wasca (`board/wasca.lib`) and Antime's USB cart
  (`usbcart-kicad/usbcart-cache.lib`), and of RGBeter's reproduction of the VA0.5 main board. The three agree on every
  pin but the address lines, where the USB cart counts one less (its AA0 is the others' AA1); the table takes the
  other two's. The two cartridges' names are the same down to the odd ones, so one may come from the other. The
  reproduction was traced from a real board, but its inner layers were deduced and its author hasn't built it.
- **rockin-b's pinout counts the other way** (its pin is 67 minus the row) and leaves rows 7 to 28 almost unnamed.
- **The external screen (EXBG):** on the VA0.5, EXBG0-23 go from the slot to the VDP2's pins 48-73 and to the CD
  board's connector, where the Video CD card's red, green and blue are bits 0-7, 8-15 and 16-23: both can't drive them
  at once. The VDP2 takes them in NBG1's place with EXTEN's EXBGEN (ST-058-R2 pp. 19-21, Table 2.2).
- **Directions, at the VDP2** (the PAL service manual's pin list): in, EXBG0-23 (outputs in its test mode), EXON (the
  external data's display timing), EXLAT (the HV counter's latch) and EXSYNC; out, DOTCLK (through a buffer on the
  VA0.5), HSYNC, VSYNC and EXSL (external video select). So a cartridge gets the clock and the syncs it needs to follow
  the picture. `//?` EXON's polarity: the VA0.5's drawing has it active low at the slot and active high at the VDP2.
- **Audio:** ISD, IBCK and ILRCK go in; SSEL low puts them in the place of the CD's digital audio (a 74HC157 on the
  VA0.5). DSD, DBCK and DLRCLK are the SCSP's output on its way to the DAC.
- **What no source shows:** a way for the cartridge to take the bus. The SAROO's FPGA takes the address as an input only.
- The SAROO's FPGA has no video line (`FPGA/SSMaster.v`): it can't try the external screen.

## libyaul inside

| layer | what's there | lines of C |
|---|---|---|
| CPU and SMPC | SH-2, interrupts, slave CPU, peripherals (multitap) | ~6,900 |
| VDP1, VDP2 and SCSP | VDP1, full VDP2 (cells, bitmaps, rotation, CRAM, TV modes) and SCSP | ~7,500 |
| A-Bus | CD block, RAM carts, flash, Action Replay, USB cart | ~3,000 |
| kernel | boot, memory, DMA queue, callbacks, debug output, CDFS | ~5,700 |
| gamemath | fixed point, matrices, color | ~5,100 |
| **libmic3d** | 3D: camera, perspective, Z sort, lights, Gouraud | ~2,400, **with parts marked "Not yet implemented"** |
| libfiber, libmenu, libtga, libbcl | cooperative threads, menus, TGA, compression | small |
| tools | make-iso, make-cue, make-ip, satconv, bin2o | |

**Sound: almost nothing.** The SCSP is 43 lines, init only. No 68k driver, no sequences, no PCM.

## SGL and SBL against libyaul

**SGL**

| module | what it does | in libyaul |
|---|---|---|
| system (`slInitSystem`, `slSynch`) | boot, frame sync | covered |
| events and tasks (`slInitEvent`, `slSetEvent`) | per-frame event list, work memory | **missing** (libfiber is close) |
| math (`slSin`, `slPushMatrix`, `slTranslate`) | fixed point and matrix stack | gamemath; the SGL-shaped stack is missing |
| 3D (`slPutPolygon`, `slLight`, `slPerspective`, `slWindow`) | transform, light, clip, sort, on both SH-2 | mic3d, half done |
| 2D sprites (`slDispSprite`, `slPutSprite`) | sprites into the VDP1 list | raw VDP1; **layer missing** |
| scroll (`slScrPosNbg0`, `slBitMapNbg1`, rotation) | high-level VDP2 backgrounds | raw VDP2; **layer missing** |
| slave (`slSlaveFunc`) | work to the second SH-2 | covered |
| DMA, peripherals | copies, pads | covered |
| sound (`slSndSeqPlay`, `slPCMOn`, `slBGMOn`) | API over the 68k driver | **all missing** |

**SBL**

| module | what it does | in libyaul |
|---|---|---|
| GFS / CDC | CD file system / CD block commands | CDFS / covered |
| **STM** | streaming from the CD | **missing** |
| **MPG, CPK** | MPEG (with the card) and Cinepak | **missing** |
| SCL, SPR | scroll and sprites | partial |
| PER, INT, TIM, DMA, CSH, BUP | peripherals, interrupts, timers, DMA, cache, backup | covered |
| **SND + `SDDRVS.TSK`** | the 68k driver (Sega's binary on the disc) | **all missing** |

## The documentation of docs.xbox.com, and ours (added 26-12-2026, #440)

What Microsoft gives for making an Xbox game, read on 03-12-2026 (the site's organization) and on 26-12-2026 (the pages
under "Sources", with no account), and where each thing is here. It is the measure #440 asks for.

### What is there

- **The organization.** Four areas and the online services apart: how to start, paths by platform and by where a game
  comes from, building it, and publishing it. A page has numbered steps, tables, commands to copy and callouts, and ends
  with the pages that follow from it. Each page is also a plain Markdown file, and `llms.txt` lists them all, one link a
  line and no description, thousands of them.
- **Starting.** The first page is about access: an account, an agreement, the studio's data, the devkits. The first
  title's guide then goes from a template to a program running on the devkit: it builds the template before touching it,
  so that a fault of the installation shows alone, and closes with a table of common problems.
- **Porting.** An index by where the game comes from (another store, another console, the generation before), a guide in
  steps for the older kit, and tables from the other platform's calls to theirs.
- **The glossary.** Some thirty words in five tables, a definition each.
- **The samples.** A repository apart by subject, also installed with the kit.
- **The tools**, each with its page: the packager, the comparison of two packages, the submission validator, the console's
  manager, its picture inside the debugger, the profiler, the audio encoders.
- **From new to shipped.** A map of the files is made from the game's folder, one command packs it, and the validator runs
  by itself at the end. The package is installed on a devkit, uploaded, sent to certification against published
  requirements, and released. An update is made against the package before, with a report of what changed and how much a
  player downloads, and is tried over an installed copy.
- **The validator** is what `janus release` is closest to. Its page has an entry for each check: what it looks for, how
  bad it is, the message as the log has it and what to do. It can run alone before the package is made, writes a log a
  program can read, and gives one result at the end.

What was taken for ours: one command with the checks inside it, a check's page with what to do when it fails, the checks
run alone on any disc (`--disc`), and an index of the site with a line for each page. What was not: severities. A disc
starts or it doesn't, so a requirement here has a source or isn't one.

### The gap table

"Is" is a path of this repository. `#N` is an open issue. "None" says why nothing is missing.

| Microsoft gives | ours |
| --- | --- |
| an index a program can read | is: `llms.txt`, written beside the site by `sdk/docs/build.py` |
| the site without a network | is: `sdk/docs/build.py`, or the build's `janus_docs` target (`sdk/CMakeLists.txt`) |
| the site on the network | is, not published yet: `.github/workflows/docs.yml` has the job; it waits for the repository's Pages to be turned on |
| access, accounts, devkits | none: there is nothing to ask for. A console and a SAROO, `sdk/GETTING_STARTED.md` step 5 |
| install and first title | is: `sdk/GETTING_STARTED.md` |
| the first title followed from a clean machine | #901; the steps are below |
| the same build in a container | #30 |
| project templates | is: `sdk/template`, `sdk/template-2d`, by `janus new` |
| porting, by where a game comes from | is: `sdk/docs/guides/porting.md` (from SGL), `sdk/template/.claude/skills/janus/reference/porting.md` (from libyaul and others) |
| a real game's port as the example | #24 |
| a guide for each part of the kit | is: `sdk/docs/MANUAL.md` |
| the hardware's manual | #21; meanwhile `sdk/template/.claude/skills/janus/reference/hardware.md` |
| the reference of every function, with an example | is: the site, from the headers; `sdk/docs/build.py --check` counts them |
| the examples built | is: `sdk/tests/doc_examples.py` |
| samples | is: `sdk/samples` |
| a page for each sample | proposed: three of them have a README, the others are described in `sdk/README.md` |
| glossary | is: `sdk/docs/guides/glossary.md` |
| release notes by version | is: `CHANGELOG.md`, `docs/releases` |
| moving a project to a newer kit | is: `janus migrate` (`tools/README.md`) |
| the packager | is: `tools/disc` (satdisc), called by `saturn_add_disc` (`sdk/cmake/saturn.cmake`) |
| the validator and its page | is: `tools/janus/release.c`, `sdk/docs/guides/release.md` |
| the comparison of two packages, an update's size | none: a disc isn't updated. What a build takes of each memory is `sdk/tests/size_report.py` |
| the program tried on a devkit before it ships | is, in the emulator: `janus check`, `janus release`. On the console: `sdk/GETTING_STARTED.md` step 5; from the PC over a cable, #92 |
| the console's manager | #92, #28 |
| the debugger on the console | #91, #900 |
| the console's picture beside the debugger | is, of the emulator: `janus run --window`, and the MCP's `screenshot` (`sdk/template/.claude/skills/janus/reference/debugging.md`) |
| the profiler | is: `sdk/tests/profile_zones.py` and "Profiling zones" in `sdk/README.md`; on the console, #712 |
| the frame's time on the screen | is: `sdk/janus/libmeter`; on the console, #29 |
| audio and video encoders | is: `tools/asset`, `tools/video` |
| a model's editor | #1049 |
| network capture | none until there is a network: #47 |
| editor support | is: `sdk/vscode`, `sdk/template/.vscode` |
| certification | none: nobody certifies a disc. The list of `janus release` is the hardware's |
| publishing, store, sandboxes | none: a disc is given as files. `janus release` writes them with their sums |

### From a clean machine to a release, for a person to follow

Not run: it needs a person, a machine of each system with nothing installed, and a console. `sdk/GETTING_STARTED.md`, "From a
clean machine", has what was measured up to `janus check` with 0.1.0. The run is #901's. On Windows 11, Ubuntu 24.04 and macOS
(Intel, and Apple silicon if there is one):

1. Write down the machine, the system's version and the package's name and sum. Start a clock.
2. Open the release's page, download the package of that system, and follow `sdk/GETTING_STARTED.md` from its step 1 with
   nothing else open. Note the time at the end of each step.
3. At step 4, `janus check` has to say PASS.
4. Change the text of `main.c`, look at `build/check/frame.png` and take it with `janus check --accept`.
5. Follow `sdk/docs/guides/release.md` from its start to a `release` folder.
6. Copy the folder in `saroo/ISO` to the card, start the console with it, and take a photo of the menu and of the program.
7. Note each place where the page was not enough, or another page or a person was needed. Each one is an issue.

Pass: the program of step 6 is the one of step 4, and nothing but the pages was used.

**Sources** (docs.xbox.com, read 26-12-2026): `/llms.txt`, `/home/onboarding.md`, `/home/glossary.md`, `/home/setup-install/samples.md`,
`/home/build-first-title/first-console-title-walkthrough.md`, `/home/build-first-title/porting-guides.md`,
`/build/core-features/common/packaging/overviews/packaging-getting-started-for-console.md`,
`/build/core-features/common/packaging/subval/submissionvalidator.md` and `submissionvalidator-tests.md`,
`/build/core-features/common/packaging/packaging-testing-updates.md`,
`/publishing/game-publishing/tutorial-xbox-managed/how-to-certify-a-game.md`. The console's manager, the picture in the debugger and the
profiler are from the reading of 03-12-2026 in #440.

## Sources

- libyaul: https://github.com/yaul-org/libyaul
- libyaul-examples: https://github.com/yaul-org/libyaul-examples — fork: https://github.com/cheviman/libyaul-examples
- libyaul-gdbstub: https://github.com/yaul-org/libyaul-gdbstub — fork: https://github.com/cheviman/libyaul-gdbstub
- libssusb: https://github.com/yaul-org/libssusb — fork: https://github.com/cheviman/libssusb
- ssshell: https://github.com/yaul-org/ssshell — fork: https://github.com/cheviman/ssshell
- libgimbal: https://github.com/gyrovorbis/libgimbal — fork: https://github.com/cheviman/libgimbal
- sh4zam: https://github.com/gyrovorbis/sh4zam — fork: https://github.com/cheviman/sh4zam
- Jo Engine: https://jo-engine.org/ — serial cable: https://www.segasaturnshiro.com/2025/10/17/serial-link-cable-support-added-to-joengine/
- SaturnRingLib: https://www.segasaturnshiro.com/2025/04/01/saturn-ring-library-releases-to-the-public/
- SaturnSDK GCC: https://relatedrepos.com/gh/SaturnSDK/Saturn-SDK-GCC-SH2
- saturn-recomp: https://github.com/callumjenkins/saturn-recomp
- satrecomp: https://github.com/tmcleroy/satrecomp
- SaturnRecomp: https://github.com/sonsegajp/SaturnRecomp
- ctrnative: https://github.com/zeranemesis/ctrnative — 3dsrecomp: https://github.com/fearkov/3dsrecomp —
  picanative: https://github.com/zeranemesis/picanative
- segarally-decomp: https://github.com/indieindie7/segarally-decomp
- diehard-stv-decomp: https://github.com/dnb4ever/diehard-stv-decomp
- tgm2p-decomp: https://github.com/masonc15/tgm2p-decomp
- Ymir: https://emulation.gametechwiki.com/index.php/Ymir
- YabaSanshiro's VDP1 on compute shaders: https://www.yabasanshiro.com/blog/2026-05-09_vdp1_emulation_with_compute_shader
- Saturn_MiSTer: https://github.com/MiSTer-devel/Saturn_MiSTer (current; the old one https://github.com/srg320/Saturn_MiSTer), its drive https://github.com/MiSTer-devel/Main_MiSTer/tree/master/support/saturn — the tests: https://www.segasaturnshiro.com/2025/11/14/tests-continue-to-pay-dividends-for-saturn-mister-core-development/ — optimisations of 05-2026: https://www.segasaturnshiro.com/2026/05/08/saturn-mister-core-optimizations-overcome-chock-full-fpga/
- Saturn_hw (logic analyser captures): https://github.com/srg320/Saturn_hw
- Sega-Saturn-CDB-Emulator: https://github.com/LysergicWarp/Sega-Saturn-CDB-Emulator — its firmware guides: https://github.com/LysergicWarp/Sega-Saturn-CDblock-Reverse-Engineering-Documentation
- The CD block dumps: https://segaxtreme.net/threads/saturn-cd-block-rom-dumped-again.24610/ and https://assemblergames.org/viewtopic.php?t=40344
- INRESET (Mark 16, Mark S planned): https://ninjaops001.github.io/inreset/en/index.html — https://x.com/tellmit611
- SAROO: https://github.com/tpunix/SAROO (board, FPGA and both firmwares, GPL-3.0)
- SAROO-FW: https://github.com/deadpahn/SAROO-FW — review: https://www.timeextension.com/reviews/saroo-a-usd60-sega-saturn-flash-cart-thats-worth-every-penny
- ODE comparisons: https://retrorgb.com/sega-saturn-ode-comparison.html and https://www.segasaturnshiro.com/2025/06/17/sega-saturn-ode-comparison-chart
- Fenrir over Wi-Fi: https://www.segasaturnshiro.com/2025/03/13/fenrir-game-streaming-via-wifi-smb-beta-fw/
- wasca: https://github.com/hitomi2500/wasca/
- Antime's USB cart: https://antime.kapsi.fi/sega/usbcart/usbcart.html — its schematics: https://github.com/andersm/usbcart
- The cartridge connector (#1061): VA0.5 main board reproduction https://github.com/RGBeter/Sega_Saturn_VA0.5_Reproduction —
  PAL service manual https://archive.org/details/Sega_Saturn_PAL_Service_Manual_13-1_1995_e — rockin-b's pinout
  http://www.rockin-b.de/saturn/cartridgeport/SATURN-CartridgePort.htm
- Pseudo Saturn Kai: https://ppcenter.webou.net/pskai/howto
- NetLink tunnel: https://www.segasaturnshiro.com/2022/05/26/saturn-netlink-tunnels-its-way-online/ and https://segasaturnshiro.com/saturn-community-projects/online-play
- Taisen Cable: https://chromagi.com/sega/ss/hss-0107/ — Saturn System Link: https://chromagi.com/sega/ss/satlink01/
- Sega's manuals, translated: https://www.infochunk.com/saturn/segahtml_en/
- The Action Replay and its Comms Link card (#205), Charles MacDonald's hardware notes: "EMS Action Replay Plus
  notes" (the cartridge's memory map, the link's three registers, the table of the card's two flags by access,
  the firmware's exchange routine) http://dreamjam.co.uk/emuviews/txt/satar.txt and "Comms Link hardware notes"
  (the handshake with STB and ACK) http://dreamjam.co.uk/emuviews/txt/comlink.txt. They may not be
  redistributed: only what they say, in our words, is in the repository. The same link from the Saturn's side
  in code: iapetus's `src/ar/commlink.c` https://github.com/cyberwarriorx/iapetus
