# Decisions in force and dead hypotheses

The frame of the project. The work itself lives in the repository's GitHub issues.

## Decisions in force

- **MIT license**, same as libyaul and Jo Engine. **Except `emu/`: GPL v2 or later** (Sebas,
  16-11-2026), because it ports htmlsaturn, which carries GPL code from EstyJS, Yabause and
  Mednafen. The emulator is a separate program; the SDK, tools and games stay MIT.
- **English** in the repository; conversation with Sebas in Spanish.
- **The work is tracked in GitHub issues**, by milestone; every commit names its issue.
- **The clean room is local**: only the reviewed `spec/` enters the repo (`cleanroom.md`).
- **libyaul is the base**: what it covers is not redone.
- **Janus is libyaul renamed** (Sebas, 18-11-2026: "renombraria todo lo que es *yaul por *janus asi
  ya tomamos posesion y sabemos que lo vamos a modificar"), and still the base above. `sdk/janus` is
  libyaul's tree at 6012f79 with every yaul renamed to janus, written by `sdk/rebrand.py`; it keeps
  libyaul's LICENSE, AUTHORS and CONTRIBUTORS, and its README gives libyaul the credit. Two things
  are not copied: the IP.BIN's security and area codes, which still come from the libyaul submodule
  (below), and satconv, which is GPLv3. The price is that upstream fixes no longer arrive with a
  submodule bump: the script runs on the newer libyaul and the diff is applied by hand. Measured:
  hello's A.BIN and IP.BIN came out identical byte for byte. The toolchain recipe went the same way:
  `sdk/toolchain/janus-build-scripts` is libyaul-build-scripts renamed, and both toolchains were
  rebuilt from it.
- **The emulator is LLE**, and htmlsaturn (JS) is the reference for the native port.
- **A model may annotate the emulator's events, never touch the emulated state**, and its queries
  stay off the clock path.
- **Windows, Linux and macOS** from day one.
- **C and C++ with GCC.** LLVM has no SuperH backend, so Rust and Zig don't target the Saturn
  directly. Modern C++ is fine, without exceptions or RTTI, **in the code that runs on the
  Saturn** (SDK, games). The emulator is a host program and keeps the exceptions where htmlsaturn
  throws them (the 68000 address/bus error and the double bus fault), so the port stays line for
  line (Sebas, 17-11-2026).
- **The emulator runs the VDPs in line, without htmlsaturn's workers** (Sebas, 17-11-2026): the
  workers only take the VDPs off the browser's page thread, and the reference for the frame and
  state hashes is `headless.mjs`, which runs without them. A native drawing thread, if it is ever
  needed, is designed in C++ and keeps the frames deterministic.
- **The SDK starts now, in parallel with the emulator** (Sebas, 17-11-2026: "Arrancar el SDK ya").
  It replaces the decision of the same day, "the emulator first, up to a milestone; then the
  library". The emulator keeps that milestone: the 68000 differential test at 100%; the BIOS and
  Sega Rally, X-Men and Sonic 3D identical to htmlsaturn's headless frame by frame for the frames
  measured; and the native emulator writing the image of a game frame (PNG) that matches the JS
  one. Until it reaches it, the SDK's samples are checked on htmlsaturn's headless, which already
  boots a disc image and writes the frame's image; from then on, on the native emulator. Each
  library milestone is also checked on Mednafen and on the console, because the emulators inherit
  htmlsaturn's bugs.
- **The SDK's codename is Janus** (Sebas, 17-11-2026: "la ai y el esfuerzo humano para realizar lo
  mismo"). Saturn's moon Janus shares its orbit with Epimetheus and every four years they swap
  places: two sides, the AI and the human effort, on the same orbit toward the same result. The god
  Janus kept the doors and looked both ways, and an SDK is the door to the hardware. Names already
  taken in the Saturn scene were left out: Ymir and Kronos (emulators), Titan (the ST-V board), the
  ring (SRL, Saturn Ring Library). The name is the SDK's, not the console's: `sdk/`,
  `saturn_add_disc` and the `SATURN_*` options keep naming the Saturn.
- **The IP.BIN's security code and area codes come from libyaul as they are** (Sebas, 17-11-2026).
  The BIOS checks them byte for byte when it boots a disc, so there is nothing to reimplement: it is
  interoperability. Janus's `ip.sx` pulls them in from the libyaul submodule (`LIBYAUL_IP_DIR`); this
  repository never copies them, and the implementation side of the clean room never opens them.
- **The disc's region is `IP_AREAS`, and the build writes one area code per symbol, in the field's order**
  (25-11-2026, #39). Measured with the BIOS on the native emulator (the BIOS is the console's own code; the
  emulator gives it the area from the dump: Japan for the JP dumps, North America or Europe PAL for the US/EU one):
  17 IP.BINs built from the stdio disc that differ only in the areas field and in which of libyaul's four area
  codes they carry (chosen by file name, never opened), on JP 1.00, JP 1.01, US 1.01a and EUR, 68 runs. All of
  them fit one rule: **a console boots the disc when the field holds its symbol and its area code is among the
  first N area codes, N the field's symbols; the order doesn't matter.** Field `U` with the four codes (j, t, u, e)
  booted nowhere, the US console included (u is the third code): that is what `IP_AREAS U` built before, as
  `make-ip` copied ip.sx's four lines whatever the field said. `JTUBKAEL` with only j: J only. `J` with only u:
  nowhere. `JUE` with e, u, j: all three. `UJ` with j, u or u, j: J and US. So `saturn_make_ip.cmake` and
  `make-ip` write one code per symbol, in the field's order, which for `JTUBKAEL` is ip.sx's four, byte for byte;
  they refuse an unknown symbol, one named twice, and a field with no symbol that has a code (with none, the disc
  booted on none of the consoles measured). libyaul has codes for J, T, U and E and none for B, K, A or L. //? T,
  B, K, A and L are not measured: the emulator can't be one of those consoles. //? The console itself is not
  measured (#1-#3). The symbols are libyaul's default field's.
- **An installed Janus takes libyaul's install layout** (18-11-2026, #31): `sh2eb-elf/lib` and
  `include`, `share/janus/ip`, `share/janus/cmake`, `share/janus/template` and `bin`, with the
  toolchain's folder as the prefix, as libyaul installs itself into it (`JANUS_PREFIX`). The install
  copies the IP.BIN's blobs from the libyaul submodule into `share/janus/ip`, as libyaul's install
  does: the repository still never holds them. Where a machine's Janus is goes in the project's
  `CMakeUserPresets.json`, which `janus new` writes and git ignores, not in an environment variable
  nor in a committed file.
- **clangd parses Janus's code as i386 with a 64-bit long double** (18-11-2026, #32), the closest of
  clang's targets to sh2eb-elf-gcc, measured against GCC 14.3.0 with `janus.specs`. Of ten 32-bit
  targets (i386, mips, arm and armeb, m68k, powerpc, sparc, lanai, riscv32), only i386 aligns
  `long long` and `double` to 4 as the SH-2 does: every other one aligns them to 8, which changes the
  size of any struct holding one (`struct { char c; long long x; }` is 12 bytes on the SH-2, 16 there),
  and no macro can fix that. With `-mlong-double-64`, i386 matches every size and alignment measured.
  What still differs is set in `janus-clangd.h`: the byte order, `int32_t`/`uint32_t` and the least
  types (`long` on the SH, `int` on i386), the fast 8- and 16-bit types (`int`), `wint_t`, and the
  SH-2's own macros in place of i386's. `wchar_t` and `char32_t` stay `int` (same size): clang types
  `L""` and `U""` literals itself, and another type would make every wide string a mismatch. libyaul
  had already picked i386 (`-m32` in its compile database); `long double` and the macros were what it
  missed.
- **memb_free refuses a block inside a run that is not its first** (Sebas, 19-11-2026, #87): it returns
  -1 and changes nothing, as for an address outside the pool, instead of freeing the whole run from its
  head, which would hide the caller's mistake. Either choice needed the refs to change: libyaul writes
  the run's length into every block of a run, so with two adjacent runs of the same length a block
  inside one reads exactly like a head. Now only the head holds the length and the blocks after it hold
  `MEMB_REF_TAIL`; `memb_alloc` only asks whether a ref is 0, so it is unaffected.
- **The implementation side reads Sega's hardware manuals for hardware facts** (Sebas, 18-11-2026,
  #36: "para saber las macros, rompela"). The SMPC User's Manual (ST-169-R1) and Sega's peripheral
  bulletins (Sattechs) were read to get the controller ports' IDs, byte layouts and INTBACK timing; only
  the values, in our own words and with the table they come from, enter the repository. SGL and SBL stay
  on the spec side, and a session that read these manuals does not write their layer (#18).
  Extended on 21-11-2026 (Sebas: "si, autorizalo"): the VDP1 (ST-013-R3) and VDP2 (ST-058-R2) manuals
  too, so each constant names the page and table it comes from (#119's `rules.py` named only the manual,
  because the read was refused while CLAUDE.md still said "never").
- **The first port is OutRunners.**
- **The circle closes with static recompilation, both ways** (Sebas, 17-11-2026, `recomp.md`).
  **Into the Saturn**, porting a game doesn't require decompiling it first: a generic tool
  recompiles its binary for the SH-2, and decompiling is the optional layer of improvements;
  OutRunners is the special case, decompiled and ported by hand. **Out of the Saturn**, a
  pseudo-automatic recompiler for fast ports, on a native runtime of its own (since 07-12-2026, the
  entry "The recompiler out of the Saturn is pseudo-automatic"; until then only the SH-2 was translated
  and the rest of the machine was `emu/`'s core). The repository never holds a game's code or data: the
  tools run on the user's own ROM or disc image, with the user's BIOS.
- **Designing a board is the last stage** (Sebas, 16-11-2026): our Wi-Fi cartridge, the NetLink
  modem emulation and the link cable adapter wait until the software is done. Until then the
  console is reached with what can be bought or wired: the USB serial cable to the rear port and a
  dev firmware for the SAROO.
- **satasset's palette formats keep the picture's rows in order** (21-11-2026, #83). `pal4` and `pal8`
  give index 0, the transparent code, to every pixel under alpha 128, and number the opaque colours from
  1 in the order they first appear, after reducing them to RGB1555: two 8-bit colours with the same word
  share an index, and a PNG's own palette order is not kept. pal4 holds two pixels a byte, the left one in
  the high nibble, as the VDP2 reads it (htmlsaturn's `_fetchPixelCell`); the palette is always the whole
  bank, 16 or 256 words. Rows in order are what a VDP1 character and a VDP2 bitmap take, and an
  8-pixel-wide picture's rows are already a column of cells; cutting a wider picture into cells is #129's
  tile set.
- **The 68000's toolchain is `m68k-elf`** (21-11-2026, #104). libyaul's `janus.env.in` said
  `m68keb-elf`, #19 said `m68k-elf`: GNU's `config.sub` (binutils 2.44's and GCC 14.3.0's, the
  versions it is built with) rejects the first, "machine 'm68keb-unknown' not recognized", and takes
  the second as `m68k-unknown-elf` (crosstool-ng's `CT_OMIT_TARGET_VENDOR` drops the vendor, as for
  `sh2eb-elf`). The m68k has one byte order, big endian, so there is no `eb` to say. `janus.env.in`
  says `m68k-elf` now. Its configurations (`configs/m68k-elf`) are the `sh2eb-elf` ones with the same
  GCC 14.3.0 and binutils 2.44, and four changes: the 68000 (`CT_ARCH_CPU="68000"`, GCC's
  `--with-cpu`), no multilib (the 68EC000 is the only CPU it compiles for; multilib would build libgcc
  for every 68k and ColdFire), C only (the sound driver is C and assembly, #106; C++ comes when a 68k
  program needs it) and no gdb (nothing asked for it yet; it is also the piece of the Windows build
  that needs mingw-w64's posix threads).
- **crosstool-ng is at its release 1.29.0** (24-11-2026, #48), d7a90ff1, not at 70c2b00, the commit
  libyaul-build-scripts pins. The toolchain's C library is picolibc from 1.8.10 on, the release where picolibc
  started testing sh1 and sh2 on binutils' simulator (its README), and 70c2b00 can't build those: its picolibc
  step passes meson options 1.8.10 dropped (`lite-exit`, `newlib-multithread`, `newlib-retargetable-locking`) and
  1.8.11 the rest (`newlib-nano-malloc`, `newlib-register-fini`...), and copies the headers from
  `newlib/libc/include`, which 1.8.11 moved to `libc/include` (checked in each release's `meson_options.txt` and
  tarball). 1.29.0 has the fixes (2fb4cf18, 16cdea88, d7a90ff1) and lists picolibc 1.8.10 to 1.8.12. Measured
  with the configurations unchanged (libc none): the SDK's 245 program binaries (81 discs' A.BIN and IP.BIN, and
  every `.bin`) came out identical byte for byte with either crosstool-ng, Linux, for `sh2eb-elf` (built in 643 s)
  and for `m68k-elf` (442 s; the sound driver and the programs that embed it among them). The Windows
  toolchains with 1.29.0 come with the picolibc configurations.
- **The toolchain's C library is picolibc 1.8.12, with libstdc++ built against it** (24-11-2026, #48), not
  newlib and not libyaul's own libc: libyaul's is strings, a `printf` that goes nowhere and an empty `math.h`,
  and the toolchain had no C++ header at all. picolibc and not newlib: SuperH is among the architectures picolibc
  tests on every change (sh1 and sh2 on binutils' simulator), its sources are under BSD-like licenses, its stdio
  needs no malloc, and crosstool-ng, which already builds the toolchain, takes it as a C library and builds
  libstdc++ against it (newlib's stdio allocates and carries a reentrancy structure per thread). In the toolchain
  and not in the SDK's build: libstdc++ needs a C library when GCC is built, and GCC's own libsupc++ is then the
  C++ runtime (new and delete in all their forms, the guards of local statics, `__cxa_atexit`), not a runtime of
  our own. picolibc's malloc is left out (`-Denable-malloc=false`): Janus's TLSF is the allocator, and two would
  each take the heap for its own. Its state (`errno` among it) is thread-local, at GBR on the SH: each CPU gets
  its own, and a program sets GBR before the first call. Measured: with picolibc in the toolchain and libjanus
  still on its own libc, the SDK's 245 program binaries came out identical byte for byte (Linux, and Windows with
  the Windows-hosted toolchain).
- **The toolchain carries a `nosys.specs` of its own, with a stub library whose one member is `_exit`** (28-11-2026,
  #247), `sdk/toolchain/nosys/`, installed by the toolchain build's last step (`cmake -P
  sdk/toolchain/nosys/install.cmake`, CMake alone, `sdk/toolchain/README.md`), not a picolibc `_exit` outside
  Janus. SaturnRingLib links with `-specs=nosys.specs` when its GCC is 14 (`saturnringlib/shared.mk`, 796552f), and
  without the file gcc stops before the link ("cannot read spec file 'nosys.specs'"): a picolibc `_exit` alone
  would leave its link line failing, so the file it names has to exist whatever gives `_exit`, and the file is
  then the one place for it. In libc.a an `_exit` would be in every program's link, Janus's among them, where
  only the group's order would decide which `_exit` is taken; behind the specs it is in the link of a program that
  asks for it and no other. `nosys.specs` does what newlib's does, the stub library in the group with libc and
  libgcc, but the library is `libnosys-saturn.a`, not `libnosys.a`: picolibc installs an empty `libnosys.a`
  (`empty-libs/meson.build`, "for compatibility with existing build scripts"), and two installs of one file
  overwrite each other, as Janus's `crt0.o` did picolibc's until #191. Not picolibc's own `libdummyhost.a`, which
  has an `_exit`: it is `bra .` with interrupts still taken (its disassembly), so a program's interrupt handlers
  go on running after it, and it brings fifteen more stubs and a `stdin`/`stdout`/`stderr` that nothing asked for.
  `_exit` sets SR's interrupt mask to 15 and loops, as Janus's `_exit` does: I3-I0 are SR's bits 7-4 (SH7604
  Hardware Manual 2.1.2, figure 2.2), a request at or below the mask is held pending (5.4.1, step 3) and every
  source but NMI is at level 15 or below (4.4.2, table 4.8), so after `_exit` the CPU takes only NMI. The other
  CPU is not stopped. **The stubs SaturnRingLib's programs reach:** `_exit`, and no other. Measured on Windows
  and on Linux (WSL) by linking its 38 samples with shared.mk's link line (`-m2 -nostartfiles`, entry `___Start`,
  `-specs=nosys.specs`) less what is in SGL's folder, which this side doesn't have: SGL's linker script and `.A`
  libraries, `preloader.cxx` and `workarea.c`; the samples compiled with shared.mk's flags against libsgl's
  headers, with TLSF where the sample's makefile asks for it. Without the specs, the undefined references that
  aren't SGL's names are `__exit` in exactly the 15 samples #247 lists (from picolibc's `abort` and
  `__fallback_raise`), and SGL's variables SaturnRingLib declares (`SynchCount`, `SynchConst`, `VDP2_EXTEN`,
  `VDP2_RAMCTL`); no `_sbrk`, `_write`, `_read`, `_close`, `_fstat`, `_isatty`, `_lseek`, `_kill`, `_getpid` or
  `malloc`. With the specs installed, `__exit` is gone from all 38 and nothing else appears. //? What SGL's own
  libraries, `preloader.cxx` and `workarea.c` reach from libc is not seen from this side: #247 reports that the spec
  side's reference builds, with SGL's, link with an `_exit` added and nothing else, and the link of the 38 with
  the toolchain's `nosys.specs` there is the spec side's to run. The control: Janus's programs nearest libc,
  built before and after the install, each time in a new build folder, give the same A.BIN and IP.BIN. On
  Windows, hello, `planes_control_assert` (`assert`), `sh2_exceptions` and its control, `dbgio_utf8` and
  `text_console`, and the discs `tls.py`, `cxx_runtime.py` and `cxx_new.py` build (`--keep`): 1296 of 1296 files
  the same, and the three tests pass on the native emulator both times (21 of 21, and each control fails where it
  must). On Linux the same six discs, 12 of 12 the same; hello's A.BIN is the same on both. `libnosys-saturn.a`
  came out the same bytes from the Windows and the Linux toolchain. macOS was not built (no toolchain for it yet,
  #19).
  - **Run on the native** (03-12-2026, #247): `sdk/tests/nosys.py` builds `sdk/tests/nosys` with the toolchain alone,
    linked as SaturnRingLib links (`-m2 -nostartfiles`, entry `___Start`, `-specs=nosys.specs`), as a disc folder with
    the IP.BIN of the SDK's hello. The program writes `before abort` to the Mednafen debug port and calls `abort()`:
    on Windows (round 4's emulator) the port holds that line alone and the run ends with the master's PC in `__exit`
    and the interrupt mask at 15. Control: the same link without the specs fails on `__exit`. The default linker script
    needs two things of a program run this way: its entry in `.text.unlikely` of the first object (in `.text` the
    IP.BIN's loader jumped into `abort`; `-Ttext` doesn't move `.init`), and `objcopy -R .stack` (kept, the binary was
    973 MB, up to 0x3FFFFF00). The shared Windows toolchain's installed `nosys.specs` and `libnosys-saturn.a` are the
    repository's, byte for byte, so no toolchain was rebuilt.
- **A program on the SGL face starts as SGL's does, not through Janus's start** (29-11-2026, #269). Janus's
  `__sys_init` starts every chip before `main` and clears VDP1 VRAM, both frame buffers, color RAM and VDP2 VRAM;
  SGL's start clears nothing and touches no chip before `main` (spec/sgl/system.md, "What SGL's start does before
  main", #260), and the base state keeps what the BIOS left. So `saturn_add_disc(... LIBRARIES sgl)` links
  `sgl-main.specs` in place of `janus-main.specs`: libsgl's `sgl-crt0` (no `init.o`) zeroes the BSS, puts the
  master's thread-local block at `MasterStack` and Janus's heap below SGL's system area (`__mm_init_heap_end` to
  060FB800; `__mm_init` keeps the end of work RAM), runs the constructors and calls `___Start` (section SLSTART: R15
  and GBR from `MasterStack`, SR 00F0, a jump to `main`); `slInitSystem` starts Janus's chips through
  `__sys_init_kept` (libjanus.a, `kernel/sys/init-kept.c`), which is `__sys_init`'s chip part with
  `__vdp_init_kept`, the VDP state without the clears, written beside `__vdp_init` rather than sharing its code
  (below). A program that defines no work area gets libsgl's
  (`workarea.c`, SaturnRingLib's defaults as system.md measured them). Measured on the native, BIOS 1.01a (U),
  frame 1200: `sdk/tests/sgl_system`'s four discs pass every check of `sgl_system.py`, and m224's whole VDP1 VRAM
  has the SHA-256 system.md gives the reference (3512b39269059c32...): the BIOS's 283873 non-zero bytes outside
  SGL's tables, which Janus's start cleared, and the four tables, which libsgl writes whole from the record
  (their words SGL itself doesn't write were the record's there; since #319 they are left, below); color RAM
  differs from the reference's hash by 956 non-zero bytes, as many as system.md measured the IP to change (these
  discs boot with Janus's IP). The control: hello and layer2d built from the commit before, at the same path, give
  the same dumps except two words of layer2d's VDP1 VRAM that hold the heap's start (`___end`, 0601F554 before
  and 0601F574 after), 0x20 higher because the code was then (see the A.BIN control below). //? GBR: loaded from `MasterStack`, which equals 060FFC00 in both measured programs.
  The master's thread-local block starts `___sh32_tls_tcb_offset` above `MasterStack` (`preload.c`), since
  picolibc's `_set_tls` puts GBR at the block less that offset: given `MasterStack` itself, GBR was 060FFBF8 while
  the constructors ran and 060FFC00 at `main`, and a thread-local variable read 00000000 instead of its
  initializer (`sgl_system`'s start disc; now 1234ABCD at 060FFC08). A second implementation (1c6d1a5, merged
  into this one) left the chips' memories the same at frame 1200 and was dropped; its start file moved to
  `MasterStack` and masked the interrupts first, where this one, as SaturnRingLib's start file, runs on the BIOS's
  R15 and SR (system.md: 06001FE4 and 0001 in the constructor). What it brought: `sgl_system`'s `bios` disc
  (`pre.sx`, no start file) and `pre` disc (stopped at `main`), which hold the same VDP1 VRAM, VDP2 VRAM, color RAM
  and sound RAM, 283896 non-zero bytes of VDP1 VRAM among them, where the start before #269 left VDP1 VRAM, VDP2
  VRAM and color RAM cleared at `main` (283895, 73147 and 3292 bytes differ from the BIOS's) and sound RAM as the
  BIOS left it: so the sound RAM runs of the judge's first verdict (#18) are the IP's, not the start's. And
  #269's "Janus's own programs byte for byte unchanged", measured on the SDK's whole build: with #269's libjanus
  changes as they were merged, 0 of 235 A.BIN were the same as without them. Two causes, each found on hello's
  symbols: the heap's end as a link symbol (`___heap_end` in janus.x) and `__end` declared an array, either of
  which grew `tlsf_pool_create` from 0xB4 to 0xCC bytes (the pool's size no longer a constant, its start no longer
  4-aligned to GCC); and a clear flag passed down `__vdp_init`'s functions, or their shared lines split into
  functions of their own, which changed `__sys_init`'s code (2550 bytes of hello). So `__mm_init` and `__vdp_init`
  are as they were, and `__mm_init_heap_end` and `__vdp_init_kept` repeat their few lines without the end's
  constant or the clears; the heap's start goes to TLSF through an empty asm there, which keeps GCC from warning
  that a 4-byte `__end` is overflowed (the reason `__end` had become an array).
  The verdict that closes #269 is asked with Janus's IP on both sides (Sebas, 29-11-2026): SaturnRingLib's
  IP.BIN is in its `modules/sgl` (Sega's folder), which this side doesn't read, and the IP is not what #269 is
  about, so the reference disc boots with the same IP as the candidate and color RAM can be compared whole.
- **libsgl writes only the command table words slInitSystem writes; the others keep what was in VDP1 VRAM**
  (30-11-2026, #319). Before, the base state wrote the four tables whole from system.md's m224, so table 2's words
  that follow the IP and table 3's past END held the record's IP and the record's program's layout. Now
  (`gen_base_state.py`, `VDP1_WRITTEN`): tables 0 and 1 whole, their CMDXC and CMDYC following slInitSystem's first
  argument and the rest the same with either IP system.md measured; table 2's CMDXA and CMDYA (the argument) and
  //? CMDCTRL and CMDLINK, the other eleven left, the words the local coordinate set command ignores (ST-013-R3 7.3);
  table 3's CMDCTRL 8000 alone (past END the VDP1 reads nothing, ST-013-R3 7.10, and system.md: the words are not
  constant). spec/ says table 2 has words SGL doesn't write but not which, nor whether SGL writes table 3's past
  END: #350 asks the spec side, word by word. Measured on the native, BIOS 1.01a (U), frame 1200, Janus's IP:
  `sgl_system.py` passes, its new `fill` disc (the 64 table words marked A500 + index before slInitSystem) holds
  system.md's value in the 35 words written and the mark in the other 29 (each table's 16th word among them);
  the four modes hold pre's bytes in the 25 words left. m224's whole VDP1 VRAM no longer hashes as system.md's
  reference directly: 41 bytes of the 25 words differ from the record, 17 in table 2, as many as system.md
  measured the IP to change there (so none of those falls in the four words written), and 24 in table 3; with
  the record's values put back in those words it gives the reference's SHA-256 (3512b39269059c32...), so nothing
  else moved. The control, the same test with the base state before #319: the fill disc fails on table 2's eleven
  words (0000) and table 3's fourteen, and the four modes' BIOS bytes on the same 41.
  //? What the BIOS leaves in table 3 here (0028 8421 306E...) is not work RAM addresses, while the reference's
  are and grow with its program: so in SGL's run something of the program's writes them, likely SGL itself (#350);
  their values would be SGL's own layout, which libsgl hasn't, and the VDP1 never reads them.
  **The control is in the test** (03-12-2026, #319, on `ec6e180b`, after #269's clock and #362's cells):
  `sgl_system.py --control whole` writes 0000 after slInitSystem to the 29 table words libsgl leaves, the four
  16th words among them. Measured on the native (main cce4f0e9), BIOS 1.01a (U), frame 1200, Janus's IP: the test
  passes (fill: 35 words system.md's, 29 the mark); the control fails 7 parts, the fill disc's four tables on those
  29 words and 40 bytes of the BIOS's in each of m224, m240tex and m256 (m704's BIOS bytes aren't expected, #269).
  Which words SGL writes is still not settled in `spec/`: #350's answer waits for its review (#412).
  **system.md's rule, word by word** (05-12-2026, #319, #350, on 9b621fac's reviewed spec): slInitSystem writes
  table 0's words of mask 0C03 (CTRL, LINK, XC, YC), table 1's 0CC3 (CTRL, LINK, XA, YA, XC, YC), table 2's 00C3
  (CTRL, LINK, XA, YA) and table 3's 15 words CMDCTRL to CMDGRDA (7FFF): END, the addresses of the program's own
  `SortList` and `Zbuffer` at 0x62 and 0x66, and five link longwords at 0x6A-0x7D, which a verdict leaves out.
  `gen_base_state.py` reads the list from system.md (and fails if a line's byte ranges and its fields disagree) and
  checks list.c's opening tables against it; `sgl_system.py` reads the same list, takes `_SortList` and `_Zbuffer`
  from each disc's ELF, and leaves the link longwords out. libsgl writes the 15 words at slInitSystem and after the
  last command of every frame (`_sgl_list_end_write`), the links as 0: //? what SGL puts there is its own layout,
  not given. Tables 1 and 2's CTRL and LINK are written again every frame, as system.md says SGL's frames do.
  //? With slInitSystem's frame count -1 SGL's frames write table 4's first 15 words too (fm1); with what isn't
  given, so libsgl doesn't. The new control, `--control word`, writes 0000 to table 0's CMDXA (a word the rule
  leaves) after slInitSystem and must fail. The m224 whole-VRAM hash is shown, not counted: with the program's own
  addresses at 0x62-0x69 it can't be the record's.
- **libsgl leaves the master's CPU exception vectors as the BIOS had them; Janus's crash screen is the program's
  choice** (05-12-2026, #364). system.md: slInitSystem and the 8 frames after it change none of the master's 128
  vectors (VBR 06000000), so a program on SGL has the BIOS's handlers for vectors 4 to 12. Janus's start writes its
  own there (`__cpu_init`: 4, 6, 9, 10; `__crash_init`: 11; `cpu_ubc.c`: 12, with the stack guard on channel A), so
  slInitSystem keeps the BIOS's 4 to 12 before `__sys_init_kept`, keeps Janus's after it, and puts the BIOS's back
  through the BIOS's own `cpu_intc_ihr_set` (only where they differ), and clears the stack guard. A program that
  wants Janus's exception screen calls `sgl_crash_screen_set()` (`libsgl.h`), before slInitSystem or after it: it
  puts Janus's handlers back and arms the guard again. The slave's table is left as Janus's: //? system.md gives
  the master's only. `sgl_events.py` checks it on every disc (the line `frames vectors changed=...`, the vectors
  whose longword differs after the 8 frames from before slInitSystem), and its control `sgl_events_s9_crash` asks
  for the crash screen and must fail: on the native it lists 4, 6, 9-12 too and prints Janus's "Exception occurred:
  CPU address error" after `s9 close`. The on-chip interrupts, 11 more of the master's vectors that libsgl changed
  until #504, are the next decision.
- **Janus's start leaves the master's on-chip vectors as the BIOS had them; each service sets its own when asked
  for** (07-12-2026, #504). system.md: slInitSystem and the 8 frames after it change none of the master's 128 vectors,
  and libsgl after #364 still changed 11, SCI's four (0x60-0x63), FRT's three (0x64-0x66), WDT's (0x68), DMAC's two and
  DIVU's (0x6C-0x6E), which Janus's start (`__cpu_init`) wrote for its services. What each needs, read in libjanus: the
  log's FIFO sends on TXI (`cpu_sci_tx.c`), the slave tells the master through FRT ICI only when the program gives the
  master an entry (`cpu_dual_master_set`: TIER's ICIE stays 0 without one, and the job system and the slave's crash
  look at the flag, not the interrupt), FRT's compares and overflow call the program's handler (`cpu_frt_oca_set`,
  `ocb_set`, `ovi_set`, the meter's `cpu_perf`), the WDT's interval timer, the DIVU's overflow and the DMAC's channel
  ends likewise, and the SCI's four the program's (`cpu_sci_config_set`); none of them is on unless asked for, and
  libsgl asks for none (its copies use the DMAC without its interrupt, its divisions the DIVU without OVFI).
  - **Chosen: on demand, in Janus, for every program** (`__cpu_intc_master_claim`, cpu-internal.h): the start writes
    only the slave's table (from the master: set from the slave, the BIOS's call leaves it, #26), and the master's
    vector is set by the call that turns the service's interrupt on, before it does: `cpu_dual_master_set` with an
    entry, `cpu_frt_oca_set`/`ocb_set`/`ovi_set` with a handler, `cpu_wdt_timer_mode_set` and `cpu_wdt_enable` (ITI
    has no enable bit of its own), `cpu_divu_ovfi_set` and `cpu_dmac_channel_config_set` with a handler,
    `cpu_sci_config_set`/`cpu_sci_with_dmac_enable` with any of the SCI's (all four: RIE turns RXI and ERI on
    together), and the log's FIFO at each start (TXI). Through the BIOS's calls, only when the vector holds another
    handler. Rejected: libsgl putting the BIOS's 11 back after Janus's start, as it does with 4 to 12 (#364): a libsgl
    program that logged or used a timer would then send the interrupt to the BIOS's handler, which isn't Janus's
    and //? isn't known to clear the source's flag; and polling for the log: its lines would wait for the wire,
    which the FIFO exists to avoid.
  - **Measured** (native, the round's chevoz_headless at 977c661d, BIOS 1.01a (U)): `sgl_events.py` passes with
    every scenario's line at `frames vectors changed=none` (s0 to s17 and s0_nofill); its control
    `sgl_events_s2_services` asks for every one of those services right after slInitSystem and lists exactly
    `96..102,104,108..110`, the 11; the same script
    on the discs of 977c661d (today's code before #504) fails on that line alone, in all 20 (the 19 scenarios and
    the control). Janus's own tests of those services pass: log.py (the FIFO on TXI, and its controls),
    cpu_dual_entry.py (the master's entry on ICI), jobs.py, frt_perf.py, crash.py (every check, every control
    failing its own), crash_symbols_default.py, perf_meter.py (cpu_perf on FRT OVI) and hello's framecheck.
  //? The VCRs and IPRs: Janus's start still writes the on-chip modules' vector numbers and levels (VCRA-VCRWDT,
  IPRA, IPRB); what SGL leaves there is not in spec/ (the --events trace holds no on-chip register). Not measured: the
  console, Linux and macOS.
- **slCloseEvent's link writes can't be followed by another write before their error is taken** (05-12-2026, #364).
  #16's verdict: with libsgl's plain C the compiler put the first link write in a branch's delay slot and the second
  right after it, and on the native both went out (s9: 0x5A5AC-0x5A5AF written), where SGL's left the second unwritten
  (event.md). A late address error (#162) lets the next instruction complete, and one more in a delay slot: so each
  link write is now its own asm statement (GCC puts none in a delay slot, and the "memory" clobber keeps other
  memory accesses on their side) followed by `SGL_LINK_GUARD` (4) NOPs. Checked in the object code (sh2eb-elf-gcc
  -O2): both `mov.l` stores of slCloseEvent outside any delay slot, each followed by four `nop`. `sgl_events.py`
  checks s9 in sound RAM, from event.md: 0x5A5A8-0x5A5AB A5A5A5A5 (the write that erred, on the native), 0x5A5AC-
  0x5A5AF 0, nothing printed after `s9 close`; its control `sgl_events_s9_plain` links event.c with the plain C
  stores and must fail. **The console probe** is `sdk/tests/sh2_write_error` (sh2_exceptions' harness, its own
  vector 9 handler reading the memory back): on the native (sdk-r9-base's, 9b621fac, BIOS 1.01a (U), frame 1900)
  a misaligned longword write to sound RAM at +1, +2 and +3 lands aligned down (C1C2C3C4 at +0) with R6 1, as in
  work RAM; in a BRA's delay slot R6 is 2, in both memories; a second write four bytes on right after the one that
  errs goes out (D1D2D3D4 at +4, R6 0), and so does one at the branch's target after a slot write (R6 1); s9's own
  address 0xA5A5A5A9 behaves as sound RAM +1 there (SUM 547DD0C8, back screen green, the control red). //? On the
  console: whether sound RAM, on the B-bus, takes the misaligned longword at all, and where; whether a slot write's
  error lets two run as a slot read's does (#162 row 17); whether the 101 partition reaches sound RAM. So the guard's
  4 is more than any count measured or shown on the native (2), and the photo of the probe says whether it is enough.
- **libsgl's own cells in SGL's two cell regions of VDP2 VRAM, one block the judge can replace** (03-12-2026,
  #362). system.md gives the 9664 bytes at 0x25E00040 and at 0x25E60040 by place, size and hash only (SGL's data,
  #255), so libsgl had left them zero and every verdict differed there. Sebas (30-11-2026, #16): libsgl gets cells of
  its own and only the judge, on the spec side's machine, puts SGL's in their place. The block is
  `sdk/janus/libsgl/cells.bin` (SHA-256 fbeb840c70078eff6660e1dfa459bf3a1f965c9b2b49114859000cff553f02ba), written
  by `gen_cells.py` from Janus's dbgio font (`kernel/dbgio/font/default_font.c`, libyaul's, MIT), nothing drawn
  after SGL's. The layout is a choice: 151 cells of 256 colors, character k + 1 in cell k (character c at 0x40 x c
  from VRAM's start), a lit pixel color 1 (white in slInitSystem's color RAM), because system.md's CHCTLA (1010)
  sets NBG0 and NBG1 to 256 colors and slPrint's pattern names step by 2 a character (print.md); //? what SGL uses
  its cells for is not measured and nothing in libsgl reads them. The program holds the block once as a C array
  (`cells.inc`, the same bytes; gcc doesn't pass -I to gas, so `.incbin` couldn't find the file from libsgl's
  folder), and slInitSystem copies it to both regions. Measured on the native (control-8e1ebd45), BIOS 1.01a (U),
  frame 1200, Janus's IP: `sgl_system.py` passes, both regions equal `cells.bin` in the four modes, and the block is
  once in each mode's ISO (0 times in `pre` and `bios`, which never call slInitSystem). The controls fail where they
  must and nowhere else: `--control twice` (the test program includes `cells.inc` again; `nm` shows the second copy
  at 0x0600EAB4, the libsgl one at 0x0600B2E0 has no symbol after LTO) finds it twice in each of the four ISOs, and
  `--control empty` (the second region cleared after slInitSystem) finds 2511 bytes of it differing, the block's
  non-zero bytes. `gen_cells.py --check` runs in `sgl_interface.py`, which fails with one byte of `cells.bin`
  flipped. Not measured: the judge's verdict with SGL's block put in (the spec side's), macOS, the console.
- **slInitSystem puts the 352 family on the 352 mode's clock, through the boot ROM's routine** (03-12-2026, #269).
  m704's sound RAM and audio differed from the reference's (the judge's ref704 against cand704: 789, 24,962 and
  28,139 bytes at frames 686, 800 and 1500, the first at 0x0781A) because libsgl wrote TV_704x480's TVMD (HRESO 011)
  on the 320 mode's clock: the 352 and 704 modes need the 352 mode's 28.6364 MHz (SMPC ST-169-R1, Table 1.1), and
  the clock changes only through the boot ROM's routine at 0x06000320 (p.30). The native's field is the console's,
  449,204 cycles in the 320 family and 478,660 in the 352 one (#197), NTSC's 16.715 ms when each runs on its own
  clock; on 26.8741 MHz m704's field lasted 17.81 ms and the SCSP and the 68000 ran 6.6% more a frame. Measured on
  the native (control-8e1ebd45), BIOS 1.01a (U), before the fix: by frame 1200 m704 had given 909,603 samples and
  m224 884,564 (+25,039, 34 fields), and m704's sound RAM against m224's, the same program in another mode, differed
  by about what the judge found against the reference (972, 25,061 and 28,263 bytes at 686, 800 and 1500, the first
  at 0x781A): the reference's m704 runs its sound as m224 does, so SGL's 704 is on the 352 clock. slInitSystem now
  calls `bios_clock_speed_chg` when `bios_clock_speed_get` isn't the mode's clock, before Janus's chips are started
  (`__sys_init_kept`), so what the routine resets is started after it. Where in the call, the next sub-point (#514).
  - **The routine, not COMREG 0E** (chosen: the manual's way). Written directly after Janus's start, 0E's NMI went to
    Janus's crash handler, which chains to the BIOS's reset path (0x4DA: RESDIS, then CKCHG320); with an empty NMI
    handler it ran, but on the native from before #279 (control-056effe5) its sound RAM was further from both m224's
    and the old m704's than the routine's (884,190 samples to frame 1200 against the routine's 884,461 and m224's
    884,564). With the routine, on that native, VDP1 VRAM, color RAM and VDP2 VRAM are the old m704's byte for byte
    at frames 800 and 1500, and its sound RAM is about 520 bytes from m224's.
  - **The test compares the rate, not the totals.** Right after the change VDP2 is at its power-on values until
    slInitSystem writes TVMD (p.30), so the first fields are the 320 family's on the 352 clock and m704 ends 885
    samples (1.2 fields) behind m224 by frame 1200. `sgl_system.py` compares the samples from frame 1200 to 1500:
    221,141 samples in m224 and in m704 (+0), the whole test passing. Its control, the discs of fb17dc86 (#362, before the fix): m704 235,642 (+14,501, +48.3 a field, the 6.6% of 320's clock), the one part failing.
  - **m704's VDP1 VRAM and color RAM don't keep the BIOS's bytes**: VRAM is "not retained" after the clock change
    (p.30), and the native models it since #279 (18899322: the clock change resets the chips, VRAM included).
    system.md's m704 keeps them because it was measured on a native from before #279; the manual is chosen, and
    `sgl_system.py` only shows m704's count there (283,875 bytes of VDP1 VRAM and 3,262 of color RAM differ from
    `pre`'s). The judge's m704 verdict needs a native with #279 on both sides.
  - **The clock change is slInitSystem's first act** (07-12-2026, #514). system.md (#435, "TV_704x480: the clock
    change") gives SGL's order: the routine first, before SGL's own code writes any chip register (the boot ROM's code
    sends RESDISA, CKCHG352 and, after the command's end, 00; the BIOS's code below the program sends RESENAB), then
    SGL's own commands from RESENAB on. libsgl sent its RESENAB first, and the m704 verdict had its CKCHG352 35,889
    master cycles before SGL's, with sound RAM differing from frame 679 on. The call now starts with the clock
    change, and the RESENAB of libsgl's own follows it. `sgl_system.py` checks the order on m704's --events (frames
    600-760, from a read of the SCU's VER the disc makes right before the call, each COMREG write told by where the
    master's PC is), the sentences checked in system.md word for word: no chip write of the program's before
    RESDISA, then RESDISA (+77 master cycles from the mark), CKCHG352 (+14,171), MSHON (+2,701,822) from the boot
    ROM's code, RESENAB (+2,715,420) from the BIOS's, and the program's RESENAB (+2,715,925), SSHOFF and SSHON.
    system.md's, from SGL's call's start: 197, 14,290, 2,701,870 and 2,715,469, so libsgl's come 120 to 48 cycles
    sooner (its mark is not the call's start, and what SGL does before the routine isn't given). Its control,
    `--control order`, sends RESENAB between the mark and the call, the old order, and fails that part alone (the
    program's SF and RESENAB at +54, then RESDISA at +1,552). The whole test passes otherwise (the field's length: +0 samples over 300 fields). //? The judge's m704 verdict after the change
    (sound RAM and audio from frame 679) is the spec side's to give; the 224 control's sound RAM difference is not
    this one.
  Not measured: the console, the judge's verdict, macOS and Linux.
- **scroll.md's round 2 is read as one program: a line keeps what the lines before it left** (30-11-2026, #270).
  Its sweeps are then one rule: a field goes to 0 and the argument, shifted to it, is ORed in whole, within its byte
  or word. 28-11's drafts of slPlaneRA, slOverRB, slColRAMMode, slColorCalc, slColOffsetAUse and slColOffsetBUse read
  each line as if it started from the base state (slPlaneRA as its highest argument bit, for one), which gave the
  same states only in the sweep's order. Measured with `sgl_registers.py` (Linux): with the old slPlaneRA in the new
  `scroll.c`, #270's slPlaneRA(3) gives PLSZ 0200 where the record has 0300 (54 differences in sl16MapRA's run, 55 in
  sl1MapRA's), and the new rule gives none. //? The other five have no record in another order (#380).
- **SGL's VDP1 list is libsgl's own (`list.c`), not liblayer2d's `draw_list`** (30-11-2026, #271, #18), which #15 had
  left waiting for #271. A frame of SGL's can have a second window in the middle of its list, with two tables of its
  own, and each window is sorted alone; `draw_list` opens its list once and sorts all of it together. `draw_list`
  stops the program where SGL's calls return 0, writes the opening tables and the end whole where SGL leaves words
  (#319), and can't hold a SPRITE's words as given or a model that is read only at slSynch. `draw_list` isn't
  changed. `sgl_list.py` replays #271's records on the PC and on the native, with the same counts and no difference;
  what it leaves out, and why, is in `janus/libsgl/README.md`.
- **libsgl's flat models (`polygon.c`) stay out of libsgl.a until `spec/` gives Single_Plane's value** (30-11-2026,
  #386). ATTR's `flag` holds it, and the records name Single_Plane and Dual_Plane without a value. A value taken from
  memory would break the clean room. The code names the constant, so it builds once `sl_def.h` has it;
  `sgl_list.py` builds it with two made-up values, which check the rules and say nothing about SGL's values.
- **slPerspective is polygon.md's rule, with slTan's table generated from the record** (07-12-2026, #506, #386).
  `libsgl/gen_tan.py` writes `tan_table.inc`, T(j) for j from 0 to 8192: up to 2048 the true tangent of pi j / 8192
  times 65536, rounded down, worked out in decimal to 60 digits (j 0 and 2048 are the only whole values, any
  other one near a whole number stops it), and from 2049 on `records/slPerspective.txt`'s values, never pasted
  by hand; it checks the SHA-256 of the 65535 distances with W 160 against the record's (b033e332...). The table
  is SGL's own (#484): Janus's `math3d_view_distance_calc` takes its own sine table and clamps the angle to 20 to
  120 degrees, so `perspective.c` stays in libsgl, a file of its own so the 32 KB come only into a program that
  calls slPerspective. slZdspLevel takes 1 to 7 and leaves the level as it was for 0 and anything above 7
  (polygon.md, "Levels"); it clamped to 31 before. Measured on the PC (MinGW-w64 gcc 16.2.0): `sgl_list.py`
  replays list_depth's 12 slPerspective scenarios and list_z's 8 lines, and 30 level cases (1 to 7, 0, 8 to 17,
  20 to FFFF, each read through slSetSprite at the near plane and one past it) with no difference, and
  slPerspective is out of LEFT_EXPECTED. Its four controls each fail list_z: the half angle not rounded (+4
  dropped), the true tangent above 2048, the record's below it, and the clamp at 31.
- **A model's projection is Janus's `math3d_view_point_project`; near and far go by the face's key** (07-12-2026,
  #507, #386, #484). polygon.md's projection is a generic one (f = (D << 16) / z cut towards 0, each corner x f >> 32),
  so it went into gamemath beside `math3d_point_perspective_xform`, which keeps its own copy, interleaved with its
  dot products so the divider works under them; libsgl passes the screen's distance with its fraction cleared,
  which is SGL's. A face is drawn by its key alone: at least the near plane (more than half of it with
  UseNearClip) and not past the near plane plus slWindow's fifth argument; its corners are never moved or cut.
  //? UseNearClip's half is from level 1's quads; polygon.md's level-3 sentence doesn't fit it. Measured on the PC
  (MinGW-w64 gcc 16.2.0): `sgl_list.py` replays list_models and list_depth with no difference, with list_models'
  run adding polygon.md's six "Near and far are the key's" quads (keys 80 and 60 at the near plane 80, 60 and 40
  with UseNearClip, 175 and 200 about the far limit 180); the rule before it (a corner past either plane left the
  face out) differs there, and so do the controls without UseNearClip's half and without the far limit. //? The
  records can't tell the distance's fraction cleared from kept: no record has slPerspective with a model's corners
  compared (#386's 735 projection quads and 576 near and far faces aren't records), so that control passes. The
  control of a SORT_BFR face with no face drawn before it can't fail as it did: that face's key is 0, which the near
  plane leaves out too; it now draws the face at a key just past the near plane, and list_depth differs in 44.
- **A face's options are polygon.md's words: UseTexture, UseLight, UseDepth, and slLight and slSetDepthLimit**
  (07-12-2026, #508, #386). UseTexture puts the texture table entry's CGadr and HVsize in CMDSRCA and CMDSIZE.
  UseLight moves each 5-bit channel of the color by the light's index less 16, kept from 0 to 31: the index is
  65536 less (from the back, plus) the light turned into the model's axes times the face's normal, over 4096,
  rounded down, kept from 0 to 31; before any slLight the light is (0, 0, 1), as polygon.md's quads read the same
  with and without that call. UseDepth ORs Gouraud's code into CMDPMOD and puts slSetDepthLimit's level in
  CMDGRDA: (key - near) >> (depth - step), from 0 to 2^step - 1, and the top one with depth below step; before any
  call the limit is (0, 10, 5). All of it is SGL's own (#484): libmic3d's flat light and depth cue (#574) give other values, so libsgl
  keeps its own. (Since #580 the index, the colour and the level are libmic3d's rules, called with SGL's values.) //? The
  table slSetDepthTbl would give is taken as 0; lit and depth faces in a model of several faces, and with a texture
  or Gouraud, aren't measured. Measured on the PC (MinGW-w64 gcc 16.2.0): `sgl_list.py`'s list_models run adds
  polygon.md's quads (slLight none, (0, 0, 1), (0, 0, -1), (0.7071, 0, 0.7071); UseDepth by default,
  slSetDepthLimit(0, 4, 5), near 100 at z 134 and 118; a textured face) with no difference, and its controls fail
  there: the light's index from the front, the channel not moved by 16, the level without the shift, without
  Gouraud's bit, without the texture's words. The cubes' verdict is the spec side's: `sdk/tests/sgl_cubes` (three
  cubes, one disc per option and its control), `sgl_cubes.py` checks on the native only that each option's disc
  differs from its control in VDP1 VRAM: at frame 1500 by 34 bytes (light), 58 (depth) and 66 (texture), and the
  light and depth controls, the same plain cubes, have one VDP1 VRAM. On the native (r10-base's chevoz_headless,
  BIOS 1.01a (U)) `sgl_list.py` replays every file with the PC's counts and no difference. //? Two bytes of sound
  RAM (0x7843 and 0x9FFF) differ between these discs, which never touch the sound: the judge compares sound RAM.
- **The event list's variables are libsgl's own objects, not at SGL's addresses** (29-11-2026, #16). SGL keeps
  `EventTop`, `EventLast`, `EventNow`, `EventCount` and `WorkCount` at 060FFC00 to 060FFC0F (interface.json's
  `library_address`); libsgl's start puts the master's thread-local block there (above), so the five live in
  libsgl's BSS, as `SynchConst` does, and a program reaches them by name. Measured on the native, BIOS 1.01a (U),
  frame 1500: `sdk/tests/sgl_events`' 19 discs print every line the test expects, part stated by event.md and
  part worked out from its rules (s15's `next` in the run was corrected after the first run: the probe logs it
  before it changes the list); the spec side's own probe and its verdict against Sega's SGL are still to be run
  (`sgl_events.py`, 28 of 28), with a control (s2's disc with its switch byte set to 0) whose eight chip dumps
  equal s2's; a mutant `slExecuteEvent` that keeps each event's `next` before calling it fails s14 and s15. The
  discs' A.BIN are the same bytes from Windows and Linux (WSL), 19 of 19; their ISOs differ only in the volume's
  timestamps. Nothing a program sees changes with the place except a program that reads 060FFC00 by address.
  //? Whether a game does is not known (#331 has event.md's other open questions).
- **The console prints libsgl's events as the native does; its address error shows no text** (30-11-2026, #16,
  #348). The console has no serial link (#1-#3), so `sgl_events` 0.2.0 (28348bb) keeps a copy of every line it
  sends over the SCI and, once the case is done, shows the copy on NBG3 with Janus's dbgio, 27 rows a page, the
  FNV-1a of the whole stored text in every page's header, computed before the first page: one photo of a disc
  says whether the console printed the native's bytes. The 19 discs on the SAROO (US Model 2, one SD folder each,
  `<letter>-16 events-sN <SHA-256 prefix>`), photographed by Sebas: 18 of 19 show the native's fnv
  (`build/events-run.log`, the native at 1500 frames, BIOS 1.01a (U)): s0 A7533B6E, s0_nofill 1B858F1C, s1
  1497D981, s2 DC23668D, s3 08751079, s4 A22C3A98, s5 509E4AD0, s6 B77B9CA9, s7 56C5054E, s8 BD7AEB9F, s10
  84918D7A, s11 E43ED6CF, s12 24476479, s13 B133152B, s14 59E9D5EF, s15 F8D7D5A4, s16 6DC564B3, s17 7A3BAAE3.
  Eighteen distinct values, so the header is not a fixed string, and the second pages photographed (s5 to s7,
  s10 to s17) hold the native's lines word for word where the photo reads. The console's verdict on libsgl's
  events is the native's: 18 scenarios equal in text; the chips are not dumped on the console. s9, the address
  error inside `slCloseEvent` (above), shows on the console one green frame and no text, where the native shows
  Janus's exception screen with the registers (pc 06005014, r1 = r2 = A5A5A5A5): the green is `__reset()`'s back
  colour, so the console took the error and ran `__exception_assert` to its commit and lost NBG3's text between
  the font load, the page's flush and the commit; s9's own lines (up to `s9 close`) are not read on the
  console. //? Which step the console does not complete, and what the native assumes there: #348, with its
  probe. The control (s2 with its switch byte at 0) ran on the native only (`sgl_events.py`, 28 of 28, its
  VDP2 VRAM equal to s2's outside the screen's page): it is not an ISO on the SD card. 0.2.0's discs were
  built on Windows; Linux and macOS (#19) not measured for it.
- **libjanus's C library is picolibc; `libjanus/libc` is what Janus adds to it** (24-11-2026, #48). Gone: its
  ctype, errno, stdio, string, `atoi`/`atol`/`strtol`, `exit`/`atexit`, `rand`, `sys/queue.h` (picolibc's
  is FreeBSD's, and the 16 macros Janus uses are the same, whitespace aside) and every header but three. Kept:
  `crc`, `prng`, `abort`, and the malloc family over TLSF, with `calloc` and `posix_memalign`, which went
  with picolibc's malloc. New: `_exit` (where picolibc's `exit` ends: mask 15 and stop, what libyaul's
  `exit` did after the atexit calls), `__assert_func` (libyaul's `_assert`, the same message on the
  screen, the line an int), and `stdin`/`stdout`/`stderr`, weak, which take output and drop it as
  libyaul's `printf` did until step 3 sends it over the SCI. `sys/cdefs.h` is picolibc's (`#include_next`)
  and the 13 macros of libyaul's that Janus's sources use and picolibc's lacks, each as libyaul defined
  it, installed in `include/janus/sys`, where a program finds it first (`-I include/janus`): in
  `include/sys` an install into the toolchain's own folder, as the README says to, would overwrite
  picolibc's, as `crt0.o` did until #191 named Janus's `janus-crt0.o`; and `__always_inline` redefined as libyaul's, the attribute alone, since picolibc's carries an
  `__inline` that made Janus's `static inline ... __always_inline` say inline twice and its uses after a
  declarator not compile. The dbgio devices write through picolibc's `FILE` a character at a time;
  the USB cartridge's keeps its buffer in its own state, where libyaul's took it with `malloc` and gave
  it back with `__free`, to another heap. Thread-local storage: `janus.x` keeps `.tdata`/`.tbss` as the
  template, which nothing writes, and each CPU gets a copy in `.bss` (`__master_tls`, `__slave_tls`)
  filled by picolibc's `_init_tls` and pointed at by `_set_tls` (GBR is the block less
  `MAX(8, alignment)`, bfd's SH TLS offset): `__sys_init` right after `.bss` is cleared, before
  `user_early_init`, and `_slave_init` first thing. Not the master's block in place: a slave started late
  would copy what the master's variables hold by then, not their initial values. Measured with
  `sdk/tests/tls` on the native emulator: each CPU's `__thread` variables and `errno` (set by picolibc's
  `strtol`) sit in its own block, GBR is the block less 8, each starts from the template whatever the other
  wrote, and keeps its own values; with the slave pointed at the master's block (the control) the ten
  checks that must fail do. No `-ffreestanding` (libstdc++'s headers refuse it), and `-D_DEFAULT_SOURCE`
  beside every `-std`, which hides what isn't ISO C from picolibc's headers. `memalign` is in picolibc's
  `<malloc.h>`. `gamemath/defs.h` includes `<stdlib.h>` before its `abs` macro (C only), which turned
  picolibc's `int abs(int)` in a later `<stdlib.h>` into a `_Generic` that doesn't compile.
  clangd (#32) parses as i386 and knows no folder of GCC's, and the C library's headers are now the
  toolchain's, not Janus's: a program's compile takes `-idirafter <toolchain>/sh2eb-elf/include`, which GCC
  drops as a copy of a folder it searches already (`gcc -v`: the same list in C and C++; the SDK's 247
  binaries the same), and which CMake leaves on the line where it takes Janus's `-isystem` off when Janus is
  installed into the toolchain's own folder (an implicit folder of the compiler).
  The link is a group, `-ljanus -lc -lm -lgcc`, as each calls the other (`janus-main.specs`, and
  `janus-main-c++.specs`, whose own lib spec replaced it on a C++ program's link). A program with specs or a
  linker script of its own does neither yet (#188), and one that set libyaul's stdout's write function has
  no such field in picolibc's `FILE` (#189).
  Without `-ffreestanding` GCC takes `malloc` and the others for builtins, whose calls the symbol table of
  an LTO object doesn't list, so a call can surface only in LTO's output, after LTO has dropped what
  nothing listed (`undefined reference to ___user_malloc`, liblayer2d): the family and its `__user_*` are
  `__used`, as `abort` already was. And `calloc` is compiled without `-foptimize-strlen`, which turned
  its `malloc` and `memset` into a call to `calloc`, itself.
- **`stdout` and `stderr` go out through the SCI of the CPU that writes them** (24-11-2026, #48 step 3),
  `libc/stdio/stdio.c`: a character at a time, the SH7604 manual's transmit loop (figure 13.5: wait for
  TDRE, write TDR, clear TDRE), with TDRE read again under mask 15 before the write, so an interrupt
  handler that prints between the wait and the write doesn't have its character overwritten; the wait
  itself runs with interrupts on (a character is about a millisecond). Each CPU sets its SCI up at its start
  (`__cpu_sci_stdio_init`, from `__cpu_init` and `_slave_init`), the manual's initialization (13.3.2):
  asynchronous, 8 data bits, no parity, one stop bit, 9600 bit/s (n = 0, N = 22, table 13.3's 28.7 MHz
  column, 1.55% off), the internal clock with SCK unused (SCR written whole: `cpu_sci_config_set` clears
  only TE and RE, and would leave whatever else the BIOS set), one bit time, then TE alone (stdin has no
  source: the receiver stays off). 9600 and
  not the column's 19200 or 38400: those are 2.68% off, which leaves a receiver little room for its own
  error, and 9600 is the rate the emulator's SCI test measured (#149). stdout and stderr are the same line,
  in the order written, with no newline translation. A program that clears TE silences them without
  hanging: with TE at 0, TDRE stays at 1 (13.2.6). `stdin`/`stdout`/`stderr` are `__used`: a program that
  names `stderr` brings `stdio.c` in before LTO, which then kept `stderr` alone, and picolibc's `printf`,
  brought in by LTO's output (`printf` is a builtin), asked for `stdout` (`undefined reference to
  _stdout`). Measured with `sdk/tests/stdio` on the native emulator: the master's 75 characters
  (`printf` with `%d %s %f %.2f %5d %-5s %c`, `fprintf` to `stderr` with `%u %x`, `puts`) and the slave's 17
  (`printf` with `%d %f`) in `--sci-out`, byte for byte, every character 29,440 cycles after the one before;
  the control, each CPU clearing TE first, sends nothing. //? Which SH-2's TxD reaches a connector on the
  Saturn's board isn't known here: the emulator shows both. Since #26 the loop is `cpu_sci_tx.c`'s (next).
- **The log, stdout, dbgio's SCI device and a crash's text have one way to the SCI, and the log's FIFO goes first**
  (30-11-2026, #26), `scu/bus/cpu/cpu_sci_tx.c`: nothing else in the SDK writes TDR, and before anything does, the
  FIFO sends its next character. Each CPU has its own FIFO (1024 bytes), its own SCI and no lock against the other.
  - **stdout isn't put in the FIFO.** Its characters have no line to drop whole, a test or a crash that stops with
    interrupts masked must have sent what it printed, and the programs that print between measurements (bus_timing,
    field_length) would get TXI inside them. So it still polls, and waits for the FIFO as well. The wait matters at
    TXI's level or above, in a handler or with interrupts masked; below it TXI always gets to TDR before the polling
    does. The control, #48's put kept in the program, sent `wmasked two` in the middle of a masked `warn: masked one`,
    and the same text with interrupts on stayed whole. A line logged in an interrupt still goes inside a printf's
    text, whole: stdout has no buffer to know where its own lines end.
  - **The overflow line goes in with the next line that fits beside it, or when the FIFO is empty.** It was not put
    in as soon as it alone fits: with lines logged faster than the SCI sends them, it would fill the room each time
    and no line would ever go out. On the wire it is in the same place, after the lines that were kept and before any
    newer one, and the count takes in every line lost until then. After a text of dbgio's with no newline it starts
    with one. Sebas's rule (21-11-2026): the newest line is the one lost, and a line in the FIFO is never overwritten.
  - **TXI is at level 1 on the master**, under every other interrupt; TDR holds a character while TSR sends one, so
    it can wait a whole character. The slave runs at level 14, so there it is 15. TIE is set before the first
    character: the manual says TXI is asked for while TDRE is 1 (13.4, p. 380) and also when TSR's load sets it
    (13.3.2, step 2, p. 359), and this works either way. The handler is the one `__cpu_sci_init` sets for both CPUs:
    the BIOS's vector call made by the slave didn't set the slave's vector, and the old handler, which cleared TDRE
    with nothing new in TDR, sent the first character 17,000 times. It now ignores a TXI with TIE at 0.
    `cpu_sci_interrupt_priority_set` cleared one bit of IPRB's four (libyaul's), so a lower level stayed at the old
    one; it now clears all four.
  - **A crash's text goes out before the screen**, through `__cpu_sci_tx_crash_puts`, which #25 also calls: it needs
    only that CPU and its SCI, and an assert on the slave ends when `__reset` turns the slave off. It sends the FIFO
    first, with no interrupts and no wait longer than a working SCI's two characters. //? That limit is for an SCI
    left on an external clock with nothing driving it, which the native doesn't emulate: not measured. `abort` and
    `_exit` send the FIFO too; they name it as weak and it is `__used`, because GCC takes both for builtins and links
    them after LTO dropped it (`undefined reference to ___cpu_sci_tx_flush`, as #48's stdout).
  - The FIFO's counts are volatile, with a compiler barrier before the head: `cpu_intc_mask_set` isn't one (#358).
  - **The levels are a constant condition, not an `#if`**: GCC drops the call and its text even at `-Og`, and still
    checks what it drops. The build always gives `JANUS_LOG_LEVEL`, because libjanus's Release defines `DEBUG` for its
    asserts (#103). In Debug and in Release, a program with four calls below its threshold is byte for byte the one
    without them, and links no `log.o`; with the calls kept, the binaries differ and `log.o` is linked.
  - Measured on the native with #351 (Windows): a burst of 40 lines of 50 characters keeps 20, as 1024 bytes hold,
    and counts 20, and 21 with a 13-character line after it that would have fit; the 1036 characters of the 20 lines
    and the count go out with no gap. The fields with 41 lines, with 10 and with nothing take 56,150, 56,151 and
    56,150 ticks at phi/8 (Release), one tick apart. With stdout, 2 lines take 7 fields. That is the field, not the call: the 41 lines took 21,257
    ticks of CPU to format and copy. Before the test purged the cache at each sleep, the burst's field read up to 18
    ticks longer, with V-BLANK-IN taken every 449,204 cycles in every field: V-BLANK-OUT's handler had warmed
    V-BLANK-IN's code only where the purge came before it. Without TXI (the native before #351), 8 checks fail, the
    ones that need it. hello's binary grew from 88,248 to 92,248 bytes with libjanus's asserts and from 80,376 to
    84,120 without them, 2,048 of them the two FIFOs: dbgio's table names the SCI device, so it links it.
    //? The rate and the framing the cable takes are #1's and #2's; the console, Linux and macOS are not measured.
  - **Measured again after rounds r1 to r6** (03-12-2026, ec6e180b, Windows, the native of cce4f0e9), as #25, #358,
    #411 and #425 changed the assert's and the FIFO's code since: `sdk/tests/log.py` passes, 85 checks and controls.
    The fields with 41 lines, 10 and none are within one tick (Release 56,151, 56,150 and 56,150 at phi/8; Debug
    56,151 each). Without libjanus's asserts: none of the 104 expressions and no `assert` member at all; with them,
    `assert.c` and `assert_entry.sx` (the check now looks for both). Three programs cover what 6ff4fd56 left out:
    `log_output_set` (the screen has the lines, one the FIFO discarded too, the SCI keeps its own; no output set, an
    empty screen), TE at 0 (40 lines and a printf send nothing and nothing waits, the lines after TE is back go out,
    and an assert with TE at 0 reaches the screen; with TE left at 1 they are all sent), and C++ (a global object's
    constructor, a member and a template log; at trace the extra line and its argument's evaluation show). The
    slave's assert is `crash.py`'s (#25). //? A crash's wait with an SCI on an external clock: the native has no SCK.
- **A program starts and ends through GCC's start files, and its C++ runtime is libsupc++ and libstdc++**
  (24-11-2026, #48 step 4); `c++-support.cxx` is gone. The toolchain's GCC is built with
  `--disable-initfini-array` (`gcc -v`): constructors and destructors go in `.ctors` and `.dtors` (`.ctors.N`
  with a priority, N = 65535 less it), and GCC's own runtime for them is crtstuff, so `janus-main.specs`
  links `crt0 crti crtbegin init ... crtend crtn` (crt0 first: the BIOS jumps to the program's first byte),
  `janus-c++.x` lays the lists out as GNU ld's default script does (crtbegin's -1, the default `.ctors`, the
  sorted `.ctors.*`, crtend's 0), and `__sys_init` calls `atexit(_fini)` and then `_init`, as newlib's crt0
  does. c++-support's own walk had `.ctors.*` before `.ctors`, so a `constructor(101)` ran after the default
  ones, and it was linked into C++ programs only, so a C program's `constructor` functions never ran.
  crtbegin's `frame_dummy` registers `.eh_frame` with libgcc's unwinder: libsupc++ throws inside itself
  (operator new's `bad_alloc`, which the `std::nothrow` form catches, new_opnt.cc) though programs compile
  with `-fno-exceptions` (since #193 those are libjanus's and don't throw: the next decision). `janus.x` keeps `.eh_frame` (`KEEP`, as GNU's script does: nothing points at an
  FDE, and `--gc-sections` had dropped them all, so the nothrow `new` that failed never returned) and places
  `.gcc_except_table` and the `.got.plt` crti's `_init` asks for (it loads r12 from
  `_GLOBAL_OFFSET_TABLE_`). picolibc, though, is built with `__INIT_FINI_ARRAY`: its `exit` runs
  `__libc_fini_array` alone, and the `atexit` functions are one entry of that array (`.fini_array_onexit`),
  which `janus.x` didn't lay out, so since step 2 `exit` ran no `atexit` function at all; `janus.x` now
  gives it `__fini_array_start`/`__fini_array_end` around that section, and the link stops on any
  `.init_array` or `.fini_array`, which nothing here would run. GCC refers to `__cxa_pure_virtual`
  weakly from every vtable with a pure slot ("if no definition is available, resolve references to NULL",
  gcc/cp/decl.cc), which takes no object out of an archive: `janus-main-c++.specs` passes
  `-u ___cxa_pure_virtual`, or a pure virtual call jumps to address 0, the BIOS (measured). libsupc++'s
  emergency pool for exceptions is `malloc`ed by a constructor: 4 objects without threads (`Thread model:
  single`), about a kilobyte. Measured with `sdk/tests/cxx_runtime` on the native emulator: priorities in
  order, a global object and a `constructor` function run, a function-local static made once, `new`/`delete`,
  1,000 sized `delete[]` of 1,000 objects (4 MB, more than work RAM: c++-support's sized `delete[]` freed
  nothing), a 64-byte-aligned `new`, a failing nothrow `new` that returns `nullptr`, `<vector>`, `<string>`,
  `~Global` and then `destructor(101)` after `main` returns, and on the slave a pure virtual call that reaches
  the `std::set_terminate` handler; the control, a -1 in `.ctors.00000` that stops crtend's walk before the
  default constructors, fails the three checks of them. Programs keep libyaul's `-fno-threadsafe-statics`
  and `-fno-use-cxa-atexit`: with one thread model the guards would lock nothing anyway, and neither makes a
  function-local static safe when both CPUs reach it first at once. Not a runtime fault but worth knowing:
  calling a pure virtual function is undefined, and GCC is free to turn a call it can see through into
  anything (with LTO and no `__cxa_pure_virtual` it wrote 0 in the slot).
- **What of the C++ runtime would throw or catch is libjanus's own, and doesn't** (27-11-2026, #193):
  `common/c++-runtime.cxx`. Programs compile with `-fno-exceptions`, but libsupc++ and libstdc++ are built with
  exceptions, and three ways brought the exception runtime into every C++ program (`__cxa_throw`, the
  personality routine, `__cxa_begin_catch`, libgcc's unwinder and their `.eh_frame`): `operator new` throws
  `bad_alloc` and the `std::nothrow` forms catch it (new_op.o, new_opnt.o); `std::terminate` calls the handler
  inside a `try` (eh_terminate.o), and `__cxa_pure_virtual` calls it; libstdc++'s `std::__throw_*`
  (functexcept.o), which `<vector>` calls, throw. libjanus defines every global symbol of each of those
  objects (if one were left out and asked for, ld would take the object and the rest would be defined twice):
  `operator new` and `delete` in all their forms, weak so a program's own replace them
  ([replacement.functions]), the defaults calling each other as [new.delete] says, and a nothrow form calling
  the program's throwing form when the program has one (the throwing forms are weak aliases of C-named
  functions, whose addresses it compares); `std::terminate`, `std::set_terminate` and the rest, with libsupc++'s
  handler variables (eh_term_handler.o, which holds only the handler); `__cxa_pure_virtual` and
  `__cxa_deleted_virtual`; the 15 `__throw_*`. Where the standard throws, nothing in a `-fno-exceptions`
  program could catch it, and an exception with no handler calls `std::terminate` ([except.handle]), so that
  is where each goes. They get in first through the `-u ___cxa_pure_virtual` janus-main-c++.specs already
  passes: libjanus comes before `-lstdc++` in the group, and ld takes an archive's members one after another
  while they resolve something, so a reference made only from inside libstdc++ (string-inst.o's to
  `operator new`) would otherwise have taken libstdc++'s. Measured on Windows, Linux in the commit:
  libyaul-examples' c++ 122,284 to 91,068 bytes (its map: no `__cxa_throw`, unwinder or personality;
  `.eh_frame` 8,004 to 220); `sdk/tests/cxx_new` (every form `cxx_runtime` checks and a class with a pure
  virtual function) 121,548 to 89,564, `.eh_frame` 8,392 to 240; `sdk/tests/cxx_runtime` 123,900 to 115,276
  and still passing with its control; the SDK's own 205 programs, all C, byte for byte the same. What stays,
  and why: **`std::string`** (`cxx_runtime`'s map: `.text` 15,456, `.rodata` 431 and `.eh_frame` about 6,200
  bytes of the exception runtime, about 22 KB), because its members are libstdc++'s (string-inst.o, an
  explicit instantiation `c++config.h` turns on with no way to turn it off, `_GLIBCXX_EXTERN_TEMPLATE 1`) and
  catch and rethrow inside (since #240 they are libjanus's too: the next decision). **`.eh_frame`**, kept by
  `janus-eh.x`: a program with `<string>` or one built with `-fexceptions` needs it, and `KEEP` can't depend
  on whether the unwinder is linked; without either, it holds the FDEs of the libgcc and libstdc++ objects the
  program calls, 200 bytes in hello and 240 in `cxx_new`, and nothing reads them. libsupc++'s emergency pool
  (about a kilobyte of heap) goes with the exception runtime. //? libstdc++'s own code that throws one of the
  `__throw_*` and catches it itself now ends the program instead; which paths do that was not reviewed.
  **A program may compile with `-fexceptions`** (Sebas, 28-11-2026): `janus.specs` gave cc1plus
  `-fno-exceptions` after the program's own options, and the last one wins, so no program could throw at all
  and nothing ran the unwinder once the nothrow `new` stopped catching (a test of it failed to compile:
  "exception handling disabled"). It gives `-fno-exceptions` only when the program doesn't ask for
  `-fexceptions` (`%{!fexceptions:...}`), so every other program compiles as before. `sdk/tests/cxx_new`'s
  `cxx_new_throw` throws an `int` two frames down and catches it in `main`, a destructor run on the way, and
  passes on the native; its control, the same throw with no handler, ends in the `std::set_terminate` handler,
  which is where the throw would end if the unwinder found no frame. In such a program Janus's runtime still
  throws nothing: a `new` that fails and libstdc++'s `__throw_*` end it.
- **`std::string`'s and `std::wstring`'s members are libjanus's, built without exceptions** (28-11-2026, #240):
  `common/c++-string.cxx`, the explicit instantiation definitions libstdc++'s string-inst.o and wstring-inst.o
  hold, from the same headers and with the same `_GLIBCXX_DEFINING_STRING_INSTANTIATIONS`, compiled with
  libjanus's `-fno-exceptions`, so `__try`/`__catch` become `if (true)`/`if (false)` and nothing catches or
  rethrows. A program's objects come before the group and libjanus before `-lstdc++` in it, so the first member
  a program calls takes this object, and libstdc++'s stays out. It defines 404 of those objects' 406 global
  symbols (sh2eb-elf-nm, GCC 14.3.0; if one were left out and called, ld would take libstdc++'s object and the
  exception runtime with it): the two left are `char_traits<char>::compare` and `char_traits<wchar_t>::compare`,
  inline functions a program that calls them out of line emits itself. Measured on the native emulator,
  Windows: `sdk/tests/cxx_runtime` 115,516 to 91,132 bytes (`.text` 52,360 to 34,944, `.rodata` 13,628 to
  13,116, `.eh_frame` 6,432 to 220; its map: none of libsupc++'s exception objects, libgcc's unwinder or their
  symbols, where it had 9 members), all four discs passing; `sdk/tests/cxx_new`'s new `cxx_new_string`, the
  same operations on `std::string` and `std::wstring`, 94,524 bytes with no exception runtime in its map, and
  its control `cxx_new_string_libstdcxx` (`-lstdc++` before libjanus: libstdc++'s members) 129,452 bytes with
  15 of its members, both writing what the standard gives. **Not chosen: libstdc++ built without exceptions
  in the toolchain** (the way #240 named first): it takes the same members out, but a toolchain rebuilt on
  three platforms (874 s on Linux, 1,631 s for Windows) for what one libjanus source gives, and
  `CXXFLAGS_FOR_TARGET` would build libsupc++'s own exception runtime without exceptions too, which the
  `-fexceptions` programs of #193 throw and catch through; not built, not measured. //? A program built with
  `-fexceptions` whose own `operator new` throws can't catch that throw through a string member: these have no
  unwind tables (libjanus's `-fno-unwind-tables`), so the unwinder stops at their frame and `std::terminate`
  runs, where libstdc++'s would have unwound and freed the buffer; Janus's own `operator new` doesn't throw, so
  only such a program is affected. Not measured.
- **Programs and libjanus compile without `-ffast-math`** (Sebas, 24-11-2026, #48 step 5), which libyaul's
  `env.mk` and `yaul.specs` gave both, and `janus_flags.cmake`, `env.mk` and `janus.specs`' cc1 still had. Under
  `-ffinite-math-only` GCC takes every value as finite and folds `isnan()` and `isinf()` to 0: cJSON's
  `cjson_get_number_value_should_get_a_number` failed on the native emulator (`Expected NaN Was 0`, Unity's
  `TEST_ASSERT_DOUBLE_IS_NAN` on the `NAN` cJSON returns) and passed with `-fno-fast-math`. The SH-2 has no FPU,
  so every `float` and `double` operation is a libgcc call with or without it. Measured on Linux: the SDK built
  twice from one tree (samples and tests on), with and without it in both `janus_flags.cmake` and `janus.specs`,
  gives the same 85 `.bin` files byte for byte; only the 7 libraries differ, whose LTO objects carry the options,
  which shows the change reached the compile. A program that wants it adds `-ffast-math` to its own compile options.
- **`printf`'s floating point is picolibc's, which prints the shortest digits that read back as the same value,
  then zeros** (Sebas, 24-11-2026, #48 step 5), not the exact decimal expansion glibc prints. picolibc's
  `io-float-exact` (on in our build: `__IO_FLOAT_EXACT` in `picolibc.h`) is Ryu's shortest conversion limited to
  the precision asked for; its documentation promises that 17 digits read back exactly, and its own suite expects
  `%.18f` of pi to be `3.141592653589793000` under `__PICOLIBC__` and `3.141592653589793116` elsewhere
  (`test/libc-testsuite/snprintf.c`). C11 7.21.6.1p13 only recommends ("should") a correctly rounded result up to
  `DECIMAL_DIG` digits. So cJSON's `print_number_should_print_positive_reals`, written against glibc, fails:
  `%1.17g` of pi is `3.141592653589793`, not `3.1415926535897931`; cJSON prints that only after `%1.15g` didn't
  read back, and the text still reads back as the same double, which is what cJSON's printing is for. The
  alternatives were worse: `io-float-exact=false` gives digits from floating-point arithmetic with no
  round-trip at all, and an exact engine (Ryu's `d2fixed`) is not in picolibc. `sdk/tests/cjson.py` expects that
  line.
- **cJSON's own suite is the C library's test** (24-11-2026, #48 step 5): cJSON v1.7.19 (c859b25), a submodule in
  `sdk/tests/cjson/cJSON`, unchanged, its Unity suite one disc per test program as its CMake makes one executable
  per test, with Janus's flags and the definitions cJSON's CMake gives by default (`ENABLE_LOCALES` among them:
  `localeconv`). On the Linux host (gcc, cJSON's own CMake) all 21 programs pass, one test ignored
  (`TEST_IGNORE`). `parse_examples` and `json_patch_tests` read their inputs with `fopen`, which Janus couldn't
  serve then (satdisc's ISO 9660 Level 1 names, and no `open`/`read`); since #195 their discs hold `inputs/` and
  `json-patch-tests/` and they run too, with a second control (one byte of `inputs/test9.expected`). The discs put the master's
  stack at the top of low work RAM (`0x00300000`): `misc_tests` nests `parse_value` 1,000 deep and
  `cJSON_Duplicate_rec` 10,000 deep, about 280 KB, and on the default 8.5 KB stack it wrote over the vector table
  (#194). The expected text is built from each test's `RUN_TEST` lines (a test that passes prints the line of its
  `RUN_TEST`), the host's `IGNORE` line and the `%1.17g` line above; only Unity's lines are compared, as some
  tests print text of their own. The control wraps `strtod` (`--wrap=strtod`) to give back one more than it
  read, and fails `parse_number`'s five value checks with exactly the lines the same control prints on the host.
  `parse_hex4` runs through all 65,536 values before it prints, so its last line leaves at frame 1464; the
  others are done by frame 961.
- **The 2D layer is a Janus library, `liblayer2d`** (21-11-2026, #121), in `sdk/janus` beside libtga
  and libmic3d: listed in Janus's `Makefile` `PROJECTS` with its own `build-files.mk`, so
  `libjanus.cmake` builds it as it builds theirs (`janus_layer2d`), a program takes it with
  `LIBRARIES layer2d`, and the install puts its headers in `include/layer2d`. Janus is ours to change
  (above), the layer stands on it as libmic3d does, and a separate tree would have needed its own
  build and install for the same thing. Its names are ours, from the hardware and Janus, in Janus's
  style: one part a file, named for what it manages (`sprite_vram_*`, VDP1 VRAM for sprites;
  `vram_pool_*`, a region of video memory in blocks), and no SGL name (#18 puts those over it). Its
  host tests go in `sdk/tests/<part>`, as `mm` does (`sprite_vram`); `layer2d/` stays the disc test.
- **VDP1 VRAM is placed with memb** (21-11-2026, #121): one pool for each region
  `vdp1_vram_partitions_set` cuts (textures, lookup tables, Gouraud tables), its references in work
  RAM and the region itself as the pool, so nothing of the bookkeeping is written where the VDP1
  reads. TLSF (libjanus's malloc) keeps a header in front of every block, inside the memory it
  manages; pagep is memb with power-of-two pages and the SH-2's divider. Everything starts on 8 bytes,
  as CMDSRCA, CMDCOLR and CMDGRDA count. A lookup table (32 bytes) and a Gouraud table (8) are one
  block each; the characters' block is the program's choice, 32 by default (an 8x8 cell at 4 bits a
  dot; the references cost 1/16 of the region) or 8 (1/4). Loads go on Janus's VBLANK-IN DMA queue;
  whether one can land under a frame the VDP1 is still drawing is `//?` until the console says
  (#1-#3).
- **Tile sets and sprite sheets are our own code, not satconv** (Sebas, 20-11-2026, #129). libyaul's satconv
  (Nathan Misner) already converts BMP sprites, tiles and maps, but it is GPLv3 and the SDK is MIT, and Janus
  leaves it out for that (`sdk/janus/README.md`). satasset writes the formats from the hardware's own (the VDP
  manuals, htmlsaturn, Janus's macros), and satconv's code was not read for it.
- **satasset's tile map is the two-word pattern name, relative** (21-11-2026, #129). The 2D layer (#122)
  doesn't exist yet, so the map takes the form the VDP2 reads: one long word a cell, vertical flip bit 31,
  horizontal flip bit 30, the palette number in bits 22-16 (banks of 16 colours: a 256-colour bank is 16 of
  them) and the character number in bits 14-0 (32 bytes of VRAM), as Janus's `VDP2_SCRN_PND_CONFIG_8` and
  htmlsaturn's `_pixelTile` read it. The two-word form is the one with every field: the one-word forms drop
  the flips or bits of the character number, and the layer can narrow a long word to one, never widen it.
  Both numbers count from 0, the tile set's first character and the asset's first bank, so the layer adds
  where it put them. A tile is 8x8 or 16x16 dots (`CELL`), the 16x16 one the 2x2 character, its cells upper
  left, upper right, lower left, lower right. Tiles are visited left to right, top to bottom; each takes the
  first bank its colours fit in with the bank's (15 or 255 with index 0, the transparent code), else a new
  one, and the colours a bank lacks are added in the order they appear. A tile equal to one kept, index for
  index, is that one; with flips on (the default; `NO_FLIP` turns them off), equal once flipped horizontally,
  then vertically, then both, is that one with those bits. Two tiles that differ only in their bank are one
  tile with two palette numbers, as the VDP2 allows. At most 128 banks of 16 or 8 of 256 (the palette
  number's 7 bits) and 32768 characters.
- **satasset's sprite frames are VDP1 characters** (21-11-2026, #129). A sheet is cut into `FRAME`s, left to
  right, top to bottom; each is padded on the right with the transparent code to a multiple of 8 dots, the
  width step CMDSIZE holds (width / 8 in bits 13-8, height in bits 7-0: at most 504x255), and with zero bytes
  at its end to a multiple of 20H bytes, where a character starts (02-12-2026, #352: CMDSRCA is the address / 8
  with its low two bits 0, ST-013-R3 6.5, p. 103). Until #352 the padding was 8 bytes, CMDSRCA's unit, and a sheet
  whose frame isn't a multiple of 32 bytes (12x10 at 4 bits: 80) couldn't be copied as it was and drawn through the
  draw list, which asks for the 20H the same page gives: frame 1 stopped on its assert. The page is the one
  description, so 20H is the boundary; the font's glyphs (32 and 64 bytes) don't change, and `loadSprite` copies a
  sheet in one go. `//?` What the VDP1 does with a CMDSRCA whose low two bits aren't 0 isn't measured on the
  console. Its probe is `sdk/tests/vdp1_srca` (03-12-2026): a staircase character drawn with CMDSRCA at its
  address / 8 plus 0, 1, 2, 3, 4 and 8, as normal and scaled sprites, whose top bar has one dot more for each 8
  bytes the VDP1 started further on. On the native (cce4f0e9) the top bars have 1, 2, 3, 4, 5 and 9 dots: it
  reads from the address as written (`vdp1.cpp`'s `srca << 3`), which no manual page says and no console run
  has shown. One bank serves the whole sheet, numbered by first
  appearance frame by frame; at 4 bits the same 16 words are the colour bank and the lookup table, as an
  opaque word carries bit 15, which the VDP1's lookup table mode passes on as an RGB pixel (htmlsaturn
  vdp1.js). The end codes (dot 15 at 4 bits, 255 at 8) are colours like any other: a program that draws a
  sheet using them turns the end codes off (ECD).
- **A program with its own specs gets no libjanus flags** (21-11-2026, #90). `saturn_add_disc` gives
  every program libjanus's Release (or Debug) flags before its own (#100), so that a program that sets
  none keeps the binary it had. A program with `SPECS` is new, and in make its specs are its whole
  compile: `build.post.bin.mk` passes `SH_SPECS` and the program's `SH_CFLAGS`, nothing of libjanus's
  `env.mk`. So `SPECS` replaces `janus.specs` and the libjanus flags both; build.pre.mk's warnings and
  `-std` stay, as for every program. `-flto` is not one of those flags: `janus.specs` adds it, so a
  program whose specs don't (libyaul-examples' `overlay.specs`, libyaul-gdbstub's `gdbstub.specs`)
  compiles without it, as in make, and its linker script can place sections by object file.
- **A program's linker script reaches ld through a specs file of its own** (21-11-2026, #90). gcc
  writes the link spec, and so its `-T`, ahead of every `-L`, and ld looks for a `-T` script and its
  INCLUDEs only in the current folder and the `-L` folders before it (`janus-stage.specs` hit the same
  for Janus's scripts). `LINKER_SCRIPT` writes `<program>.ld.specs`, which puts the script's folder in a
  `-L` in front of the link spec (with `SPECS`, which name the script) or replaces janus.specs' `-T`
  (without). Spaces are kept in one argument with gcc's own escape, a backslash.
- **`janus.x` names its segments, and none is read, write and execute** (01-12-2026, #359). With no `PHDRS`,
  ld made the segments itself and every SH-2 link warned "LOAD segment with RWX permissions", for two reasons read
  with `sh2eb-elf-readelf -l` on hello: `.text`, `.rodata` and `.data` shared one LOAD segment (they are in one
  page of ld's page size), and `.uncached` was `WAX` itself, as it held the shared variables (`__uncached`) and
  the code that runs at the cache-through address (`__uncached_function`). Fixed in the script, not silenced:
  `PHDRS` gives code and read-only data one segment, data and `.bss` another, and the cache-through partition's
  variables and functions one each (`.uncached` and a `.uncached.function` output section right after it, at the
  addresses one section gave them). The text segment's flags are set, `PF_R | PF_X`, because picolibc marks
  exit's `.fini_array_onexit` writable and `janus-exit.x` puts it in `.rodata`; nothing writes it at run time.
  The console doesn't care: the SH-2 has no MMU, and nothing here loads a program by its segments (the disc's
  binary is `objcopy -O binary`, satsym reads sections and `___end`). Measured: hello's `.bin` is the same byte
  for byte as before (SHA-1 51c2d048), every symbol at the same address, and its link gives no warning, while
  the old script still gives the RWX one and a real ld warning still shows (`-Wl,-z,<unknown>`). The 68000's
  sound driver keeps `--no-warn-rwx-segments` (`saturn_m68k.cmake`): there code and data share sound RAM in one
  section. A program's own linker script without `PHDRS` still gets the warning, as ld lays out its segments.
- **No legacy API: libyaul's `smpc_peripheral_intback_issue()` is not in Janus** (Sebas, 21-11-2026,
  #97). Since #36, Janus sends the SMPC's INTBACK itself from VBLANK-IN's handler, every frame, with
  acquisition time not optimized, and a program only calls `smpc_peripheral_process()`. A call kept for
  libyaul's programs would either do nothing, hiding that the request moved, or send a second INTBACK in
  the same frame; a `deprecated` one would keep the old API alive. libyaul's programs are changed the way
  a port to Janus would change them: the compile test of libyaul-examples (`sdk/tests/examples.py`,
  `JANUS_API`) removes the call from their sources and names the difference in its table.
- **libjanus's CMake Release keeps its asserts, as make's default environment** (Sebas, 21-11-2026,
  #103). `janus.env.in` sets `DEBUG_RELEASE=1` and `env.mk` then adds `-DDEBUG` to the Release flags;
  `assert.h` defines `assert` only under `DEBUG`. The SDK's layers stop with an assert on what the
  hardware won't take (#120, #122, #126, #128), and a Release without them would draw something else
  instead of stopping and saying why. `LIBJANUS_DEBUG_RELEASE` (libjanus.cmake, beside
  `LIBJANUS_MALLOC_IMPL`) stands for `DEBUG_RELEASE`, default 1; a finished game that wants the asserts
  out builds Janus with 0. It reaches libjanus's own compile and its tree's libraries only: make gives a
  program no `-DDEBUG` (build.pre.mk), so `LIBJANUS_FLAGS_RELEASE`, which programs also take, has none.
  An assert keeps `__FILE__`, which make leaves as the absolute path the tree was built from: the tree's
  folder is taken off with `-fmacro-prefix-map`, so the binary doesn't depend on where the SDK sits,
  and Windows and Linux give the same one (they gave 78188 and 78252 bytes without it). Hello's A.BIN,
  the same on both, is 77228 bytes with 1
  (sha256 `55f515a1189cbabc1ed8f67c81a0064f703ce1e38ad0325c2ba97339891bf2a4`) and the old 70828 with 0
  (`0fac968c6440c8c07386c41c7f6d9f4d1c0c23159fa1714314e9037246c5528c`); libyaul-examples' `gamemath`
  pulls in `libjanus.a(assert.o)` and with it the 72 archive members of the make reference's map, 71
  with 0. Since #48 the assert is picolibc's, the standard one, which asserts unless `NDEBUG`: what is on
  and off stays so with `NDEBUG` wherever `DEBUG` isn't. libjanus's Release takes `-DDEBUG` under
  `LIBJANUS_DEBUG_RELEASE` and `-DNDEBUG` without it; a program's compile, own specs or not, ends with
  `cmake/janus-assert.specs`, where gcc adds `-DNDEBUG` unless the command line defines `DEBUG`, since a
  program may add `-DDEBUG` itself after `saturn_add_disc`, where CMake doesn't see it (libyaul-examples'
  `c++`, and `overlay`, which has its own specs).
- **A frame's VDP1 list is liblayer2d's `draw_list`, put at table 0** (21-11-2026, #120). The program
  adds sprites and shapes with a depth; `draw_list_submit` sorts them (a larger depth first, under a
  nearer one; equal depths in the order added: a stable merge sort of indices, then the tables permuted in
  place), opens the list with Janus's preamble (from the display mode in force unless the program gives
  the coordinates) and closes it with the end, and puts it with `vdp1_sync_cmdt_put` at table 0, where
  the VDP1 starts reading every frame (VDP1 User's Manual, §5.4, p. 66). Janus keeps table 0 out of
  `vdp1_vram_partitions_set`'s region for that start (`vdp1_vram.c`), so the list holds table 0 and the
  region: 2049 tables with the defaults. One more stops with
  `draw_list: more tables than the command table region holds`, an assert in the layer, which keeps them
  in Release (above); so do a character not on 20H bytes (§6.5, p. 103), a size CMDSIZE can't hold
  (Table 8.5, p. 149), a vertex outside -1024..1023 (§6.7, p. 105), colour calculation 5 or any but
  replace and shadow on a colour bank code (§6.3, p. 93), MSB on with a colour calculation (p. 97), Clip 0
  with Cmod 1 (p. 84), high-speed shrink (#133). Janus's `vdp1_cmdt_cc_t` gets the manual's 6 and 7,
  `GOURAUD_HALF_LUMINANCE` and `GOURAUD_HALF_TRANSPARENT` (pp. 93-95). The manual's pages on end codes
  and the transparent pixel (pp. 86-88) are figures our copy lost: the test's characters hold no word
  that could be an end code, and dot 0 as the transparent code is #119's measurement (`//?` in
  `sprites.py`).
- **The layer2d test decides the frame where the manual does, and by regions elsewhere** (21-11-2026,
  #120). `sprites.py` draws the list into a model of the frame buffer: an unscaled sprite, a mesh, the
  colour calculations on RGB words and axis-aligned shape edges pixel for pixel; a scaled or distorted
  sprite, a slanted edge and a Gouraud gradient are left undecided (the manual gives the drawing area,
  §6.1, p. 75, not which dot each pixel takes), with a region where each quadrant of the character lands
  or near each corner. The expected PNG holds the undecided pixels at alpha 0 and the frame check skips them.
  A half the manual doesn't say how to round (half-luminance, shadow, half-transparency of odd channels,
  p. 95) is undecided too, so the scene's colours are even.
- **libmic3d's lights: Lambert per light, the direction turned by L R, each channel kept in 0..31**
  (21-11-2026, #110). The three lights are the rows of the light matrix (directions) and the columns
  of the colour matrix (colours); `light_dir_set`, `light_color_set` and `light_toggle` set them, and
  they start off. Two descriptions disagreed and one was chosen each time:
  - *Each light's reach is kept at 0 before the lights are summed*, not the colour matrix times the
    signed products as `__light_transform` did: with the signed sum, a light behind a vertex takes its
    share away from the lights in front of it (a red light from one side darkens the red a white light
    gives the other). Then each channel is floored and kept in 0..31 instead of masked to 5 bits.
  - *The light turns into the mesh's space by L R*, not L (-R^T): render.c turns a point by R p, so a
    normal turns to R n, and -d . (R n) = -(d R) . n. The old product was right only for a symmetric
    R. Measured on htmlsaturn with libmic3d's original maths behind the new API (`mic3d_light0..2`,
    frame 18, the cube turned 38 degrees about Y): the floor, turned away from every light, wrapped
    to 13 instead of 0 (20 20 13 with three lights), and the cube's corners came out turned the wrong
    way (22 where 8.26, 13 where 30.84); with the new maths every table of the three cases is within
    one step and the floor is 0.
  - A table's entry of 0 *darkens* the part by 10H and 31 brightens it by 0FH (VDP1 User's Manual
    ST-013-R3, Gouraud Shading Processing, page 64, Table 5.3): a vertex no light reaches is darker
    than the part's colour, not black.
- **The SCU's DMA does not reach low work RAM** (21-11-2026, #110). SCU User's Manual (third version,
  1994), 2.1 DMA Transfer, page 17, Figure 2.2: a DMA started from the main CPU reaches Work RAM-H,
  the A-Bus and the B-Bus. `__gst_put` already sent tables in low work RAM with the CPU's DMAC;
  `__light_gst_put` now goes through it too instead of always using SCU DMA level 0.
- **Low work RAM is a TLSF heap of its own, apart from malloc's, made on the first call** (25-11-2026, #39).
  `lwram_malloc`, `lwram_memalign`, `lwram_realloc` and `lwram_free` (`mm/lwram.h`, `kernel/mm/lwram.c`) over the
  whole MB at `0x00200000` (`map.h`'s `LWRAM`, `LWRAM_SIZE`). Not one heap over both RAMs (TLSF takes several
  pools): malloc would then hand out low work RAM once high work RAM is full, and a block the SCU's DMA must move
  (the VDP DMA queue, `gst_put`) would land where that DMA doesn't reach (above). TLSF and not memb: blocks of any
  size, and its control block and headers live in the zone itself, which the CPU alone reads (memb is for VRAM,
  where nothing of the bookkeeping may go). Made on the first call, not at start: a program that never calls it
  finds low work RAM as the BIOS left it, and the SDK's programs didn't change by a byte. When a CPU's stack top is
  in low work RAM the heap is the part from `0x00200000` up to that stack's end, its top less its size (#218, since
  #194 gave stacks a size): TLSF writes its control block at the pool's start and a header at its end, so a pool
  over the whole MB would write over the stack. With both stacks there, up to the lower end; with too little below
  it for the control block and one block (the cJSON discs' stack is all of low work RAM), no heap. What is above a
  stack is not the heap's (a second pool could take it; no disc asks for it). Measured 27-11-2026 with
  `tests/lwram`'s `lwram_below`, a 256 KB stack at the top: the twelve checks pass against a 786,432-byte heap
  (11 fill blocks of 64 KB, not 15), and the allocator before #218 fails eight of them (no heap).
  Measured on the native emulator with `sdk/tests/lwram` (576058c). Left aside: the same heap made at start in
  `__mm_init`, which measured the same layout (3,188 bytes of control block, 15 blocks of 64 KB) but changed every
  program's binary and wrote into low work RAM whether the program used it or not.
- **What is used of the four memories without an allocator is read at run time, from those who place things there**
  (02-12-2026, #388).
  - **VDP2 VRAM and colour RAM: a query (`vdp2/usage.h`), not a build step and not a watch.** The places are worked
    out as the program runs (`plane_layer_set` plans when it is called, dbgio takes its bytes when it starts), so no
    tool sees them at build time; and the VDP2 keeps no record of its own. So it counts what it is told, once where
    ranges overlap: dbgio's 16 KB and 16 colours while it is started with its default parameters, the colour RAM the
    libraries' palettes take (the claims they already make to dbgio for #355, read back, so nothing new is asked of
    them), and the ranges a program adds, its own and its layers' (`plane_layer_usage_add`, `rotation_layer_usage_add`,
    called by the program after each set). Dead: liblayer2d adding its layers by itself in `plane_layer_set`, which
    would change every program with planes, and #388 asks that a program that uses none of it doesn't change by a
    byte. Colour RAM's size is its mode's: in mode 0 the VDP2 writes each entry in both halves (ST-058-R2 Figure 3.10,
    p. 44), so it has 800H bytes and a range in the second half counts as the first's.
    //? The coefficient table in colour RAM (RAMCTL CRKTE, p. 45) is nobody's claim: a program that puts it there
    //? adds it itself.
  - **The RAM cartridge gets a heap, as low work RAM has** (`mm/dram_cart_heap.h`): a TLSF pool over the cartridge
    `dram_cart_init` found, from `dram_cart_area_get` for `dram_cart_size_get` bytes, made on the first call, its
    blocks in `mm_stats_walk` as `MM_STATS_TYPE_DRAM_CART`. One pool for both sizes: Janus's detection gives the 1 MB
    cartridge's last DRAM #0 mirror (0x22580000) as its area, right before DRAM #1 (0x22600000), one range of 1 MB
    (`dram-cart.h`'s map). Before a cartridge is found the calls give NULL and the pool stays unmade, so a later
    `dram_cart_init` still gets its heap. Measured on the native since 03-12-2026 (below); //? no console run has
    had a RAM cartridge yet.
  - **Sound RAM: `scsp_sound_loaded`.** `scsp_sound_free_get` gives 0 both before the driver and when it is full;
    the driver's end (`_next`) is never 0 once it is loaded, so that tells them apart.
  - **What #388 adds to a library's file is at its end, its include with it.** A line added above moves the
    `__LINE__` of every assert below it: with the three functions in the middle of dbgio's `vdp2.c`, hello, music
    and the other programs with dbgio, none of them using #388, changed by 16 bytes: line numbers 719 and 730 became
    764 and 775.
  - Measured on the native emulator with `sdk/tests/perf_meter.py` (`perf_meter_times`): VDP2 VRAM 94,384 bytes
    used of 524,288 (dbgio's 16 KB, a 512x256 bit map's 64 KB at 4 bits, the record's and the program's own
    ranges), colour RAM 230 of 4,096, sound RAM 524,288 used and 0 free after the driver and samples until none
    fits, each what `perf_meter_test.h` says; its stale control reads them before anything is taken (16,384,
    32, and sound not known) and fails all three. A program that uses none of it: of the SDK's 561 discs, built with and without
    #388 at the same path, the 556 that don't link libmeter are the same byte for byte; the five
    `game2d_meter` ones show the meter's memory, so they change.
  - **The cartridge is measured on the native's RAM cartridges** (03-12-2026): `saturn_headless --cart ram-1m|ram-4m`
    puts the RAM cart `cart.cpp` already had (its maps and IDs are Yabause's and Mednafen's, //? there) in the slot,
    and `--dump` writes its DRAM as `cart-dram.bin`. `perf_meter.py` runs the figures disc with `--cart ram-1m` by
    default and walks the heap's blocks in that DRAM from the buffer's first byte, where both areas Janus finds
    start: 1 MB, used 57,524 and free 991,052; 4 MB, used 57,524 and free 4,136,780; in both the one used block is
    the program's 54,321 bytes rounded to 54,324, and the meter's row is those figures. `--cart none`: no row. The
    stale control, the memory read before `dram_cart_init`, fails it with both cartridges ("the meter shows none,
    and the slot has a cartridge of 1048576 / 4194304 bytes"). Nothing in `sdk/janus` changed, so no other disc did.
- **satasset's models come from Wavefront OBJ and MTL first, glTF next** (Sebas, 21-11-2026, #85). OBJ is
  plain text that every modelling tool writes, so its reader is a page of our own (`tools/asset/model.c`)
  and no third party's code comes in; glTF carries normals, materials and textures in one file at the price
  of a JSON and binary reader, and comes after through the same writer (#141). The reader takes `v`, `vn`,
  `f` (three or four corners), `mtllib`, `usemtl` and the MTL's `newmtl` and `Kd`; it reads past what
  changes nothing the VDP1 draws (`vt`, `o`, `g`, `s`, the MTL's lighting terms) and refuses every other
  statement, a face of five corners and an MTL `map_Kd` (textures are #140), so a model is never drawn
  with part of it silently gone. The coordinates go as they are, rounded to fix16: with #109's camera
  (up (0, -1, 0)) a model's +Y is drawn up the screen, so a Y-up model from a tool stands without a turn,
  and OBJ's counter-clockwise faces are the ones libmic3d's back face cull keeps (`sdk/tests/model`
  checks both on htmlsaturn). A point is a distinct (vertex, normal) pair the faces use, so a vertex
  with two normals (a hard edge) becomes two points, as libmic3d keeps one normal a point; the normals
  are normalized, since libmic3d's light takes the dot product as the intensity (`light.c`). A triangle
  repeats C as D (VDP1 User's Manual ST-013-R3 p. 127: two vertices at the same coordinates draw a
  triangle). A material's `Kd` goes to 8 bits a channel and then to 5, the step a PNG's pixel takes, so a
  colour picked in a tool is the same in a model and a picture; a face with no material is white, the
  tool's choice. The MTL files a model reads go in a depfile, so changing a material converts it again.
- **A model's polygons take colour mode 000, as the VDP1 manual says** (21-11-2026, #85). The polygon
  draw command's figure (ST-013-R3 p. 126) has CMDPMOD's colour mode bits 5-3 at 000, and the colour mode
  section says to set 000B for non-textured commands (p. 89); the colour is CMDCOLR, an RGB code with its
  MSB set (p. 91). #109's test scene gives its polygons mode 5 (0x00E8) and htmlsaturn draws them; what
  the hardware does with 5 on a polygon is not known, so satasset's mesh writes the manual's 0x00C0
  (ECD and SPD at 1, as the figure has them, and replace).
- **satasset's pcm format keeps the WAV's samples as they are, mono, 44.1 kHz or less** (Sebas,
  21-11-2026, #84). A slot plays 8- or 16-bit two's complement (SCSP User's Manual ST-077-R2 p. 37, Table
  4.13), so `pcm` keeps the WAV's depth, flipping the top bit of 8-bit samples (unsigned around 128 in a WAV)
  and giving 16-bit ones as words. A slot plays one channel, so a stereo WAV is refused: two mono files, one
  slot each, panned by the program. Nothing is resampled: the slot steps the samples at the source's own rate
  with OCT and FNS (p. 73-74), which satasset works out (`<SYMBOL>_OCT`, `_FNS`, rounded half up, integers
  only), and that reaches 44100 / 256 Hz to 44.1 kHz, the source rates the manual gives (p. 10); outside it
  the WAV is refused, for the sound tool to resample. A WAV larger than sound memory (4 Mbit, p. 4) is
  refused; a longer sound than one slot's 16-bit LEA reaches converts, for the driver to play in parts
  (#106). The byte order of a 16-bit sample in sound memory is not in the manual's words: the word goes
  through the big-endian SH-2's compiler, high byte first, the order the 68000 and htmlsaturn's engine read
  it (`//?` in `tools/asset/pcm.c`). The pcm sample writes the SCSP's registers from the SH-2 with bit
  positions from htmlsaturn's scsp.js, since the manual's Figure 4.2 is a drawing whose columns don't
  survive its text; its check therefore reads the slots as htmlsaturn's engine decodes them, against the
  WAVs read by Python's `wave` module, never the words back with the same positions. The BIOS leaves the
  68000 running its own driver, which writes the slots too: in htmlsaturn it rewrote slot 0's OCT/FNS after
  the sample had set them, so a program that drives the SCSP from the SH-2 stops it first with SMPC's SNDOFF,
  as `sdk/tests/m68k` does before loading its program. The SH-2's sound API is #106's.
- **A program's link depends on the stage's files it reads, by name** (21-11-2026, #139). gcc
  reaches libjanus through the specs (`crt0.o`, `janus-crt0.o` since #191, and `init.o` as start files, `-ljanus` as the lib,
  `c++-support.o` for C++) and the optional libraries through a bare `-l`, so CMake saw no file:
  `janus_stage` only ordered the builds, and a rebuilt `libjanus.a` left every program stale until
  a build from scratch. `saturn.cmake` puts the four stage files on every program's `LINK_DEPENDS`,
  and each `LIBRARIES` archive on its own; the specs keep `-ljanus` where make's link order has it.
  Every program gets the four, its own `SPECS` too: CMake can't read a specs file to see what it
  names, and an extra link gives the same bytes, while a missing one is this bug. The same names
  work against an installed Janus (its `sh2eb-elf/lib`): installing it again links again.
  `sdk/tests/relink.py` checks it (libjanus.a, init.o and libtga.a each changed in a built folder),
  with three controls, each failing at its own step: both lines taken out, the start files taken
  out of the list, the `LIBRARIES` line taken out. Janus's linker scripts (#188) and specs files
  (27-11-2026, #192) are named the same way, since gcc and ld find them by name too: `janus.x`, the
  `janus-c++.x` and TLS fragments it INCLUDEs, `janus.specs`, `janus-main.specs`, `janus-main-c++.specs`
  and `janus-stage.specs` on every program's `LINK_DEPENDS`; `janus.specs` and `janus-assert.specs`,
  which the compile reads too, on its sources' `OBJECT_DEPENDS`, so a change there compiles the program
  again (not only links it: its cc1 spec is half of a program's flags), and libjanus, which compiles
  without them, is left alone; a stage specs file a program's own `SPECS` names by name the same; and
  `ip.specs` and `ip.x` on the IP.BIN's command. relink.py changes each one by a comment and must see
  what reads it done again, nothing more, the same bytes; four more controls (`scripts`, `specs`,
  `compile`, `ip`) take one line each out. Not used: CMake's
  linker depfile (`CMAKE_LINK_DEPENDS_USE_LINKER`, `ld --dependency-file`), which would also
  catch what a linker script INCLUDEs; ld would name `libjanus.a` by the absolute `-L` path and
  Ninja's rule by one relative to the build folder, two nodes to Ninja. Not measured.
- **libmic3d cuts a face at the near plane and at guard planes, and sends what is left as quads**
  (21-11-2026, #112). A face with a corner before the near plane is cut in view space, before its back face
  test (a corner behind the eye has no screen point), and the faces entirely in front of it go the way they
  went: the VDP1 VRAM of every earlier mic3d run, and of a near floor entirely in front and entirely behind,
  is byte for byte what libmic3d left before #112. The near plane alone is not enough: a corner on it
  projects at d / near = 2^(level + 1) times its x and y, 256 at the default level, so a floor four units
  from the eye's axis already lands past the 11-bit vertex coordinates the VDP1 takes, -1024..1023 (VDP1
  User's Manual ST-013-R3, §6.7, page 105). So the face is cut by four guard planes too, |x| and |y| <=
  (1022 / d) w, which keep every corner inside that range by one pixel; what is left, three to nine corners,
  goes out as a fan of quads from its first corner, a triangle repeating its last corner. Each quad is a face
  of its own from the far cull on (far, off screen, sort, orientation). A cut corner's colour is taken at the
  cut: with lighting, from the vertices' light in fix16 before the floor (`__light_vertex_channels`), so it
  is one floor from the float colour and not two; without lighting, a Gouraud face's own table, read from
  VDP1 VRAM where the VDP1 reads it (a word read the CPU may do, §2.1, page 19), after `gst_put`'s transfer.
  The quads' tables are libmic3d's own, `light_gst_set`'s pool, which a program with Gouraud faces that
  can cross the plane must give even with lighting off: a pool too small stops on a named assert. An
  orthographic camera keeps the whole-face cull (`//?` in render.c: its guard planes differ).
- **A cut textured face takes the whole character on each of its quads** (21-11-2026, #112), as an
  untextured one is cut. The VDP1 maps a whole character onto a quad and takes no texture coordinates, so
  no cut quad shows exactly its part of the character. `sdk/tests/mic3d/near_texture.py` measured the near
  floor's textured quad against the perspective-correct picture, pixel by pixel, with the VDP1 modelled as
  the bilinear map of the character onto the quad (its control: the scene's own textured quad, far and
  facing the camera, 87.9 % right, and 12.1 % with a flip lost). Culled, as before #112, the face loses
  every pixel it covers (6672 to 11081 at the three depths). The whole character on each quad covers
  exactly what is left, no pixel missing and none outside, with 34.1 to 59.2 % of the pixels the right
  colour; the same face uncut, where it can be drawn whole, scores the same (34.1 % at z 197, 57.9 % at
  z 194): this close to the eye the bilinear map is as far from perspective on the whole face as on its
  pieces, and drawing the face whole is possible only until a corner is behind the eye (0 pixels at
  z 199 and 201). On the 2x2 checkerboard a random colour scores about half, so the measure separates
  drawn from not drawn, not one mapping from another; what would show the near texture right is
  subdividing the face before the VDP1, which is not #112's.
- **What a cut face costs the master, measured with #114's counters** (29-11-2026, #112), on the native at
  94cdeaa: the near discs' own frame times (`mic3d.py --near-case`, the master's FRT at phi/8, which counts
  each instruction's cycles since #73), each run twice with the same ticks. The control is `mic3d_f1`, the
  same scene and frame without the near floor: 554 us. The floor entirely in front (`mic3d_near4`), three
  faces drawn whole, 672 us: 118 us for its 8 points and 3 faces. Against that whole floor, the floor cut at
  z 197 (`mic3d_near0`, two faces cut into four quads, one whole) is 1033 us, +361; at z 199 (`mic3d_near1`,
  three cut into four quads and one quad off the screen) 1142 us, +470; at z 201 (`mic3d_near2`, three cut,
  three quads drawn) 1095 us, +423; one face cut by the guard planes alone (`mic3d_near6`, #142) 834 us
  against its own uncut 672, +162. So a face that goes through the cut costs about 140 to 180 us more than
  the same face drawn whole, which is about 5 times a whole face here. The floor entirely behind the plane
  (`mic3d_near5`, all three culled by the cut) is 722 us, 50 us over the floor drawn whole: about 17 us a
  face to find nothing left. All unlit. What this leaves out: the native is about 19 % short of the
  console on mic3d_dual (be84574) and emulates no data cache (#116), so the console's figures are expected
  higher; which part of the cut (the fix16 divisions of each edge's cut, the VRAM read of an unlit Gouraud
  face's table, the quads' own culls) costs what is not split.
- **A textured face near the eye is drawn as pieces of its character, held in a table beside the texture list**
  (30-11-2026, #147). **The data:** `texture_pieces_t`, one a texture slot (`tlist_pieces_set`), says where a
  character's pieces are, their size and how many columns and rows. The program makes it with `tlist_pieces_make`
  from a character already in VDP1 VRAM, so `texture_t`, the mesh format and satasset stay as they are and any
  model can use it. Not chosen: the pieces in `texture_t`, which is 4 bytes in every texture list, satasset's
  included; or in the mesh format, which fixes a program's VRAM cost when the model is converted.
  **The VRAM:** a character is its rows with nothing between them, and a command can't skip part of a row
  (ST-013-R3, 6.5, p. 103). So rows cost nothing, each being some of the character's own rows, and more than one
  column costs one copy of the character, column by column, however many columns and rows: 2,048 bytes for a
  32x32 RGB one. A road whose character's rows follow its depth needs no copy.
  **The choice** is the program's, by distance: `render_subdivide_set` takes a distance in front of the eye, and a
  face whose texture has pieces and that has a corner nearer is drawn as them. `RENDER_SUBDIVIDE_NEVER` (the
  default) and `RENDER_SUBDIVIDE_ALWAYS`, set before a mesh, choose by mesh.
  **The geometry:** the face is cut evenly in view space, before anything divides by depth, so each piece covers
  the part its character is of. Each then goes through the near plane, the guard planes, the far level, the off
  screen cull, the sort and its own Gouraud table (`light_gst_set`'s pool: a lit or Gouraud face takes one for each
  quad). The back face test is the whole face's: a piece a few pixels across can come out turned around once its
  corners are whole pixels, and culling it would leave a hole (the projection refused that decision first). A
  face flipped by its own control takes its pieces from the other end.
  **Measured with the model** (`near_texture.py`, on #112's floor: the textured quad, the scene's checkerboard
  with each texel 4x4 dots, so the picture is the same; the old table came out the same). Right pixels, whole
  to 4x4: 34.1 to 100 % at z 197, 52.9 to 100 % at 199, 59.2 to 100 % at 201, 57.9 to 100 % at 194 and 53.2 to
  100 % at z 195 moved to the side. That 100 % flatters the pieces: the checkerboard has 4 squares a side, so each
  piece is one colour. The distance from perspective doesn't depend on the picture: whole, 7.37, 8.81, 9.00, 3.53
  and 4.03 texels of 32; 4x4, 0.35, 0.44, 0.54, 0.25 and 0.29, with 99.3 % of the pixels or more within one texel.
  4x4 takes 14, 10, 7, 16 and 16 quads, where the whole face takes 1, 2, 2, 1 and 1, and 2,048 bytes. 4x2 takes
  half the rows and is between them: 93.6 to 97.7 % right, 0.30 to 0.73 texels. One column by 4 rows takes no more
  VRAM, but this quad's depth changes the most along the columns: at four of the five it hardly moves the distance
  (7.29, 9.43, 3.44 and 3.91 texels, at z 199 farther than the whole's 8.81) and at z 197 and 199 it gets 6 to 14
  points fewer pixels right. With the character's sides swapped on the quad it would be near 4x1's figures, 72.9 to
  89.1 % and 0.95 to 2.29 texels, at no VRAM: worked out from the symmetry, not run.
  **Measured in the frame** (`subdivide.py`, native): every one of the twelve discs' lists, pieces' characters,
  Gouraud tables and vertices match the projection, including cut pieces, flipped characters, the light and the
  orthographic camera. With a pixel of tolerance, as #109 gives a vertex, the quads drawn as 4x4 pieces are 0.06
  to 0.26 texels from perspective, against 1.01 to 6.62 whole in the same place, and no pixel of the floor is left
  out, where a quad drawn as pieces meets one drawn whole too.
  **The cost to the master** (native, FRT): the six quads whole, 297 us; with 4 of them as 4x4, 64 pieces,
  3,875 us, so about 56 us a piece, near what a whole quad takes; with 2 as 4x4, 2,185 us. A distance no quad is
  within costs 39 us (336), about 10 us for each of the four quads it asks about. So a 4x4 face is about 0.9 ms,
  5 % of a frame: the distance has to keep it to the few faces that need it. The console and its data cache are not
  measured, as #112's costs.
  **The control:** the default draws no pieces, and with it the 36 mic3d discs that have a split twin and the 36
  twins leave VDP1 VRAM, colour RAM, the VDP2 and the frame byte for byte as with c80a1d8's libmic3d, on c80a1d8's
  native; `split.py` passes 36 of 36 with both. A distance no quad is within leaves VDP1 VRAM and the frame as a
  distance of 0. The default isn't free: on the 29 of those master-only discs with no inserted command and no
  short pool, the master's frame went from 7 us less to 40 more (-0.7 to +3.9 %), one run each on the same
  emulator. How much of it is the new tests and how much the code's placement is not split.
  //? Two faces that meet cut differently don't share the points on the side between them, and two cut pieces each
  work out the corner the cut makes, so a pixel could be left out there: none is in the test's frames, which is not
  a proof.
  **What the frames need of the native: #346's DSTA.** c80a1d8's `saturn_headless` was built twice in one tree, the
  only difference #346's read of DSTA (7d9c00b and 534c3e3, `system_bus.cpp` and `.h`, not merged yet). With it
  `subdivide.py` passes 12 of 12. Without it cases 1, 2, 6, 7 and 10 leave the frame empty and fail on the frame
  checks alone, their lists and tables being right; the other seven pass, with the same last frame on both builds.
  Those five draw 29 to 66 quads and the seven 6 to 27; the limit between them isn't measured. In case 6 at
  c80a1d8, the one traced, the master waits for ever in `vdp1_sync_render` (`vdp_sync.c:523`), where #346 found it.
  The frames and the times above, first taken on 186e456 with DSTA and other changes, are the same times with
  DSTA alone on c80a1d8.
  //? Case 6 also draws at f2c4ca2 (#329's merge, no DSTA), where `mic3d_dual` hangs: which of the two hangs may
  follow the transfers' timing, which isn't measured.
- **At 352x224 the clear polygon starts where the manual's figures say, as in every other mode** (01-12-2026, #381).
  #111 had kept libyaul's row 182 there. Sebas chose to change it before the console run: the manual's figures
  (ST-013-R3, section 4.4, pp. 49-50) are only sure of rows 0 to 174, so 175 to 181 had neither the erase nor the polygon.
  It starts at row 175 on NTSC and 171 with single-density interlace; on PAL the erase reaches every row, so it's
  skipped. A few more rows are painted each frame on NTSC, and none on PAL.
  **What changes in VDP1 VRAM,** against c3b772fd: on NTSC two words of the clear polygon's table, CMDYA and CMDYB
  (4EH and 52H), 0046H to 003FH, or 003BH with single density; on PAL, with or without it, those two to 006FH, the
  last row, and CMDCTRL (40H) 2004H to 6004H, the skip. Measured on the native (Windows, 99fb11aa's emulator
  sources): 53 of the 56 discs compared, the viewer's and the models' among them, change those two words and
  nothing else in VDP1 VRAM, colour RAM, the VDP2 (but each disc's times) or the frame, and the two gst_wait discs,
  at 320x224, nothing. `mic3d_dual` also changes the times and hashes it leaves in VDP2 VRAM. The four 352x224 modes'
  discs change the words above alone, and the five other modes compared, with their orthographic discs, nothing.
  **`mic3d_dual`'s hashes change,** since they include that table: 8495AA7A and E476C468, equal in 32 of 32 steps,
  where the native and the console gave 7AE2063A and 4B9F85C8. `mic3d_dual_stale`'s are 4F578417 and C73AA111. The
  console hasn't run either since.
  `mic3d.py` now checks the polygon's corners on every disc it checks the list of. On c3b772fd's discs it
  fails as it must: `mic3d_f1` and mode 6 name the corners (row 182 and not 175), and mode 37 (PAL) CMDCTRL.
  Not run on the console: whether those rows did keep the frame before. `mic3d_clear_rows6` has the new row, and
  built at c3b772fd the old one.
  //? The polygon's ECD and SPD are still 0, where chapter 9 (p. 157) asks for 1 in a part with no character. What
  that draws with colour 0 is the console's to say, so it's left as it was (#381).
- **libmic3d follows the VDP2's display mode, in units of the dots of 320 and 352** (01-12-2026, #111). It had one
  mode, 352x224, in two macros (`SCREEN_WIDTH` and `SCREEN_HEIGHT`, gone). `sdk/janus/libmic3d/display.c` works out
  each mode from TVMD.
  **The modes:** TVMD's table (ST-058-R2, pp. 16-17) allows 64: 224 and 240 lines on NTSC, 224, 240 and 256 on PAL,
  at 320, 352, 640 and 704 dots, each with no interlace, single- and double-density; and the exclusive monitor's
  four, 480 lines and no interlace.
  **The mode is read, not passed.** libmic3d compares TVMD's mode bits (Janus's copy) at the start of each call that
  depends on them, and works everything out again when they change, with the projection the program last set.
  Not chosen: the mode as an argument of `mic3d_init`, which the program would keep equal to the VDP2's by hand,
  or read only there: a program that sets its mode after it would draw in another.
  **Units.** A dot is half as wide at 640 and 704, and half as tall in double density. The field of view, the near
  and far planes and the orthographic scale are in dots of 320's and 352's shape, so the same program draws the
  same picture in a finer mode, with the same culls and sort. Not chosen: the view distance in the mode's dots,
  which would double the near and far planes at 640, and with them what's drawn. The projection is in the dots of
  the finer way, and the view matrix's row of the other way is halved, so a point, the cut, its guard planes and
  the pieces pay nothing for it. The other row isn't doubled, which would halve how far a point's coordinate
  reaches. At 352x224 nothing is halved.
  **The frame buffer** is the program's (`vdp1_env_set`): 8 bits at 640 and 704, 16 at 320 and 352, and HDTV on the
  exclusive monitor (ST-013-R3, Table 4.2, p. 37), or it stops on an assert. So do, in 8 bits, Gouraud shading and
  any other colour calculation (6.3, p. 93), the RGB colour mode, and an RGB colour in a part with no character
  (chapter 9, p. 157), as the 2D layer's (#128).
  //? Chapter 9 also asks for MON at 1 in 8 bits, against 6.3 (p. 97), where MON draws no colour: it stays the
  program's. Not measured.
  **The exclusive monitor is drawn, though #128 refused it:** the VDP1 draws 320x240 or 352x240 and each dot covers
  2x2 of 640x480 or 704x480 (Table 1.2's notes, p. 14: one colour to each 4-pixel group), which is how
  the two meet. #128's entry says neither manual has it. The 2D layer still refuses it.
  **Double density is one list, put once.** The VDP1 takes the same coordinates, 0 to 447, 479 or 511, and draws
  the lines FBCR's DIL picks (4.2, p. 43), which Janus's `vdp_sync` sets each field (#128). It asks for the 1-cycle
  mode there, Janus's automatic interval.
  **The rotated frame buffer is refused:** what's on the screen and the shape of its dots are the VDP2's rotation
  parameter's (1.2, p. 15), so there's no screen to centre on or to clip to, and nothing in Janus sets that side.
  **The clear polygon** starts at the first row the V-blank erase isn't sure to reach: (dots a raster - 200) x
  (rasters a field - those displayed) dots (p. 49), over the 8 (X3 - X1 + 1) a row takes; 640 and 704 take what 320
  and 352 do, EWRR's unit being 16 dots there. On PAL it reaches every row of most modes, and the polygon is
  skipped. On the exclusive monitor it paints every row: the erase can't run during the display (p. 48), and
  libmic3d can't tell whether the program's interval uses the V-blank's. Table 4.5 is for no interlace.
  //? With interlace a raster less is taken than Table 4.4's, since two fields share one, which neither manual says.
  **352x224 first kept its row, 182,** so a program there left the VDP1 VRAM it did, the control below. The same
  figures give 175 on NTSC, and #381 (below) took that exception out.
  **#147's choice stays:** the distance from which a face is drawn as pieces doesn't depend on the mode. At 640x224
  and 704x448 (`near_texture.py --mode`) the 4x4 pieces are 0.35, 0.44, 0.54, 0.25 and 0.29 texels from
  perspective, 352x224's figures, with as many quads: the error is the depth's ratio across a piece, and the mode
  changes only its dots. In 8 bits a character is in a palette mode, whose pieces `tlist_pieces_make` makes as well.
  **The test** (`sdk/tests/mic3d/modes.py`, native) runs a disc a mode, and 25 with the orthographic camera.
  `projection.py` works each mode out from the manuals' tables, and its erase matches Table 4.5's ten TV figures.
  All 89 pass (Windows, 99fb11aa's emulator sources; at c3b772fd, before #381): the list, the vertices, the clear
  polygon and the frame in all 64 modes. 42 of them have nothing else to say. In 18 the native leaves out a face with an edge over 999 dots
  (#146, 20 discs): in those discs that face's list and vertices are checked and its dots in the frame are not
  there to pass, so in 10 of the double-density modes one untextured face isn't seen on either field. In the four
  352x224 ones the clear polygon is the one that mode keeps (#381, 5 discs). Every other untextured face with room
  for a region has its colour on the lines of both fields. A disc that goes from 352x240 to 352x448 after four frames
  leaves what 352x448's does, and the seven discs that ask for what libmic3d refuses stop on the assert that names
  it. The test's own controls fail as they must: 352x448's disc checked as 352x224, and its frame with either field
  blanked, on every region's line of that field and on none of the other's.
  **The control, 352x224:** of the 56 discs of the base that aren't split twins (mic3d's but `mic3d_dual_stale`, the
  models' and the viewer), 53 leave VDP1 VRAM, colour RAM, the VDP2 (but each disc's times) and the frame byte for
  byte as 99fb11aa's. `mic3d_dual` differs only in the times it shows, and gives the same two hashes. The two gst_wait
  discs run at 320x224, and in their first three tables the clip, the origin and the clear polygon are now 320's.
  `split.py` passes on 55 pairs, six of them mode discs.
  **The cost to the master** (native, one run each): a frame takes 1.4 to 12.6 % more than with 99fb11aa's, 5.8 % on
  average over the 47 discs that leave their time, #372 and #375 included: 678 to 704 us on `mic3d_f1`, 4,568 to
  4,838 on `mic3d_subdivide1`, and the most on frames of about 300 us. `mic3d_dual`: 17,654 to 18,239 us alone
  (3.3 %), and 15,481 to 16,021 split. How much is the code's placement and how much the work (the bounds read from
  memory, where they were constants, the mode compared at each call, and the checks at each frame and command) is
  not split.
  Not run on the console: `clear_rows.c`'s 24 discs, one for each NTSC mode, show whether a row keeps the frame
  before. Nor on Linux or macOS.
- **The pieces' columns are checked where they are drawn, not only where they are made** (30-11-2026, #375).
  `render.c` holds a row of a face's points on the stack, `TEXTURE_PIECES_COLUMNS_MAX` + 1 of them, and only
  `tlist_pieces_make` checked the count, so a `texture_pieces_t` filled by hand went past them. Reproduced first
  (`sdk/tests/mic3d/pieces_limit.py`, native): 9 columns by hand end in an illegal instruction exception and 255
  put no list. Both now stop on one assert, the one `tlist_pieces_make` gives, which names the limit and the
  count. It isn't in `tlist_pieces_set`, which keeps the program's array and not a copy, so the program can change
  the array after it. Rows have no such limit. The two points a review had only read in the code were right:
  `mic3d.h` still described the slave's entry from before #49, and now says what `slave.c` does with the job
  system; and the subdivision discs and `mic3d_insert` had no split twin. `mic3d_insert` has no mesh, so its twin
  only checks that a frame without points is the same split.
- **A frame's commands stop at the program's command table region, read when the frame starts** (30-11-2026,
  #372). Command i goes to table 4 + i, counted from the start of VDP1 VRAM, and Janus's default region ends at
  table 2048, so 2045 fit; the assert let 2047 through, two tables over the first texture. The limit is now the
  region's (`vdp1_vram_partitions_get`) or the work area's, whichever is smaller. It is worked out at the frame's first
  command, not at `mic3d_init`, because a program can set its regions at any time, and it is checked again before
  the list is put; a frame's other commands pay the one compare the old assert did. The work area holds 2047: entry
  0 of the sort's pool is the end of a list. The command is now taken before its sort entry, since the 2048th wrote
  its entry past that pool before it stopped. The assert names what is full and its size, as #144's pool's does.
  Reproduced first (`sdk/tests/mic3d/table_limit.py`, native, 99fb11aa's libmic3d): its four rows with one command
  too many fail, three of them with 32 bytes of the texture overwritten, and its four that fit pass; now all
  eight pass. Seven of the other discs compared leave VDP1 VRAM, colour RAM, the VDP2 and the frame byte for byte
  as before. The master's frame goes from 20 us less to 135 more (-1.4 to +3 %) on the four discs timed again with
  the final code, one run each on the native; how much is the code's placement is not split. Not run on the
  console.
- **`render_cmdt_insert` reads the words each command has, and turns only commands with four vertices**
  (30-11-2026, #335). It culled and turned every command by the eight words from CMDXA to CMDYD, and the VDP1
  ignores some of them in a normal sprite, a scaled sprite and a line (ST-013-R3, Table 6.6, p. 105, 8.4,
  p. 152-155). Now the cull and the pre-clipping read the dots the command draws: A and CMDSIZE, A and C, the
  zoom point and the display width (Figure 6.2, p. 75), or A and B. Reproduced first
  (`sdk/tests/mic3d/insert.py`, native): with the old code all 24 of the test's commands without four vertices
  fail, and its distorted sprites, polygons and polyline pass, as they do with the new one. A line whose A is past
  a side was drawn on the same dots, turned; past the top it was drawn between the words of C and D. These
  commands are never turned, though a line or a scaled sprite by two vertices could be: the turn is there so that
  A is on the screen, pre-clipping stays on for them, and a turned Gouraud line would take a table of the pool.
  //? Whether turning one would draw it faster on the console is not measured. The discs of #312 (`mic3d_cmdt0`
  to `4`) and `mic3d_near1` leave VDP1 VRAM, colour RAM, the VDP2 and the frame byte for byte as before. Not run
  on the console.
- **A textured face of a model is one character drawn as a distorted sprite** (21-11-2026, #140). The
  VDP1 takes no texture coordinates: a distorted sprite maps its whole character onto the four vertices,
  the character's upper left at A, upper right at B, lower right at C and lower left at D, flipped
  horizontally, vertically or both by CMDCTRL's Dir bits (ST-013-R3 7.6, p. 124). So satasset's mesh
  format takes a textured face (a material with `map_Kd`) only when its `vt`'s are the corners of a
  rectangle of whole pixels of the picture (x = u * width, y = (1 - v) * height, OBJ's v counting up from
  the bottom row; within 1/64 of a pixel, the rounding of a tool's decimals), going round it as a
  character's corners go round in one of the four flips, from the face's corner A or, turning its corners
  (which keeps the winding the back face cull reads), from B, C or D: the eight ways a rectangle sits on a
  quad. That rectangle is the face's character, cut from the picture as `sprite16`'s RGB words (the
  shared `pixel.h`), so the faces draw in colour mode 5, CMDCOLR 0, SPD 0 (the transparent code, alpha
  under 128, shows what is behind) and ECD 1; its width a multiple of 8 and at most 504x255 (CMDSIZE,
  6.6 p. 104), each character from 20H bytes (6.5, p. 103). Faces on the same rectangle share a character.
  A `vt` that is no such rectangle, falls inside a pixel or leaves 0..1 is refused, as is `map_Kd` with
  options: the VDP1 repeats, clamps and scales nothing. A **textured triangle is refused**: the VDP1 draws
  a triangle as a quad with C and D at one point (p. 124), which squashes the character's whole bottom
  edge into that point, so no triangle of a picture comes out as the picture has it; the modelling tool
  makes it a quad. A textured face's `Kd` is not used, since the RGB mode takes its colours from the
  character alone. The characters come out as `<symbol>_characters` with `<symbol>_textures` counted from
  their start, and the program puts them where its VRAM has room and adds that before `tlist_set`
  (`sdk/tests/model/main.c`): a model doesn't fix its program's VRAM layout. This replaces #85's refusal
  of `map_Kd`. Turning a face's corners changes which diagonal libmic3d's centre sort reads (A and C);
  the model test's projection turns them the same way. Every other case (UV maps of a whole model on one
  picture, tiling, triangles) is the modelling tool's to bake into one rectangle a face.
- **A glTF model makes the mesh its OBJ export makes, one triangle a face** (29-11-2026, #141). glTF 2.0
  holds triangles only (a primitive's mode 4; the strips, fans, lines and points are refused), so each one
  is a face with corner D repeating C, as an OBJ triangle is; quads are not put back together, since a
  triangle pair is no record of which diagonal or which corner A the model had. A point is a distinct
  position and normal by value, in the order the faces first use them, which is what an OBJ export of the
  same model gives (one `v` a position, one `vn` a normal, a point a distinct pair): two OBJ `v` lines at the
  same coordinates would be two points there and one here, the one case where the two part. The default
  scene's nodes are walked depth first with their matrices (T * R * S, or `matrix`), the normals turned by
  the inverse transpose and normalized as an OBJ's are. A material's `baseColorFactor` is its colour as
  `Kd` is, both linear 0..1 through the same 8 bits; a `baseColorTexture` is refused, by #140's rule for a
  textured triangle. The JSON is read by cJSON (MIT, `tools/third_party/cjson`, the version
  `sdk/tests/cjson` holds), not a reader of our own. The reference models are `sdk/tests/model/house_gltf.py`'s
  from `house_tri.obj`, written from the specification: no modelling tool's export has been tried (`//?`
  there).
- **libmic3d's unfinished pieces: `gst_put_wait` finished, the other five removed** (21-11-2026, #113).
  What a function is for is not guessed from its name: a program that needs it is the reason to write
  it. `gst_put_wait` has those: libmic3d calls it itself (`render.c`, before it reads back the table of a
  cut unlit face; `light.c`, after the lights' tables), and a program that puts tables with `gst_put`
  waits with it before it touches them again. Its state started at zero, which is CPU DMAC channel 0 and
  SCU DMA level 0, so before any `gst_put` it waited on whatever channel 0 was doing. It now starts with
  no transfer (`GST_TRANSFER_NONE`), keeps the DMAC channel and the SCU level apart (tables from both work
  RAMs are both waited on; before, the later `gst_put` forgot the earlier) and forgets a transfer once it
  has waited for it. `sdk/tests/mic3d/gst_wait.c` holds channel 0 armed with a transfer that never ends
  (AR = 0, its request from DREQ: SH7604 Hardware Manual 9.2.4 p. 241 and Table 9.3 p. 247) and calls
  it: before any `gst_put` it returns, which the old `gst.c` doesn't; the control, after a `gst_put` from
  low work RAM, waits on that channel, which a `gst_put_wait` that waits for nothing doesn't. htmlsaturn
  runs a DMAC transfer whole inside the CHCR write, so "it waits for that transfer" is measured on the
  channel the transfer used, not on a transfer still running; that DREQ0 is never asserted on the Saturn
  is htmlsaturn's reading, not a measurement. Removed, since nothing calls them (not the repository or a
  port; of libyaul-examples only `render_start`, below): `render_cmdts_reserve` and `render_cmdts_relinquish` (empty, and nothing
  says what they reserve; `__render_single` takes a command table's link from its sort single's index,
  which holds while libmic3d allocates both in step), `render_debug_log` (empty, under a
  `CONFIG_MIC3D_LOGGING` nothing defines), `render_start` (empty: `render_end` resets the frame; the mic3d
  and model tests' calls go with it; libyaul-examples' `vdp1-mic3d` called it, so no empty stub comes
  back: a program ported to Janus drops the call, and `sdk/tests/examples.py` drops it from that example
  as it does `smpc_peripheral_intback_issue()` (#97), its Janus API column naming #171) and `render_pool_transform.sx` (built by nothing, called by nothing,
  and older than the C: it stores the raw Z in 32 bits where `_perspective_transform` stores
  `_depth_normalize(z)` in 16, and doesn't negate Y). Keeping the assembly would take rewriting it from
  today's C and showing it faster with #114's counters, interleaved and counterbalanced, with #109's
  command list byte for byte the same; htmlsaturn's FRT counts one cycle an instruction (#73), so a
  schedule around the DIVU's latency can't show there, and no program has asked for a faster transform.
  When one does, the assembly is written again from the C and measured; git keeps this one. A program that
  needs one of the others brings it back with its own test.
- **light_gst_set's pool has one bound, in `__light_gst_alloc`, and its assert names the numbers**
  (21-11-2026, #144). Every Gouraud table libmic3d works out, a lit face's and a cut face's quad's (#112),
  is taken there, so the bound is there and #112's assert in `render.c` went with it: two asserts on one
  pool would be two messages for one fault. Measured on htmlsaturn before the bound: a pool of 6 for the
  7 lit faces of light case 2 let libmic3d write a seventh table past the pool, into the program's memory
  after it and into VDP1 VRAM after the pool's tables, and draw on. `assert` can only print its
  expression, so `__light_gst_pool_overrun` (`light.c`) formats "light_gst_set's pool: N Gouraud tables
  asked, M held" and calls `_assert` itself, under `DEBUG` as an assert is (libmic3d keeps it in
  Release, #103). Lighting turned on with no `light_gst_set` call stops on it too (27-11-2026, #148,
  measured on the native emulator): `mic3d_pool2` lights light case 2 with the empty pool `__light_init`
  sets and stops at its first lit face on "1 Gouraud tables asked, 0 held", none of the 24 tables the
  program filled written (before #144 it wrote that table through a null pointer: read from the code, that
  tree not run); `mic3d_pool1`, the same disc with `light_gst_set` called, passes with no assert, and
  checked as the unset case `mic3d_pool1` fails (no assert) and so does `mic3d_pool0` ("7 asked, 6 held").

- **The model viewer turns the model, not the camera, and a press is one step** (21-11-2026, #86). The
  D-pad turns the model about Y and X by whole angle_t steps, kept as integers and the world matrix built
  again each frame (identity, X then Y, as `fix16_mat33_*_rotate` multiply on the right), so nothing
  drifts; the camera only moves along X, Y and Z and always looks down -Z at a target 100 in front, so
  `camera_lookat` stayed exact and under the 181 where it overflowed until #136. Orbiting the camera instead
  would put fix16 sines in its position and its look-at. A press is one step and a hold repeats after 20
  frames, so a check reaches a known angle with short presses whatever the frame rate; the edges are
  worked out from `held`. The viewer starts with its front face 176 units away (the screen's distance at
  90 degrees), 63 units across and with its corners on half pixels, so the VDP1 draws its 64-texel
  picture one texel a pixel: measured in htmlsaturn, all 64x64 pixels are the PNG's. In htmlsaturn the
  viewer reads no press before about frame 650 (its 199 KB A.BIN is still loading; from 660 on every
  press counts), so `viewer.py` presses from frame 720, not the input sample's 600. Most views of a box
  have a corner within 0.1 of a whole pixel, where fix16 and floating point could floor apart, so the
  check's five views were chosen among those the presses reach with every corner at least 0.16 away.
- **The frame checks: one checker, either emulator, the machine's parameters in an INI** (22-11-2026,
  #154). `sdk/tests/framecheck.py` reads `expected.json` and checks the frame (a port of what
  `frame.mjs` checked, its lines character for character); the emulators only run the disc and write
  the frame, the dump and the input steps, with the same arguments after their own (`saturn_headless`,
  and `frame.mjs` as htmlsaturn's runner). So the check is written once and judges both emulators
  alike. The emulator, its path and the BIOS folder are in `sdk/tests/emulator.ini` (git ignores it;
  the repo has `emulator.example.ini`), and an option on the command line overrides it. INI and not
  YAML or JSON (Sebas: YAML first; then "json no soporta comentarios", "vamos con ini"): comments for
  the paths, `configparser` in Python's standard library on every platform, a dozen lines to read in
  C++, and what emulators keep their settings in. Measured: the 63 frame checks of the README (with
  their controls and eight controls of the checker itself) give the same lines and exit codes on the
  native emulator as `frame.mjs` gave on htmlsaturn, and the native's 287 dump files and 58 frames are
  identical to htmlsaturn's, on Windows and on Linux (WSL), each emulator on each system.
  `sdk/tests/m68k_counter.py` (#104) runs the same way: it reads sound RAM from the `--dump` of a run
  of F + 1 frames, which is what `--trace F` dumped, and its counters are the ones the old
  `--trace` path gave, on both emulators.
- **The native headless's audio goes out as a 32-bit float WAV, not 16-bit PCM** (22-11-2026, #105).
  `saturn_headless --audio <file.wav>` writes every sample the SCSP engine pushed (format 3, IEEE float,
  stereo, 44,100 Hz, the rate `runFrame` generates at). The file is evidence before it is sound: with the
  engine's bits it reproduces htmlsaturn's `diag/audio-hash.mjs` and tells two emulators apart, where a
  16-bit rounding would hide a difference below the last bit; players read it all the same (ffprobe:
  `pcm_f32le`). The ring is drained after every frame, so its 16,384 samples never overwrite themselves.
  `--trace` hashes each frame's samples with `audio-hash.mjs`'s mix (FNV-1a over each float's 32 bits, left
  then right, not byte by byte). Measured on Sega Rally Championship Plus, 1200 frames: the native's
  `an=` and `au=` are htmlsaturn's every frame (BIOS 1.00a (U)), and with BIOS 1.01a (U) the native's WAV
  read by `emu/tests/compare/audio_hash.py` gives `audio-hash.mjs`'s own line (`e57599c5`, 882,688
  samples); the traces and WAVs are byte for byte the same on Windows and Linux (WSL). Controls: frames 0
  to 85 are zeros on both emulators (the SMPC turns the sound on at frame 43, the first sample sounds at
  86), and a native with the DSP's rounding before 7235930 parts in `au=` at frame 86, one frame before
  the sound RAM.
- **The native headless starts with the console's SMEM, and keeps it in a file written once, after the
  last frame** (22-11-2026, #151). The SMPC's SMEM is 4 bytes of battery-backed memory (ST-169-R1 p.44),
  written all four at once by SETSMEM (17H, IREG0-3, Table 2.2) and read back in INTBACK's status, OREG12-15
  (p.41); a cold reset, which is the main power coming on with no battery, clears it to 0 (p.44). The bus
  has no battery, so the headless is the battery: `--smem <8 hex digits>` (SMEM1 first) gives the bytes at
  power-on, and `--smem-file <file>` reads them from the file at power-on (a missing file reads as all zeros,
  as when a battery is fitted during a power-off, p.44) and writes SMEM back after the last frame.
  Written once at the end, not at each SETSMEM: SETSMEM already keeps the bytes in the bus for the rest of
  the run, the battery only matters at the next power-on, and one write after the run leaves the run itself
  untouched. `--smem` beats the file at power-on, so a run can start from given bytes and still keep what
  it writes. **Native only**: since 22-11-2026 htmlsaturn stays fixed as the reference (Sebas), so the
  issue's "the headlesses" is the native one. Where the BIOS keeps the language inside SMEM is not in
  ST-169-R1 (Mednafen puts it in SMEM4's low nibble) and is left `//?` in `system_bus.cpp`. Measured with
  BIOS 1.00a (U) on `sdk/tests/smem` (a disc that reads SMEM through a status-only INTBACK, writes `5ac30f81`
  with SETSMEM and reads it back): without the option it reads `00000000`, with `--smem 1234abcd` it reads
  `1234abcd`, a missing `--smem-file` reads 0 and leaves `5ac30f81` in the file, the next run reads
  `5ac30f81` from it, and `--smem` over a file holding `01020304` reads its own bytes; OREG31 echoes 10H,
  17H and 10H. The BIOS wrote no SETSMEM while booting that disc. The control: without the option the
  traces of Sega Rally Championship Plus and Sonic 3D Blast are identical to htmlsaturn's for 1200 frames,
  and `--smem 00000000` gives Rally's trace byte for byte; htmlsaturn's control reads 0 too, and
  `sdk/tests/smem_intback.py` fails every case but the control on a `saturn_headless` from before this
  change. The same on Windows and Linux (WSL); macOS is not measured.
- **The backup memories go in and out of the native headless as images, and only there** (22-11-2026,
  #150). `saturn_headless --cart backup-4m|backup-8m|backup-16m|backup-32m` puts that cartridge in the slot
  instead of the one the disc's serial asks for; `--backup <file>` and `--cart-backup <file>` load the
  internal and the cartridge's memory from the image at power-on when the file exists, and write it back
  after the last frame; `--unformatted` starts both as nothing has formatted them, so the format is the
  BIOS's (or the program's) own work; `--dump` adds `backup.bin` and, with a backup cartridge,
  `cart-backup.bin`. The images are the bus's bytes as they are: the internal 64 KB, and the cartridge's
  whole buffer, its bytes at odd addresses with the even ones between them. htmlsaturn and
  `sdk/tests/frame.mjs` are not changed (htmlsaturn stays fixed since 22-11-2026 and is only the reference),
  so these options are the native's and their measurement too.
  - What the manuals give: the internal memory is the 256 Kbit battery backup RAM a SYSRES keeps (SMPC
    User's Manual ST-169-R1, p. 29), in the 64 Kbyte region at 0x00180000 (SCU User's Manual, third
    version, Figure 1.3, p. 4); the cartridge sits in the A-bus CS0 and CS1 regions (the same figure), and
    the SMPC reports a two-bit cartridge code, CTG1 and CTG0, in bits 1-0 of OREG8 (ST-169-R1, p. 39). The
    backup carts' sizes and the byte their ID register returns are in none of them: they stay Yabause's and
    Mednafen's, which agree, marked `//?` in `cart.h` and `cart.cpp`. So does what a memory holds before its
    first format (zeros in the internal one; 0x00 in the cartridge's odd bytes, 0xFF in the even ones as
    `formatBackup()` leaves them), and whether a console's internal memory comes up formatted after its
    battery dies.
  - Measured with BIOS 1.00a (U): Daytona USA saves to the internal memory by itself (file `DAYTONA__00`)
    and Daytona USA C.C.E. to a 4 Mbit cartridge (`DAYTONA97_0`, comment `RECORDS`) within 3000 frames;
    with `--unformatted` the Daytona run formats the internal memory itself (the four signatures appear),
    while in 1200 frames of Sonic 3D Blast nothing formats either memory. Run 2 from run 1's image sees
    the same bytes; without `--backup` it sees the emulator's formatted memory, and with `--unformatted` the
    blank one (`emu/tests/compare/backup_images.py`, the expected images computed, not read from a run: 16
    of 16 checks on Windows and Linux (WSL), and run 1's images byte for byte the same on both; the build
    before #150 fails all 16). Without the new options the traces of Sega Rally Championship Plus and
    Sonic 3D Blast stay htmlsaturn's for 1200 frames on both systems. macOS is not measured.
  - Found on the way, not changed here: OREG8 returns the whole cartridge ID (0x21 for a 4 Mbit backup
    cart) where the manual has bits 7-2 at 0 (`system_bus.cpp`, ported from bus.js).
- **The native SH-2's SCI transmits on the manual's clock, not on the program's polling** (22-11-2026,
  #149). htmlsaturn loads the next character into TSR at the SSR read that notices the end of the last
  one, and its idle skip jumps over that end; the SH7604 manual has the SCI load TDR into TSR when the
  last one ends and send the next frame at once (13.3.2 step 3, p. 359; 13.3.4, p. 371: double buffered,
  continuous). The native now dates every load at the end of the character before, so its state depends
  only on the cycle (`Sh2::_sciPutToDay`), and `runDry` stops on the cycle before a character ends, as it
  does for the timers. htmlsaturn stays as it is (it is the reference, 22-11-2026), so the native departs
  from it wherever a program sends on the SCI. Measured, BIOS 1.00a (U): the BIOS sends 8-byte packets
  in clocked synchronous mode at BRR 16 (16 x 17 x 8 = 2176 cycles a character) when it boots Sega
  Rally Championship Plus (frames 864, 865, 1062...) and Daytona USA (frame 1104); with htmlsaturn's
  model they leave 2187, 2178 and up to 3466 cycles apart, the native's now every 2176. Rally's trace is
  htmlsaturn's to frame 863 and parts at 864 (4 cycles of the master); Sonic 3D Blast, which sends
  nothing, stays identical for 1200 frames. The A/B that pins it to the SCI: with the load at the poll
  and no `runDry` stop, the native (with everything else of #149) is htmlsaturn's again for 1200 frames;
  either correction alone parts at 864. Over the nine test discs, against the native at f596032: the five
  the BIOS sends for (Daytona USA, its C.C.E. Net Link Edition, Rally, Sega Touring Car, Virtua Cop) part
  in the frame of their first character or the next, and the four it sends nothing for (Sonic 3D Blast,
  Street Fighter Alpha, Virtua Fighter 2, X-Men: Children of the Atom) are identical for 1200 frames.
- **The native SH-2's SCI asks for TXI and TEI, at the cycle of their event** (30-11-2026, #351). The log (#26) drains
  its FIFO with TXI, and nothing looked at SCR's TIE or TEIE. `Sh2::_sciLines` compares what TDRE and TIE, and TEND and
  TEIE, ask for before and after each change, and requests or withdraws the interrupt at IPRB's and VCRB's level and
  vectors (SH7604 manual 13.2.6, 13.3.2 and 13.4; 5.3.2 and 5.3.5). A `step()` looks whether a character ended, one
  comparison with 0 while nothing is being sent, and `runDry` doesn't jump over an interrupt that end asked for. With
  TIE and TEIE at 0 nothing is requested. //? TIE set with TDRE already 1 asks at once, as a level, which the
  manual's clearing rules describe and step 2 of 13.3.2 doesn't; not measured. Serving a request again at the RTE
  with its flag still 1 is #268's. `emu/tests/sh2/sci.cpp` (0.2.0) passes; it fails 8 checks with the old `sh2.cpp`,
  and 2, 1 and 2 without the step's look, without `runDry`'s and without the one at SSR's write. The ten games' A/B,
  the rest of the emulator's tests, Linux and macOS have not been run.
- **`--sci-out`'s flush changes nothing, and TXI and TEI with one vector each keep their own request** (01-12-2026,
  #367, two faults of #351).
  - **The flush between frames** took the characters that had ended, so since #351 it could ask for TEI before the
    next step's FRT asked for OVI; without the option OVI went first. At one level the CPU took TEI with the option
    and OVI without it. Now `Sh2::sciFlush` gives the characters that ended, TSR's and TDR's after it, and takes none:
    the step does. `sciFlushed` counts the ones given, so each is written once. It isn't in the save state
    (`STATE_VERSION` stays 4), a reset clears it, and a load counts again: those characters are the saved run's.
  - **One vector for both** (STXV equal to STEV) is one entry in the queue, and clearing TIE or TEIE withdrew it with
    the other still asked for. Each request goes to the interrupt controller apart (SH7604 manual 13.4, p. 380), so the
    entry stays while either is asked for. With both asked for, TXI is served first (table 5.4, p. 88; table 13.13),
    and with one vector a program can't tell which it got. Once the entry is served both requests have gone, where
    the chip would still hold TEI's: that and the order within a level are #268's.
  - `emu/tests/sh2/sci.cpp` (0.3.0, 83 checks) fails 8 on 99fb11aa's `emu/src`: 5 of the flush (the state, and the
    order, TEI taken with the option and OVI without it) and 3 of the one vector. With the flush's fix alone the 3
    remain, and with both none. Two vectors, the control, pass on all three.
  - Windows (MSVC Release): the whole ctest passes, 49 of 49, with the window and the six tests that need case files
    (sh2_differential 215,008 pass, 0 fail, 64 not compared; m68k_differential 262,144 and 0). `log.py`, `sci_out.py`
    and `stdio.py` pass before and after. On six of their discs (33 to 4,022 characters, TXI in log's, 1,200 frames),
    the `--sci-out` files are the same bytes before and after, and so are the trace and the save state, with and
    without the option. They were also the same with and without it before: none of them meets the case, so what
    shows the fault is the test. Not run: the ten games, Linux, macOS and the console.
- **`saturn_headless --sci-out <file>` writes text, one line per character** (22-11-2026, #149):
  `<frame> <master|slave> <cycle> <byte>`, the cycle on that CPU's own counter (the `mc=`/`sc=` of
  `--trace`) at which its last stop bit ended, the byte in hex as it left TxD (7-bit data without TDR's
  MSB). Text and not a binary stream: a diff or a grep reads it, a test parses it in one line, and naming
  the CPU on each line keeps master and slave apart in one file. A character TE cut short is not
  written: it never left whole. The native only: htmlsaturn stays as it is.
- **The native takes the Mednafen debug port as an output of the harness, `saturn_headless --mednafen-debug
  <file>`** (28-11-2026, #207). libjanus's `DBGIO_DEV_MEDNAFEN_DEBUG` device and libyaul-examples' gamemath write
  their text a byte at a time to CS0's 0x00100001 (0x22100001 cache-through). It isn't hardware: a Saturn with
  nothing in the slot, or a cartridge with nothing at 0x021xxxxx, drops the write, and so the native's bus still
  does; the option only copies each byte to the file, so the program can't tell it is on. Taken because without it
  a program's dbgio text, which is how the SDK's tests and ports report, is lost on the emulator that judges them.
  What is taken: byte writes at 0x02100001 as the bus sees them (27 bits, so the cached and the cache-through
  address are one; the SH-2's cache writes through), from either SH-2 or its DMAC, including under a read-only
  cartridge page; not a word or longword over it, which the device never writes. The file is the bytes, raw: a cat
  shows the text. Mednafen's own handler wasn't found: mednafen-git master (`src/ss/scu.inc`'s `ABusRW_DB`,
  `cart.cpp`, `cart/*.cpp`, read 28-11-2026) sends every CS0 write to the cartridge's handlers, and no cart type
  has one for 0x021xxxxx, so the default `DummyWrite` drops it with a dev-build warning at most; what prints the
  text there (another build, a fork) is not known, and the format is ours. Measured: gamemath's ET output (1,269
  bytes, its 28 tests) is in the file, the same bytes on Windows and on Linux; with and without the option the
  `--trace` line of every frame (both SH-2s' PC and cycles, the hashes of both WRAMs, VDP1 and VDP2 VRAM, sound
  RAM and the SCSP's output) is identical, 1500 frames, each disc run off then on and on then off, on gamemath,
  libyaul-examples' cpu-dual and vdp1-balls, Sonic 3D Blast and X-Men vs. Street Fighter (the 4 MB RAM cart its
  serial asks for in CS0); the four that don't write the port leave the file empty. On Linux, gamemath off and on
  (the trace and the file the same as on Windows, but for stdout's CRLF there); macOS not run.
- **The native SH-2 takes the exceptions of a program's error, as the SH7604 manual's section 4 says** (22-11-2026,
  #72). htmlsaturn reads and writes misaligned words and longwords as they come and halts the CPU on undefined code;
  the native now takes vector 9 for the CPU's accesses of table 4.6 (p. 71), vector 10 for the DMAC's (with AE set,
  both channels stopped and the faulty transfer counted, 9.2.7, p. 243 and p. 283), vector 4 for undefined code and
  vector 6 for undefined code or a PC-rewriting instruction in a delay slot (4.5.3 and 4.5.4, pp. 74-75), stacking SR
  and the PC of table 4.11 (p. 76) and leaving IMASK as it is (4.1.2, p. 66). An address error waits for the
  instruction's end and, in a delay slot, for the branch's (table 4.10, 4.6.1, p. 75); one raised while an address
  error stacks is not accepted (4.8.3, p. 77). htmlsaturn stays as it is, so the native departs from it wherever a
  program errs. Choices the manual leaves open, each marked `//?` in `sh2.cpp`: the PC stacked for a fetch at an odd
  address is that address; the "on-chip I/O space" of the PC-relative and TAS.B rows was the I/O partition (A31-A29 =
  111, table 8.2, p. 216), and since #164 it is the on-chip modules, as the console says (below); a misaligned access
  is still made with the bytes at its address (the manual: its data "cannot be guaranteed", 2.2.2, p. 18); the
  exception costs TRAPA's 8 states, the only exception time the manual gives; PREF @Rn, not an SH7604 code, stayed a
  no-op until the console said: it is undefined code (vector 4, its own address; #161's disc, below) and the native
  takes it so since #163, so the differential no longer compares the 64 cases sh2.js ran as a no-op (it counts them
  apart). Measured, BIOS 1.00a (U): no address error and no undefined code in 1200 frames of the nine test discs;
  Sonic 3D Blast stays htmlsaturn's for 1200 frames, Sega Rally Championship Plus is byte for byte the build before
  (htmlsaturn's to frame 863, #149's departure at 864), and the other seven discs too. The 11,768 codes sh2.js halts
  on, the ones `export-differential.mjs` leaves out, are exactly the codes outside tables 2.12-2.17 less PREF's 16:
  the decoder has no loose code, and the differential, whose registers are aligned, passes as before.
- **The SH-2 exceptions disc judges a TAS.B that errs without its T bit** (22-11-2026, #161). An address error
  waits for "completion of the executing instruction" (4.3.2, p. 72), so TAS.B still sets T from the byte it
  read (table 2.14), and the manual gives no byte for an access to the purge, address array, data array or I/O
  partition. The disc's first expectation (T kept as before) was wrong: the native read non-zero bytes in three
  of the four rows and stacked T = 0. The rows show T and judge the rest; the console's photo says what those
  reads return. Left out of the disc: the PC-relative reads into the purge and address array partitions (the code
  would have to sit within 1,020 bytes below H'40000000 or H'60000000, the top of the master's stack or the purge
  area on the Saturn), the writes to the synchronous DRAM mode space (they would reprogram the work RAM's SDRAM),
  and the stacking with R15 off a multiple of four (4.8.3 leaves the stacked values undefined).
- **The console answers the SH-2 exceptions disc** (22-11-2026, #161). US Model 2 (MK-80000A), SAROO firmware
  0.9, BIOS of the console; the boot control (hello) is the native's screen. Disc 0.1.0 and 0.2.0, photos of the
  TV; 0.2.0 counts in R6 the three ADD #1,R6 that follow every case's trigger, so a row says how many
  instructions ran after it before the exception. Equal to the native: the TRAPA control (vector 32, the PC after
  TRAPA), the seven "None (normal)" rows, undefined code (vector 4, its own address), the fifteen slot illegal
  instructions (vector 6, the branch's target, R6 = 0), the aligned DMA transfer, the DMAC's state after its
  address error (AE set, TCR0 = 3, TE clear), the fetch at an odd address (vector 9, the odd address itself
  stacked: the native's choice holds), the fetch from the on-chip modules (H'FFFFFE00 stacked), TAS.B in the
  purge, address array and data array partitions and to the SCI's TDR (vector 9, the instruction after, R6 = 0),
  and SR and R15 (down 8) in every row. Different, the console's values:
  - **A MOV whose access errs takes the address error one instruction late.** Rows 08-14 and 16 (word and
    longword at odd or misaligned addresses, byte read in H'FFFFFF00-H'FFFFFFFF, longword read in
    H'FFFFFE00-H'FFFFFEFF): R6 = 1 and the PC stacked is the trigger's + 4, the first instruction that did not
    run; so table 4.11's "instruction after executed instruction" holds, and what moves is when the error is
    accepted (4.3.2 says after the executing instruction completes; the console completes the next one too).
    Row 15 (byte write to H'FFFFFFF0) and row 17 (word read at an odd address in BRA's delay slot): R6 = 2, two
    instructions late, the PC after them. TAS.B is on time (R6 = 0). The native took all of them at once; since
    #162 it takes them as the console does (below).
  - **PREF @Rn (0x0n83) is undefined code**: vector 4, its own address (H'060043BE in 0.1.0, H'0600446E in
    0.2.0). The native ran it as a no-op; since #163 it takes it as the console does.
  - **TAS.B to H'E0003000, in the I/O partition outside the on-chip modules, hangs the console**: 0.1.0 stopped
    at "40>", no handler ran. TAS.B to a module register (H'FFFFFE03) takes vector 9. So table 4.6's "on-chip I/O
    space" includes the modules, and the rest of the partition is not an address error on the console; the
    native took vector 9 for the whole partition; since #164 it takes it for the modules only, and halts on
    TAS.B to the rest (below). Why it hangs is not measured (//?: a locked bus cycle no device answers, a guess).
  - **T after TAS.B to the data array partition is 0** (the byte read was not 0); the native reads 0 there.
  - **The DMAC's address error comes later**: 0.2.0's row 36 stacks H'0600450C (one NOP after the DMAOR store),
    the native H'06004504 (after the CHCR0 store, as DME was already 1). Not yet a finding: the disc doesn't set
    DME to 0 before the channel, so the two may start the transfer at different writes.
- **A field is 263 lines of 1708 master cycles in 320 mode, 1820 in 352** (26-11-2026, #197). Measured with US Model
  2, SAROO 0.9 and the console's BIOS. The `field_length` and `field_length_352` discs sum the FRT at phi/32 over 600
  VBLANK-INs (photos of the TV):
  - 320 mode: 8,422,575 ticks, 449,204.00 cycles a field (263 × 1708).
  - 352 mode: 8,974,874 ticks, 478,659.95 cycles a field (263 × 1820).

  1820 / 1708 is ST-169-R1's clock ratio (p. 3). 263 lines settle `tvmd.h`'s `//?`: libyaul's count is right and
  htmlsaturn's 262 is wrong. PAL is not measured (no PAL console at hand).
- **The native's field and line come from that measurement** (27-11-2026, #197). Before, its field was a constant
  per region from htmlsaturn (447,443 and 537,482 cycles), agreeing with neither its bus's 1708 × 262 nor the
  console, and its CPU ran past each segment's end without that being charged: 447,522.99 cycles a field in both
  modes. Now:
  - **The field is the bus's**: `latchFieldTiming` gives 263 lines (313 in PAL, `//?`) of 4 cycles a dot of the
    line HRESO gives, 427 dots (1708) or 455 (1820), and the frame takes it as it starts. The line follows HRESO and
    not CKCHG's clock: both run on that clock, and a program with one family's HRESO and the other's clock is not
    measured (`//?`).
  - **The SCSP, the sound CPU and the CD run by the clock** (`clockHz`, ST-169-R1 p. 3, Table 1.1, by region and
    CKCHG), not by a field's share of 60000/1001 or 50 Hz: 737 samples a field in 320 mode.
  - **The CPU's overshoot is carried**: each SH-2 runs the next segment less what it ran past the last one, so its
    cycles and the clock's are one count; the scheduler's interpolation starts from the segment's start.

  Measured (Windows, US BIOS 1.01a and the European one): `field_length` reads 8,422,574 ticks (449,203.95 cycles a
  field) and `field_length_352` 8,974,875 (478,660.00), one tick from the console each; before, 8,391,056 in both.
  PAL reads 313 × 1708 and 313 × 1820. The timing sample reads 60 fields a second (61 before; 26,880,000 /
  449,204 = 59.84) and 50 in PAL. Against htmlsaturn (Sega Rally, 300 frames) the native already parted at frame 0
  (its cycles and PC) and its memories at the same frames before and after (WRAM-H 4, VDP1 36, sound RAM 42, VDP2
  53); the change adds the audio, 737 samples a field from frame 0.
  - ✖ **The SCSP envelope disc's ratio is not this overshoot**, as #197's comment of 26-11 took it: with the carry
    its FRT ticks a timer A request moved 0.25% (268,123 to 268,798, about 8,400 cycles a sample against 609.4).
    It is #221.
- **`field_length` checks the FRT read in VBLANK-IN's interrupt, with the master asleep; the polled sum is the
  control** (28-11-2026, #241). A sum over 600 fields is the last FRT read less the first, so it is the fields plus
  the difference between the two reads' delays after their VBLANK-IN. Polled (0.2.0, #197's photos) that delay is not
  one: on the native (`--events`, 320 mode) VBLANK-IN's interrupt, vdp_sync's handler, is taken 0 to about 50 cycles
  after the request, when the TVSTAT read in progress ends (one every 50 or 51 cycles), and the TVSTAT read that sees
  VBLANK, which the FRT read follows, comes 157 to 171 cycles after that; and the first read follows the out-of-line
  `vdp2_tvmd_vblank_in_next_wait` (0x06004D94) while the loop's follows its inlined copy in `main`. Disc 0.3.0 reads the FRT first thing in a vdp_sync VBLANK-IN
  callback while the master waits in `sleep` (`cpu_instr_sleep`, new in `instructions.h`) with every other SCU
  interrupt masked: VBLANK-IN's interrupt is taken at the `sleep` in all 80 fields looked at, and the field is read whole,
  8,422,575 and 8,974,875 ticks (600 × 263 × 1708 / 32 and 600 × 263 × 1820 / 32).
  - **A/B moving code the measurement doesn't run** (`field_length.py --pad N`, N NOPs in a function nothing calls,
    which moves `main`, the callback and vdp_sync's handler 4 bytes a step): pads 0, 1, 3, 5, 7, 9, 11, 13 and 0
    again, in two interleaved lanes. The interrupt sum reads 8,422,575 and 8,974,875 in all 18 runs; the polled one
    reads 8,422,574 or 8,422,575 and 8,974,874 to 8,974,876 (and 8,422,573 with the 0.2.0 disc on the same native):
    the two ticks #241 saw.
  - ✖ **The polled sum measures the field to a tick**: it moves two ticks with where the code sits, on the native,
    with nothing measured changed.
  - **The console** (US Model 2, SAROO 0.9, the console's BIOS, 28-11-2026, one run of each disc, Sebas's photos):
    the interrupt sum reads 8,422,575 (pad 0) and 8,422,576 (pad 5) in 320 mode, 8,974,875 with both pads in 352;
    the polled one 8,422,575 and 8,422,574, 8,974,873 and 8,974,875 (#197's photos: 8,422,575 and 8,974,874). The
    check takes pad 0's interrupt sums, the exact fields, within one tick: the console's interrupt sum moved one
    tick in one of four runs, so the window is the console's own spread and not only the read's phase.
  - //? Why the console read 8,422,576 once is not measured: one run per disc doesn't tell the pad from the run.
    The field is a whole number of ticks in both modes, so a sum off by one needs the first and the last read's
    delays after VBLANK-IN to differ, by as little as a cycle; with the same code at every field a pad moves both
    delays alike, so the run is the likelier, but that is reasoning. The native takes the interrupt from `sleep` with
    the same delay every field (no instruction in progress); what on the console can move it (the sleep's wake-up,
    the slave's polling, started again on the 352 disc since #238, which the native charges no bus time) is not
    measured. Two more runs of the 320 discs, pad 0 and pad 5, would tell.
  - Found on the way: a master asleep loses a cycle of its counter (`mc=`) at each FRC overflow the dry jump stops
    on, -17 cycles over 79 fields in 320 mode and -18 in 352, while the FRT reads the field exactly: #245.
- **The SCSP's envelope: 1 step of attenuation each T(R) samples, the attack from 280H by att -= (att >> 4) + 1**
  (26-11-2026, #202). Measured with US Model 2, SAROO 0.9 and `sdk/tests/scsp_envelope` 0.2.0 and 0.3.0 (photos of
  their pages; KRS 0FH, OCT 0).

  **The monitor word.** `$408`'s bits 6-0 are the monitored slot's envelope, MAME's layout: bits 6-5 are the segment
  (0 attack, 1 decay 1, 2 decay 2, 3 release) and bits 4-0 are the attenuation's top 5 bits (7FH at rest). The disc
  times every change with timer A's ticks and the FRT. The master SH-2 runs 609.40 cycles a sample in NTSC 320 mode,
  the same over all 128 windows (609.398 to 609.405). MIXS, read by the CPU with the DSP's program cleared, is 0.

  **The rate's period.** At rate R (KRS off, so R's effective rate is 2R) the 10-bit attenuation moves one step
  every T(R) samples:
  - T(R) = 2^(13 - R/2) for even R: 02H takes 4,096, 10H 32, 1EH 0.25;
  - T(R) = 2/3 of the even rate below it for odd R: 01H takes 5,461.3, 0DH 85.3;
  - 1FH is as fast as 1EH;
  - 00H never moves.

  Decay 1, decay 2 and the release fall one step a tick in a straight line. Release 10H changes level every 1,024
  samples to the sample (61H at 1,019, 62H at 2,043, ... 7EH at 30,715). Decay 1 08H changes level every 16,384. Over
  rates 0BH-1EH, the release's 16th level comes at 16 × 32 × T(R), within a tick's phase (0BH: 87,339 against
  87,381; 1AH: 513 against 512). The slow rates' few levels agree as well: decay 1 01H, 3 levels in 524,288; 04H,
  4 in 262,144.

  **The attack.** At the key on the attenuation jumps to 280H (level 14H). Each tick then takes away (att >> 4) + 1
  until it reaches 0, which is 66 ticks; at the next sample the slot goes to decay 1. That rule gives the whole
  curve of attack 10H (T = 32: 19 level changes at 27, 59, ..., 1,403, the end at 2,108) and of attack 08H (T = 512:
  43, 555, ..., 22,059, the end at 33,324) to the sample.

  The attack's ends at AR 01H-18H agree with about 65 ticks plus a tick's phase:

  | AR | samples | AR | samples | AR | samples | AR | samples |
  |---|---|---|---|---|---|---|---|
  | 01H | 359,468 | 07H | 44,076 | 0DH | 5,612 | 13H | 700 |
  | 02H | 267,052 | 08H | 33,324 | 0EH | 4,172 | 14H | 528 |
  | 03H | 178,476 | 09H | 22,316 | 0FH | 2,796 | 15H | 352 |
  | 04H | 133,676 | 0AH | 16,812 | 10H | 2,108 | 16H | 266 |
  | 05H | 89,900 | 0BH | 11,180 | 11H | 1,404 | 17H | 178 |
  | 06H | 67,372 | 0CH | 8,428 | 12H | 1,044 | 18H | 134 |

  //? From 19H up the attack takes longer than 66 ticks: 96, 76, 52, 40, 26, 20 and 20 samples at 19H-1FH, where
  66 ticks would be 88 down to 11. How a tick shorter than a sample steps the attack is not known.

  **KRS** (`scsp_envelope_krs` 0.4.1: a release at RR 08H for KRS 0, 1, 2, 4, 8, EH and FH at every OCT, with
  FNS's top bit 0 and 1, 224 tests). The rate's effective value is 2R plus 2 × (KRS + OCT) plus FNS's top bit:
  - KRS + OCT is at most 15;
  - nothing at all is added (FNS's bit included) when KRS + OCT is under 0, or when KRS is FH.

  The effective value 2R + scale gives a step every 2^(13 - eff / 4) samples, and 1.25, 1.5 and 1.75 times as many
  steps for eff 1, 2 and 3 more. Examples:
  - KRS 0 at OCT 0 with FNS 200H: 13,141 samples a level against 16,384;
  - KRS 0 at OCT 7: 1,365 and 1,163;
  - KRS EH from OCT 1 up: 86 and 73, the top.

  Not measured: the odd effective values' step pattern within their four ticks (their averages are), EGHOLD and
  LPSLNK.

  **The native follows it since then.** Before, the attack started at 3FFH with Yabause's exponential shape, and an
  integer step a sample made many slow rates the same: decay 01H-07H were all a level every 32,768 samples, where
  the console takes 174,763 at 01H, 87,381 at 03H and 21,845 at 07H. Now `scsp.cpp`'s `_egSteps`, `_egKeyScale` and
  `_egAdvance` count every slot's ticks on one sample counter, and the fast attacks take the measured lengths.
  `emu/tests/scsp/envelope.cpp` checks the native against these values.
- **The native SH-2 takes a CPU address error as late as the console does** (23-11-2026, #162). An instruction's
  access that errs leaves the error waiting for more instructions to complete (`Sh2::aeLate`, set by `_aeLate`):
  one after a MOV's read or write (rows 08-14 and 16 of #161's disc 0.2.0), two after a write to the on-chip
  modules (row 15, a byte to RTCSR), one more when the access is in a delay slot (row 17, a read: two), none
  after TAS.B (rows 39, 41, 42, 44) and none for exception handling's own accesses (the stacking, 4.8.3, p. 77)
  or a fetch. A delay slot counts as an instruction of its own. The PC stacked is still table 4.11's, the first
  instruction that did not run; what moved is when 4.3.2's "completion of the executing instruction" comes. While
  the error waits no NMI, interrupt or DMA error is taken (the address error ranks above them, table 4.1, p. 65,
  and is under way); in SLEEP it is taken at once, since no instruction completes. Not measured, each a `//?` in
  `sh2.cpp`: the rule behind one and two (one fits the pipeline, the error seen at the access while the next
  instruction executes, figure 5.7, p. 100; why a module write adds one and TAS.B none is not known); whether
  every module write is two or only row 15's kind; a second error while one waits (not accepted); a branch
  after the faulting instruction; an interrupt during the wait; a PC-relative read (taken as the MOV it is). Disc
  0.3.0 of `sdk/tests/sh2_exceptions` asks the console the open ones, rows 45-52 on its page 3 with R6 beside
  each: 45 a word write at an odd address in the modules (SAR0 + 1), 46 a byte write to SAR0 (another module than
  row 15's), 47 a longword write to the SCI's four bytes (the lower half), 48 a second error right after the
  first, 49 and 50 a BRA with an ADD in its slot after a faulting read and after a module write, 51 a module write
  in a slot. The native answers 45-47 two (the write rule), 48 one exception at the second MOV's next PC with R6 =
  0, 49 the target with R6 = 1, 50 the target with R6 = 1 (branch and slot two instructions), 51 R6 = 3: where the
  console differs, the rule changes. 0.3.0 judges rows 08-17 by the console (PC and R6) and is green on the
  native: 52 rows, OK 36, BAD 0, OPEN 15; its control fails. `emu/tests/sh2/exceptions.cpp` expects the console's
  PCs (its former expectation of table 4.11 alone was the native's mistake), adds the two-late write, the slot
  read's two and a second error while one waits, and its controls now run three steps, so an error taken even two
  late would show (they ran one, which could not see one taken at the next boundary).
- **TAS.B's and the PC-relative reads' "on-chip I/O space" is the on-chip modules, and TAS.B to the rest of the
  I/O partition halts the CPU** (23-11-2026, #164). Table 4.6 (p. 71) names the space and #72 read it as the
  whole I/O partition (A31-A29 = 111); the console takes vector 9 for TAS.B to the SCI's TDR (H'FFFFFE03) and
  hangs on TAS.B to H'E0003000 (#161's disc 0.1.0, no handler ran). So the address error covers H'FFFFFE00 up,
  and TAS.B to H'E0000000-H'FFFFFDFF stops the CPU with its PC on the TAS.B and the address-error alert's log,
  as on a bus that never answers. Table 7.3 (p. 135) calls that range reserved, "do not access". Not measured,
  `//?` in `sh2.cpp`: why it hangs (a guess: the locked read-modify-write of 8.4.4, p. 220, that no device
  answers); whether the other SH-2 and the DMAC stop too (the native stops only this CPU); the SDRAM mode space
  (taken with the rest of the partition); what a plain read or write there does. 0.3.0's row 52, the last case
  of the disc, reads a byte at H'E0003000: a console that hangs there shows "RUN 52>" on the summary line; the
  native reads the bus as before (H'A0 there) and takes no exception. A PC-relative read outside the modules
  can't be made on the Saturn (the code would sit in the partition) and is let through as a plain read.
- **The native VDP2 leaves out a screen its VRAM reads don't feed** (22-11-2026, #130). Every frame,
  `Vdp2::_checkCycles` counts the reads each displayed NBG needs against what the cycle pattern registers
  give it, as ST-058-R2 states them: pattern name reads by reduction (Table 3.2, p. 33), character or
  bitmap reads by colours and reduction (Table 3.3, p. 34), one vertical cell scroll table read (p. 35),
  the reduction being ZMCTL's designation (p. 129) and not the zoom register. Only the registers the chip
  obeys count: the A1 and B1 registers are ignored when that VRAM is not split (p. 40), a bank RAMCTL gives
  to RBG0 while RBG0 is displayed (p. 31, p. 149) and B0 and B1 while RBG1 is (p. 31), T4-T7 in hi-res and
  exclusive monitor modes (p. 31). A short count leaves the screen out of the frame, and so does Table
  5.2 (p. 130: NBG0 at 16 colours up to 1/4 or 256 colours up to 1/2 takes NBG2 off the screen, NBG1
  NBG3), and so do the colour counts p. 61 names (#176, 29-11-2026: NBG0 at 2048 or 32,768 colours takes
  NBG2 off, at 16,770,000 NBG1 to NBG3; NBG1 at 2048 or 32,768 takes NBG3 off; one cause reported a
  screen, NBG0's first). What the console shows instead is not in the manual and not measured (`//?`,
  the link's work): the choice is to leave the screen out, because the image asked for cannot reach the chip and the
  emulator, as the SDK's judge, must not draw it anyway. Reported and drawn as before, since the
  manual does not say what they do: a reduction ZMCTL does not allow with those colours, a zoom past
  ZMCTL's range (p. 129), too few character reads in Table 3.4's range after a pattern name read, and a
  vertical cell scroll read outside Figure 3.5's timings. Two readings, each chosen against a source:
  - **The reads are counted over all the obeyed banks, not bank by bank**: the tables count "accesses
    required during 1 cycle", and the manual's own example (Figure 3.8, p. 38) feeds NBG3's 256 colours
    with one character read in VRAM-A1 and one in VRAM-B0, which a per-bank rule would call short.
    Whether a read in a bank that holds none of the screen's data is of use is `//?`.
  - **Table 3.4 asks for the needed number of reads in each range, not every read**: the text says that
    every character pattern data read must respect the selection limits; Sonic 3D Blast feeds its
    256-colour NBG2 six character reads, two in the range of its pattern name read (T4) and four outside,
    and draws on the console. The first rule, every read in range, reported it on 438 frames: a fault in
    the rule, fixed. Figure 3.4's note counts the same way ("must be selected twice in each selectable
    range").

  Measured, 1200 frames of the ten test games (BIOS 1.00a (U); Virtua Fighter 2, X-Men: Children of
  the Atom and X-Men vs. Street Fighter with 1.01 (J), their region): the only screen left out is Virtua
  Fighter 2's NBG1 in frames 653-658, a real fault of the game: it switches to 704x448 double-density
  interlace with NBG1's two character reads in VRAM-B1's T4 and T5, which a hi-res cycle does not have.
  The frame is black there (a transition), so it is pixel for pixel the same as before #130. Every other
  frame of the ten has no screen left out, so its picture cannot change (`_checkCycles` only takes
  screens out of `cfg->layers`); the sampled frames are the same before and after (the last one of the
  seven with a picture there, 799 or 999 of the rest but Daytona USA, which is loading in all three), VF2's
  656 is htmlsaturn's, and the traces are untouched (the VDP2's config is not in them). The 38 discs `build/sdk` makes report nothing for
  600 frames: Janus's programs feed their screens. `emu/tests/vdp2/cells.cpp`'s scenes had every cycle
  pattern at 0 (all NBG0 pattern name reads, no character read): `export-cells.mjs` now writes T0 pattern
  name and T1-T2 character reads in VRAM-A, which htmlsaturn's frames don't depend on.
- **`saturn_headless --vdp2-reads <file>` writes text, one line per fault and frame** (22-11-2026, #130):
  `<frame> <screen> <read> <drawn|left-out> <detail>`, the detail as `needed 2 reserved 1`. A file of its
  own and not lines in `--trace`: the trace is compared line by line with htmlsaturn's `trace.mjs`, which
  has no such check, and htmlsaturn stays as it is. The native only, and the native has no debugger yet:
  one would read the same `cfg->cycleFaults`.
- **The native VDP2 reads the rotation parameter tables on every display line** (22-11-2026, #131), as
  the VDP2 manual says (ST-058-R2 section 6.1, p.146-147, and 6.3, p.151). The frame is still drawn at
  its end, so `Vdp2::latchRotationLine()` keeps what each line read: the headless calls it at the line's
  HBlank-IN, before `hblankIn()`, so what an HBlank interrupt or DMA writes lands on the next line (the
  exact point of the read is not in the manual, `//?`). Every field is the line's own read except the
  starts RPRCTL governs: the lines add delta Xst, delta Yst and delta KAst to the Xst, Yst and KAst last
  read, and a line with RxXSTRE, RxYSTRE or RxKASTRE at 1 reads them again (p.157). RPRCTL is read on
  every line, as a setting (p.157: it is cleared only at power-on or reset); Mednafen (`ss/vdp2.c`,
  `FetchRotParams`) clears it after each line's read instead, so a write reaches one line only. That one
  is for the console to settle. Without latches (a bare `render()`, double-density interlace) the lines
  take the frame-end read, as before.
- **A rotation pixel's line colour from its coefficient: bits 10-7 from the line colour table, 6-0 from
  the coefficient** (22-11-2026, #131). The coefficient's 7-bit field is in Figure 6.7 (p.165) and the
  table's 11-bit address in Figure 7.3 (p.173), but p.164 ("Line Color Screen Data", Figure 6.6), which
  says how they make the address, is missing from our copy of the manual. The split is Mednafen's
  (`ss/vdp2_render.c`) and fits both figures; `//?` until the page or the console says. A 1-word
  coefficient has no field (Figure 6.7) and leaves the line's own colour (Mednafen reads it as 0).
- **Screen-over 1 decodes OVPNRA/OVPNRB as a 1-word pattern name** with PNCR's supplement bits and the
  plane's character size and colours (p.115), outside the plane's map, as mode 2 tests it. In bitmap
  format the manual says only that mode 1 cannot be used; the native repeats the bitmap, as before (`//?`).
- **The native VDP2 follows ST-058-R2 in three places where `vdp2.js` doesn't** (22-11-2026, #132). The
  native only: htmlsaturn stays as it is.
  - **Color offset after color calculation, with the top image's enable bits** (CLOFEN's note, p.251).
    `_putPixelLayer` records the offset of the layer it writes, the last one written is the top image's,
    and `render()` adds it to the finished image; the back screen's (BKCOEN) counts only where it is the
    top image. Before, each layer added its own before the blend, so the second image's offset entered
    the result and saturated inside it. Still out: the sprite, composed afterwards by `vdp1.cpp`, adds its
    own before its blend and blends against the VDP2 image with the layer's offset in it (#157). Also open:
    the window's vertical coordinates in double-density interlace (Table 8.2, #158) and the sprite layer,
    which no window reaches (#159).
  - **The sprite window** (p.187): the MSB of the sprite data, inside at 1, when SPWINEN is on, every
    sprite pixel is palette data (SPCLMD 0) and the type is 2-7. `Vdp1::publishSpriteWindow` writes the
    display bank's MSB under each screen pixel to `bus.vdp2SpriteWin` before the VDP2 renders; the SPCTL
    conditions are read by the VDP2. Without them nothing is inside (not measured: the manual says when
    the window is obtained, not what an enabled sprite window is when it isn't).
  - **A normal window whose WPEYx is 1FCH-1FFH in interlaced hi-res is invalid** (the restriction on the
    window position register, p.181), read as its enable bit at 0, so every combination of W0, W1 and the
    sprite window sees the same. "Hi-res" is HRESO 010B/011B (the exclusive monitor has no interlace,
    Table 8.2, p.183); "interlaced" is both modes, single- and double-density, since the text names
    neither (not measured on a console).
  - Measured: `emu/tests/vdp2/window_offset.cpp`, 20 frames worked out by hand (11 with the features, 9
    controls without): 20 of 20, and the build before fails the 11. Over 3000 frames of the ten test
    discs (BIOS 1.00a (U)) no game turns on a sprite window or an invalid window end; the offset with
    color calculation is on in the BIOS's boot animation (frames 324-561, every disc), Daytona USA C.C.E.
    (1131-1950) and Sonic 3D Blast (761-1615). Of 79 frames compared, two change, both the BIOS's:
    Sonic 3D Blast's 326 (8,219 pixels: translucent NBG1, without offset, over NBG0 with offset B at -61,
    which no longer darkens the result) and 340 (9,613: both with +153, which no longer saturates before
    the blend). With the old order put back both are htmlsaturn's again, pixel by pixel.
- **The sprite's color offset goes after its color calculation, and only the top image's counts**
  (23-11-2026, #157; CLOFEN's note, p.251). The native only, as #132. The VDP2 keeps its finished image before
  its offset (`fbBeforeOffset`); where a sprite is the top image, `Vdp1::_composeOutput` blends it with that
  image and then adds its own offset (SPCOEN/SPCOSL), so a layer under it no longer brings its offset into the
  result, and the sprite's is no longer blended. Where a layer is above the sprite, the VDP2's image with that
  layer's offset stands. Left as it was, `//?`: the shadow halves the VDP2's image with its offset in it, since
  chapters 13 and 14 do not order the shadow against the color offset.
  - Measured: `emu/tests/vdp2/sprite_layer.cpp`, 5 frames worked out by hand (2 with the feature, 3 controls
    without), 5 of 5; the core before fails the 2 and passes the 3. The scenes are all black, so the blend is 0
    whatever the ratio's rounding and the frames depend only on where the offsets go. With #159's change on top
    (measured together): of 75 frames of the ten test discs (BIOS 1.00a (U)) none changes pixel by pixel, and
    the traces of Sonic 3D Blast and Rally (1200 frames) are byte for byte the build before's. Windows and Linux
    (WSL) the same; macOS not measured.
- **The sprite layer is windowed** (23-11-2026, #159) by WCTLC's upper byte (SPW0E/A, SPW1E/A, SPSWE/A, SPLOG,
  p.193), laid out as a scroll screen's byte. The native only, as #132. The window is evaluated in one place:
  the VDP2 runs the same `_prepareWindows`/`_testBothWindows` over it and leaves the answer per pixel in
  `spriteShown`, which `Vdp1::_composeOutput` reads; a pixel it hides is transparent, a shadow sprite's too
  (`//?`, not measured). Area bit 0 makes the inside transparent and 1 the outside, OR joins the transparent
  areas and AND keeps their common part (p.193), the reading the scroll screens already had.
  - Measured: `emu/tests/vdp2/sprite_layer.cpp`, 11 more frames worked out by hand (9 with the feature, 2
    controls: no sprite window bits, and NBG0 windowed beside the sprite), 16 of 16 with #157's; the core before
    fails the 9 and passes the 2. Of 75 frames of the ten test discs (BIOS 1.00a (U)) none changes pixel by
    pixel; the traces of Sonic 3D Blast and Rally (1200 frames) are byte for byte the build before's. Windows
    and Linux (WSL) the same; macOS not measured.
- **A sprite that is the top image blends by CCCTL's mode, the VDP2's rule** (23-11-2026, #168; p.235). The native
  only, as #132. CCMD (bit 8) adds the top and second images and saturates at FFH; CCRTMD (bit 9) takes the second
  image's screen's ratio: the layer's, the back screen's (BKCCRT) or the line color's (LCCCRT); with both at 0 the
  sprite's own ratio, as before. The rule is written once, `Vdp2::colorCalc`/`ccModeOf`, and both
  `_putPixelLayer` and `Vdp1::_composeOutput` call it; the second image's ratio is the VDP2's `_alpha` per pixel.
  LNCLEN's SPLCEN (bit 5, p.231) now inserts the line color screen under a sprite that is the top image: the VDP2
  leaves its colour and ratio per line in `spriteLineColor`, and the compositor takes it as the second image.
  Still open: a layer above a sprite blends with the VDP2's image under it, not with the sprite; how the console
  rounds its 32 ratio steps is #169.
  - Measured: `emu/tests/vdp2/sprite_layer.cpp`, 11 more frames worked out by hand (6 with the feature: CCMD with
    NBG0 and with the line color, CCRTMD with NBG0's, the back screen's and the line color's ratio, and the line
    color under the sprite's own ratio; 5 controls: both bits at 0 over NBG0 and the back screen, NBG0 above the
    sprite with CCMD and with SPLCEN, CCMD without SPCCEN), 27 of 27; built with `-DSPRITE_LAYER_BEFORE_168`
    against the core before, it fails the 6, with the old values (209, 16, 127) and (201, 32, 103), and passes
    the 5 and the 16 before them. Of 37 frames of the ten test discs (600, 1200, 2000 and 3000; BIOS 1.00a (U);
    three more give no image on either build) none changes pixel by pixel, and the ten traces (1200 frames) are
    byte for byte the build before's. Windows and Linux (WSL) the same; macOS not measured.

- **INTBACK's OREG8 carries only the cartridge code, CTG1 and CTG0 in bits 1-0, with bits 7-2 at 0** (23-11-2026,
  #156). `bus.js`, and the native port of it (`system_bus.cpp`), put the cartridge's whole ID byte there: 0x5C for the
  4 MB RAM cart, 0x21-0x24 for the backup carts. That byte is the ID register's, read on the A-bus at the last byte of
  CS1 (`CART_ADDR_ID`), not the SMPC's. Native only: htmlsaturn stays fixed.
  - What the manuals give: the SMPC User's Manual ST-169-R1 (OREG8 20100031H, p. 39) and the Technical Bulletin's
    INTBACK table name bits 1-0 CTG1 and CTG0, and no value for any cartridge or for the empty slot. Each row of
    `cart.cpp`'s `CART_SPECS` now has a `ctg` field, all `CART_CTG_UNMEASURED` (0), marked `//?` in `cart.h`: 0 is
    what Ymir (`smpc.cpp`, "TODO: read cartridge code from cartridge"), Mednafen (`smpc.cpp`, "TODO FIXME: Cartridge
    code?") and Yabause (`smpc.c`, "FIXME : random value") report for any cartridge. Settling it needs a console with
    each cartridge in the slot; the SAROO sits in that slot itself, so the empty slot needs another way to boot a disc.
  - `saturn_headless --cart none` leaves the slot empty whatever the disc's serial asks for. Found on the way: every
    Janus disc carries the product ID T-99901G (`libjanus/ip/ip.sx`), which the native's table of games (`cart.cpp`
    `CART_GAMES`, from `cart.js`) gives the 1 MB RAM cart (it is Real Bout Garou Densetsu's demo), so without `--cart`
    every Janus disc runs with that cartridge in the slot. Not changed here.
  - The test: `sdk/tests/cartcode` (a Janus disc) reads OREG8 through INTBACK and the ID register's byte, and
    `sdk/tests/cart_intback.py` runs it with `--cart none` and the four backup carts: OREG8 0x00 in all five, the ID
    0x00 in the empty slot and 0x21-0x24 with the backup carts. The control, the build before the change, fails the
    four backup carts (OREG8 0x21-0x24, bits 7-2 not 0) and has no `--cart none`. The same on Windows and Linux
    (WSL), with the disc's A.BIN byte for byte the same.
  - Measured with BIOS 1.00a (U) (1.01 (J) for the Japanese discs), 1200-frame traces against the build before:
    Daytona USA C.C.E. (which saves to a 4 Mbit backup cart), Daytona USA, Sega Rally Championship Plus, Sega Touring
    Car Championship, Sonic 3D Blast, Street Fighter Alpha, Virtua Cop, Virtua Fighter 2 and X-Men: Children of the
    Atom are byte for byte identical. X-Men vs. Street Fighter (4 MB RAM cart) differs only in the hash of the high
    work RAM, from frame 654 on: the game reads OREG8 once (master PC 0x0600C102, frame 653) and stores it; to frame
    4000 the PCs, cycles, VDP1/VDP2, audio and the frame (its title screen, PRESS START BUTTON) are the same as
    before, and it reads the ID register at 0x04FFFFFF (0x5C) during boot. `bus.js`'s comment that the game finds its
    cartridge through OREG8 is not borne out: it finds it as before with OREG8 at 0. The native tests pass as before
    (m68k_differential the same 3632 cases). Windows and Linux (WSL) give the same traces; macOS is not measured.
- **The native VDP1 draws high-speed shrink as ST-013-R3's Figure 6.5 shows it** (23-11-2026, #133). Native
  only. HSS (CMDPMOD bit 12, p.81) on a scaled or distorted sprite: a line drawn with fewer dots than the
  character is wide keeps only the character's dots of FBCR's EOS parity (bit 4, p.44) and draws those
  W/2 as a W/2-dot line. Figure 6.5 (p.82) gives the dots of an 8-dot character drawn 3 to 10 wide, and all
  its rows, with HSS off and on, follow two rules: reduced, dot k takes `floor((2k + 1) * W / (2n))`, the
  centre of its share; enlarged, the dot nearest `k * (W - 1) / (n - 1)`, a half going down
  (`emu/tests/vdp1/hss.py` checks them against every row before it writes the test's cases). The native
  used them only where HSS reduces a line and kept `floor(k * W / n)` elsewhere, which isn't the figure's,
  until #165 (below). Choices, each a `//?` for the console (#1-#3):
  - **End codes with HSS on are ignored, enlarged or reduced**, read as ECD 1: p.81 and the command notes
    (p.158) say so; the end code table (p.145) says an enlarged sprite with ECD 0 keeps them. Two texts
    against one row.
  - The parity is the character's own under horizontal flip ("coordinates of the original picture data");
    other widths follow the same rules; rows of a sprite reduced vertically are sampled as without HSS (the
    figure shows X only); HSS on another command is read as off (the manual forbids it).
  - EOS was read as the register stood, as DIE and DIL were, though p.35 says the three change at the frame
    buffer switch, until #166 (below).
  - Measured: `emu/tests/vdp1/hss.cpp`, 536 reduced sprites (8 to 64-dot characters, every width below,
    scaled and distorted, both EOS, flip and not) against `hss.py`'s columns, and 74 checks of what HSS
    leaves alone against the same sprite without it; the build before fails 520 of the 536 and the 6 HSS
    end code checks, and its HSS-off sprites hash the same. Over 3000 frames of the ten test discs (BIOS
    1.00a (U)), four set HSS, always on distorted sprites with ECD 1 and EOS 0: Daytona USA, its C.C.E.
    Net Link Edition, Sega Rally Championship Plus and Virtua Cop (2,450,948 commands). Of 37 frames
    compared (600, 1200, 2000 and 3000 of each disc; three show no video), seven change, all theirs, in
    their distant textured polygons (2,138 to 33,580 pixels); their traces are the build before's to
    frame 3000, the fix with its sampling turned off gives the seven frames before pixel by pixel, and EOS
    forced to 1 changes them again.
- **In double-density interlace the window's vertical coordinates give the field's line** (23-11-2026,
  #158; Table 8.2, ST-058-R2 p.183). Native only. In the normal and hi-res modes with LSMD 11B, bit 0 of
  WPSYx/WPEYx is invalid and bits 8-1 (V7-V0) are the V counter's value in the field; the frame is 448
  lines, line y of field y & 1 is its line y >> 1, so `_readCoordWindow` shifts the coordinates right by one
  and `_testWindow` the y it tests (`WindowClip::yShift`): a window from sy to ey covers frame lines
  (sy >> 1) * 2 to (ey >> 1) * 2 + 1, an odd value reading as the even one below it. Before, the 9 bits were
  compared with the 448-line y as written. Not interlaced, single-density interlace and the exclusive
  monitor keep V8-V0 (the table's other two rows). The Yabause note on a window running past the screen
  compares in the same units, field lines against 224. Read as `//?` for the console (#1-#3): the table's
  one V7-V0 is the same field line in the even and the odd field ("in various fields"), and the odd
  field's V counter does not start a line apart. The line window table is still read per frame line, as
  Figure 8.4 (p.185) asks in double density (save line data for both the even and odd fields).
  - Measured: `emu/tests/vdp2/window_offset.cpp`, 11 more frames worked out by hand: 6 in double density
    (W0 inside and outside, W1, a start equal to its end, hi-res; odd and even starts and ends), 5 controls
    with the same values not interlaced and in single-density interlace; 31 of 31 with #132's. The core
    before fails 5 of the 6, one line of each field apiece (the sixth, an even start and odd end, is the
    same either way), and passes the controls. Over 3000 frames of the ten test discs (BIOS 1.00a (U)), read
    from the registers at the end of every frame by a probe outside the repo: Sega Touring Car
    Championship (860-2999) and Daytona USA C.C.E. (1131-1950) use double density, four games windows,
    and only Daytona USA C.C.E. both: W0 and W1 enabled on NBG1-NBG3 at 704x448 from line 0 to 480, which
    covers every line before (480 > 447) and after (240 > 223). Of 43 frames compared with `--png` (600,
    1200, 2000 and 3000 of each disc, and Daytona USA C.C.E.'s 1132, 1500 and 1900, inside that stretch)
    none changes pixel by pixel (three more show no video in both builds), and the ten discs' traces (1200
    frames) are the build before's byte for byte. Windows and Linux (WSL) the same: the tests, Daytona USA
    C.C.E.'s frame 1500, Touring Car's 2000 and Rally's trace; macOS not measured.
- **A scaled or distorted sprite's dots follow Figure 6.5's rules with HSS off too** (23-11-2026, #165). Native
  only. Every line `_drawQuad` draws picks its character's dots by the figure's two rules over the whole
  character (`Vdp1::_figureDot`; `_hssColumn` uses it over the W/2 dots of EOS's parity), not by
  `floor(k * W / n)`: an 8-dot character drawn 3 wide shows columns 1, 4, 6 (before 0, 2, 5), 9 wide
  0, 1, 2, 3, 3, 4, 5, 6, 7 (before 0, 0, 1, 2, ...). Lines and polylines have no character and keep their
  step (`_lineGouraud` sets `_drawTexLength` to 0); a normal sprite and a sprite as wide as its character
  get dot k from both rules. Each a `//?` for the console (#1-#3):
  - Other widths than the figure's 8 follow the same rules; under horizontal flip the column picked in drawing
    order is mirrored, as before (the figure has no flipped rows, and the reduced rule isn't symmetric);
    the rows of a sprite drawn taller or shorter than its character stay `floor(i * H / total)` (the
    figure shows X only).
  - Measured: `emu/tests/vdp1/hss.cpp` checks 1480 sprites of `hss.py`'s case file against its columns: 536
    reduced with HSS on (#133's), 120 with HSS on not reduced and 824 with HSS off (8 to 64-dot characters,
    reduced and enlarged up to three times, scaled and distorted, both EOS, flip and not), and #133's 74
    checks; the build before passes the 536 and the 74 and fails 728 of the 824 and 72 of the 120. A hash
    of control scenes the change mustn't touch (polygons, lines and polylines with and without gouraud,
    normal sprites, sprites as wide as their character) is the same in both builds (cfe49d4c6693c413). On the
    ten test discs (BIOS 1.00a (U)) the 1200-frame traces are the build before's; of 37 frames compared (600,
    1200, 2000 and 3000 of each; three show no video in both builds) 16 change: Daytona USA, its C.C.E. Net
    Link Edition, Sega Rally Championship Plus and Virtua Cop in their textured polygons (1,594 to 10,378
    pixels), and Virtua Fighter 2, X-Men: Children of the Atom and X-Men vs. Street Fighter, Japanese discs
    that show the US BIOS's "Game disc unsuitable" screen, in its sparkles (91 to 111 pixels). The fix with
    the old rule put back gives the build before's frames, all 18 of those discs' frames, pixel by pixel, and
    their traces byte for byte.
- **FBCR's EOS, DIE and DIL take effect at the frame buffer switch** (23-11-2026, #166). Native only. ST-013-R3
  p.35 lists them among the settings that are affected when the frame buffer switches: `Vdp1::_swapBanks`
  latches them (`_fbcrSwitch`) when it switches, every frame with FCM 0 and on the program's request with
  FCM 1, and the drawing reads the latch: `_configureGeometry` (DIE), `_checkDil` (DIL), `_precomputeCommand`
  (EOS). A write between two commands of a frame, or after the switch, waits for the next one. The same list
  names PTM (written as 00B or 10B) and the erase/write data and coordinates, which the native still
  reads as they stand.
  - `//?` (#1-#3): the native switches at the end of `plot()`, after the frame's drawing and one frame before
    the console (see `plot()`), so a write in the V blank is latched before the next drawing as at the
    console's switch, but a write during the display, before the console's switch, reaches the drawing one
    frame later here.
  - Measured: `emu/tests/vdp1/fbcr_latch.cpp` writes FBCR between two commands (the drawing stopped by
    `_drawCommands`' pixel budget and resumed) and after the switch, for EOS (two HSS sprites), DIL and DIE
    (two normal sprites, field by field), and with FCM 1 with and without a change request: 14 of 14; the
    build before passes the 3 controls (the write before the switch) and the next frames, and fails 6 of the
    7 checks where the frame must keep the old value: DIE written between two commands it already kept,
    since it read DIE once at the start of the frame. On the ten test discs (BIOS 1.00a (U)) the 1200-frame
    traces and the 37 frames are #165's; a probe (not in the repo, no control of its own) found no plot of
    those 1200 frames where the register's three bits differ from the latch.
- **The native VDP1's drawing commands are checked against ST-013-R3 scene by scene** (28-11-2026, #273). Native
  only. `emu/tests/vdp1/commands.cpp` draws scenes worked out by hand from the manual, each case naming its page and
  figure, and compares the whole draw bank word for word: normal, scaled (two points, every zoom point of Figure 6.2)
  and distorted sprites, inversion, polygon, polyline and line, the colour modes, SPD and ECD, the system and user
  clipping and pre-clipping, the colour calculations, mesh and MSB on, the draw end. Where the native and the manual
  disagree:
  - **Fixed: a lookup table's word is written as it is.** Figure 6.18 (p.101) states that the 16-bit table entry
    goes to the frame buffer unchanged: the transparent pixel is the character's code 0 (unless SPD), not the word
    it becomes. The native skipped a dot whose table word is 0000H, and with MSB on didn't set the MSB under it.
    `Vdp1::_getpixel` now says whether the dot is drawn (`_pixOpaque`) from the code, and `_putpixel` writes every
    opaque dot as it is.
  - **Chosen: the user clipping's lines are drawn inside and not outside.** p.84's text says the opposite of both
    modes (that with Cmod = 0 the drawing area excludes the lines); 7.2 says that under inside drawing mode such
    points get drawn while under outside drawing mode they do not (p.113), which Figure 7.3 and the system
    clipping's rule (p.111) agree with. p.113 is taken; the native already followed it.
  - **Chosen: Figure 6.2's halves drop their fraction.** A centred side goes from XA - XB/2 to XA + (XB + 1)/2,
    p.75 says fractional values are rounded off: read as the fraction dropped, every zoom point
    draws XB + 1 dots, as the figure's own examples (even widths) do; rounding to the nearest would draw XB + 2 for
    an odd XB. The native already dropped it.
  - **Issues:** a non-textured colour and an RGB word without the MSB treated as transparent (#282), the end codes in
    64 and 128 colours and with inversion (#283), Gouraud's value at a vertex (#285): fixed or chosen on 02-12-2026
    (the entry below; #285's stepping measured on the console 04-12-2026), the test has their cases since; the vertex range is #146's.
  - `//?`: pages 77, 83, 86-88 and 90 are only pictures in the repository's copy of the manual (htmlsaturn's
    `docs/ST-013-R3-061694.md`); what the test takes from them is what the readable pages repeat (CMDCTRL's Dir
    bits, Figure 8.3 p.142; the SPD and ECD rows, p.147) and the code values decisions #129 already uses.
  - Measured: `vdp1_commands` passes 75 of 75 on Windows and Linux; the control, the same test against the core
    before the fix, fails the two cases with a table word 0000H ("lookup table", "transparent pixel, lookup table,
    SPD 0") and passes the other 73. The ten test games (`build/i117_games_ab.py`, frames 900 to 3600, BIOS 1.00a
    (U) and 1.01 (J)): the 36 frames both builds write are the same pixel for pixel; Daytona USA, Sega Touring Car
    and Virtua Fighter 2 at 900 and Sonic 3D Blast at 1800 write no frame on either build, as before. Whether a
    game drew a table word 0000H that landed on a 0000H bank was not measured.
- **The native VDP1's rules the console decides are taken from the manual's readable pages meanwhile** (02-12-2026,
  #282, #283, #285). Native only. No console run backs them yet (#1-#3): each has its `//?` in `vdp1.cpp` naming the
  disc its issue asks for, and the issues stay open until it runs.
  - **A non-textured part has no transparent pixel** (#282). SPD and the transparent code are the character
    pattern's (CMDPMOD bit 6, p.79, defines whether the character pattern's transparent pixel is disabled;
    the SPD row, p.145-147), and the colour mode bits are valid only for sprites, 000B for non-textured
    parts (p.89). The native skipped a polygon, polyline or line whose CMDCOLR had 0 in the colour mode's bits with
    SPD 0, as Yabause does, so colour mode 000 lost RGB 8000H and FC00H; now every dot is drawn.
  - **MSB on sets bit 15 under every dot of a non-textured part** (#282): p.97 says the non-textured colour
    does not affect the drawing, so CMDCOLR 0000H doesn't keep it from setting the MSB, as the native did.
  - ~~Chosen: an RGB word without the MSB stays transparent with SPD 0~~ (#282): **dead, the console disproved it**
    (below, 04-12-2026). It rested on Mode 5's statement (p.91) that an RGB code has a MSB of value 1, and on Yabause.
  - **Measured: the end code of the 8-bit modes is the byte FFH, before the dot's upper bits are ignored** (#283;
    chosen 02-12, measured on the console 04-12-2026, the disc's sub-entry below). pp.86-88 (Figure 6.10, the end code values) are pictures in the repository's copy. p.91 says the upper 2 bits
    (mode 2) or upper 1 bit (mode 3) are ignored, but that is said of the palette code; the end code is a value
    of the pattern. The native compared the masked dot, as Yabause does: in 64 colours 3FH, 7FH, BFH and FFH were all
    end codes, and Yabause, finding that cutting lines there dropped dots the console draws in Scud and that no end
    code left white lines around its sprites, turned code 63 transparent; in 128 colours it compared the 7-bit dot
    with FFH and found none. FFH alone fits both of Yabause's symptoms: 3FH, 7FH and BFH draw colour 63, FFH ends.
  - **Measured: an inverted line meets its end codes in the line's order, the character's right end first** (#283,
    04-12-2026). The 02-12 choice, the character's order read from Figure 6.10's picture text, is a dead hypothesis
    (below); the native is back to what it did before b1fcc595, without `_drawLine`'s scan.
  - **#283's disc, `vdp1_endcode` 0.1.0 (16962fae), on the console** (SAROO, 04-12-2026, one photo): 28 one-row
    sprites 1 2 V 3 4 V 5...E drawn once with PTMR 01B in manual mode without change, the frame buffer read back.
    Controls ok (16-colour FH with ECD 0 D800 and ECD 1 FFFF, the background, a second drawing the same). 64 and 128
    colours: 3FH, 7FH and BFH draw (3FH; 7FH and 3FH in 128) with ECD 0 and 1, FFH ends the line with ECD 0 and draws
    3FH/7FH with ECD 1; 256 colours: FFH ends, 7FH draws. Every inverted case (16 colours bank and table, 64, 128,
    256 with FFH) keeps the character's dots 3, 4 and 6-F (1BFF). The native from this branch gives the same 28 rows.
    `//?`: normal sprites only; a scaled or distorted sprite with mirrored vertices walks its line from the other
    end, unmeasured.
  - **Gouraud shading steps as the console does: a character of the entries' values, drawn by Figure 6.5's
    rules** (#285; 02-12-2026, measured on the console 04-12-2026). The manual says only that the R, G, and B values
    are interpolated between the four points (two points for lines) (p.64, Table 5.3
    p.65). #285's disc (`sdk/tests/vdp1_gouraud`, SAROO folder `285a-gouraud 8df9371`) draws lines of 16, 32 and 64
    dots (both ways, vertical and slanted), polygons and a distorted sprite of 16 x 16 and 32 x 64 with 00H, 1FH and
    10H at the vertices over the colour 10H a channel, reads the frame buffer back and prints each walk's channels
    and a box sum. What the console drew: for a walk of n dots between entries a and b, the u = |b - a| + 1 values
    from the lower entry to the higher are a character u dots wide drawn n dots long, each dot the character's dot
    Figure 6.5 gives (p.82, `_figureDot`: reduced, the centre of its share; enlarged, the nearest), read from the
    walk's start when the channel rises and from its end when it falls. So 00H to 1FH over 16 dots is 01H, 03H ...
    1FH and 1FH to 00H is 1FH, 1DH ... 01H: a vertex takes its own entry only when the walk is at least as long as
    the values; over 64 dots, 00H 00H 01H 01H ... 1FH 1FH, and 00H to 01H turns at the middle dot. A quad takes A to
    D and B to C over its rows by the same rule, then each row from its left entry to its right: the polygon's
    corner A reads FC21H (R 01H, G 01H), not A's entry. The sprite drew the polygon's dots exactly. The ten parts
    whose dots sit where the native puts them give the console's box sums dot for dot (the eleventh, a slanted
    line, has the same values in other rows: #458).
    - **Dead: each vertex takes its own entry, the steps a double from it** (02-12-2026, 2c237b69). It read
      "interpolated between the points" as reaching each point; the console's first dot of a 00H-1FH line over 16
      dots is 01H. The test it brought (each corner its entry, each channel monotonic between) checked that reading,
      not the console.
    - `//?`: a tie in the enlarged rule (a half going down) never came up in the disc's walks, and neither did a
      slanted quad's row, whose greedy dots are counted as the texture counts them (`_drawQuad`).
    - Measured on Windows: `vdp1_commands` passes 95 of 95, the ten console sums among them; the control, this
      test on the core before (8df93710), fails the seven parts with a gradient and passes LK, PK and PF, whose
      tables are flat. emu ctest 52 of 52. The disc on the native gives the console's summary page but LD32 (#458);
      its draw end comes after 1 FRT tick, the console's after 1214 (#428). The games A/B (`build/i117_games_ab.py`,
      the eleven runs, `--jobs 2`): 41 of 41 frames the same pixel for pixel; whether those frames draw Gouraud at
      all wasn't looked at. Linux and macOS not run.
  - Measured on Windows, the three with #281's SMPC change at the branch's last commit: `vdp1_commands` passes 86
    of 86; the control, this test on the core before (9212ad39), fails the eight new cases (non-textured colours
    with SPD 0 and MSB on over colour 0000H; the end codes in 64 and 128 colours with ECD 0 and with inversion;
    Gouraud's vertices on a line, a polygon and a distorted sprite) and passes the other 78, the ECD 1 cases among
    them. emu ctest 38 of 38. The README's VDP1 tests (mic3d, layer2d, model, game2d, sprite types, fx, gradation,
    text, dbgio, the viewer, the VDP1 environment modes and the frame checks, 118 commands) pass, but
    `fade_control`, the control that must fail, which fails on both builds; their frames are judged by their own
    rules, not compared with the base's pixel for pixel. The games A/B (`build/i117_games_ab.py`, Virtua Cop, X-Men:
    Children of the Atom, Street Fighter Alpha and Daytona USA, frames 900 to 3600, `--jobs 1`): 16 of 16 the same
    pixel for pixel. Linux and macOS not run; no console run.
- **The master's PC history count wraps: a state the emulator wrote always loads** (03-12-2026, #431). `machine.cpp`'s
  `historyPcWritten` counts every master step. It was an `int32_t`: past 2^31 it went negative, and the bound #333
  put on the loaded state (`>= 0`) refused the state the same executable had saved (the cause r6-speed found). It is
  unsigned and unbounded now: it is masked to the ring's 64 entries where it is used, 2^32 is a multiple of 64, and
  the state's bytes don't change (same `STATE_VERSION`). `state_corrupt` loads counts of 80000005H and FFFFFFF0H,
  saves them back the same and loads again a frame later: with the old `machine.cpp` those two fail (the control).
  - Measured on the joined round (499f1f38), Daytona USA, `build/daytona-race.json`: at frame 8900 the count is
    2,183,758,259. The build without the fix refuses its own state; the fixed one loads it and frames 8901 to 9000
    hash as the uninterrupted run's. The two builds' whole runs hash the same on all 9000 frames and their states
    saved at 8900 are the same bytes. At 8700, where the issue's state was refused on 8e1ebd45, the count of this
    base is still 2,131,636,333.
  - Full Release build on Windows, ctest 52 of 52; the games A/B against the build without the fix (`--jobs 1`, ten
    games at 900 to 3600 and `daytona-race` at 9000), 41 of 41 the same pixel for pixel. Linux and macOS not run.
- **A short Start in Daytona USA's attract was acted on only at some moments; today's native takes every one** (03-12-2026,
  #432, closed 06-12-2026). Native only, BIOS 1.00a (U), pad 1 connected at frame 0; the console in the bullet below.
  - **The game reads the button.** With Start held from frame 2000 to 2020 on 8e1ebd45, 10 INTBACKs in `--events`
    give the game F7H in port 1's first data byte (OREG2 in the layout read; ST-169-R1 figure 3.10), and the frames
    hash the same as without the press up to 2900.
  - **Both builds drop some presses.** One 20-frame Start every 40 frames from 1880 to 2640, each from a state saved
    at 1840 (control: the run from that state without input hashes as the whole run, 960 frames, on both builds);
    acted on = a frame within 40 of the press hashes differently. 8e1ebd45 acts on 1920, 1960, 2120, 2200 to 2280,
    2360 to 2480 and 2600; the joined round (499f1f38) on 2000, 2040, 2120, 2200 to 2360 and 2640. The rest change
    nothing up to 60 frames after the press. So the round did not fix the 2000: the moments moved.
  - **Quick taps are mostly dropped** (04-12-2026): a 6-frame Start every 20 frames from 1880 to 2640, from the same
    kind of state on the joined round: 3 of 39 acted on (2180, 2280, 2360).
  - **A held Start is always taken, later:** held from 2000 on 8e1ebd45 the first different frame is 2081, held
    from 2400 on the joined round 2443; both end in Mode Select at 2800.
  - **Longer presses** (04-12-2026), the same sweep: 18 frames, 13 of 39 acted on; 30 frames, 22 of 39.
  - **The console takes them** (04-12-2026, Sebas's videos of the TV and the pad, outside the repo): 10 of 10 quick
    taps down in the Options menu (the control), and 5 of 5 voice-marked Starts on the attract's race demo, each with
    the thumb on the button for up to about 0.3 to 0.5 s. At the native's rates five in a row would be about 0.4% to
    5.5% likely, so the native most likely differs. Not known: where in the demo the console's taps fell, and whether
    the disc was read by the SAROO or by the drive.
  - **Gone on today's native** (06-12-2026): the same 6-frame sweep (`build/p432-recheck/sweep.py`) on emu-native-core
    94e68f0a, whose emulator differs from main's 53936a8e only in the CD block on the SH-1 board (#463 to #465, off
    without `--cdblock-firmware`): 39 of 39 acted on. The control, the build the 04-12 sweep used, gives 3 of 39 again,
    on 2180, 2280 and 2360; both runs' loaded state hashes as the whole run, 960 frames. The 04-12 session had a fix
    left uncommitted (the continue after the status collecting at once with the display active, not at the next
    V-BLANK-OUT); today's native acts within 5 frames of where that fix did, on all 39, so it is dropped.
  - `//?` What changed between the two is not bisected. The likeliest is #281: a continue's first batch now comes at
    the optimized point before that field's V-BLANK-IN, wherever the continue was, as the console's intback_session
    gave (VCNT 209 for a continue in the display), not held to the next V-BLANK-OUT. The 18- and 30-frame sweeps were
    not run again.
- **Daytona USA's race renders headless and its cars are drawn as their commands say; the 30-11 garbage is gone,
  its fix not proven** (03-12-2026, #365). Native only, BIOS 1.00a (U) unless said; no console run.
  - **The race headless:** pad connected at frame 0; Start at 1400, 2000, 2600, 3000 and 3400, C at 4200, 4800,
    5400, 6000 and 6600, each held 20 frames. On 8e1ebd45: Mode Select at 3200, Circuit Select at 4600, Mission
    Select at 6000 (its timer runs out), the rolling start at 9000. It is the A/B's `daytona-race`, frame 9000
    (`build/i117_games_ab.py`, with `build/daytona-race.json` beside it). The issue's script, without the Starts at
    3000 and 3400, stays in the attract on 8e1ebd45 (to 8400; to 9000 with 1.01a (U)) and on a build of round 4's
    base (at 9000); the Start at 2000 is read and not acted on (#432, above).
  - **The garbage:** the window's screenshot of 30-11 (core c80a1d8) has, at "ACCEL ON!", a block of noise under
    CONDITION and random colours along the car's sides. The same moment has neither on 8e1ebd45 (frame 9000) nor on
    534c3e3a (frame 6400, its timing). c80a1d8 headless never gets there: it hangs on Mission Select, the timer at
    27, with C pressed there or not, with either BIOS (its own build, and 534c3e3a's tree with its `system_bus`).
    534c3e3a, which changes the machine over c80a1d8 by #346's
    read of DSTA (besides #49's observer of the SCU DSP and its reset of RA0 and WA0), reaches the race, and that
    tree with c80a1d8's `system_bus` hangs again: #346 is what ended the hang. `//?` Which change removed the
    garbage is not proven, as no headless run of c80a1d8 shows it: it is gone from 534c3e3a on, and #346 is the
    likely one (with DSTA at 0 a program finds a level free while its transfer runs), unmeasured.
  - **The attract's speckled cars** (frame 3600, on 9212ad39, 24864852 and 8e1ebd45): the near cars' textures, read
    from that frame's VRAM through their lookup tables, are whole pictures (a green car's "23", sponsors' names,
    wheels), drawn several times smaller with high-speed shrink: the colours are those textures' dots, sampled
    (p.81, Figure 6.5 p.82). Not compared with a console.
  - **The race's cars** are distorted sprites in colour mode 1 (Figure 6.18, p.101): at frame 9400, 604 of the
    list's 618 drawing commands have CMDPMOD 14C8H (HSS, user clipping, ECD 1, SPD 1) and 9 1488H (SPD 0). The VDP1
    needed no change. `vdp1_commands` has a case for each: 88 of 88; the controls fail them, HSS ignored (86 of
    88, those two) and ECD ignored (83 of 88, those two and the three other ECD 1 cases).
    The player's car at frame 9400 (commands 590 to 613) is those distorted sprites, some with the character
    inverted, over one mesh polygon (CMDPMOD 05C0H, colour mode 0).
  - **Measured with this change** (tests and docs only, the core is 8e1ebd45's): full Release build on Windows,
    ctest 49 of 49, `test_vdp1_hss` with the main checkout's generated cases passes all four groups (536, 120,
    824 and 74). The games A/B against `build/control-8e1ebd45` (`--jobs 1`, ten games at 900 to 3600 and
    `daytona-race` at 9000): 41 of 41 the same pixel for pixel. X-Men vs. Street Fighter's 1800 to 3600 are the
    BIOS CD player on both sides (it falls back there on this base), so they say nothing about the game.
    Linux and macOS not run.
- **A Janus disc's product ID is `saturn_add_disc`'s `IP_PRODUCT_ID`, `JANUS` by default** (23-11-2026, #167).
  libyaul's `ip.sx` fixed `T-99901G`, Real Bout Garou Densetsu's demo, which the native's table of games
  (`cart.cpp`'s `CART_GAMES`, from Mednafen's database) gives the 1 MB RAM cart: every Janus disc ran with a
  cartridge in the slot that a console with nothing in it doesn't have (#156 found it).
  - `ip.sx` holds `$PRODUCT_ID`; `saturn_make_ip.cmake` fills it padded with spaces to the field's 10 bytes (0x20,
    between the manufacturer ID and the version, as `ip.sx` lays the header out) and stops the build for an ID
    that is not 1 to 10 printable ASCII characters (0x20-0x7E), is all spaces, or holds a quote or a backslash.
    It is checked, not cut as make-ip cuts the areas and peripherals: a cut ID names another product in silence.
    What the console itself takes in the field is in no manual Sebas allows (`#?` in the script).
  - `JANUS` is no game's: not in `CART_GAMES`, and with no digit it has the form of no retail ID (`T-nnnnnX`,
    `MK-nnnnn`, `GS-nnnn`, digits only). libyaul's old Makefile route (make-ip, `ip.bin.mk`) takes it as an
    optional eleventh argument with the same default and refuses the same IDs (dash and bash, measured), so
    `ip.sx` doesn't reach the assembler with the token in it. The make files still pass every IP field inside
    double quotes unescaped, as libyaul's did: a quote in the Makefile's value breaks the command before make-ip.
  - With `T-99901G` given, `saturn_make_ip.cmake` still writes libyaul's `ip.sx` line for line
    (`sdk/tests/make_ip.py`, its 12 cases); 9 new cases check the field and the refusals, and fail against the
    tree before the change, where the 12 pass.
  - `sdk/tests/cart_intback.py` runs the cartcode disc also with no `--cart`: its ID register reads 0x00, the
    empty slot's; against the build before it reads 0x5A, the 1 MB RAM cart's, and the case fails.
- **The 2D layer's fades, windows and back colour a line follow ST-058-R2's registers** (23-11-2026, #127). SDK
  (liblayer2d): `fade.h` steps the colour offset through Janus's `vdp2_scrn_coff_*`, `window.h` writes the window
  registers Janus had only in `vdp2/map.h`, `back_lines.h` fills the table Janus's `vdp2_scrn_back_buffer_set`
  sends.
  - **Fades**: step k of N is `from + (to - from) * k / N`, truncated toward 0, so the last step is `to`. Black
    and white are -255 and +255, inside the offset's 9-bit two's complement (p. 253), and enough to take any 8-bit
    channel to 0 or FFH: colour RAM's 5 bits become 8 with three 0 bits below (p. 43). The offset goes after the
    colour calculation, on the top image (CLOFEN's note, p. 251, #132). The result kept in 0..FFH is `#?` in
    `fx.py`: p. 250, where the chapter would say it, is a figure our copy lost.
  - **Window coordinates** are the display's dots and lines, written by Table 8.1 (p. 182; its copy on p. 369:
    the normal modes take x in bits 9-1) and Table 8.2 (p. 183: in double-density interlace bit 0 is invalid, so
    a frame line goes in with bit 0 clear). Start and end are both inside the window, the reading of "start and
    end point coordinates" the native has; not measured on a console.
  - **A screen's byte**: area 0 is a window's inside and 1 its outside (pp. 195-197), and the area is where the
    screen is hidden; LOG 0 is OR, 1 AND (p. 193). A screen with no window gets its byte at 0: what LOG at 1 does
    with no window enabled is in no page (the native hides the screen whole), so the layer never writes it.
  - **The line window**: one start and end a line (Figure 8.4, p. 185), read from the display's line 0, so
    `window_lines_set` puts the table's lead address 4 bytes a line before the first line it is given; LWTA's
    bit 15 turns it on and the address is the register's value times 4 (p. 186). The vertical extent is still
    WPSY/WPEY, since the table holds only horizontal coordinates; p. 184, which describes the line window, is a
    figure our copy lost, so the table's lines the layer leaves unwritten (outside the lines given) being never
    used is `//?`.
  - **The sprite window**: SPWINEN (SPCTL bit 4, p. 188) only with SPCLMD 0 and a sprite type from 2 to 7 (p. 187),
    which `window_sprite_mask_set` asserts; Janus's `vdp1_env_set` rewrites SPCTL's bits 5-0, so it goes after.
    The mask's dots take priority 0, read as transparent (p. 224). Whether a dot with SD set and a priority above
    0 shows is in no page (`//?`): no scene draws one, so "the sprite hidden inside the sprite window" changes no
    dot against the plain scene (its window holds only transparent mask dots), and the sprite layer's sprite
    window is seen at work in the outside case.
  - Measured: `sdk/tests/fx`, 29 discs, one scene of `scenes.h` each: a striped NBG0 with a sprite over it, the
    plain scene, a fade to black and one to white in four steps (each step a disc), W0, W1, the sprite window and
    the line window hiding NBG0 or the sprite, inside and outside, joined by OR and AND, and the back screen a
    colour a line. `fx.py` works out each frame from `scenes.h` by the rules above (74 dots of them worked out by
    hand from the manual first) and compares it dot by dot, 8 bits a channel: 29 of 29 on the native (BIOS us,
    1.01a (U)), and every scene's frame but that one differs from the plain scene's (1440 to 71680 dots). The
    control, scene 9 with W0 one dot wider, fails as it must: "28 dots differ, columns 200, lines 32-59" (lines
    60-143 of that column are the sprite's, above NBG0). The layer2d test passes as before. Windows and Linux
    (WSL) the same, and the fx discs' A.BIN and IP.BIN byte for byte the same on both; macOS not measured.
- **SNDON resets the 68000 when the command ends** (23-11-2026, #173). Native only. Before,
  `emu/src/headless/headless.cpp` applied the reset only at the start of the next frame, while `smpcSoundOn` went
  true at once: until then the 68000 ran on from the PC and registers SNDOFF had stopped it with, over what the
  SH-2 had loaded meanwhile. Now `reset68kIfPending()` runs right after `bus.smpcTick()` in `advancePeripherals`,
  before the 68000 runs the segment's cycles. ST-169-R1 p. 3, Table 1.1: the sound CPU is held in reset at power on
  and starts when the SNDON command delivers a power-on vector; p. 25: SNDON takes 30 us at least.
  - Found in #106's `sound_pcm16` disc (BIOS 1.00a (U)): the driver's image in sound RAM had words written at
    0x501-0x551 and 0x700, 0x770 already at the first frame after the copy; the driver refused the first command or
    took none. With the fix the image is the built binary byte for byte and every command is executed.
  - `htmlsaturn` does what the native did (the native was ported from it); `htmlsaturn` stays as it is, so the
    native now parts from it at frame 43.
  - Ten test discs, BIOS 1.00a (U), before and after: the 10 traces (1200 frames) differ from frame 43 on, first in
    `sr=` only (sound RAM's hash). Frame 43 is the BIOS's own SNDON (#105), and the 68000 now starts within that
    frame instead of at frame 44.
  - Of 37 frames (600, 1200, 2000, 3000; 3 give no image on either build) 30 are identical and 7 differ: Daytona
    USA C.C.E. 1200, Daytona USA 2000 and 3000, Sonic 3D Blast 3000, Street Fighter Alpha 3000, Virtua Cop 2000 and
    3000. Looked at, Virtua Cop 3000 and Sonic 3D Blast 3000 are the same attract scenes a few frames apart,
    nothing broken.
  - Every disc sounds from frame 86 as before; frames with sound in the 1200: within 4 of before for 9 discs,
    Daytona USA C.C.E. 1009 against 928.
  - Native tests as before (`m68k_differential` the same 3632 cases). Windows and Linux (WSL) the same.
- **Janus plays sound through its own 68000 driver, which the SH-2 commands through a mailbox in sound RAM**
  (23-11-2026, #106). `sdk/sound` is a 68000 program in sound RAM from address 0, built for each program by
  `saturn_add_sound_driver(<program>)` and embedded between `janus_sound_driver_m68k` and
  `janus_sound_driver_m68k_end`. Its image is 3,144 bytes (vectors, mailbox, code, its 1 KB stack in .data). The
  mailbox is at sound RAM 0x400, right after the 68000's vector table, inside the driver's image so the copy that
  loads the driver clears it.
  - The mailbox (`scsp/sound.h`) is read by both compilers, only numbers. Words: `DRIVER_END` (a long: the first
    byte samples may use), `VERSION`, `READY`, `HEAD` (written by the SH-2), `TAIL`, `DONE`, `REFUSED` (written by
    the 68000), then 16 entries of 0x20 bytes (15 can wait). One writer per word; the SH-2 fills the entry, then
    moves `HEAD`; the 68000 executes it, counts it in `DONE` or `REFUSED`, then moves `TAIL`. Commands: `PLAY`,
    `STOP`, `LEVEL` (TL and DIPAN). Offsets, not a struct, so the two compilers can't lay it out differently.
  - The SH-2 writes no slot register: the driver does. The driver keys a playing slot off before keying it on again
    (ST-077-R2 p. 35, Figure 4.8: a key on while on is ignored) and keeps a shadow of each slot's $00 word.
  - The API (`libjanus` `scsp_sound.c`, declared in `scsp.h`): `scsp_sound_init` (SNDOFF, the DSP's program
    cleared, MEM4MB and MVOL, the driver copied, SNDON), `scsp_sound_free_get`, `scsp_sound_sample_load` (copies
    after the driver; what doesn't fit is refused with `SCSP_SOUND_ERROR_NO_ROOM`, -1, before anything is copied;
    samples 4-aligned), `scsp_sound_play`, `scsp_sound_stop`, `scsp_sound_level_set` (queued;
    `SCSP_SOUND_ERROR_QUEUE_FULL` when 15 wait), `scsp_sound_done_get`, `scsp_sound_sync`. Errors: -1 NO_ROOM, -2
    ARGUMENT, -3 QUEUE_FULL, -4 NOT_LOADED.
  - A play: one pass or the normal loop; `LEA = length - 1` (marked `//?`: the manual doesn't say in words whether
    the sample at `LEA` plays; with a loop the data at `LSA` and at `LEA` are the same, p. 38); up to 65,536
    samples (`LSA` and `LEA` are 16 bits, p. 37; a longer one in parts is #175, which #84's decision had left to
    #106); AR and RR the fastest, D1R and D2R 0, DISDL 7.
  - The DSP: the BIOS leaves a 100-step program in the DSP with RBP at 0x30000; between frames 400 and 600, 65,375
    bytes of 0x30000-0x3FFFF changed. `scsp_sound_init` clears the program after SNDOFF, before anything is loaded
    (not the driver: that would leave samples loaded with the 68000 stopped under the DSP's writes); after it none
    changed in 700 frames. The test's fill covers it at every run; its control (the clear left out) overwrote
    64,954 bytes of 0x30000-0x3FFFF and the check failed at 0x30000.
  - GCC (m68k-elf 14.3) refuses an access through a constant pointer below 4 KB (-Warray-bounds, "source object is
    likely at address zero"): the driver reaches the mailbox by the symbol `vectors.sx` exports.
  - The test: `sdk/tests/sound` (the program), `sdk/tests/sound_pcm.py` (builds and runs it),
    `sdk/tests/sound_analysis.py` (the analysis). One SH-2 program, five discs (SOUND_TEST 1-5): 1, a 16-bit sample
    (60,000 samples, a period of 200, rising for 150 and falling for 50) at OCT -1 FNS 512 (0.75) on slot 0, TL 0
    DIPAN 0x13, then TL 0x10, then DIPAN 0x0F, then stopped; 2, the same with an 8-bit sample (50,000, a period of
    128) at OCT -1 FNS 256 (0.625); 3, both at once on slots 0 and 1, TL 0x10 DIPAN 0, slot 1 stopped first; 4, the
    control: test 1 without the play call; 5, the control: test 1 with the 68000 stopped (SNDOFF) right after
    `scsp_sound_init`. Every disc also refuses one sample more than the room in each width and then fills the room
    left exactly with a known pattern (351,080 bytes from 0x2A498). The program's results are in VDP2 VRAM (bank
    2), read from `--dump`; the audio from `--audio` (#105).
  - The reference is external: the samples' formulas, worked out again in Python, and the manual: the rate 2^OCT *
    (1024 + FNS) / 1024 (p. 73), TL bit 4 is half the amplitude (p. 72, Table 4.18), DIPAN 0x13 takes the right 9
    dB down and 0x0F leaves the left nothing (p. 86, Table 4.28).
  - Measured with BIOS 1.01a (U) (the test's default) and 1.00a (U), the same numbers: the output is the sample
    stepped at OCT/FNS's rate times a gain, a relative residual under 1 % (the floor model fits: the native's slot
    doesn't interpolate); a period of 266.667 samples for 266.667 (16-bit) and 204.789 for 204.8 (8-bit); right /
    left 0.3548 in the first part; the second / the first 0.5; in the third the left silent and the right the
    second's left; silence after the stop; the mix fits a * s16 + b * s8 with a and b the gains of tests 1 and 2
    within 2 %, and slot 0 goes on as it was after slot 1's stop; the controls silent; the mailbox's `DONE` the
    commands sent (4; 3 for the silent control), `REFUSED` 0; the stopped control `DONE` 0, `TAIL` 0, `HEAD` 4
    (queued, never taken), `READY` 0; the oversize loads refused (-1) with the free bytes unchanged; the fill taken
    whole, 0 bytes left, intact at the end.
  - The check's own controls (`sound_pcm.py`), each a real run checked against what it isn't, all fail as they
    must: the 16-bit audio where the 8-bit should sound and the reverse; the channels swapped; the 16-bit audio
    where the silent control must be silent; the silent control's audio where the 16-bit should sound; the 16-bit
    audio where the mix should sound; the 16-bit run expected one FNS step higher (residual 0.103); the sample's
    bytes swapped in sound RAM; the mix against twice the gain.
  - The manual says the SCSP interpolates ("primary interpolation", ST-077-R2 p. 11); the native doesn't (the floor
    model fits): #174. Since 29-11-2026 (2d49add1) it does, and the linear model is the one that fits.
  - Not run on the console (the hardware link, #1-#3, isn't there); macOS not measured. Windows and Linux (WSL)
    give the same numbers.
  - Reused: the 68000's toolchain, `saturn_add_m68k_program` and `_saturn_builtin_asset` (#104, #89); the pcm
    sample's slot register layout, from `htmlsaturn`'s `_decodeSlot` (#84); `audio_hash.py`'s `parse_wav` (#105);
    `m68k_counter.py`'s structure. libyaul's PR #110 (an SCSP register map) was looked at: closed, SH-2 only (it
    includes `assert.h` and `sys/cdefs.h`), not taken.

- **A delayed branch costs its own states and its slot instruction's** (23-11-2026, #172). Native only. The SH7604
  manual gives every instruction its execution states, a delay slot's included (tables 2.12-2.17, pp. 35-41): BRA
  is 2 and the NOP in its slot 1 more. `Sh2::jumpDelayed` ran the slot without charging it, so every BRA, BSR,
  BRAF, BSRF, JMP, JSR, RTS, RTE and taken BT/S or BF/S cost the native the slot's states less than the console;
  the CPU's clock, which the frame, the scheduler, the FRT and the WDT run on, fell behind by about one cycle a
  delayed branch. #114's calibrated loops found it: DT; NOP x4; BF/S; NOP is 8 cycles an iteration by the tables
  and DT; BRA; NOP; BRA; NOP; BF/S; NOP 10, and the native's FRT measured 7.00 for both, on the master and the
  slave. `jumpDelayed` now adds `SH2_CYCLES[slot]`; undefined code in a slot is charged as `step()` charges it
  outside one. htmlsaturn keeps the old count (it stays fixed), so `emu/tests/sh2/differential.cpp`, whose cases
  htmlsaturn exports, expects the slot NOP's state on top of htmlsaturn's for a delayed branch that runs its slot
  (`slotRuns`): 215,008 of 215,008 pass, and against the core before 34,026 fail, all of them delayed branches.
  Every disc's timing moves: on the ten test discs (BIOS 1.00a (U)) the ten 1200-frame traces differ, and 22 of
  the 37 frames show the same scene at another moment (none breaks; the three runs with no image are the same
  three).
- **Janus measures each SH-2's time with that CPU's own FRT** (23-11-2026, #114). `cpu/perf.h`: `cpu_perf_init`,
  `cpu_perf_start`, `cpu_perf_stop`, `cpu_perf_clear`, `cpu_perf_ticks_get`, `cpu_perf_us_get`,
  `cpu_perf_ticks_us`, `cpu_perf_clock_get`.
  - Each SH-2 has its FRT on chip (section 11, p.295), so a counter started and stopped on a CPU measures that CPU.
    FRC is 16 bits; `cpu_perf_init` gives this CPU's OVI a count of the wraps, and `cpu_perf_count_get` joins the
    two at interrupt mask 15, with a wrap whose OVI has not run yet taken from OVF (FTCSR bit 1, p.301), FRC read
    again after the flag. FRC is never written. What is lost, and said in the header: a CPU that stays at mask 15
    (an FRT interrupt handler, cpu_dual's ICI entries) across more than one wrap loses the wraps after the first;
    the test shows the one-wrap case right at mask 15.
  - A counter is in memory, and every access goes through the cache-through partition (p.216): the SH-2's cache is
    write-through (p.219) but does not see the other CPU's writes, so the master reads the slave's counter as
    memory holds it. The native emulates no data cache (#116), so it can't show the difference: the test records
    the master's cached read beside the through read, as information.
  - Microseconds are the ticks times the divisor (TCR's CKS1-0 at the counter's start) over the clock in force: the
    SMPC manual's four (ST-169-R1 p.3, table 1.1: 26.8741 and 28.6364 MHz NTSC, 26.6875 and 28.4375 MHz PAL, in
    320 and 352 mode), chosen by VDP2's TV standard and the BIOS's clock, rounded, saturated at 32 bits. `frt.h`'s
    twelve 1 ms counts are now those clocks rounded: nine are libyaul's literals, and the three of PAL 352 mode,
    libyaul's copy of NTSC 352 mode's, are now 0x0DE3, 0x0379 and 0x00DE (the `//?` of #37 is settled by the
    manual's clock).
  - The reference is external (`sdk/tests/frt_perf.py`): two loops whose cycles come from the manual's tables run
    from the cache on each CPU, at phi/8 and phi/32, with and without the OVI, one across a wrap at mask 15. On the
    native after #172 the 13 cases measure within 0.04% of the tables, twice the iterations measure 20,000 and
    25,000 ticks more exactly (the counter's own cost, 7-9 ticks, cancels), and the 32 conversions are exact.
    Before #172 every case fails by 12.5% or 30%, as on htmlsaturn; `--control slot`, the expectations without
    the slots, fails every case on the native after it. The console's run waits for the link (#1-#3): what the
    tables don't count, such as a branch target off a longword, is a `//?` in `loops.sx`.
  - libmic3d's counters are `cpu_perf_t`: its own counted wraps with an OVI of its own, set FRC to 0 whenever no
    counter ran, and turned ticks into time by NTSC 320 mode's clock in any mode. #109's scene reports the master's
    and the slave's time per frame (`sdk/tests/mic3d/frame_time.h`): about 383-396 us on the master at 352 mode's
    clock, and the slave's empty part (5 ticks, the counter's cost) until #115 gives it work.
- **The 2D layer works out the VDP2's banks and cycle patterns from the screens in use** (23-11-2026, #123).
  liblayer2d's `plane_banks` takes NBG0-NBG3 as they will be displayed (cells or bit map, colours, ZMCTL's
  reduction, vertical cell scroll, the size of each one's pattern names and characters, a bank where the
  program has already put them), the mode (hi-res or exclusive monitor: four timings) and the banks the CPU
  touches during the display; it places each piece of data in a bank and each read in a timing, or stops with
  an assert naming the screen (or CPU bank) and what it lacks. `sdk/tests/layer2d/plane_banks.py` is the same
  rules written apart from the layer, and judges it. The rules, all ST-058-R2: the colours each screen's CHCN
  bits name, 16,770,000 not in hi-res (pp. 59-61); bit maps on NBG0 and NBG1 (NxBMEN, p. 59); reductions on
  NBG0 and NBG1 only (ZMCTL, p. 129) and only where Table 3.3 has a column; vertical cell scroll on NBG0 and
  NBG1 (p. 35); the screens p. 61's colours and Table 5.2's reductions take off the display; Table 3.2's and
  3.3's read counts; Table 3.4's ranges, read as #130 reads them; Figure 3.5's vertical cell scroll timings;
  nothing past T3 in hi-res (Figure 3.3); CPU read/write timings where the CPU accesses VRAM (p. 35). Chosen
  where the manual leaves room:
  - **The full count in each bank that holds the data, and none elsewhere.** The tables count "accesses
    required during 1 cycle" and p. 33 says the access count has to match the count that the conditions
    determine; whether reads in two banks add up is what #130 left `//?`, and Figure 3.8 has both kinds
    (NBG0's four in B0 and four in B1, NBG3's one in A1 and one in B0). A plan that gives each bank of the data
    the whole count passes the emulator's reading (over all banks) and the per-bank one, so it is fed
    whichever the console does; the cost is slots, and Figure 3.8's NBG3 is the one case of the manual it
    refuses. The same goes for Table 3.4: its ranges are met in each bank of the characters.
  - **One bank for each screen's pattern names**; data larger than a bank (a bit map, or pattern name tables)
    takes the banks after its first, from a bank's start. All the screens' pattern names share Figure 3.3's two
    banks, a rule this entry's layer and script both lacked until #341 (the next entry).
  - **Exact counts**, not more: the same p. 33 sentence. The native draws a screen with more (Sonic 3D
    Blast's NBG2 has six character reads), so this is the layer's choice, not a fault the emulator judges.
  - **Every free timing of a CPU bank goes to the CPU.** Figures 3.6 and 3.7, the limits of the CPU's timings
    in each bank split, are pictures our copy lost (only their legend is left), so no limit is applied, `//?`.
  - The plan is for both VRAMs split, as Janus's `__vdp2_vram_init` leaves them; the rotation screens' banks
    (RAMCTL RDBS, p. 31) are #124's.
  - The search tries every placement (banks that nothing tells apart once) and every choice of timings, so a
    refusal means no plan exists under these rules; the screen it names is the first that, with the ones
    before it and no CPU access, has no plan (space when no placement of their data fits, reads otherwise).

  Measured. `sdk/tests/plane_banks` runs the layer, built for the PC, over every set of screens #122 sets
  (35,620 with both cycle lengths and 16 sets with fixed banks, settings no plan gives and CPU banks): 8,851
  plans that the script's rules pass, 26,769 refusals that its own search can't beat and that name what it
  names, and 4,072 controls, a plan with one character read moved out of Table 3.4's range or a vertical cell
  scroll read out of Figure 3.5's, refused by the layer's check and by the script. Against a layer with Table
  3.4's T0 range widened to T3, 1,736 answers fail. The five samples that wrote patterns by hand (asset,
  input, tga, palette, tiles) and the layer2d test take the layer's: on the native, at 1200 frames, palette
  and tiles had their 256-colour NBG1 out of Table 3.4's range on all 536 frames they run (pattern name in T7
  or T6, characters in T6-T7 or T5-T6 of the bank), reported and drawn; with the layer's none of the SDK's
  40 discs reports anything, and every frame check passes on both emulators. #130's "the 38 discs of
  build/sdk report nothing for 600 frames" was measured while they were still in the BIOS (the programs
  start about frame 664), so it measured nothing. The native does not take p. 61's screens off (NBG0 at 2048
  or 32,768 colours takes NBG2 off): the layer refuses them, the emulator would draw them.

- **`plane_banks` reads pattern names from two banks at most: one of A0 and B0, and one of A1 and B1** (29-11-2026,
  #341, from #169). ST-058-R2 p. 33 and Figure 3.3 ("only one can be selected") say it of a cycle, so it binds all
  the screens together. `cc_ratio` 0.1 read them from all four banks: the plan passed the layer's check and the
  script's, and the console lost NBG0's and NBG1's, in A0 and A1 (photos, 29-11-2026, #169). Two searches that
  agree don't show a rule both lack. So 55 of `plane_banks_test`'s sets now carry the answer read from the page,
  which the layer and the script's search must both give. Chosen:
  - **`PLANE_BANKS_LACK_READS` names the screen, with no new lack.** The data fits in a third bank, so it isn't
    `LACK_SPACE`. What it lacks is a bank whose timings its pattern name reads may take.
  - **Every bank the tables go through counts.** Tables that go on into the next bank are read from both, with
    Table 3.2's count in each and Table 3.4 for all of those reads. Two neighbouring banks keep the rule and
    three never do. Until now `plane_banks_work_out` read them from the first bank only, and
    `plane_banks_check` refused its plan. A scroll plane's table is one page, so no scroll plane had one.
  - **Two empty banks are alike only while their rivals are empty too.** The search tries alike banks once. With
    pattern names in A0, B0 can take none and B1 can, and the old symmetry refused a set that has a plan. The
    script works another way: it picks the two banks first, in each of the four ways, and places the data for
    each. Both end on the first placement in the search's order, so a plan that keeps the rule stays as it was.
  - //? Which pattern names the console loses when a cycle breaks the rule, by bank or by screen, is #342's.
    `cc_ratio_swapped` asks it, with cycle patterns written by hand, so `plane_banks` never sees them.
  - //? Whether RBG0's and RBG1's pattern names count. Figure 3.3 is drawn in the cycle pattern registers'
    timings, which their banks don't use, and p. 33 doesn't say. `plane_banks` doesn't plan those screens.

  Measured on Windows. `plane_banks_test`: 10,137 plans, 30,647 refusals, 4,742 controls and 3,579 new ones (a
  screen's pattern names moved to the bank another screen's shut out, which only this rule forbids), 0 wrong. Of
  the 55 sets, 31 have a plan and 24 are refused. Over the 29,937 different sets listed before, 424 plans change
  and 2 sets are now refused; all 426 old plans broke the rule, no other did, and every other answer is the same
  byte for byte. Without the rule, in the layer's check, its search or both, the test fails.

  The discs were built twice from one tree, with the old `plane_banks` and with the new one, and run for 1,300
  frames on the native, with the same emulator. These are the discs of each sample and test that plans with
  `plane_banks`, directly or through `plane_layer_set`, controls included:
  - directly: the palette and tiles samples (1 each), layer2d (8) and cc_ratio (3, of which `cc_ratio_swapped`
    doesn't plan);
  - through `plane_layer_set`: the asset, input and tga samples (1 each), fade (2), planes (26), sprite_types (25),
    modes (67) and text (4).

  gradation (3) and rotation (18) don't plan with it, and ran as well: 161 discs in all. **No disc's plan
  changed**: all have the same VDP2 registers, cycle patterns included, and the same colour RAM. 61 discs leave
  every dumped memory and the frame the same. 99 differ in two RAM addresses left at bytes 2-9 of VDP1 VRAM,
  which move with the code (1A0H, 1C0H or 1E0H; `plane_banks` is 492 bytes larger). 12 of those also differ in up
  to 9 bytes of sound RAM, not traced. The last one, `planes_control_screen_off`, shows its assert's new line
  number, and that is its only difference. Four of the discs run twice from one build gave no difference. The
  cycle patterns break the rule on two discs, with the old layer and the new one:
  - `cc_ratio_swapped`, on purpose;
  - `planes_control_zoom_past`, on its assert's screen, where no plan is being displayed. dbgio adds NBG3's reads
    in B1 to the plan's cycle patterns, which read NBG3's pattern names from A1. Not fixed here: #344 did (its
    entry is after the debug console's, "An assert's or an exception's screen").

  `cc_ratio` 0.1's scene (168ebb2), built with the new layer, stops on the assert that names NBG2, so the scene
  here is 0.2.0 (4aff628), with pattern names in A0 and A1. The frame checks of layer2d, planes, rotation,
  sprite_types, gradation, modes, text and the six samples pass, and so do `cc_ratio`'s and `cc_ratio_swapped`'s.
  The controls that were run (the README's, less text_console's and po_build) fail as they must. The exception is
  `cc_ratio_control`: its 12 failures, all in row A's sprite patches, are #316's and were there before. The input
  sample's check ran in its tap2 case only. Not measured: the console with the new layer, Linux, macOS,
  htmlsaturn, and how long the search takes on the SH-2. On the PC, over the sets listed before, the largest
  search that finds no plan tries 21,113 placements (3,713 before), and the largest that finds one 3,402 (5,067).

- **The 2D layer's scroll planes take a plane as a game has it, and place it by fixed rules** (23-11-2026, #122).
  liblayer2d's `scroll_plane.h` (not `plane.h`: an asset named `plane`, the tiles sample's, writes a header of
  that name, and on Linux the layer's include folder came first): a `plane_t` is a screen (NBG0-NBG3), its
  colours, a tile set (8x8 or 16x16), a map of `plane_cell_t` (tile, palette index, flips, the special priority and colour calculation bits) and its
  palettes, or a picture (a bit map on NBG0 and NBG1); `plane_layer_set` places them, writes VRAM and colour RAM
  and the registers through Janus's setters, and `plane_scroll_set` scrolls one, streaming the map. The rules
  (ST-058-R2), each where the layer applies it: the colours each screen takes (pp. 59-61), bit maps on NBG0 and
  NBG1 (CHCTLA NxBMEN, p. 59), fractions on NBG0 and NBG1 only (p. 123; Janus rounds NBG2's and NBG3's, the
  layer asserts on one), pattern name words (Figure 4.9 p. 69, Table 4.6 p. 70, Figure 4.10 pp. 71-73), the map
  number (Table 4.8 p. 84), the bit map's 20000H boundary (Table 4.11 p. 97), the dot colour code (Figure 4.18
  p. 111) plus the colour RAM offset (CRAOFA, p. 217). Chosen where the manual leaves room:
  - **Banks by `plane_banks` (#123); in a bank, a bit map alone, else the pattern name tables by page size, larger
    first, then the tile sets.** Every size is a multiple of the alignment it needs and the alignments fall, so a
    bank holds exactly the bytes `plane_banks` counted (a bit map counts as whole banks).
  - **A cell plane is one page and its four planes A-D that page**: the screen repeats every 512 dots and the
    page holds a window of the map, margin tiles around the screen's span, map tile (x, y) at page tile (x, y)
    mod the page; the map repeats past its edges. Scrolling writes the columns and rows that enter the window,
    so a map of any size scrolls past the plane's edge both ways, and a scroll of less than the margin a frame
    never writes a tile on screen.
  - **One word (supplement mode 0) when the map allows it, else two**: no special priority or colour
    calculation bit, at 16 colours one value of the palette number's bits 6-4, and the characters, where they
    land, sharing the supplement's bits; a plane whose characters don't goes to two words and the plan is made
    again. Mode 1 (12-bit characters, no flips) is never chosen.
  - **Each plane's palettes in a region of colour RAM from a 256-entry boundary, its CRAOFA offset pointing
    there**, so palette numbers are the map's indices (16 colours) or index << 4 (256).
  - **16,770,000 colours is a bit map**: as cells, its 8 character reads a cycle (Table 3.3) fit in no range of
    Table 3.4 beside a pattern name read, so `plane_banks` refuses it; a 512 x 256 bit map at 32 bits a dot is
    all of VRAM, dbgio's pages and the back screen table included (the scene keeps nothing, and the back screen
    shows the word the bit map leaves at the table).
  - **The VRAM a program keeps** (dbgio, the back screen table) is `plane_layer_config_t.reserved`, which goes to
    `plane_banks_screens_t.reserved`: a bank holds its 20000H less the bytes kept at its end, so the plan goes
    around them or refuses the screen whose data has no room (#179). A bit map is planned as whole banks, so it
    takes no bank with bytes kept, even one it would not fill (#214).
  - Figures 10.3 and 10.4 (the scroll dot's colour RAM address) are pictures our copy lost; the address is
    Figure 4.18's for bit maps, which Table 4.6's palette bits give cells too, `//?` where it is used.

  Janus, on the way: every switch of `vdp2_scrn_cell.c` and `vdp2_scrn_bitmap.c` that passed over a screen, size
  or mode it doesn't list asserts; NBG2/NBG3 above 256 colours and an NBG1 bit map at 16,770,000 assert (their
  fields have one and two bits, so the value landed in other bits); `vdp2_scrn_map_plane_set`'s question is
  answered by the manual (MPOFN is one map offset a screen, so planes B-D assert outside plane A's 64 pages); and
  the map number is taken from the VRAM offset, not the CPU's address, whose 25E00000H put bits in MPOFN that a
  512 KB VRAM doesn't have (harmless on screen, wrong in the register).

  Measured. `sdk/tests/planes`: seven scenes, one disc each (every NBG at every colour count it takes, 8x8 and
  16x16 tiles, one- and two-word names, flips, two maps larger than the plane scrolled past its edge both ways
  along a path, bit maps on NBG0 and NBG1, a fractional scroll on NBG0 and NBG1); `planes.py` works out from
  `scenes.h` alone, by `planes_rules.py`, the registers, VRAM, colour RAM, the cycle patterns (`plane_banks.py`)
  and the frame, exact at whole dots and decided where the fraction can't change a dot. All seven pass on the
  native and on htmlsaturn. Controls: one map entry's palette changed fails on 48 dots, all inside that entry's
  tiles, and on that one page word; NBG2 at 2048 colours stops on the layer's assert. The asset, input (its five
  devices) and tga samples are written on the layer and their frames pass. `sdk/tests/vdp2`: 27 checks, the six
  new ones failing against Janus before.

- **A cue's FILE is read from its path relative to the cue** (23-11-2026, #178). Native only. `filesOfCue`
  dropped every name's folder and the headless looked the base name up in the cue's folder, as htmlsaturn's
  `cd.js` does with the flat list of files a browser hands it; a cue that names its tracks in a folder beside it
  (`FILE "<disc>.audio/01.bin"`, as libyaul's `make-cue` and `satdisc cue` write them) didn't mount. Now the
  path as written, relative to the cue's folder, first; only when that isn't a file, the base name in the
  cue's folder in any case, as before; `resolveBin` takes the exact name before the base name, so two files of
  one base name in two folders are two files. Measured: #108's discs mount (the build before stops with "The
  .bin the cue asks for is missing: 01.bin"); the traces of nine test discs for 1200 frames (BIOS 1.00a (U))
  are byte for byte the build before's; the tenth, X-Men vs. Street Fighter, stops on Windows with 0xC0000409
  before any frame with every build, the one before this change and the main checkout's included, with BIOS
  1.00a (U) and 1.01 (J): not this change's; on Linux (WSL) it runs its 1200 frames with it (1.01 (J)). The
  native tests as before (`m68k_differential` the same 3632 cases) on Windows and Linux, and Sega Rally's,
  Sonic 3D Blast's and Daytona USA C.C.E.'s traces the same on both.
- **The native SCSP's CD-DA input waits 16 samples before it reads a stream that starts** (23-11-2026, #180).
  Native only. The CD block's sectors reach the SCSP from `cdTick`, which the headless runs once per scheduler
  segment; a segment ends at the next event, a line's HBlank-IN at the latest while the CPU runs (2.8 samples),
  so a sector lands up to that much after its time. The ring read EXTS from a stream's first sample, with no
  slack: a sector later than the one before left the input empty. Measured on #108's discs: the repeat's second
  pass and a play after a pause had 2 samples of zeros between their first and second sectors (the first play
  of each disc came out whole, by its phase). A sector that finds the ring empty now starts a pre-roll of 16
  samples, more than a segment's lateness and less than a sector: a first try with a sector's pre-roll (588)
  left the repeat with a sector of silence in its middle, since the drive's repeat costs it a sector (the step
  that finds the range's end delivers none) and the slack was gone after it. `//?` The console's delay from
  the drive to the DAC isn't known; this one is the emulator's.
  - Measured: #108's six discs pass, every sample of each stretch in order (BIOS 1.01a and 1.00a (U)); the
    build before fails the repeat and the pause. Nine test discs' traces for 1200 frames are byte for byte the
    build before's (their audio hash included: none plays CD-DA in its first 1200 frames); X-Men vs. Street
    Fighter as in #178's entry. Linux (WSL) gives the same.
- **`saturn_add_disc` puts audio tracks on the disc from `AUDIO_TRACKS`** (23-11-2026, #177). Each file is the
  track's audio from its first sample: 16-bit stereo, little-endian, left first, with no header (a CD audio
  sector's layout). `satdisc track` writes the track's file: 150 sectors of silence (the 2-second pregap the cue
  gives every audio track, INDEX 00 at 00:00:00 and INDEX 01 at 00:02:00, as libyaul's `make-cue` writes it),
  the audio, and its last sector padded with silence; it refuses an empty file and one that isn't whole stereo
  samples, and leaves nothing behind when it can't write. The files go in `<name>.audio/NN.bin` beside the cue,
  which names them by a path relative to itself (#178). Before, `saturn_add_disc` gave `satdisc cue` an
  `audio-tracks` folder of the sources, which the cue in the build folder named from there: no out-of-source
  build had its audio tracks, and a track lost its first 2 seconds to the pregap; that folder is gone.
  `tools/tests/satdisc_test.py` checks the bytes and the cue's lines; it runs on every system, before the ISO
  checks that need xorriso (passed on Windows, and on Linux (WSL) with xorriso's checks too). `//?` The data track has no postgap before the audio: the CD standards' 2-second
  rule between tracks of two kinds isn't in our documents, and the emulator doesn't need it; to see on a
  burned disc on the console (#1-#3).
- **A CD CHD is read as the split .cue/.bin it holds, every hunk checked before the machine runs** (29-11-2026,
  #262). Native only, through libchdr v0.3.0 (`emu/CREDITS.md`), in the one disc loader `saturn_headless` and
  `saturn` share (`src/machine/chd_disc.cpp`): a folder's first `.cue` still wins, and a `.chd` is taken when
  there is none. The tracks come from the CHD's CHT2 metadata (CHTR without gaps): one bin per track and a cue
  of one FILE per track, as Redump splits a disc, so `CdReader::loadCue` mounts it as it mounts any cue. A
  frame is 2352 bytes of sector and 96 of subcode; chdman pads every track to a whole number of 4 frames, which
  the reader skips; audio is stored big-endian and its byte pairs are swapped back, so the CD block gets the
  sector the `.bin` gives. A pregap the CHD holds (PGTYPE starting `V`, counted in FRAMES) goes at the head of
  its track's bin, under INDEX 00; one it doesn't hold (a cue's PREGAP) is written back as PREGAP.
  - **Split FILEs, not one.** A disc made from a cue of one FILE (X-Men vs. Street Fighter's) gives its pregap
    LBAs to the track before in `loadCue` (a track runs to the next one's start), and to no track when read
    back split. Chosen split: the CHD keeps no trace of the cue's FILE layout, and Redump's discs are split;
    a game that reads a pregap LBA of such a disc would read it differently from its single-FILE `.cue`.
  - **No sector is made up.** libchdr is built with `CHDR_VERIFY_BLOCK_CRC`: a hunk that fails its CRC stops
    the mount with a `DiscError` naming the hunk and the track. A track past the hunks stored, a pregap longer
    than its track, a disc of more than 100 minutes, a GD-ROM CHD and a hunk that isn't whole frames are
    refused. `//?` A stored pregap in another sector size than its track is refused: chdman writes none.
  - The whole disc is decoded at mount: Daytona USA's 22 tracks (285 MB of CHD, 400 MB of bins) mount in
    5.4-5.6 s against 3.9 s from its `.cue/.bin` (two runs each, interleaved).
  - Measured: the ten test discs, Daytona USA with its CD audio tracks among them, each converted with chdman
    0.205 `createcd` from its `.cue/.bin`, give byte for byte the `.cue/.bin`'s 1200-frame `--trace` and
    `--frame-hashes` (BIOS 1.00a (U); 1.01 (J) for Virtua Fighter 2, X-Men and X-Men vs. Street Fighter), on
    Windows (MSVC) and Linux (WSL gcc 13.3). `tests/cd/chd.cpp` reads `tests/cd/chd_fixture.chd` (a data track
    of 17 frames, an audio track with a stored pregap, one with a cue PREGAP) against the bins
    `chd_fixture.py` writes: every bin, the tracks `loadCue` gives, every sector to 150 past the end; its
    control, the audio swap left out, fails on two bins and 125 sectors. A byte flipped in its hunks (seven
    places) stops with the damaged-hunk error; one flipped in Sonic 3D Blast's CHD stops the headless with it,
    no frame run. macOS not measured.
- **A disc holds folders and any file name through a Joliet tree; the primary tree stays ISO 9660 Level 1**
  (26-11-2026, #195). `satdisc iso` takes the disc folder's subfolders (8 levels, the root's included, ECMA-119
  6.8.2.1) and names that aren't 8.3. The primary volume keeps Level 1, the tree the BIOS reads: a name that isn't
  one is given one made from it (lower case to capitals, any other byte to `_`, the name cut to 8 and the
  extension to 3; `test1.expected` is `TEST1.EXP`, `json-patch-tests` is `JSON_PAT`), and two entries of a folder
  that would share one are refused, naming both. The names as they are go in a Joliet tree (UCS-2, up to 64
  characters, escape `%/E`): a supplementary volume descriptor at sector 17 with its own path tables and
  directories, pointing at the same files. It is written only when some name needs it, so a disc of 8.3 names in
  one folder keeps its layout and its files their sectors. Chosen over the other two ways to longer names:
  **Level 2** is still `A-Z 0-9 _` (no lower case, no `-`), so cJSON's `cjson-utils-tests.json` can't be one;
  **Rock Ridge** puts its names in the System Use field of the primary tree's own records, the ones the BIOS walks,
  where Joliet leaves those records as they were. A root folder that would sort before every file is refused:
  `//?` the BIOS boots the root's first file record (A.BIN) as libyaul's `make-iso` and the emulators' CD blocks
  take it; the console's rule is not measured. The path tables (ECMA-119 9.4) were malformed until then: their
  one entry began with the root's sector where the identifier's length goes; no reader we had used them, and the
  fix changes sectors 18 and 19 of every disc and nothing else (hello's image, before and after). Checked by
  `tools/tests/satdisc_test.py`: a tree with folders 8 deep, lower case, `-`, a non-ASCII letter, an empty file
  and one of a whole sector reads back as its sources through both trees, path tables included, with a reader of
  ours written from ECMA-119 and the Joliet specification (every system) and with xorriso (`-read_fs norock` and
  `ecma119`, Linux); and refused: two names that are one in Level 1, a root folder first, a ninth level, a name of
  65 characters and, where the file system allows one, a `?`. HEAD's satdisc fails it (subfolders refused).
- **A program reads the disc's files through stdio: picolibc's `fopen` over libjanus's `open`, `read`, `lseek` and
  `close`, read only** (26-11-2026, #195). picolibc's `fopen` and `fdopen` call `open`, `read`, `write`, `lseek`
  and `close` (`nm` of the toolchain's `libc.a`), which libjanus now gives (`libc/sys/file.c`): `open` finds the
  path with `cdfs_path_find` (`kernel/fs/cd/cdfs_path.c`), in the Joliet tree when the disc has one, by the
  build's names exactly (case included), else in the primary tree by its Level 1 names; a mode that writes is
  `EROFS`, a folder `EISDIR`, and `FILE_OPEN_MAX` (8, ours) files are open at once, the next `EMFILE`. The first
  `open` runs `cd_block_init()`, so a portable program needs no Saturn call before `fopen`. `read` takes a sector
  at a time into the file's own buffer (`cd_block_sector_read`): `//?` how slow that is against one read of
  several sectors is not measured (the native's CD block is high level, #9). Both sector buffers are aligned to 4:
  `sector_buffer_t` is packed, the CD block's transfer writes it 16 bits at a time, and the first run put one at
  an odd address (an address error in `cd_block_transfer_data`, 0x06011FA1). `cdfs_path_find`'s first draft (the
  local worker's) stopped at the primary descriptor and never used Joliet, which a host harness over satdisc's
  images caught (lookups through both trees, a directory of more than a sector, a non-ASCII name, the errors).
  Checked by `sdk/tests/file.py` on the native emulator, and by cJSON's `parse_examples` and `json_patch_tests`
  (`sdk/tests/cjson.py`), which read their inputs with `fopen`.
- **Full ISO 9660 names in the primary volume are a switch of satdisc, `--full-names` (`saturn_add_disc(...
  ISO9660_FULL_NAMES)`); Level 1 stays the default** (29-11-2026, #248). SaturnRingLib makes its discs with
  `xorrisofs -full-iso9660-filenames` (`saturnringlib/shared.mk`, 796552f), and the one of its 39 samples our Level 1
  stopped is "VDP2 - RBG0 Rotation Parameters": `testgrass.aseprite` and `testgrass2.aseprite` are both
  `TESTGRAS.ASE`. Chosen over leaving SaturnRingLib's discs to its own tool: the witnesses of #82 are judged on
  discs our tools make on the three platforms, and xorriso is not part of our toolchain on Windows; the switch is
  a few lines and changes nothing for a disc that doesn't ask for it.
  - **What the samples need from it, measured on SaturnRingLib 796552f:** of the 28 samples with a data folder, only
    that one has a name that Level 1 and full names write differently (its three `.aseprite` files), and every
    file name the samples' code passes as a literal (`Samples/*/src`, 43 of them, `GROUND.BIN`, `COVEROFF.TGA`...)
    is already 8.3 in capitals: no sample opens a long name. What the switch gives RBG0 Parameters is a disc that
    builds, with the primary tree xorrisofs gives it; `GROUND.BIN` and `CLOUDS.BIN`, the names its code opens, are
    the same in both.
  - **The rule, measured on xorriso 1.5.6** (names of 1 to 36 characters with extensions of 0 to 36, through our
    reader of the primary tree): the d-characters of Level 1 (#195: capitals, `_` for any other byte); a file's
    name and extension 30 characters together (ECMA-119 7.5.1), 31 with the `.`, the extension cut first but not
    below 3 (one of 3 or fewer stays whole) and then the name (`overworld_tileset_grass.aseprite` is
    `OVERWORLD_TILESET_GRASS.ASEPRIT`, `x` with an extension of 36 keeps 29 of it); a folder cut to 30, as xorriso
    does, though ECMA-119 7.6.3 allows 31, so the tree is the one SaturnRingLib's tool makes. Two differences are
    kept on purpose: a `.` in a folder's name, which xorriso keeps though it isn't a d-character, is `_`; and two
    names that become one are refused, naming both, where xorriso puts digits in their last characters (a name no
    program knows), as #195 refuses them in Level 1. The Joliet tree is written as before, so `fopen` finds the
    build's names. A tree of 8.3 names is the same image with the switch and without it.
  - **GFS holds 12 bytes of a name:** `GfsDirName` is `{ CdcFile dirrec; int8_t fname[12]; }` in
    `spec/sgl/interface.json`, so a primary name longer than 12 characters can't be in GFS's directory table whole.
    `//?` What `GFS_NameToId` does with one (cut, skipped, matched by its first 12) is not measured:
    `spec/sgl/cd.md` has no disc probe yet. The switch puts the long names on the disc; whether a program finds
    them through GFS is the spec side's measurement, and no SaturnRingLib sample asks for it.
  - **The console** (US Model 2, SAROO 0.9, the console's BIOS, 29-11-2026, one run of each disc, Sebas's photos):
    the BIOS reads the primary volume to boot the root's first file (A.BIN, #195), and a disc whose directories
    hold records longer than Level 1's (identifiers up to 33 bytes) boots. `long_names` (`sdk/tests/long_names`
    0.1.0, 05a5a30) shows the six full names in the primary volume, each record pointing at its own file, both
    names the sample opens found, the six `fopen` "ok" and "done"; its control `long_names_level1` shows the
    Level 1 names (`OVERWORL.ASE`, `TESTGRAS.ASE`), "none" for `testgrass2.aseprite` (not on that disc) and the
    rest as on the native. Screen for screen what the native gives. The test is the emulator's
    (`sdk/tests/long_names.py`); the console run is its check through SAROO.
    `//?` SAROO's firmware takes the CD block's place, so the console's own drive and CD block reading these
    directories (what GFS asks it for) are not measured: a CD-R copy booted on the console's own drive is pending,
    #324 (no burner yet).
  - **Janus's readers:** `cdfs_path_find` (`fopen`'s, #195) already took names of up to 255 bytes. libyaul's
    `cdfs_filelist` held 11 characters (`ISO_FILENAME_MAX_LENGTH`): a whole 8.3 name such as `COVEROFF.TGA` wrote
    its terminator past `name[]` (on the SH-2, big-endian, into the high byte of `starting_fad`, which a FAD below
    0x01000000 already has at 0), and a full name wrote its bytes over the entry's sector and size and past the
    entry. It holds 31 now (`cdfs_filelist_entry_t` is 48 bytes, it was 28), and a longer name, off the standard, is
    cut. The same walk left out a record that ends on its sector's last byte (`>=` where `>` is the test), which
    satdisc lays out whenever a record fits exactly, and the walk's default sector buffer was not aligned for the
    CD block's transfer (cdfs_path.c's was, since #195). Checked by `sdk/tests/cdfs` (host, Windows and Linux:
    HEAD's `cdfs.c` fails 6 of its 13 checks, the long names and the exact fill) and by `sdk/tests/long_names.py`
    on the native, whose program lists the data folder through the primary volume, reads each record's file, finds
    `GROUND.BIN` and `CLOUDS.BIN` and opens every file with `fopen`: with HEAD's `cdfs.c` neither disc printed a line
    (the unaligned buffer: with it aligned and nothing else, the Level 1 disc passed and the full names one still
    printed nothing); with all three fixed both pass, and the Level 1 control lists `OVERWORL.ASE` and `TESTGRAS.ASE`
    where the full names disc lists `OVERWORLD_TILESET_GRASS.ASEPRIT` and `TESTGRASS.ASEPRITE`.
  - **Nothing else changed:** the 231 discs of the SDK's build, each disc folder through HEAD's satdisc and the new
    one with the same `SOURCE_DATE_EPOCH`, gave the same image byte for byte, and their 231 A.BIN came out the same
    after libjanus was rebuilt with the reader's fixes (no program of the SDK links `cdfs.c`). The long_names discs'
    A.BIN and images are the same built on Windows and on Linux, but for ABS.TXT, BIB.TXT and CPY.TXT, which
    `saturn_add_disc` wrote with `file(WRITE)` and so with CR LF on Windows, on every disc (#320, the same as #314,
    which writes them LF).
  - **After #70 moved the image to `satdisc_iso.c` (29-11-2026):** the names are `satdisc_iso_write`'s
    `SatdiscNames` (`SATDISC_NAMES_LEVEL1`, the default, or `SATDISC_NAMES_FULL`), and the emulator's disc folder
    takes them from the headless's `--full-names`. A switch of the run and not something the folder holds: the folder
    is the build's files, the names are the build's choice (`saturn_add_disc`'s `ISO9660_FULL_NAMES`), and a file
    in it to say so would be a file of the disc. Measured: the 231 SDK disc folders give the same image through
    emu-native-core's satdisc and the merge's in Level 1, and through 05a5a30's and the merge's with `--full-names`;
    `emu/tests/cd/disc_folder.py` checks the image in memory against satdisc's in both names, with the other names
    as a control (the same only for the 8.3 folder); `sdk/tests/long_names.py` passes each disc as its image and as
    its folder, and long_names's folder without `--full-names` is refused as satdisc refuses it in Level 1; all on
    Windows and Linux, whose long_names images are now the same byte for byte at one `SOURCE_DATE_EPOCH`. The
    console discs of 29-11 (05a5a30) are not those bytes: since the merge A.BIN is 32 bytes longer (libjanus of
    emu-native-core), the three TXT files are LF (#314) and the folder holds its IP.BIN (#70, not in the listing);
    the primary names and the data folder are the same.
  - **The console again, on the merge's bytes** (US Model 2, SAROO 0.9, 29-11-2026, one run of each disc, Sebas's
    photos): `long_names` 0.2.0 (b8c861b), which also prints its version and the root's A.BIN and ABS.TXT sizes,
    because SAROO has run one ISO folder's disc for another whose name began the same and the 0.1.0 screen was the
    same for every build. The folders `A-248 long_names` and `B-248 level1` (no other folder began with A or B)
    showed "long names 0.2.0 (#248)" and `R A.BIN 122916 ABS.TXT 6`, the sizes of b8c861b's discs (md5
    131605387e098a6e62761923cfd8b115 and 39f65c55dc21d8ac8557d5156bc7cf12), and the rest of each screen as on
    the native and as the 05a5a30 run. So the console's run stands on the final bytes.
- **Janus plays the disc's audio tracks through the CD block, and the SCSP lets them through by its EFSDL and
  EFPAN** (23-11-2026, #108). `cd-block.h`: `cd_block_cdda_play(first, last, repeat)`, `cd_block_cdda_pause()`,
  `cd_block_cdda_stop()` (`cd-block_cdda.c`); `scsp.h`: `scsp_sound_cdda_level_set(channel, level, pan)`.
  - The CD block plays by itself; its samples go to the SCSP's external input with no CPU and no sound RAM.
    Play Disc is sent by track and index: from the first track's index 1 to the last's index 99, so the range
    ends where the subcode says the next track starts, not at its index 1 from the TOC (which would play its
    pregap). Pause is Seek Disc to 0xFFFFFF, stop is Seek Disc to 0. `//?` No manual in our set describes the
    CD block's commands: the fields are those Janus's own `cd_block_cmd_disk_play`/`disk_seek` send (libyaul's)
    and the emulator's CD block reads (after Mednafen's `cdb.c`); repeat 15 forever is the emulator's rule.
  - No resume: the CD block has no command our sources describe to go on with a range from where it paused,
    and a play from the paused FAD would repeat from there; the header says pause holds the pickup and the next
    play starts over.
  - The level goes through the sound driver (#106), which writes every slot register: a new command, `EFFECT`
    (mailbox version 2), sets a slot's EFSDL and EFPAN (ST-077-R2 p. 86-87, Tables 4.29 and 4.30), and the
    driver keeps a shadow of each slot's $16 word so PLAY and LEVEL (its high byte, DISDL and DIPAN) and EFFECT
    (its low byte) don't clear each other. EXTS0 and EXTS1 are slots 16 and 17's, the CD's left and right:
    `//?` Table 4.31, which gives them, is a picture our copy lost; the slots are the emulator's, as EFREG 0-15
    take slots 0-15, and which input is the left is the sector's order (left first) as the emulator reads it.
    The driver starts with every slot's $16 at 0, so the CD is silent until the program sets its level.
  - One pickup: a data read while a track plays (`cd_block_sector_read`) stops the track, reads the sector,
    and leaves the drive paused; the track doesn't come back. The read's one-sector range ends at the FAD after
    the sector's, and the drive reports PLAY there until its next sector step, a sector time (1/150 s, 105 of
    the field's 263 lines) after the sector, so the check lets the first frame after the read show PLAY at that
    FAD and asks PAUSE from then on; the track coming back is a PLAY at its own FADs (27-11-2026, #223: the
    check asked PAUSE on that first frame, and passed only while the sector came in the field's first 158 lines;
    with #197's field it came at line 202).
  - The test: `sdk/tests/cdda` (the program, six discs), `sdk/tests/cdda.py` (builds and runs them),
    `sdk/tests/cdda_analysis.py` (the analysis). Each disc has a data track and a 4-second audio track of
    random samples (a seeded LCG, a quarter of full scale). The reference is the track's bytes read back from
    the image the build wrote (its cue and its file), and the ISO's sector 16 for the read: the output must be
    those samples, one output sample for each, in order, times a gain fitted block by block (the emulator's mix
    scale is no value of the manual's), so a dropped, repeated or shifted sample, or the channels swapped, break
    the stretch. What the manual fixes is checked: a level a step down is 6 dB (10^(-6/20) = 0.501, Table 4.29)
    and each channel on its own side (Table 4.30). The times are no document's: measured and printed, and held
    to loose bounds that a command doing nothing breaks.
  - Measured (native, BIOS 1.01a and 1.00a (U), the same numbers): the play, every one of the 176,400 samples of
    each channel in order, the gain 1/32768 and steady, the audio 0.94 frames after the command, PLAY for 240
    frames (the track's 239.76) with the FAD from 367 to 666 (track 2 is 366 to 666), then PAUSE; the repeat,
    the track twice whole, the second 0.8 frames after the first (a sector's time and the pre-roll, #180), the
    level a step down 0.50119 of before on both channels; the pause, the audio stopped 0.45 frames after the
    command, PAUSE until the next play, which starts from the track's first sample, then the stop silences it
    within a frame and the drive is in STANDBY; the read, the audio stopped with it, the sector the ISO's, the
    drive in PAUSE after and the track silent; the controls silent (the CD played its 240 frames with no level
    set; with the levels and no play, never PLAY). The driver executed exactly the level commands sent.
  - The check's own controls, each a real run checked as what it isn't, all fail: the channels swapped; the
    track one sample on; the play's audio where the silent control must be silent and the reverse; the play as
    the repeat and the repeat as the play; the read's audio as the play and the play's as the read; the pause's
    run with a frame after the stop in PAUSE; the read's run with the track in PLAY the frame after the read,
    and with PLAY at the read's end a frame past the bound (#223). Before #180 the repeat and the pause failed
    (2 samples of zeros).
  - Windows and Linux (WSL) the same: the six WAVs and the six A.BIN byte for byte, the same lines. Not run on
    the console (#1-#3); macOS not measured.

- **The native SCSP's normal loop goes back by LEA - LSA and keeps the phase's fraction** (24-11-2026, #185).
  Native only. The manual makes LEA the same point as LSA ("set the data corresponding to SA+LSA and SA+LEA to the
  same value", ST-077-R2 p. 38) and takes the address pointer back through an adder/subtractor driven by
  comparators with LSA and LEA (p. 48, Figure 4.19), not by loading LSA. The native, from Yabause, set the phase to
  LSA once it passed LEA: the sample at LEA played (LSA's data twice in a row) and the fraction was lost, a lap of
  LEA - LSA + 1 samples at a step of 1.0 and a slip at any other step, so a looped wave's pitch depended on where
  the step landed. Now a lap is LEA - LSA samples at any step. `//?` The console's lap isn't measured (#1-#3); LEA
  at or before LSA, a loop of no length, isn't in the manual and goes to LSA as before. The reverse and alternative
  loops are as they were.
  - Measured: #175's discs (rings looped at 0.75 and 0.625) come out sample for sample, and fail from the first lap
    with the build before. The nine test discs' traces for 1200 frames (BIOS 1.00a (U)): the audio and sound RAM
    change (the BIOS's DSP writes the mix into sound RAM) from frame 158, the start-up jingle; Sonic 3D Blast's audio
    keeps its level (the RMS of every 30 frames the same to 4 decimals) with its loops' phase moved. Street Fighter
    Alpha's master SH-2 runs 47 cycles apart from frame 1098 on and two frames of VDP2 RAM differ, then match again:
    the game waits on its sound. htmlsaturn keeps the old loop, so the native's audio no longer matches it where a
    sample loops. The native tests as before (m68k_differential the same 3632 cases); #106's `sound_pcm.py` and
    #108's `cdda.py` pass with the SDK as it was.
- **A sample longer than a slot reaches plays through a ring the driver keeps filling** (24-11-2026, #175). A slot
  reaches 65,536 samples of a sample (LSA and LEA are 16-bit counts from SA, ST-077-R2 p. 37).
  `scsp_sound_sample_load` reserves a ring after a longer one (two blocks of 4096 samples and one more, of its
  width, 4-aligned: `scsp/sound.h`), `scsp_sound_play` sends it as `STREAM` (mailbox version 3, the entry's 16 words
  carry the length, the loop start's high bits and the ring), and the driver keys the slot on over the ring (SA the
  ring, LSA 0, LEA 8192, the normal loop) and copies the sample into each block the slot has left.
  - A ring, not SA moved on: the manual doesn't say when a slot reads SA (the native reads it at every sample), and
    the 68000 can't time a write to a sample, so a moved SA jumps the sound by however far the slot is into its
    part. With SA, LSA and LEA fixed nothing of the slot changes while it plays; the lap is LEA - LSA (#185). Where
    the slot reads comes from CA (p. 88), whose unit, 4096 samples, is the ring's block. `//?` CA's and MSLC's bits
    in $408 are the native's (`_scspRefreshCa`): Figure 4.3's columns didn't survive our copy's text.
  - The refill goes in steps of 256 samples between two reads of the mailbox, so a command waits a step, not a
    block; the first block is filled before the key on, the second while the slot plays the first. A copy that
    tested the sample's end at every sample kept up with one stream but not with two at once (measured on the test:
    the slots read the last lap's samples where the refill hadn't reached yet); it copies in runs now, 7
    instructions a sample. With no stream playing the driver's loop reads the mailbox and nothing else. `//?` How
    fast the 68000 copies in sound RAM against the slots' reads on the console isn't measured (#1-#3).
  - A loop goes back to `loop_start` when the copy reaches the sample's last sample, which is the loop's first again
    (as a slot's own loop plays it); a loop from the last sample has no length and is refused (`SCSP_SOUND_ERROR_ARGUMENT`,
    and by the driver). One pass ends with the last sample, then silence, and the slot is keyed off two blocks later.
    A long sample plays on one slot at a time: playing it on another stops it on the first.
  - The test: `sdk/tests/sound_stream` (the program), `sound_stream.py` (builds and runs it), `sound_stream_analysis.py`
    (the analysis). Four discs from one program: a 16-bit sample of 100,000 samples from a seeded LCG in one pass at
    0.75 (OCT -1, FNS 512), an 8-bit one of 150,000 looped from 100,000 at 0.625, both at once (one on each side),
    and the control, the 16-bit one's first 65,536 samples played straight. The reference is the LCG worked out again
    in Python and the manual's rate: the output must be the samples one for one, in order, times a gain, block by
    block of 4096 outputs (a relative residual under 1 %, each block's gain within 1 % of the whole play's), silent
    before and after. The key on's first output is silent in the native (the attack's start; //? the console's at
    AR 0x1F), so the blocks start 8 outputs in. Since 30-11-2026 the samples are interpolated and the residual's bound
    is 0.1 % (#376, its own entry).
  - Measured on the native (BIOS 1.01a (U)): the 16-bit pass 33 blocks, the 8-bit loop 200 (its pass and four laps of
    its loop), both at once the same, the worst residual 3.1e-5; the control matches the first part to its last
    sample but one (a straight play's last sample ends as the phase passes LEA, #106's `//?`) and fails the whole
    sample. The check's controls, real runs given the wrong expectations, all fail: a sample played twice at a ring
    block's edge, one lost where a slot's reach ends, the wrong rate, the channels swapped, the loop one sample on,
    the loop as one pass. Before #185 the 16-bit pass and the loop fail from the first lap.
  - #106's test: a sample of all the room left is long now, so its fill leaves room for its ring; and its mix searches
    the second slot's onset up to 12 samples after the first sound, since the driver executes the two plays one after
    the other (6 samples apart with this driver, measured).
  - The stream sample, `sdk/samples/stream`: `long8.wav` (`make_long.py`), 80,641 samples at 11025 Hz, played looped;
    `stream_sample.py` checks it against the WAV read with Python's `wave` module, and its control (the first part,
    straight) fails. The SDK's build adds it only when the 68k toolchain is there (`saturn_m68k_found`): the build
    needs that toolchain for nothing else.
- **The debug console takes UTF-8 and draws it in code page 437** (24-11-2026, #38). dbgio's console decodes the
  bytes ahead of its VT100 parser (`kernel/dbgio/devices/cons/utf8.inc`): ASCII goes to the parser as before; a
  well-formed sequence (The Unicode Standard, 3.9, Table 3-7) draws the default font's glyph for its character by
  Unicode's mapping of code page 437 (`VENDORS/MICSFT/PC/CP437.TXT`), or `?` when the code page lacks it (Á, Í, Ó
  and Ú among them: a game's own font is the way to them); a byte that starts or continues no well-formed sequence
  draws its own glyph, and so does each byte of a broken one, split where Python's UTF-8 decoder splits it
  (maximal subparts), so `"\x82"` is é. A flush draws what a sequence cut short still holds. The parser no longer
  gets 8-bit C1 controls: 0x80-0x9F are UTF-8's continuation bytes; ESC's 7-bit forms stay.
  - Before, measured with the same test against libjanus at c69543b: every byte from 0x80 indexed the parser's
    table with a sign-extended `char` (128 bytes before its row); 0x80-0x9F ran as C1 controls, so `"\x82"` drew
    nothing and UTF-8's capital letters (Á is C3 81) broke; the default charmap had 255 entries, so glyph 0xFF read
    past it; and it was made after the page's first clear, which read a NULL charmap (the BIOS ROM's halfword at
    address 0), so every empty cell pointed at VRAM's character 0 instead of the font's blank glyph. All 17 cases
    of `sdk/tests/dbgio_utf8` failed; they pass now, and the control (`ä` printed where the case says `ã`) fails on
    that one cell.
- **An assert's or an exception's screen makes dbgio's VDP2 reads and no other** (30-11-2026, #344, found by
  #341). `__reset()`, which both run before they start dbgio, now clears the four banks' cycle patterns
  (`vdp2_vram_cycp_clear`), where it already turned every screen off. Only `__vdp_init` cleared them, at the
  program's start, and dbgio changes just two timings of VRAM-B1 (NBG3's characters in T3, its pattern names in
  T7; libyaul's comment said T4 and T0). So a program's plan outlived it. The VDP2 ignores the reads of a screen
  that is off (ST-058-R2 p. 49), but dbgio turns NBG3 on again, and the reads the plan gave NBG3 are made. On
  `planes_control_zoom_past` they left NBG3's pattern names read from A1 and B1, and p. 33 and Figure 3.3 allow
  one of those two.
  - **The clear is in `__reset()` and not in dbgio's start.** Nothing of the program's is displayed after
    `__reset()`. dbgio's start is also how a running program opens its console, and a clear there would take
    its planes' reads away in silence.
  - **dbgio beside a running program's own planes stays as it was** in this change; #345 fixed that case, and its
    entry is the next one. Started after the
    planes, it replaces B1's T3 and T7 and can break p. 33. Started before them, the plan replaces its reads.
    `dbgio.h` says so where the devices are declared, and `sdk/README.md` beside dbgio's VRAM. #345 decides
    whether its reads are planned with the program's or refused. No disc of the SDK starts dbgio beside scroll
    planes.
  - **The check is `chipcheck.py`'s `check_dbgio_reads`**, which gives `plane_banks.py`'s `check` a set with NBG3
    alone, its data in B1. It writes no rule of its own, and #341's Figure 3.3 rule came with the rebase. It also
    refuses reads of screens that are off: they break no rule of the manual, but they are not dbgio's. layer2d,
    planes, sprite_types and modes run it when there is an assert on the screen, and a control that expects the
    assert still fails on it. `dbgio_utf8` runs it on both its discs.
  - //? Whether the console lost the assert's text. Its photos are of a running disc that reads pattern names
    from all four banks (#169), not of this screen. The native doesn't have the rule (#342), and its frames are
    the same with the fix and without it.

  Measured on Windows, with Janus as it was at efa86c6 and with the fix, built in one folder, with this change's
  tests and one `saturn_headless` (built at 8a57587; `emu/` is the same at efa86c6). The scripts ran the nine
  assert controls of layer2d, planes, sprite_types and modes, and `dbgio_utf8`'s two discs:
  - **Without the fix, five of the 11 fail the check**, and all five assert after their planes are set.
    `planes_control_zoom_past` has 00144445 37FFFFFF FFFFFFFF FFF7FFF3, and it is the only one that breaks Figure
    3.3. `layer2d_overflow`, `sprite_types_control_none_fits`, `modes_control_rgb` and `modes_control_exclusive`
    have only reads of NBG0 and NBG1, which are off, beside dbgio's.
  - **With it, all 11 pass**, with FFFFFFFF FFFFFFFF FFFFFFFF FFF7FFF3. Those five change in the cycle pattern
    registers only. The other six, the check's controls, leave every dump and the frame the same byte for byte:
    the asserts that come before any plan (planes' `assert`, `screen_off` and `cram2_2048`, and modes' `pal256`)
    and `dbgio_utf8`'s two discs.
  - **The exception's screen**, with a probe that isn't in the repository (an illegal instruction in place of the
    zoom control's assert), has `zoom_past`'s cycle patterns without the fix and fails. With it, it passes. The
    only other difference is in the digits of the PC and PR it prints, which move with the code.
  - **With the fix, the README's other runs of those four tests pass**: planes' 20 scenes, sprite_types' 23,
    modes' 64, `layer2d.cue`, `layer2d_fill` and the eight controls that don't stop on an assert.

  Not measured: the console, Linux, macOS, htmlsaturn, dbgio beside a program's planes, and the discs of the other
  samples and tests, which weren't built. `__reset()` is in every Janus program and is one call longer, so code
  after it moves.
- **dbgio's reads are planned with the program's planes, and what can't be done stops with an assert that says
  why** (30-11-2026, #345; pages are ST-058-R2's). dbgio never replaces a read of the program's, and liblayer2d's
  plans never remove dbgio's. NBG3 and its two reads in VRAM-B1 are dbgio's from its start to its
  `dbgio_dev_deinit`, with its default parameters. `dbgio_vdp2_default_started()` says so, and liblayer2d asks it.
  - **Why it is planned and not always refused:** for the cycle, dbgio is one screen more, and the manual has a
    place for it. At 16 colours NBG3 needs one pattern name and one character read (Tables 3.2 and 3.3). Table
    3.4 only binds from two character reads, so both fit in hi-res's four timings too. Figure 3.3 (p. 33) only
    stops it beside pattern names in A1, and the plan can choose another bank. A debug console that can't run
    beside a game's planes is of little use to it.
  - **dbgio first:** `plane_banks_screens_t.dbgio`, a reserved read beside #179's reserved bytes. `plane_banks`
    puts NBG3 in the set with its data fixed in B1, and the search, the check and the refusals are the ones it
    already had. Its 4000H bytes count as kept, so nothing is counted twice. `plane_layer_set` sets the field,
    leaves NBG3's BGON bits alone, and keeps dbgio's bytes from the line scroll tables as well. The rotation
    layer stops with RBG1 (p. 49) or with RBG0's data in B1 (p. 31).
  - **The field must be whether dbgio is started, both ways, or `plane_banks_set` stops.** If dbgio took an idle
    pair of NBG3 reads as kept for it, it couldn't tell them from a hidden NBG3 plane of the program's. A program
    that wants its text later starts dbgio before the planes, with `dbgio_display_set(false)`.
  - **The planes first:** dbgio takes two of B1's timings with no access, and moves nothing. The CPU's timings are
    the program's too. It stops if NBG3 is the program's, B1 is RBG0's or RBG1's, another screen takes NBG3 off
    the display (p. 61, Table 5.2), pattern names are read from A1, or B1 has no two timings free. A screen that
    is off but has reads is still the program's: the VDP2 ignores them (p. 49), but the program can turn the
    screen on again with nothing to warn dbgio. RAMCTL's RDBS counts only with RBG0 on (p. 149), because
    `__reset()` leaves it as it was and an assert's screen must always start.
  - **The libraries stay apart.** liblayer2d uses libjanus and not the other way round, so dbgio checks its own
    two reads against the registers and doesn't call `plane_banks`.
  - **A program that writes the cycle patterns itself** (`vdp2_vram_cycp_set`, or the pointer that
    `vdp2_vram_cycp_get` gives) can't be stopped when it writes them. Each `dbgio_flush` that has something to
    write makes the checks again, and stops if the two reads are gone. Nothing checks between two flushes. A
    libyaul program that sets its own patterns after dbgio starts now stops where its text used to vanish, and
    #88's examples may have some. They weren't run.
  - **Alone in a normal mode nothing changes:** characters in T3, pattern names in T7. Elsewhere they take the
    first two free timings. In hi-res and on the exclusive monitor T7 isn't in the cycle (p. 31), and if the mode
    changes after dbgio starts, the next flush moves them.
  - **dbgio never started in hi-res.** 640 and 704 dots gave the console 80 and 88 columns, and `__cons_resize`
    stops at more than 64. More than 256 lines gave it more than the 32 rows its page buffer has, and a row past
    them was written past the buffer's end (read in the code, not measured). The console now has no more columns
    and rows than the page.
  - **`dbgio_dev_deinit` gives back NBG3 and its two timings.** They stayed before, and a later start couldn't
    have told them from the program's. A program that closed dbgio to leave its text on the screen loses the
    text. No disc of the SDK calls it.
  - **Without asserts** (`LIBJANUS_DEBUG_RELEASE=0`) a dbgio that can't start writes nothing and shows nothing.
    That build was neither made nor run.

  Measured on Windows, with one `saturn_headless` (the main checkout's of 30-11-2026, 09:26, not one built
  for this change) and `sdk/` as it was
  at 4930f3d (c80a1d8 and #344) and with this change:
  - **`sdk/tests/dbgio_planes`, 13 discs and 15 controls, all pass.** In both orders and in the three modes, the
    cycle patterns pass `plane_banks.py` with NBG3 in the set, and the frame's dots are the planes' with the text
    over them. With A0 kept whole, the planes planned alone read their pattern names from A1 (FFFFFFFF 0124655F
    FFFFFFFF FFFFFFFF). Planned with dbgio they read them from B0 (FFFFFFFF 4556FFFF 012FFFFF 37FFFFFF).
  - **Pattern names in A1, the issue's control:** dbgio first, `plane_banks_set` stops and names NBG3 as dbgio's
    text. Planes first, dbgio stops and names VRAM-A1. This is so for a bank the program fixed and for one the
    plan chose.
  - **The same test on the old `sdk/`:** nine of the 11 discs run there fail (not `first_in_b1` or
    `closed_normal`, which weren't run there). With dbgio first and no hi-res (three
    discs) the text is gone from the frame (1267 dots), and so are its reads. In hi-res (three discs) dbgio stops
    on `__cons_resize`'s assert. On the exclusive monitor with the planes first, or with no planes, the read in
    T7 is past T3. `after_in_b1` loses NBG1's character read in T3, and 13232 dots are wrong. `after_normal` and
    `again_normal` are the controls that keep the rules: they pass with the old `sdk/` too. Five of the 15
    controls were run there, and none of them stops on an assert. `after_a1` reads pattern names from A1 and B1
    (124655FF 0FFFFFFF FFFFFFFF FFF7FFF3).
  - **`plane_banks_test` passes:** 10372 plans, 31543 refusals, 0 wrong. The 52 sets with dbgio read from the
    manual (32 with a plan, 20 refused) have 0 wrong. A layer that leaves dbgio's screen out of the plan fails
    the test, with 2365 wrong answers.
  - **83 discs before and after, at frame 1300:** every VDP2 register is the same, so every cycle pattern is, and
    so is colour RAM. They are all the discs of layer2d, planes, rotation, `cc_ratio` and `dbgio_utf8`; scenes
    0, 1 and 10 to 19 of modes and its three controls; scene 0 of sprite_types and its two; and `hello`, `timing`,
    `palette`, `tiles`, `mic3d_dual`, `mic3d_dual_stale`, `fx_0` and `gradation_0`. The frame and VDP2 VRAM are the same on 79. The other four are
    planes' asserts, and only the digits of the line number they print changed. VDP1 VRAM changes on 25, where
    table 0 has two addresses the heap left (#356).
  - **#344's checks pass:** the nine assert controls and `dbgio_utf8`'s two discs, all with FFFFFFFF FFFFFFFF
    FFFFFFFF FFF7FFF3.

  Not measured: the console, Linux, macOS, htmlsaturn, the discs of the other samples and tests, and a build
  without asserts. //? What the console shows with dbgio beside planes. The native doesn't have p. 33's rule
  (#342), so the rule is checked in the registers. dbgio's colours in colour RAM still aren't kept (#355).
- **A game's font is a sheet of 8x8 or 8x16 glyphs and a UTF-8 file of its characters** (25-11-2026, #38).
  `satasset font <sheet.png> <chars.txt>` cuts the sheet as sprite4 cuts one (#129): left to right, top to bottom,
  4 bits a dot, the left dot in the high nibble, one bank of 15 colours and the transparent code for the whole font.
  Glyph i is the character at place i of `chars.txt`.
  - **8 dots wide and no wider.** An 8-dot-wide VDP1 character's rows are the VDP2's 8x8 cells stacked, so an 8x16
    glyph's 64 bytes are a VDP1 sprite and two VDP2 characters, the upper one first, with no second copy. A 16-dot
    glyph would be a VDP2 2x2 character, upper left, upper right, lower left, lower right (#129), which is not a VDP1
    character's row order. Wider glyphs (kanji) wait until a game needs them.
  - **`chars.txt`**: UTF-8 (The Unicode Standard, 3.9, Table 3-7), so it can be laid out like the sheet. A byte
    order mark at the start is skipped (Windows' Notepad writes one). LF and CR LF end lines and are no characters.
    A space is a character, so a space at a line's end is a glyph. Refused, naming the line and column: bytes that
    are not well-formed UTF-8, a control character (C0 but LF, DEL, C1, a lone CR), a character already in the file
    (naming where), and a file with no characters. The reader is `tools/asset/chars.c`, which the strings (step 3)
    share.
  - **The table** is the code points ascending (`<sym>_chars`, `uint32_t`, past U+FFFF included) with each one's
    glyph (`<sym>_char_glyphs`), for a binary search: a game's font has a few hundred characters scattered from
    U+0020 to U+20AC and beyond, so neither a 64K table nor the file's order serves.
  - **Widths** (`--widths`, `<sym>_widths` in glyph order): the columns from the glyph's left edge to its rightmost
    dot that isn't the transparent code. A glyph with no dot (a space) gives nothing to measure, so it keeps the
    whole 8, the room its author drew. Spacing between glyphs is the drawing's, not the font's.
  - Refused too: more characters than the sheet has glyphs; a dot in a glyph after the last character (the
    characters file and the sheet have come apart, so the font would come out shifted); more glyph cells than
    the pattern name's 32768 characters (bits 14-0).
- **A game's strings are one PO file per language, each msgid the string's name** (25-11-2026, #38).
  `satasset strings <chars.txt> <out.c> <out.h> <symbol> <language.po>...` (`tools/asset/po.c`; in the build,
  `saturn_add_asset(<program> en.po FORMAT strings CHARS font.txt LANGUAGES es.po NAME game_text)`) gives
  `game_text[<SYM>_LANGUAGES][<SYM>_STRINGS]`, UTF-8 strings, with `<SYM>_LANG_<NAME>` for each language (its
  file's name: `en.po` is `EN`) and `<SYM>_STR_<KEY>` for each string, in the first file's order.
  - **Monolingual PO** (Weblate's name for it): the msgid is a C identifier that names the string, and every
    language, the first one included, has its text in msgstr. gettext's other use, the English text as the msgid,
    would need a lookup by text at run time or names made up from it; a name keeps the program's code apart from
    every language's text, and Poedit and Weblate edit such files as they are.
  - **What is read**: GNU gettext's PO format as its manual gives it, the subset the tools write: comments (`#`,
    `#.`, `#:`, `#|`) and obsolete entries (`#~`) are skipped; strings run over lines; the escapes are `\n`, `\t`,
    `\"` and `\\`; the header (msgid "") must say UTF-8 if it names a charset. Our own reader, no third party's.
  - **Refused, naming the file and line**: a string whose text has a character the font's characters file lacks
    (LF aside, which the drawing takes as a new line), naming the character and its code point; a string marked
    `fuzzy` or with an empty msgstr (not translated yet: the build does not ship one language's text as another's);
    a name missing from a language, or one the first file doesn't have; `msgctxt` and plural forms (none needed
    yet); a name twice; two names equal in capitals; a header that names another charset.
  - **In the C file**, a string is written as it is, but for `\"`, `\\`, `\n`, and `\?` after a `?` (no trigraph
    can form in C11's standard mode).
- **Text is drawn by liblayer2d's text.c** (25-11-2026, #38). A string, from the PO files or built at run time, is
  decoded as UTF-8 (a byte that starts no well-formed sequence is U+FFFD, one byte); each character draws its glyph,
  found by a binary search of the font's table; one the font lacks draws its '?', and with no '?' nothing.
  - **VDP1**: one normal sprite a glyph through the draw list (#120), the glyphs and the 16 colours placed in VDP1
    VRAM as characters and a lookup table (#121), colour mode 1, so the font needs no colour RAM; end codes off,
    as dot 15 is a colour (#129). The pen moves by the glyph's width and the spacing (`--widths`), or by the whole
    glyph; LF takes it back to the string's x, a glyph's height down.
  - **VDP2**: the string written into a plane's map (#122), a whole cell a glyph across and its height in cells
    down; the plane's tiles are the font's glyphs themselves. A glyph whose cells don't all fit is not written.
- **Janus's VDP DMA queue moves at most 4 KB a transfer** (25-11-2026, #198). The queue runs on SCU DMA level 1,
  whose byte count is 12 bits: a longer count keeps its low 12 bits, a count of 0 is the 4 KB (the native emulator's
  `SystemBus::_scuDmaCount`, which Sega Rally's palette DMAs measured). libyaul's comment said level 0, its code
  used 1. `vdp_dma_enqueue` queues a longer copy as transfers of at most `VDP_DMA_XFER_MAX` (4 KB), a request each,
  and `sprite_vram_load` asks for room for all of them. Found by #38's font: 7104 bytes, of which 3008 arrived.
- **The console's language is the low nibble of SMEM4** (25-11-2026, #38). Measured on the native emulator running
  the US 1.01a, Japanese 1.01 and European BIOS with an audio CD in (the CD player names its buttons in the BIOS's
  language), `--smem` at power-on: 0 English, 1 German, 2 French, 3 Spanish, 4 Italian, 5 Japanese; 6 and 15 show
  English; 3 in SMEM1 shows English and 13H in SMEM4 Spanish, so only SMEM4's low nibble counts. That is not
  `bup_language_t`'s order (Japanese first), which numbers a save's language for the backup library.
  - Janus keeps SMEM from its own INTBACK, which already asks for the SMPC's status (`smpc_smem_get`,
    `smpc_smem_language_get`, `smpc/smem.h`); a program that calls `input_init()` has it a frame later. Before the
    first read the language is English, what the BIOS shows with SMEM at 0.
  - satasset's strings format writes `<sym>_console`, the game's language for each of the console's, by the PO
    files' names (ISO 639-1: `es.po`, or `es_AR.po`, is Spanish), the first file where the game lacks one. A program
    takes `game_text_console[smpc_smem_language_get()]` as its default.
  - Not measured: the console itself (#1-#3), and the BIOS writing the language with SETSMEM when it is changed in
    its menu (the emulator shows only that it reads it).
- **`saturn_headless --scsp-keys <file>` records the SCSP's key ons and offs as text, with the slot's register
  words** (25-11-2026, #200): one line per slot that keys on or off, `<frame> <sample> <on|off> <slot> <w0> ...
  <w15>`, `sample` being the index in `--audio`'s WAV of the first sample generated after it (the engine counts every
  sample it pushes, `ScspEngine::pushed`) and the words the slot's 16 as written, KYONEX included when it was this
  slot's write that fired it. The words and not the engine's decoded fields: a test decodes them from the manual,
  not from the engine it checks. Only what the circuit does is written: a key on while the slot is on and a key off
  while it is released are ignored (ST-077-R2 p. 35, Figure 4.8) and write nothing, so a KYONEX that keys one slot
  doesn't write 32 lines. A note of a sequence (#107) is its key on: a mix of many voices can't be taken apart into
  notes reliably, and this is the chip's record, not the driver's. The native only: htmlsaturn stays as it is.
  Since #203 (26-11-2026) the record has a third kind, `set`: a write of a sounding slot's (keyed on, not released)
  $0C (TL), $10 (OCT, FNS) or $16 (DISDL, DIPAN) word, the words as they are after it, so a pitch bend or a fade is
  seen on the notes it reaches. A key on's own writes come before its KYONEX, while the slot is released, and write
  none. Since #208 (27-11-2026) a slot sounds in its release too, until it ends, and a fourth kind, `end`, marks
  that: the release reaches 3FFH, a one-pass sample passes LEA while released, or a key off finds it already past
  (then right after the `off`). So a key on of a slot still in its release writes its three words as `set` lines
  right before its `on`, which the song test sets apart as the key on's (`song_analysis.py`'s KEY_ON_SETS). The BIOS writes one at boot (slot 0's $16, frame 90, its sound's level right after its key on), so every
  run's record has it.
- **A song is resolved by the tool: the 68000 only keys voices on and off at their times** (25-11-2026, #107).
  satasset's song format reads a .mid and its .sf2 and writes the song image (scsp/song.h) with everything a note
  needs worked out: its zones by the channel's bank and program, the key and the velocity (the SoundFont 2.01
  generator model: global zones, preset generators added to the instrument's), its pitch as OCT/FNS from the key, the
  root key, the tunings and the sample's rate against 44,100 Hz (ST-077-R2 p. 73), its level as TL and its place as
  DIPAN, its time in samples through the tempo map, and its voice. The driver reads events (KEY_ON with a zone, a pitch
  and a level; KEY_OFF; WAIT; END) and keys slots. What the game changes while the song plays is all the driver
  works out: the tempo, a factor on the times (8.8), and which tracks sound (a bit each, the .mid's tracks: a track
  turned off has its sounding notes keyed off and its notes skipped; turned on, it plays from its next note). Why
  not a driver that reads MIDI: the 68000 would do at every note what the host does once, with no float and 16-bit
  divides, and the song's voices and sound RAM are known exactly at build time, which is where the tool warns.
  - Voices: the tool gives each (note, zone) a voice, the free one released longest ago among those used, a new one
    when none is free; past 32 it takes the voice of the note that started first and warns with the count. The
    header's VOICES is the most at once, so a song takes only the slots it needs, from the play's first.
  - Times: samples at 44,100 Hz at the tempo as written, each event a delta (WAIT for gaps over 65,535). The driver's
    clock is timer A counting every sample, never reloaded, so its request comes every 256 samples (Table 4.37's
    longest time, 5.805 ms); the driver polls SCIPD's bit 6 (Table 4.38) and clears it through SCIRE, and an event
    is due at the first tick at or after its time: up to a tick late, never early. At a tick the driver executes the
    events due one after the other: measured on the native (the test song, BIOS 1.01a (U)), the first line of the
    record comes 6 samples after its tick and a busy tick (16 key ons and offs, the song's MIDI tick 3840) ends 80
    to 86 samples into it, about 5.4 samples a key on or off; so a tick of about 47 of them would run into the next
    (32 voices changing at once is 64). //? The 68000's time on the console isn't measured (#1-#3).
  - Level and place, the song format's rule (no reference synthesizer was compared): gain = (velocity/127)^2 *
    (volume/127)^2 * (expression/127)^2 * 10^(-attenuation/200), TL = round(-16 log2 gain) (Table 4.18: TL bit 4
    halves the amplitude); pan p = the zone's pan / 500 + (CC10 - 64) / 64, DIPAN the other side down round(-20
    log10(1 - |p|) / 3) steps of 3 dB (Table 4.28). Channel 9 is bank 128 (General MIDI's percussion, as SoundFont
    players take it).
  - A zone with a loop keeps its points to the loop end, the point at LEA replaced by the loop start's (p. 38: the
    data at LSA and LEA are the same); sampleModes 3 (loop, then the rest after the key off) plays as a loop (//?).
  - The volume envelope (26-11-2026, #202), from the console's rates above. A zone's attackVolEnv, decayVolEnv and
    releaseVolEnv (timecents, a preset zone's added) become the AR, D1R and RR whose lengths are nearest by ratio:
    the attack's measured length, and a whole fall's 1024 steps for the others (the SoundFont's decay and release are
    times for a whole fall). sustainVolEnv becomes DL in steps of 30.1 centibels (//? a DL step is 32 of the
    attenuation's, taken as 8 of TL's 0.376 dB: not measured). D2R is 0 (the sustain holds) and KRS is FH (off).
    Nothing set gives AR 1CH, D1R and RR 1EH, DL 0. The slot's $08 and $0A words are the zone's (song.h's zone table:
    no format change, the driver already wrote them).
  - Not carried, and said by the tool: the .sf2's delay and hold, the key-number scalings of the envelope, the
    modulation envelope, filters, LFOs and effects, the controllers but bank select, volume, pan, expression, the
    sustain pedal, RPN select and data entry (these from #203, below), and pressure; modulation (CC 1) among them,
    which would need the slot's LFO.
  - What changes a sounding note is worked out by the tool too (26-11-2026, #203), as events the driver writes into
    the voice's slot (format 2, PITCH and LEVEL): a pitch bend gives every voice sounding a note of that channel its
    new OCT/FNS, the note's pitch plus (bend - 8192) / 8192 of the channel's range in cents (General MIDI's 2
    semitones until RPN 0 sets one: RPN MSB and LSB 0, then data entry, its MSB the semitones and its LSB the
    cents); a volume, expression or pan change gives them their new TL and DIPAN by the rule above. A change is
    written only when the word differs from the voice's, and reaches a voice only while it still sounds that note:
    at one time the key offs go first, then the key ons, then the changes, so a voice another note takes at that
    time is not changed. The sustain pedal (CC 64, down from 64) moves the key off of a note released while it is
    down to the pedal's release. The driver writes a PITCH's word to $10 and a LEVEL's TL to $0C and DIPAN to $16 (as
    a key on does), for a voice its track still sounds, so a track turned off changes nothing.
  - A note sounds in its release too (27-11-2026, #208, format 3): since #202 a release is the zone's and can ring
    for seconds, where a SoundFont player still bends and fades it. A change reaches every voice of its channel
    still sounding its note, keyed on or released, until the release ends or another note's key on takes the voice;
    so a change at the time its note ends reaches its release. The tool takes the release to end a whole fall (1024
    steps at the zone's RR, the console's rates above) after the key off: the longest it takes, from the loudest,
    as a key off past a sustain at DL 0 finds it. Why the longest and not the release as the key off finds it: in
    the attack the attenuation isn't known from 19H up (above), and a change after the true end writes a silent
    slot, which costs an event and nothing else. The driver keeps each voice's sounder, the track of the last note
    keyed on it, past its KEY_OFF; a track turned off clears it on its voices, and a KEY_ON its track being off
    skips clears it too (that note took the voice). Format 3, so a driver of format 2, which drops the changes after
    a KEY_OFF, refuses the image. Before #208 a change reached a voice only while keyed on (stated when the release
    was always the fastest, 6 ms): ✖, the test song has 12 changes at or after their note's end, and in the run 9
    reach their releases (the bell's five, in its 2 s, among them; the pad chord's three at MIDI tick 3840 go to
    the voices the next chord takes); a reference without them fails it. The tool's test (`tools/tests/satasset_song.py`) has a slow release's
    bends at its key off, in it and past it (2 of 3 reach it; the tool before #208 wrote none) and the voice taken
    by a second note (its own release gets the later two).

- **A CD block reply's status is CR1's high byte; its low byte is never read as status** (27-11-2026, #236). The
  console with SAROO gave `cd_block_init() = -10` (#13's sound disc): libyaul's `_return_status_check()`
  (cd-block_cmds.c) took CR1's low byte and tested CD_STATUS_FATAL's, ERROR's, NO_DISC's and OPEN's values as bit
  masks, so any reply whose low byte had bit 1 or 3 set read as FATAL. That byte is the report's flags and repeat
  count (the native's MakeReport and Mednafen's cdb.c: is_cdrom << 7 | repcount; SAROO's saturn_cdc.c: options << 4 |
  repcnt) or a command's own data. Now the check takes the code in the high byte's low nibble (under the PERI, TRANS
  and WAIT flags, as `cd_block_cmd_execute()` and `cd_block_cmd_status_get()` already read it) and compares it for
  equality. //? No manual in our set describes the CD block's replies: the layout is these three sources'.
  - Measured on the native (`sdk/tests/cdda`'s seventh disc, BIOS 1.01a (U)): a track played with two repeats, and in
    its third pass a Reset Selector (flags 0), whose reply carries 0x02 in CR1's low byte: -10 with the old check, 0
    with the new; the pause, the play and the audio as before. `cd_block_cdda_*` never went through this check (they
    read `cd_block_cmd_execute()`'s result), which is why the console's CD-DA commands returned 0 with the init failing.
  - On the console (27-11-2026, US Model 2, SAROO 0.9): #13's sound disc built with the new check shows
    `cd_block_init: 0` on its last page, every part "ok" and the driver 24 sent, 24 executed, 0 refused (photo in
    local/screens/236); the same disc built before showed -10.

- **Janus's sound driver plays on the console as the native plays it, by ear** (27-11-2026, #13). The disc
  `sdk/tests/sound_console` 0.1.0 (154e419) on a US Model 2 with SAROO 0.9: twelve parts, each with what to hear on the
  screen, and Sebas heard every one as the screen said. Its last page: every part "ok", 24 commands sent, 24
  executed (DONE), 0 refused. What that settles, and how far (the ear tells side, pitch and presence, not levels or
  samples):
  - DIPAN 1FH plays the left alone and 0FH the right alone, as Table 4.28 reads (p. 86), on a slot and two at once.
  - The CD's sound comes through slots 16 and 17's EFSDL and EFPAN: slot 16 alone, centred, gave the track's left
    channel (its low tone), slot 17 alone its right (the high one), and EFPAN 1FH and 0FH put them on their own sides.
    scsp/sound.h's EXTS0 and EXTS1 hold. With SAROO's CD audio: SAROO replaces the CD block, so the console's own
    CD block's order isn't measured.
  - A sample longer than a slot reaches (long8.wav, 8 bits at 11,025 Hz, looped) played through its ring with no
    jump heard: the 68000 kept one stream ahead. How far ahead isn't measured.
  - The song (the song test's .mid and .sf2) played on timer A's ticks, and faster at tempo 0x0180.
  - TL 10H was quieter by ear; that it is half the amplitude is the manual's (Table 4.18) and the native's check.
  - `cd_block_init()` returned -10 on the console (0 on the native): libyaul's status check reads CR1's low byte, where
    SAROO puts other data (#236). The CD-DA commands after it returned 0 and the track played.

- **The emulator's controller ports are the SMPC manual's and the peripheral bulletins', and Janus reads the
  Stunner in SH-2 direct mode** (25-11-2026, #74, #36). Only the native emulator: htmlsaturn stays as it is.
  - Each port and each connector of a SATURN 6P multitap holds a controller (`system_bus.h`): none, pad, pad3d,
    wheel, mouse, keyboard, mission, mission6, md3, md6, gun, and 6p on a port. Port 1 starts with a pad and port
    2 empty, as bus.js. Each kind's INTBACK bytes follow ST-169-R1 section 3.3 and the bulletins: pad 02H (table
    3.10), wheel 13H with its 2nd byte 1 X Y Z 1 1 1 1 and its centre at 127 (Arcade Racer bulletin, table 1;
    bus.js has 80H), mouse E3H (table 3.16), keyboard 34H with KBTYPE 000 and its 3rd byte 0 Caps Num Scroll
    Make 1 1 Break (table 3.20), Mission Stick 15H and 19H (bulletin tables 1.1 and 2.1), Mega Drive pads E1H and
    E2H (tables 3.14 and 3.15), the 3D pad 16H as bus.js (in no manual read). A 6P reports 16H, then its six
    connectors, FFH when empty (table 3.21, figure 3.19). The Stunner's port reports A0H, its Mega Drive ID A with
    no connectors, and nothing else (Stunner bulletin). //? The six-axis Mission Stick's expansion data is not
    described and goes as 1s.
  - The peripheral data is one stream given in batches of OREG0-31: the SMPC stops when the OREGs are full and
    goes on at the next CONTINUE (p.49); the SR has PDL on the first batch and NPE while data remains (figure
    3.13). A port in 0-byte mode is left out (figure 3.11). Before, port 1 and an empty port 2 went in one batch:
    with what bus.js emulates the bytes and the SR (C0H) are the same.
  - The Stunner in SH-2 direct mode (IOSEL): its PDR lines are bit 6 the latch input, bit 5 start, bit 4 trigger,
    and bits 3-0 give ID A in the bulletin's ID check. When the beam reaches the line the harness aims it at
    (`gun<port>light`), with IOSEL and EXLE set for its port, the SCU's PAD interrupt fires and, with EXTEN's
    EXLTEN set, HCNT and VCNT latch the dot (shifted one bit) and the line and TVSTAT's EXLTFG goes to 1. //? The
    buttons' level is not stated: 0 when pressed, as every pad on that port. //? The latch is taken at the line's
    HBlank-IN, and the active level of bit 6 is Mednafen's.
  - `--input` takes port 2's and the connectors' fields: prefix + slot + suffix, the slot "1", "2" or
    "<port>_<connector>" (`pad2a`, `an1_3x`, `key2_6caps`); port 1's are bus.js's.
  - Janus switches a port whose status is A0H to SH-2 direct mode at the next VBLANK-IN, in the bulletin's order
    (EXTEN's EXLTEN, IOSEL, DDR 0 and PDR at 1, EXLE), and asks the INTBACKs after for that port in 0-byte mode
    (ST-169 figure 3.8's note). Each VBLANK-IN it reads the latch, the buttons and the bulletin's ID check; a port
    whose ID is no longer A goes back to SMPC control mode. Two guns: EXLE alternates per frame ("2 Player Mode").
  - TVSTAT's EXLTFG clears when TVSTAT is read, so every read of it in Janus goes through
    `vdp2_tvmd_tvstat_get()`, which keeps the flag until the gun takes it; `vdp2_tvmd_extern_latch()` (the line
    waits of `vdp_sync`) clears EXLTEN only for its own read and puts it back, where libyaul cleared it for good.
  - Measured: `emu/tests/smpc/peripherals.cpp`, 37 checks whose expected bytes are written from the manual's
    tables, pass on Windows (MSVC) and Linux (g++). The traces of Sonic 3D Blast, Sega Rally Championship Plus,
    Virtua Cop, Daytona USA and Street Fighter Alpha (1200 frames, BIOS 1.00a (U)) are byte for byte the ones of
    the emulator before (9d3cfb5). The input sample's 14 cases pass on the native emulator on Windows and Linux;
    each case's frame against another case's expected fails (tap2's against tap1's: 113 cells; md3 against md6: 25;
    gun against gun2: 31), and the Stunner with its light off fails its latch's 8 cells, aimed one line lower VCNT's
    lowest bit. input's, hello's and timing's A.BIN are the same bytes on Windows and Linux.
- **The 2D layer's rotation planes write RBG0's and RBG1's registers themselves and read the manual where it is
  unclear as below** (24-11-2026, #124). `liblayer2d/rotation_plane.c` writes the rotation registers into Janus's
  shadow and not through `vdp2_scrn_rotation_*`, which don't do what ST-058-R2 says (`rp_mode_set` clears only
  RPMD's bit 0, `coeff_params_set` ANDs KTCTL with FFFFH, `rp_table_set` writes the address into RPTAL as it is).
  Readings, each against a source:
  - **RPTA holds the table's address halved** (p. 158). The bit names (RPTA18 to RPTA1) read as address bits; the
    manual's own example (the value 130H or 170H puts parameter A at 260H) and Figure 6.4 (B 80H past A, the
    value's bit 6 once doubled) say halved, and so does the native emulator. The example and the figure are taken.
  - **The coefficient table's read address is (KTAOS x 10000H + KAst's integer part) x the coefficient's bytes.**
    Pages 166 (Table 6.3) and 170 (KTAOF) are missing from our copy; Janus's `coeff_table_set` and the native
    (after Mednafen) both make it so. `//?` until the page or the console. The layer puts each coefficient table on
    a 1000H boundary, so the lowest 10 bits of the integer part, which the VDP2 keeps (p. 163), start at 0 there.
  - **The parameter and line coefficient tables go in any bank**, after the layer's data in the one it is given:
    the manual names no bank for the parameter table and says a coefficient read a line needs no RAMCTL bank (p.
    149); neither read is among the cycle pattern codes (Table 3.5). `//?` for the console.
  - **With RBG1 on, RBG0 is parameter A and keeps to VRAM-A**: B0 and B1 are fixed as RBG1's (BGON, p. 49) and
    RBG1 is parameter B (p. 151); RPMD 1 to 3 with RBG1 is refused, the manual not saying what it does.
  - **The angles turn in gamemath's sine table's steps**, 1024 a turn (`fix16_trig.c`), so the matrix is within
    one step (2^-10) of the exact one at the quantised angle, and `rotation_rules.py` quantises the same way: the
    layer's resolution, not the chip's.
  - **The display area is the 4 x 4 planes of one page, 2048 x 2048** (Table 4.13), the map (one, two or four
    pages a side) repeated over it, so screen-over 1 and 2 act outside 2048 dots whatever the map's size.
  Measured: `sdk/tests/rotation` (10 scenes: angles about all three axes, scales from 0.5 to 2 and unequal, centres
  and view points off the screen's centre, parameter A and B, the four screen-over processes, one- and two-word
  names, 8x8 at 16 colours and 16x16 at 256, a floor in mode 0, floor and sky in mode 2, the window in mode 3, RBG0
  over RBG1, RBG0's bit map) passes on the native emulator, the frame by regions; the transposed matrix fails.
- **The 2D layer's per-line effects on NBG0 and NBG1, and how the native VDP2 draws them** (26-11-2026, #125,
  #209-#212). `scroll_plane.h` gains the reduction designation (ZMCTL, p. 129), the line scroll table
  (`plane_lines_set`), the vertical cell scroll (`plane_columns_set`), the increments (`plane_zoom_set`) and the
  mosaic (`plane_mosaic_set`), through Janus's setters (`vdp2_scrn_ls_set`, `vcs_set`, `reduction_*`,
  `mosaic_*`, which do what ST-058-R2 says). Readings:
  - **The line scroll tables go in any bank** (config `lines_bank`, at its end under the reserved bytes): the
    accesses of section 3.3 (p. 31) don't include them, so no cycle pattern feeds them. `//?` for the console.
  - **A vertical cell scroll column is the screen's**, 8 dots from its left edge, and NBG0's and NBG1's values
    sit side by side in a column when both take it: Figures 5.6 and 5.8 (pp. 134-136) are pictures our copy
    lost, and this is the native emulator's reading. `//?`: the test keeps its horizontal scrolls on whole columns,
    where either reading gives the same frame.
  - **A plane with a line scroll, a cell scroll or a reduction has its whole map in its page**: the page's window
    follows one scroll a frame (#122) and these show rows and columns outside it. The layer asserts.
  - **The manual's line scroll, which the native now draws** (#209, #210): between two read lines the vertical
    coordinate goes on by ZMYIN (p. 137's note, p. 133's); the vertical scroll's fraction counts (Figure 5.4); in
    single-density interlace the interval counts twice the lines (p. 137's table).
  - **The table's horizontal scroll stays whole, added after the plane's mask and wrapped at 1024**, as the native
    had it (from Yabause), against Figure 5.4's fraction and Table 4.12's wrap at a bit map's width: Street
    Fighter Alpha's CAPCOM logo (frame 1200: NBG0 a 512 x 256 bit map of 16,770,000 colours, a line scroll every
    line with offsets of 64 k) is drawn whole only this way, and taking the manual broke 2,964 of its dots. The
    console shows the logo whole, so the game wins; `//?` until the link measures what the chip does past a bit
    map's width. The SDK's tests keep their horizontal line scrolls whole and on cell planes of 1024, where both
    readings agree.
  - **A mosaic block is its top-left dot's colour** (p. 117), so its lines take the top line's line scroll
    entries (#212); before, each line took its own and a block's lines shifted apart.
  - **The headless's `--png` in double-density interlace holds both fields** (#211): `render()` draws one field a
    call, and the headless called it once, so the other field was black.
- **The 2D layer's sprite type is picked from what the program asks** (26-11-2026, #126): `sprite_format.h` takes the
  first type of 0 to 7 (or 8 to F with 8-bit dots) whose priority, ratio and dot colour bits and shadow bit hold
  the request (Figure 9.1, pp. 200-202), with RGB beside palette taking away the field that holds the word's top
  bit (Figure 9.2, p. 203); types C to F, whose priority and ratio bits are also the colour RAM address's, are taken
  only when asked for by number (`sprite_format_force`). It writes SPCTL's type and colour mode after Janus's
  `vdp1_env_set`, the priority numbers through Janus's `vdp2_sprite_priority_set`, and SPCAOS. Readings:
  - **A normal shadow halves each channel of what is under it** in the screens SDCTL names (p. 259): p. 256's text,
    which would say how much, is a picture our copy lost; the emulators halve. `//?`
  - **An RGB sprite dot takes priority register 0**: its priority bits read as 0. `//?` (p. 204's text is lost).
  - **The MSB shadow is left out of the test**: whether a transparent shadow's priority bits (all 0, Figure 14.5)
    decide which screens it darkens is not in our copy of p. 258.
  - **A plane whose map fills its page may sit on a screen wider or taller than a page** (640 and 704 dots): the
    page holds the whole map whatever the scroll, and repeats over the plane.
- **Colour calculation goes through Janus's setters, one register field each** (27-11-2026, #69): `vdp2_scrn_cc.c`
  sets a screen's enable bit (CCCTL), its ratio (CCRNA, CCRNB, CCRR, CCRLB), the mode (CCMD and CCRTMD as one enum),
  the extended calculation (EXCCEN), the line colour screen's two, and the sprite's eight ratio registers (CCRSA to
  CCRSD) and condition (SPCTL's SPCCCS and SPCCN), each a read-modify-write of its own bits (pp. 205-210, 240-243,
  appendix p. 311); `sdk/tests/vdp2`'s host test checks every field against those pages, and the whole register
  file left alone. libyaul upstream (develop, 21-11-2026) has none of it, only `vdp2_sprite_priority_set`.
  Readings:
  - **The back screen has no enable bit**: CCCTL has none (p. 311), its ratio counts only as a second image's
    under CCRTMD, so `vdp2_scrn_cc_set(VDP2_SCRN_BACK)` stops with an assert rather than do nothing.
  - **The extended calculation is refused by the TV mode in force when it is set** (p. 240: normal resolution
    only): a program that sets it and then goes to hi-res is not stopped. `//?` whether the VDP2 ignores the bit
    there or blends wrongly is not in the manual.
  - **Which end of the 32 steps a ratio of 0 is, and how the blend rounds, are #169's**: p. 234 gives "top image :
    second image = 31 : 1 to 0 : 32" without the register value of either end. The fade sample's expected admits
    the range between both readings (and both widenings of a 5-bit channel), narrower than a step, so a quad at the
    wrong ratio still fails; the native's blend (titan's arithmetic) lands inside it. On the console (27-11-2026,
    the fade disc through SAROO, a photo of the screen): the eight steps in order, from mostly the NBG to the
    quad, the gaps the NBG's, as the native's frame; a photo tells neither ratio 4 from 0 nor a channel to a
    5-bit step, so the question stays #169's.
  - **Not set by Janus yet**: the special colour calculation modes (SFCCMD) and the gradation (CCCTL BOKEN), which
    no program has asked for.
- **Translucency over libmic3d's scene in high resolution is a plane's colour calculation, not the sprite's**
  (03-12-2026, #417). #417 asked for translucent VDP1 sprites over textured VDP1 polygons, their blend the VDP2's
  colour calculation on the sprite layer. That can't be met as written:
  - the VDP2 blends "the top image and the second image" (ST-058-R2 12.1, p. 234), two screens: a sprite dot is
    blended with the screen under the sprite layer, never with another VDP1 dot, because the box's dot has already
    taken the polygon's place in the frame buffer (#69's limits say the same);
  - and at 640 and 704 dots the VDP1 can't blend either: ST-013-R3 section 6.3, p. 93 states that colour
    calculation is unavailable at 8 bits/pixel, meaning high resolution or rotation 8, and chapter 9, p. 157
    says only replace works. Chapter 9 also restricts to colour modes 0 through 4 and disallows RGB colours;
    Gouraud shading, shadow and half-luminance are colour calculations, so they go too. Mesh isn't named anywhere: `//?`.
  So `sdk/samples/hires` draws the boxes as a cell plane, NBG0, over the sprite, and the scene is the second image
  under each box: ratio 15 by the top image (CCRTMD 0, CCMD 0, p. 241), top : second = 16 : 16 (the appendix's table
  of CCRNA, p. 384). Its controls: the plane's enable bit off draws the boxes opaque; at 352 x 224 the same boxes as
  VDP1 polygons with half-transparency (p. 94, half the sum) blend the same, half and half, where the manual says
  both apply. They don't apply everywhere: the VDP1's half-transparency blends only over a frame buffer dot whose MSB
  is 1; when the MSB is 0, replacement is performed instead (p. 94), so where no polygon is behind a box (the back screen
  shows there) the 352 box is opaque and the 704 box, whose second image is then the back screen, still blends. The
  check expects each where it belongs. Both are checked by pixel against a disc without the boxes. #417's Done when, as it can be met: "an SDK sample draws, in a 640- or 704-dot
  mode, the screen covered by textured polygons in depth and translucent boxes over them whose blend is the VDP2's
  colour calculation of a scroll plane over the sprite layer, the ratio named in the code with its manual and page".
  - **Table 12.1 (p. 236), the colour calculations the high-resolution modes keep, is not in our copy of the
    manual** (the page is a picture the text lost). The extended calculation isn't one (p. 241); the normal one is
    taken to be, as the native does. `//?` in `hires.h`, until the table is read from the PDF.
  - **704 dots against 352**: Hi-Res graphic B and Normal graphic B are the same line (p. 16), a 352 dot two 704
    ones, so the scene and the boxes land in the same places in both, and the boxes' edges are on the plane's
    8-dot cells.
  - **Measured on the native** (control-8e1ebd45, 03-12-2026): at 352, 13440 box pixels, 11353 blended half and
    half and 2087 replaced over the back screen, all as the manual says. At 704 the plane is drawn in the right
    place at the right dot width (26880 box pixels, opaque in `hires_opaque` to the colour), but every box pixel is
    the box blended with the back screen, whatever is behind: the native leaves the sprite out of the VDP2's images,
    #294, so the 704 blend check fails on it until #294 is done. The controls fail as they must: `--control opaque`
    26880 of 26880 pixels off, `--control low_bare` 13440 of 13440. Load: 1097 polygons a frame at 704 (1048
    textured quads), 1111 at 352, 20 frames a second on the emulator in both (400 frames in 1200 fields), with the
    native's VDP1 drawing in no time (#387): the CPU's cost, not the VDP1's. The console's numbers are #417's other
    half.
  - **The console reads its load off the screen**: no dump is read there, so every disc shows on its top line
    (dbgio, NBG3) the commands libmic3d gave the VDP1 in the last frame, which `render_cmdt_count_get` gives
    (libmic3d had no count a program could read), and the frames drawn in the fields since the last time, counted
    by a V-blank-in callback. The emulator's run checks both numbers against what it measures from outside.
- **The 2D layer in every display mode, and what it refuses** (26-11-2026, #128). Its test is `sdk/tests/modes`, a
  scene made for every mode, not #119's scene: that one has RGB sprites, Gouraud and colour calculation, which the
  VDP1 manual forbids with 8 bits a dot (§6.3: colour calculation is not possible at 8 bits/pixel;
  §6.4: RGB "cannot be used"), so it can't pass at 640 and 704 (Sebas chose the new test, 26-11-2026). Readings:
  - **The VDP1's frame buffer by the width** (VDP1 User's Manual Table 4.2): 16 bits at 320 and 352, 8 at 640 and
    704; the layer's draw list asserts the other pairing, and in an 8-bit buffer a colour calculation or the RGB
    colour mode.
  - **The rotated frame buffer is the program's**: Table 4.2's rotation mode is an 8-bit buffer that the VDP2 turns
    through a rotation parameter (`//?`: how it reads it wasn't checked for #128), not the plain sprite screen the
    2D layer composes over its planes. The list draws into it what it's asked (the 8-bit asserts hold: no colour
    calculation, no RGB) and the width pairing isn't asserted; the modes test leaves it out, since no layer module
    sets the VDP2 side.
  - **No list on the exclusive monitor**: Table 4.2 has no mode for its 480 lines (HDTV gives 240 at 31 kHz, and how
    they meet a 480-line VDP2 screen is in neither manual), so `draw_list_begin` asserts there; the planes work.
  - **256 lines are a PAL TV's** (TVMD VRESO, p. 17) and the exclusive monitor takes no interlace (LSMD, p. 17):
    Janus's `vdp2_tvmd_display_res_set` asserts both. 256 lines with the VDP1, which Table 4.2 doesn't list, are taken as allowed: its
    frame buffer is 256 lines (`//?`).
  - **Double-density interlace draws a field a frame**: Janus's `vdp_sync` now writes FBCR's DIE and the field's DIL
    (TVSTAT ODD) with every write it makes a field, the bits its `_fbcr_bits` held unused (VDP1 manual 4.2: the
    frame buffer holds one field, DIL picks its lines, latched at the change). Which phase is right is `//?`: the
    native's capture takes each field from the bank drawn for it (#215), so either passes.
  - **A wait for a line in double-density interlace compares the line, not VCNT**: there VCNT holds the line in
    VCT9-VCT1 and the field in VCT0 (the VCNT bit table's double-density row). Janus's `vdp2_tvmd_vcount_wait(0)`
    compared the whole counter, so in an even field it never matched and ran a field more inside the VBLANK-OUT
    handler, and that field wrote no FBCR: measured once the native's ODD alternated (#217), every swap latched
    DIE with DIL 0. It now shifts the field out when TVMD's LSMD is 11B.
- **The Action Replay's link is acknowledged by the write to its output register and by nothing else** (#205).
  `arp_busy_status` only reads the status register (`0x22100001`, bit 0: the PC wrote a byte the Saturn has not
  answered); the write of `0x00` libyaul made on that path since 2018 is gone. It went to `ARP(status)`, the
  local variable, so to `0x22000001`, a byte of the cartridge's flash, and `ARP(STATUS)` was not the fix either:
  - **The source**: Charles MacDonald's "EMS Action Replay Plus notes" and "Comms Link hardware notes"
    (`docs/research.md`), from the PC's card and the firmware's own routine. The card holds the flags; a Saturn
    read of the data port changes neither, and its write clears them (the cartridge raises ACK, and the card
    latches the byte and drops its flag on that edge). The Saturn's routine is three steps: read the status until
    bit 0 is 1, read the byte, write the byte. No write to the status port is in either note.
  - **What stays open**, `//?` in `arp.c`: iapetus writes 0 to the status port after its write to the output since
    2014 ("fixed commlink communication bug"), with no hardware reason given; the notes don't say what a write
    there does, nor when the cartridge lowers ACK (its author did not probe the cartridge). It is not done here
    until a cartridge on the bench says it is needed.
  - **The test** (`sdk/tests/arp`) checks every access's address against the notes' three registers, on a model
    of the card: libyaul's code fails four of its five cases there, with the write to `0x22000001` printed.
- **The native SH-2 has the user break controller, from section 6 of the SH7604 hardware manual** (27-11-2026,
  #213; htmlsaturn's `sh2.js` has none, so nothing was ported). Both channels, on the CPU's instruction fetches
  (before or after execution) and data accesses, the stacking and vector read of exception handling among them,
  and on the on-chip DMAC's cycles; channel B's data compare, the sequential condition, the four flags, the
  reserved bits and the mode compatible with the SH7000 series. The break is an interrupt of level 15, vector 12,
  held while SR's mask is 15 and served ahead of IRL15 (table 5.4). `emu/tests/sh2/ubc.cpp` runs the manual's own
  examples (6.3.6) with their register values as printed, 255 checks; on the core before the change every case that
  expects a break fails. Nine games' 1,200-frame traces are the ones before the change. Choices the manual
  leaves open, each `//?` in `sh2.cpp`:
  - **An external bus master's cycles (EBBE) are not compared**: what each SH-2 sees of the other's and the SCU's
    cycles on the Saturn's bus is not known. A program that sets the bit is told.
  - **A register write is valid for the next bus cycle**, not "after three cycles" (6.3.7 item 4).
  - **A byte's data is compared with BDRB's bits 7-0**: the manual asks for the value in both bytes, which a
    program that follows it does.
  - **In the sequence each channel's flag is set by its own match** and only channel B's match after channel A's
    asks for the interrupt. A match with its flag already at 1 asks again; one request is kept.
  - **A break on a delay slot's fetch is taken at the branch's target with the target's address stacked**
    (6.3.5 item 1's "the address of the break" read as where it is taken). The instructions after which the chip
    accepts no interrupt (LDC and its like) are not told apart by the core, for this or any interrupt.
  - **A longword access to BBRA, BBRB or BRCR** takes the register as its upper half.
- **`.bss` is placed at an explicit address after the thread-local template** (27-11-2026, #220):
  `.bss ALIGN (ADDR (.tdata) + SIZEOF (.tdata), 16)` in `janus.x`, and in the rule `examples.py` applies to a
  program's own script. With no address ld put `.bss` at the region's next free address rounded up to its
  alignment (32), which does not count `.tdata`, itself at an explicit address since #188: it cleared the
  template only when that rounding happened to skip it. #194's 1 KB of code moved `tests/tls`'s `.data` end from
  0600ED88H to 0600F178H and both `.tdata` and `.bss` to 0600F180H; `__sys_init`'s clear of `.bss` zeroed the
  template and `tls.py` read 0 where a thread-local variable starts at 0x1234ABCD. Only a program with an
  initialised thread-local variable has a `.tdata` to lose.
- **`tls.py` reads the blocks from memory: each CPU purges its cache before it reads what the other may have
  written** (30-11-2026, #378). Since #116 the native has the SH-2's data cache, which doesn't see the other CPU's
  writes (SH7604 manual 8.5.2, p. 227). In `--control shared` the master went on reading its own cached values after
  the slave wrote over them, so 3 of the control's 10 checks passed, and in the plain test the same three passed
  whatever the slave did. Measured on the native (control-b6a2778e), the control's disc with one change before the
  master's last reads: none gives the master's three values; `cpu_cache_disable`, `cpu_cache_purge` and reads
  through 0x20000000 each give the slave's. The plain disc gives the master's in all four, and the emulator from
  before #116 (`emu-merge-8`, 28-11) gives the slave's with no change. Both discs now purge on both CPUs.
  - The control also needs each failure to be the shared block's: the ten values are the other CPU's, or the master's
    GBR and addresses, and no other check may fail. On the native 21 of 21 pass and the control fails 10 of 10 (also
    on `emu-merge-8`); with the old `main.c` it names `master tdata end`, `tbss end` and `errno end` and exits 1.
  - //? Neither disc has run on the console. Its `sh2_cache` runs (#242) point the same way. Linux and macOS not run.
- **Each SH-2's stack has a size, and its last 256 bytes are guarded** (27-11-2026, #194). The defaults: the
  master's 8,704 bytes from `0x06004000` down to `0x06001E00`, the slave's 4,096 from `0x06001E00` down to
  `0x06000E00` (`saturn_add_disc`'s `IP_MASTER_STACK_SIZE` and `IP_SLAVE_STACK_SIZE`, beside the tops it already
  took).
  - **Where the area comes from**: Sega's Technical Bulletin 35 (8-11-1995, in htmlsaturn's `docs/Sattechs.md`):
    `0x06000000`-`0x06001FFF` is the system's, of which `0x06000E00`-`0x06001FFF` may be used for stacks (its
    picture: vectors and resident routines to `0x06000E00`, the slave's stack to `0x06001000`, the master's to
    `0x06002000`). The initial program's own `0x06002000`-`0x06003FFF` is free once it has jumped to the program
    at `0x06004000`. So 12,800 bytes from `0x06000E00` to `0x06004000`, and the split keeps the slave the 4,096
    bytes Sega's default gives the master and gives the master the rest. The addresses are the ones libyaul's
    template had; now they have a reason and an end.
  - **The two descriptions that disagree**: the same collection's table of the disc's system ID gives the slave's
    default stack as `0x06000D00`-`0x06000FFF`, the bulletin `0x06000E00`. The bulletin is taken: it is the later
    text, and the higher limit is the one that is safe under both.
  - **Measured** on the native with the US BIOS 1.00a, 1,500 frames, a probe build that counts every access to
    `0x06000000`-`0x06003FFF` by who makes it once the program has started (hello, input, pcm, stream, viewer,
    mic3d): system code (the BIOS and its resident routines at `0x06000600`-`0x0600094C`) writes
    `0x06000000`-`0x060003FF`, `0x06000500`-`0x060005FF` and `0x06000A00`-`0x06000AFF`, and the running stack, where
    its interrupt dispatch pushes; nothing else up to `0x06003FFF`. It reads one address every 1 KB across the
    whole area on the two discs that load files (viewer, mic3d), which a stack does not mind. The deepest stack:
    1,168 bytes on the master (input), 80 on the slave. The BIOS leaves the slave's R15 at `0x06001000` and the
    master's at `0x06002000`, the bulletin's picture. Not measured: other BIOS versions, the console.
  - **The guard is the user break controller's channel A** (SH7604 hardware manual, section 6): a break on any
    CPU write to the 256 bytes from the stack's end, each CPU its own. The handler (vector 12) keeps one longword
    on the overflowed stack, rebuilds its frame at the stack's top, writes `Exception occurred: Stack overflow
    (master)` and the bounds through the SCI and on the crash screen (#25, below), and since #368 the slave's stops
    the master too. 256 bytes because the mask takes whole address bits
    and a frame of the recursions met so far is 28 to 64 bytes; tops and sizes are multiples of it.
  - **What it does not catch**, in `cpu/ubc.h`: a user break is level 15, so an overflow with the mask at 15 (a
    level 15 handler, a masked section) is reported when the mask comes down; a frame bigger than the guard that
    writes nothing near its top steps over it. `-fstack-check` style probes were not tried.
  - **The cJSON discs' stack is the whole of low work RAM** (top `0x00300000`, size 1 MB): their 280 KB of
    recursion would trip the default guard. Low work RAM's heap takes what is below a stack there (#218): with this
    one, nothing.
- **The stack guard's control has an end, and each of its discs a limit** (30-11-2026, #377). `stack_unguarded` was
  a recursion without end and the script waited for it for good. The cause, on the native, from the trace, the
  events and a probe in `SystemBus::_scuDma` on 99fb11aa: the stack goes down over the vectors, each address error
  taken through a written-over one (PC 0x45454545) stacks 8 bytes more, and they go through the SCU's registers. Its
  three levels are left with W and MD 0x45454545 and EN 0x3F0: enabled, indirect, start factor 5. When the sound
  request comes, in frame 691, level 0 starts with its table at 0x05454545, where each entry reads 0, so 1 Mbyte and
  never the last. Its first 100 entries take 464 to 509 ms, and the loop stops at 65,536: 304 to 334 s a level, in
  one instant of the machine. It is neither an endless loop nor alerts being formatted, and no frame can end until
  it's done (#382).
  - **When it began**: f112cdaa (#275), built from git: its parent runs 720 frames in 14 s, and f112cdaa stops at
    frame 691. #275's rule is the manual's and stays. The parent ran all 1,500 frames in 62 s, but all 64 KB of the
    image `--backup` wrote were the pair each exception stacks (000003F0 45454545, 8,192 times); the new control
    leaves that memory formatted. //? What the console does isn't known: the old control may put its saves at risk,
    so a limit alone wasn't enough.
  - **The control**: `stack_past` and `stack_unguarded` differ by the call that takes the guard away. They recurse
    until a frame is 256 bytes (the guard's size) past the stack's end and come back. The first must be reported. The
    second must say its lowest frame, in the window `main.c` gives, with every level's frame as it was left, and
    nothing may be reported. What it writes over is the top of the slave's stack, which its idle loop doesn't read.
  - **The limit** (`LIMITS`): 180 s, and 240 s for `stack_slave`, over six times the slowest of three runs (22.5 to
    27.3 s with other builds running). A disc that takes longer is stopped and fails by name. Measured (Windows,
    control-b6a2778e): the five pass, and `stack_unguarded`'s lowest frame is 0x06001CDC, with 248 of 248 kept. With
    the two discs swapped, each fails for its own reason ("not the guard's report", "reported without the guard").
    `--control limit` (1 s) fails the five by the limit. The old disc without an end is stopped at a limit of 30 s,
    with none of this test's emulators left running. Linux, macOS and the console not run.
- **A failure on either SH-2 stops the program on one screen, the master's, and the slave asks for it with an NMI**
  (01-12-2026, #25, #368), `kernel/crash/`. An exception, an assert and `abort()` go through the same steps on the
  CPU that fails: its report (the registers and the addresses of its frames), its text on its own SCI, and the
  screen. libyaul had two screens, the exception's and the assert's, both through dbgio, and `abort()` stopped with
  nothing.
  - **#368's hang had two causes.** An assert on the slave reached `__reset()`, whose SSHOFF turned the slave off
    before it drew anything; the manual lets only the master issue SSHOFF (ST-169-R1, table 2.5, p. 20). And an
    exception on the slave never reached Janus: `__cpu_init` set the four vectors in the master's table only, so it
    went to the BIOS's handlers. Now the master sets them in both tables, as the BIOS's call made by the slave doesn't
    set its own (#26).
  - **The screen is the master's.** The VDP2's registers and Janus's copy of them are the master's, and it must turn
    the slave off first. The slave leaves its report in the cache-through partition, sets its flag after it (each word
    has one writer, and a report points only at constants), and asks the SMPC for the master's NMI: NMIREQ may be
    issued by either SH-2, and it isn't masked by RESDISA (pp. 20 and 32). The answer is another flag. The slave asks
    up to four times, since two CPUs that find SF at 0 together can lose a command.
  - **An NMI and no time limit.** A wait with a limit has to tell a slow job from a failed one, and no time does. The
    NMI comes only from a CPU that has failed. It reaches a master that waits in `cpu_jobs_wait`, in
    `cpu_jobs_job_wait` or in a loop over `cpu_jobs_done`, one in a loop of its own, and one with its interrupts
    masked. It costs nothing until then. The limits there are bound what a CPU that has already failed waits for: SF,
    the master's answer, and the slave's text before SSHOFF cuts it.
    - Dead: an interrupt on the slave's notification (the master's input capture). It can be masked, the program may
      use that entry, and the job system takes the flag with no interrupt, so a waiting master puts nothing on the
      bus (#49).
    - Dead: the slave draws the screen. The master would go on writing the VDP2 over it.
    - A program with its own NMI handler takes Janus's out of the vector. For that the slave also sends its
      notification, and the job system's three waits look at the slave's flag, when one comes and before they wait.
      Nothing covers that program outside a job but the slave's SCI (the disc `crash_slave_own_nmi_out` says so).
  - **The NMI's entry is ahead of the one the vector had** (the BIOS's), which gets the NMIs that aren't a crash's,
    with the registers as they came: the reset button's and a clock change's, which the BIOS waits for asleep. What
    the master does with one depends on its state (`crash-asm.h`):
    - Running: with the slave's flag set, it takes the slave's crash.
    - Sending a crash's text: it drops it. The job system's polls can see the flag before the slave's NMI comes, and
      that NMI is then late. Given to the BIOS's handler, it starts the console again. That happened in one build of
      this work: `crash_job_assert_poll` stayed on `the program runs`, with 16 characters of the slave's text sent. The
      native's trace has the master in the ROM at frame 682 and in the BIOS's start at 683, with the slave reset; by
      frame 1500 the program had started again, failed again, and shown its screen. It depends on when the polls are,
      a few cycles between the slave's last look at the master's state and its NMI: the same build passed with a longer
      path in the assert's text, and so did eight discs that polled, with the NMI given to the BIOS. A master that
      looks at the flag in a tight loop never gets a late one, as it takes the crash before the slave's last look. So
      `crash_slave_late` doesn't depend on time: the master has failed by itself, and a healthy slave waits for its
      state, sets the flag and asks for the NMI. With the NMI given to the BIOS it stays on `the program runs`.
    - Drawing the screen: it goes to the vector's handler, since `__reset()` takes the display to 320 dots, which is a
      clock change in a program at 352. The slave stopped asking when the crash was taken, and the text took far longer
      than its NMI's 30 us. //? On the native, dropping that NMI too works (`crash_slave_clock` passes), so what
      the BIOS's handler does for a clock change isn't known; it gets it all the same.
  - **Both CPUs fail:** the master shows its own crash, then the slave's title and frames. Either one may have
    caused the other.
  - **A failure inside the crash's own code** goes on from the same step with no title and no names, since one of them
    may be what failed, and then to the next step, up to the CPU stopping. The text says so.
  - **The frames** come from `satsym`'s table, the registers and the stack (`crash_trace.c`). A read is only made at an
    aligned address in work RAM, a caller's frame must be above its callee's, and the list stops with `?` at what isn't
    known. What was found on the way:
    - **The PC of a CPU address error isn't the failure's**, and can be in another function: the console takes it one
      instruction after the access, two from a delay slot (#161, #162). The access is looked for among the ones PC can
      come from: in a row, through a branch of the function, through the call that led to its start, or through a
      return from the call before it. Each is checked against the registers: its address errs, or it is fine but a
      register it comes from has changed since. The surest one is shown, and if two are equally sure, neither: `near`.
      //? A write to the on-chip modules takes one instruction more and isn't looked for, and what the console does
      //? with a branch right after the access isn't measured (rows 49 and 50 of `sh2_exceptions`).
    - **GCC makes a frame's room in the first call's delay slot** (`add #-80,r15`), and the unwind row for it starts at
      the return address. The row before the slot is 80 bytes short. The row at the return address can be another
      block's, after a call that doesn't return. So the rule is the one at the call, plus what the slot does to R15.
    - **A function with an RTE is in a vector**, and its unwind data gives the PR of the code it interrupted, which
      called nothing. The list stops there. //? The interrupted code's PC is on the stack and isn't followed.
    - **picolibc's `memcpy` and `memset` are symbols with no type**, and their code had the name of the function
      before them (`__exception_user_break_slave`). satsym now takes global symbols with no type that aren't inside
      a function with a size, and its test takes the same from readelf.
    - **LTO put `main` inside `__sys_init`** in some programs, so a list ended with `__sys_init main.c:80`. The start
      calls it through a pointer GCC can't see through. satsym didn't read `.eh_frame` (#397).
    - **A function GCC inlined is a frame of its own** (02-12-2026, #398), as `addr2line -f -i` lists it: at the same
      address, before the function it was inlined into, with its own name and line, and that function at the line of
      the call. satsym reads `.debug_info`'s `DW_TAG_inlined_subroutine`s (`tools/sym/dwarf_info.c`: DWARF 2 to 5,
      `DW_AT_ranges` from `.debug_rnglists` or `.debug_ranges`, the name through `DW_AT_abstract_origin` and
      `DW_AT_specification`, the linkage name first, as binutils does, `DW_FORM_ref_addr` across units, as LTO
      writes them). Which call an address is in is binutils' rule too: the smallest range that holds it, the later
      one on a tie. The table (version 2) has a block of inline rows, one run a function: the calls, each its parent's
      number (parents first), its name, its call's file and line and its ranges as offsets from the function's start,
      in ULEB128s. Measured: `satsym_test.py`'s program, at -O2 and -Og, 239 and 240 of 743 and 740 addresses with
      inlined functions, every frame as `addr2line -f -i` gives it; 9212ad39's satsym fails at exactly those.
      hello (an LTO link): `satsym_test.py` passes on Linux's, every frame as binutils' Linux `addr2line` gives it
      at all 23,084 addresses, 10,695 with inlined functions; on Windows' (its disc the same bytes), the Linux
      `addr2line` and `llvm-symbolizer` 18 give satsym's frames at all of them. Not a reference there: the Windows
      build of the same `addr2line` (2.44), which gives others at 66 of them, and others again when the same
      addresses are asked in another order. The
      crash screen: `crash_inline` fails in `inline_read`, inlined twice into `inline_sum`, itself inlined into
      `main`, and `crash.py` reads the three frames at the same address; with `_frame_put`'s loop off it reads
      one, "1 frames, not 3". The table, on the same Debug hello: 43,540 bytes with 9212ad39's satsym, 51,992
      with the inline rows (454 calls), which `satsym embed --limit` (#410) takes; the 34,512 below was an
      earlier, smaller hello.
    - **Two functions on the same bytes** (GCC's `-fipa-icf`, as LTO links): satsym names them as functions.c's
      rule keeps one (the first name in strcmp order), the DWARF says which one the code is. `satsym_test.py`
      takes either for the outermost frame. A name `addr2line` takes from the ELF symbol is compared as satsym
      writes it (`__deinit.lto_priv.1` is `_deinit`); where an address has no line at all, `addr2line` names the
      nearest ELF symbol, an assembler label among them (`L_even` in newlib's memcpy), and the name isn't
      compared there.
    - gas gives a source line to an instruction and not to a `.word`, so an undefined code written as one has the line
      before it, for `addr2line` too.
  - **The symbols are in the program's binary.** `satsym embed` adds the table at `___end`, which is where the binary
    already ends (`.uncached` is loaded after `.bss`, so `.bss` is in it), and writes its size and its sum in a word
    of the program that starts at 0. The heap starts after the table. The sum (FNV-1a) is checked at the crash, so a
    table the program wrote over gives no names, not wrong ones.
    - Dead: a file on the disc read at the crash. `__reset()` turns the CD block off (CDOFF), and the read would need
      the drive, the file system and a buffer in a program that has just failed.
    - Dead: the table as a section of the link, which needs a second link with the first one's addresses.
    - On in Debug, off in Release: hello's is 34,512 bytes for 43,640 of code, most of it lines (14,200) and unwind
      rows (8,023). A program with `SPECS` or a `LINKER_SCRIPT` has none by default, as it may not link libjanus.
  - **The screen doesn't use dbgio or the heap**, which may be what is broken. The CPU writes the page, with dbgio's
    font and at its addresses, so what reads dbgio's text reads this. Every VDP2 register but the TV mode starts
    from 0: `__reset()` leaves a colour offset, the windows, the mosaic and the colour RAM mode as the program had
    them. `crash_broken` has them all, and its heap written over.
  - **How it joins #348** (`claude/priceless-solomon-1a410c`, not merged here): its change to `reset-internal.c` is the
    same `vdp2_vram_cycp_clear()` that #344 already put in the same place, so one call is left when they join, with
    both comments. The screen depends on neither, and passes (`crash_address`, `crash_broken`, `crash_job_assert_all`,
    `crash_slave_clock`) with no call there and with both: it sets the four banks' patterns itself, the three NBG3 doesn't
    use to no access, which is the state #348's console run showed the text under (its black step and its `janus`
    disc). #348's probe runs the old handler's steps one by one, in its own code, so it keeps measuring what it measured;
    what it says of s9's screen (`sgl_events`) needs a new photo, since s9 now ends on this screen.
  - **It closes the gap of #26's crash text**: an exception's goes out through the SCI too, with
    `__cpu_sci_tx_crash_puts`, before the screen. //? Which SH-2's TxD reaches the rear port isn't known (#3), so a
    crash of the slave is sent by both. `__cpu_sci_tx_char_put` is `__used` now: cpu_ubc.c's `fprintf` had been
    keeping it in every program for `stdio.c`, which LTO can bring in after dropping it.
  - **What changes for a program:** `abort()` shows its caller, and on the slave it stops the program (it stopped the
    slave alone, as `exit()` still does). The C++ tests' terminate handlers end with `_Exit`, as their slave's had
    to leave the master running. A slave's stack overflow no longer lets the master go on, which `stack.py` expected.
    An assert's screen has registers and addresses, which are each program's own, and `mic3d/split.py` compared two
    programs' frames. Other sessions were changing both scripts, so their changes are patches for the join. Both
    `cpu_job.c` copies the stale controls build (`tests/jobs`, `tests/mic3d`) need only installed headers, so
    `cpu_job.c` declares `__crash_slave_check` itself.
  - **Measured** (Windows, the native built from b6a2778e's `emu/`, BIOS 1.01a (U)): `crash.py` passes
    (312 `ok` lines), with 45 discs in Release and four in Debug. The sdk of 99fb11aa fails 11 checks, in
    `crash_address`, `crash_undefined`, `crash_null`, `crash_assert`, `crash_slave_masked` and four job discs
    (`crash_null` and the five of the slave stay on `the program runs`), and passes the two slow jobs run. One piece
    taken out at a time fails its own disc, and another disc still passes: the slave's vectors
    (`crash_job_address_all`), the NMI (`crash_slave_masked`), the job system's look at the flag
    (`crash_slave_own_nmi`), the late NMI dropped (`crash_slave_late`), the call's delay slot (`crash_place_row`) and
    the end at an interrupt handler (`crash_interrupt`). `satsym_test.py` passes on its own program, and `embed` is in
    it. With an SDK program's ELF it fails as before this, on `__udivdi3` (#397). `log.py`, `jobs.py` and its two
    controls, `cxx_runtime.py`, `cxx_new.py` and `dbgio_planes.py` pass. `split.py` gives 34 of its 36 pairs without
    its patch, all but the two that stop on an assert, and 36 of 36 with it. `stack.py` passes its five discs with its
    own, on the version #377 left.
    At -Og GCC doesn't look for NULL dereferences: that program reads the BIOS's ROM and goes on.
    hello's binary, Release and no symbols, goes from 94,616 to 102,652 bytes (+8,036; some 1,200 more before
    the crash's files were compiled with -Os). The crash takes some 650 bytes of the failing CPU's stack, by its unwind
    rows. If the slave never says it has sent its text, the screen comes 16 seconds later (fields 682 to 1669).
    Not measured: Linux, macOS, and the console, where everything here waits for photos (`sdk/README.md` has the
    discs), the slave's NMIREQ among it.
- **What the three SH-2 recompilers give us** (26-11-2026, #53; what each one does: `research.md`):
  - **Taken, as an idea: satrecomp's "exact" blocks.** An instruction of a translated block is a call to the
    interpreter's own handler with its opcode as a constant, and the block makes the interpreter's checks after
    it. It is what `recomp.md` asks of the fallback ("the same semantics as the translator, so a difference is
    a translator bug and never a difference between two models"), taken one step further: there is one model,
    and a translated block can't disagree with the interpreter about an instruction, only about where a block
    starts and stops, which the differential checks (#56). Its code is not taken: GPL-3.0-only can't go into
    `recomp/`'s GPL v2 or later, and it calls Ymir, not `emu/`.
  - **Not taken: translating each instruction to C statements of its own** (saturn-recomp's `emit.py`,
    satrecomp's "native"). A second model of the SH-2 beside `emu/`'s, which the oracle and the differential
    would have to bring back to the first one instruction by instruction (DIV1, MAC, the T bit, the address
    errors and their late completion, #162). If a measurement shows the handlers too slow, specialising one is
    an optimisation, checked as any other (the hash identical).
  - **Not taken: literal pools read at translation time** (saturn-recomp). On the console the literal is read
    when the instruction runs, and Sonic 3D reads one that a CD load has just overwritten (#54); the handler
    reads it through the bus as the interpreter does.
  - **Not taken: their runtimes.** HLE boot and BIOS, the slave as a coroutine, interrupts at safe points with
    no cycle counts (saturn-recomp), a machine that models only its games (satrecomp): the runtime here is the
    circuit, `emu/` (#55). Changed on 07-12-2026: the port has a native runtime of its own (#528), and
    translating each instruction to C of its own, set aside above, is #56's road now (the entry "The
    recompiler out of the Saturn is pseudo-automatic").
  - **To read again for #54 and #60:** saturn-recomp's function discovery (recursive descent, constant
    propagation for register calls, the four switch forms; MIT, so it may be taken with its notice) and
    satrecomp's recorded block database, with every fallback counted: the two ways of knowing which code exists.
  - **Nothing from SaturnRecomp**: no emitter yet, and no license.
- **The SH-2 translator emits blocks of the interpreter's own handlers** (26-11-2026, #56; `recomp/README.md`;
  replaced on 07-12-2026 by C of the translator's own, on the port's runtime: the entry "The recompiler out of
  the Saturn is pseudo-automatic". sh2c stays as it is until #56 rewrites it):
  - **One table of the instructions, `emu/src/sh2/sh2-ops.def`**: the manual's 142 codes (tables 2.12-2.17), each
    with its handler, its states by table 2.17 and its mnemonic. `sh2.h` declares the handlers from it, `sh2.cpp`
    builds SH2_CYCLES from it (before, a list of its own: the same states, checked code by code when the table was
    made), sh2c decodes with it. `tests/sh2/sh7604_codes.h` stays the manual's list, apart, to check against.
  - **The handlers are execute()'s cases, moved** into `sh2-ops.h` as inline members, word for word with their
    comments; `execute()` and the groups keep their switches and only dispatch. The interpreter is the same code.
  - **A translated instruction is step() with the handler known**: step() is cut in `stepBegin` (the timers' first
    cycle, the waiting address errors, NMI and interrupts, halted, sleeping, idle, a fetch that errs), `stepFetch`
    and `stepEnd` (late address errors, the states, the timers' rest, the idle loop), and a block runs the three
    with its handler between (`sh2-block.h`). The fetch still goes through the instruction cache, so its state
    stays the interpreter's, and a fetch that brings another code than the one translated (written over, or an
    interrupt's handler) runs it through `execute()`: what SF Alpha's slave does through its cache (#54) is the
    interpreter's behaviour in a block too.
  - **C++, not C**, as the issue said: the handlers are `emu/`'s C++ members, and calling them is the point
    (Sebas's call, 27-11-2026; the issue's title says C++ since).
  - **Literal pools at run time**, through the handler (#53's third point).
  - **Cycles stay per instruction**, charged where the interpreter charges them; the translator writes each
    block's states by table 2.17 (no branch taken, no slot run) in its entry, which is what #55's scheduler needs
    to know whether a block fits before the next event. Charging them once per block is an optimisation for when
    #55 shows that nothing inside a block reads the counter (the FRT, the WDT and the SCI tick on it), with the
    hash identical (Sebas's call, 27-11-2026: #56 closes with them per instruction, the per-block charge is #55's).
  - **A block per program of the input** for now (`name base words`): what the tests need. Where a game's blocks
    start comes from its code map (#54).
  - **Measured** (26-11-2026, Windows with MSVC and Linux with g++ in WSL; macOS not measured). The interpreter with
    its handlers: the oracle 6,770 / 6,770, the differential against htmlsaturn 215,008 / 215,008 (the 64 undefined
    codes not compared, as before), `emu/`'s 11 tests; 1,200-frame traces of six test discs (BIOS 1.00a (U), 1.01 (J)
    for VF2: Sonic 3D Blast, Sega Rally, Street Fighter Alpha, Virtua Fighter 2, Daytona USA, Virtua Cop) byte for
    byte the build before's, and its CPU time 1-5% less in 11 of 12 interleaved ABBA pairs, 1.4% more in one: no
    loss. The blocks (`recomp/tests/translated.cpp`): the oracle's 6,770 cases through them; the 65,536 opcodes on
    4 states for 1 step and 2, 524,288 runs, against `step()` with the whole CPU and every write; 1,024 sequences on 4
    states for 16 steps, where the blocks ran 28,817 of the 65,536 steps and the interpreter the rest, and 1,546 of
    the 2,048 straight runs went whole through their block. The controls, each made from the right blocks and each
    failing the test: a block calling MOV #imm's handler for ADD #imm's code, one saying it ran a step more than it
    did, one stopping before an instruction it holds.
- **The FRT counters measure the console's cycles within 0.16% of the SH7604 tables, on both SH-2** (27-11-2026,
  #114). Measured on the console (US Model 2, SAROO 0.9, 27-11-2026, sdk/tests/frt_perf 0.2.0's page, photo in the
  local screens): the 15 cases between 0.03% and 0.16% of the tables (worst: case 7, the slave's NOPs at N, 20,032
  ticks against 19,999.9); the doubling pairs' 2N - N within 0.05% (master NOPs 19,992 against 20,000; slave NOPs
  19,991; master branches 24,996 against 25,000; slave branches 24,995; master aligned branches 25,005).
  - The N cases' surplus (15 to 32 ticks) is the counter's own start and stop and the first pass's cache misses;
    the difference 2N - N cancels it.
  - The branch target off a longword costs nothing from the cache: the branches loop with its two targets at +6 and
    +10 measured 2N - N 24,996 ticks, the same loop with them at +8 and +16 25,005, both 25,000 by the tables. So
    loops.sx's open question is settled: no fetch the tables don't count.
  - The emulator side (8f1d785, faae0f2) was already within 0.05% on the native after #172.
- **What an SH-2's access costs on the console, and the native's model of it** (27-11-2026, #117). Figures in
  cycles an access, the instruction's own state included, the master alone, through the cache-through partition
  (sdk/tests/bus_timing 0.1.0, same console, 27-11-2026; byte / word / longword):
  - High work RAM: read 8.29 / 8.33 / 8.30, write 3.60 / 3.61 / 3.60.
  - Low work RAM: read 8.36 / 8.38 / 15.50, write 6.80 / 6.84 / 14.11: a 16-bit bus, the longword is two accesses.
  - VDP1 VRAM: read 46.21 / 46.27 / 46.21, write 10.62 / 10.62 / 11.70; the frame buffer the same within 0.1.
  - VDP2 VRAM, display off: read 40.93 / 40.90 / 40.97, write 4.96 / 4.96 / 5.57.
  - Colour RAM: read 40.64 (word) / 40.69, write 4.90 (word) / 7.50.
  - Sound RAM, the 68000 off: read 49.48 / 49.36 / 49.43, write 18.54 / 18.55 / 33.80.
  - BIOS ROM: read 9.35 / 9.32 / 17.50.
  - Registers, one read each: SMPC SF 9.32 (byte), SCU VER 8.27 (longword), VDP1 EDSR 29.58 (word), VDP2 VCNT 40.59
    (word).
  - A write followed by 15 NOPs: high work RAM 2.00, low 1.93, VDP1 VRAM 2.06, frame buffer 2.06, VDP2 VRAM 2.09,
    colour RAM 2.03, sound RAM 15.37: a write lets the CPU go on while the bus finishes it, except sound RAM's.
  - Controls: a NOP 0.98 (the tables' 1); a cached read that hits 1.48 (not 1: the load's memory access and the
    next fetch share the cache, a pipeline matter the tables count apart; not modelled, #227); a cached
    read a line apart, each a miss and a line fill, 9.15; a NOP with the cache off, its fetch from high work RAM,
    6.39 in the formula: 55.12 cycles an iteration of 11 instructions and 12 states, 4.92 a fetch. The NOP's 0.98
    is the measurement's own: the N run pays the kernel's first cache misses, the 2N run doesn't, which takes 0.16
    cycles from an iteration (0.02 from an access of 8, up to 0.13 from the spaced write's one). The native, which
    charges a miss's fill, measures the same way and shows the same 0.98.
  - Both SH-2 (the victim's figure): the slave alone on high work RAM 11.51 (3.21 more than the master: the slave
    asks for the bus each access); master and slave both reading high work RAM: master 16.61, slave 17.31; both
    writing it: master 8.89; the master reading high work RAM while the slave reads low work RAM longwords 23.78,
    or VDP2 VRAM 44.53; while the slave runs NOPs from its cache 8.30, the same as alone (the control).
  - The BSC the BIOS leaves, both CPUs: BCR1 03F1 (master) and 83F1 (slave), BCR2 00FC, WCR 5555, MCR 0078 and
    0070, RTCSR 0088 and 0000, RTCOR 0036 and 0000, CCR 01. The native shows RTCSR 0008 on the master: its refresh
    timer didn't count, so the compare match flag (bit 7) was never set (#229, which made it count: 0088 since).
  - VDP2 VRAM with the display on is not a constant: 238.75 a read in bank B0 (whose cycle pattern gives the CPU
    no slot, so it waits for a blanking) and 105.87 in bank B1, where the text screen reads two slots; the writes
    were absorbed by the buffer (-8.07 and 5.62, a run's noise). The native charges the display-off figures, a
    lower bound, until the cycle patterns are modelled (#228). (29-11-2026, #228: no bank of the disc has a CPU
    timing, both reads wait for a blanking, and -8.07 is the beam's, not noise: the #228 decision below.)
  - The model (sh2.cpp's _busWaitAdd, system_bus.cpp's table):
    - A read charges its figure less the state. A write charges S less the state, and holds the bus B cycles from
      its start: an access before then waits. S is the spaced figure, except where the native, measuring as the
      console did, gave another (the first misses above): high work RAM 2.09 (2.00 measured, the native gave 1.91)
      and sound RAM 15.24 (15.37, the native gave 15.50); S for byte and word is the longword's, the only size
      spaced. B is fitted so that 8 writes in a row give the console's figure (a simulation of the two kernels,
      then the native's run): high work RAM 3.82 / 3.83 / 3.82, low 7.30 / 7.34 / 14.61, VDP1 VRAM 11.12 / 11.12 /
      12.20, VDP2 VRAM 5.37 / 5.37 / 6.07, colour RAM 5.31 / 8.00, sound RAM 19.01 / 19.02 / 34.30. Sound RAM's
      write is not buffered: with S 15.24 the CPU waits for most of it, the spaced write included.
    - A read with the cache on of the cacheable partition is taken as a hit and charges nothing: the data cache is
      #116. A write there goes to the bus all the same and is charged as a cache-through one: the cache is
      write-through (SH7604 manual 8.1).
    - A fetch with the cache off from high work RAM charges 3.92 past the state; an instruction cache miss there
      7.67 (9.15 less the hit's 1.48, measured on data). Other areas' fetches are not measured and charge nothing.
    - A slave's read pays 3.21 more. Each access waits for the other CPU's bus time of the last segment, spread
      over this CPU's accesses and at most one of the other's accesses; the slave's wait is less its 3.21, which it
      spends while the master holds the bus. On paper it gives 16.60 and 16.60 for both on high work RAM; the
      native measures 16.59 and 16.59 (console 16.61 and 17.31, 0.1% and 4.2%), 11.49 for the slave alone
      (11.51), 24.02 against the slave's low work RAM (23.78, 1.0%), 8.23 against its NOPs (8.30). Two pairs are
      off, and kept as known in the test: 50.88 against the slave's VDP2 reads (44.53, 14% high: the B-bus access
      keeps the SH-2 bus less than all its time) and 7.38 with both writing (8.89, 17% low: the write buffers'
      interplay is not in the model); #230.
    - The test (sdk/tests/bus_timing.py) checks the native against every console figure within 1% plus a tick each
      way (8 cycles over the kernel's N accesses: 0.03 for the spaced write, 1.5% of its 2.00), the pairs within
      5%; 61 cases pass, and 8 are known: the cached hit, the sweep (#116), VDP2 VRAM with the display on (4) and
      the two pairs above. --control flat (every access 1.00, the native before #117) fails every case the console
      doesn't give 1.00, and the native before #117 fails the plain run.
    - Not measured: writes to registers, the A-bus, backup RAM, the SCSP's registers, fetches outside high work
      RAM, the slave's writes alone, the SCU's DMA against the CPUs. A dry jump of an idle loop charges no bus
      time: a CPU spinning on a cache-through flag takes the bus from the other on the console, not in the native.
  - **The ten test games with the waits** (frames 900 to 3600 every 900, against the build before): eight run as
    before, their frames different from the build before's as their CPU time is (6 of the 40 the same picture);
    Sega Rally stops before its game (no video from frame 1800) and Sonic 3D Blast's CD read takes an address
    error (a black frame at 2700 and 3600). Neither the write-through charge nor the line fills alone break them,
    both together do: the CPU's overall speed, at the console's, shows a fault elsewhere in the native that the faster
    CPU hid (#232). So the model stays on the branch `issue-117-bus-waits` until #232 is fixed. The fault was the CD
    block's command registers (the next decision); with it fixed the ten games run (none stops: each shows its picture
    at 3600, 6 of the 40 frames are the build before's picture and the rest moved as the CPU's time did, and the
    frames with no video (Daytona, Touring Car and Virtua Fighter 2 at 900, Sonic 3D Blast at 1800) are the build
    before's too).
- **The CD block's CR1-CR4 are two sets of latches: what the host writes there is not what it reads** (27-11-2026,
  #232). The native kept one array for both, as htmlsaturn's bus.js does: a command's CR1-CR3, once the host had
  written them, sat where the block writes its responses, and the periodic report (once a frame, after the host has
  read the last response) overwrote them when it landed between the host's CR3 and its CR4. The CR4 write then sent
  the report as the command. A window of some 14 cycles in a frame of 449,204; with #117's waits the CPU runs at the
  console's speed and the frame's end fell in it, in both games (`--events`):
  - Sonic 3D Blast, frame 1652: its loader writes CR1, CR2, CR3 = 0 (Get Status) at master cycles 742,084,996 to
    742,085,007; the frame ends at 742,085,008 (CSCT and SCDQ: the report, PLAY at FAD 0xA7); CR4 = 0 at
    742,085,010, and the block runs `2380 4101 0100 0000`, command 0x23, and rejects it (CR1 0xFF80). The game's
    load of DUCK.BIN (its movie player, to 0x06034000) goes on from there with nothing of the file loaded, and 0.BIN
    jumps to it at frame 1771: the address error #232 reports is that garbage (a `mov.w` to 0x00240001 at
    0x06034006, where the file holds an `extu.b`), not the CD read. Without the waits the same load ends at frame
    1681 and the player runs.
  - Sega Rally, frame 1150: a Get Status of its sector loop (Get Sector Data, End Data Transfer, Delete Sector Data)
    runs as `2380 4101 0000 0000`; in its first 1,800 frames it then asks for 248 sectors (Get Sector Data) where
    the fixed native asks for 1,168, and its display goes off at 1800.
  - The sources: Mednafen's `cdb.c` (beetle-saturn, read 27-11-2026) writes the host's CR1-CR4 to `CData[]` and
    answers its reads from `Results[]`; the command is taken from `CData[]` and the periodic report writes
    `Results[]` only. SAROO's FPGA, which takes the CD block's place on the console, has at each CR address a CRn
    register the Saturn writes and a RESPn register it reads (its `tech.txt`, MCU side +0x18-0x26). The two agree.
    The console agrees (#234, next entry).
  - The fix: `cdHostCr` keeps the host's writes to 0x18-0x27, `_cdCommandRequest` takes the command from it, and the
    request is no longer put back into the response registers before it runs (the host read back its own request
    until the response came). Native only: htmlsaturn stays as it is. An access goes to a set of latches only when it
    fits in it whole: the bus doesn't align a misaligned word or longword (the SH-2's address error lets the access
    go on), and one at 0x25890027 wrote past the host's latches, as one at 0x2589003D did past the responses since
    the port. That guard is gone with #234's decode (next entry): no access reaches past a register.
  - The test, `emu/tests/cd/cr_latches.cpp` (ctest `cd_cr_latches`): a host write to CR1 is not read back (the
    "CDBLOCK" signature stays), and a periodic report between CR3 and CR4 doesn't change the command (`cdCmdCr` is
    what the host wrote, and Get Hardware Info is not rejected). Against the native before the fix both fail, the
    second with `cdCmdCr` 2180 4101 0100 0000, the report. The control, the fix reverted with the waits on
    (`build/i117_games_ab.py`, #117's branch against it with the fix): Rally has no video at 1800, 2700 and 3600 and
    Sonic 3D takes the address error and is black from 1800; with the fix both show their game at 2700 and 3600.
- **The console's CD block: two sets of latches, and its registers picked by A5-A2** (29-11-2026, #234). Asked of
  the console's own block by `sdk/tests/cr_latches` 0.1.0 on a console with SAROO: the disc found SAROO (ID 5253),
  cleared SAROO_EN in its control register (B000 -> 3000) and sent CDON, as SAROO's `cdblock_on` does, and the block
  answered with no disc in the drive. Photographed 29-11-2026. The native's answers are the same disc on
  `saturn_headless` (US BIOS 1.01a, 1500 frames), with no SAROO (the block as the BIOS leaves it):
  | row | console | native before #234 | native |
  |---|---|---|---|
  | 1: CR1 after the host writes 0x1234 | `0043`, the "CDBLOCK" it held: 2 sets | 2 sets (1 set before 1fd8da5) | 2 sets |
  | 2: #232's race (Get Hardware Info, a report between CR3 and CR4) | `0700 0002 0000 FF00`: answer | answer (reject before 1fd8da5) | answer |
  | 3: word read 0x2589001A, 0x2589001E, 0x25890026 | CR1, CR2, CR4: `=` | 0 | `=` |
  | 3: longword read 0x25890018 | `07000700`, CR1 twice: `==` | `01000000`: `=0` | `==` |
  | 3: longword write 0x25890027 (12345678), word write 0x25890025 (ABCD), each an address error | a command each (CMOK in 0 fields, Get Status's `07FF FFFF FFFF FFFF`) | none (CMOK never came) | a command each |
  - What the native does now (`SystemBus::_cdRegister`): A5-A2 pick one of sixteen 16-bit registers and A1 is not
    looked at, as SAROO's `tech.txt` says; a longword is two 16-bit cycles to the same register, upper half first
    (CS2 with A19 = 1 is a 16-bit space, `tech.txt`), so the data register gives two words, as before. A misaligned
    access reaches the register its address picks.
  - `//?` Not measured, so chosen: which half of a longword write CR1-CR4 keep (the second, the later cycle), and
    whether a longword at CR4 is one command or two (one, after the second cycle: the block's SH-1 can't have taken
    the first before the second comes; the console's write brought one answer back, which doesn't tell them apart).
    A byte access takes its lane by A0, the other lane kept, a byte write to HIRQ keeps the other lane's bits, and a
    byte at CR4 sends a command; the data register's byte is cdRegs', as before. A1's role in the 16-bit space
    (`tech.txt`: always 0) can't be seen apart from the A5-A2 decode by a word or longword at a register.
  - Seen besides, not modelled: after CDON the block held "CDBLOCK" in CR1-CR4 and sent no report in the disc's
    600-field wait for a drive status (`---`, CR1 `0043`), yet took Get Hardware Info at once. HIRQ read `0FE1`
    where the native reads `0FC1`: DCHG (bit 5) set, the drive with no disc. `//?` Whether the block sends no
    periodic report until its first command, and after a CDON only, is not asked by this disc.
  - The test, `emu/tests/cd/cr_latches.cpp` 0.3.0: the disc's rows against the console column above, and the native
    before 1fd8da5 as its control, which fails all eight. #232's third check (a misaligned longword at 0x25890027
    changes nothing) is gone: the console proved it wrong.
- **The console's CD block under CDOFF and CDON: held it reads FFFF, released it comes up in ~27 fields**
  (04-12-2026, #280). Asked of the console's own block by `sdk/tests/cd_onoff` 0.1.0 through SAROO's switch, as
  cr_latches did (SS_CTRL B000 -> 3000, CDON; no disc in the drive), photographed 04-12-2026. The native's column is
  the same disc on `saturn_headless` (US BIOS 1.01a, 2400 frames), no SAROO:
  | step | console | native before | native |
  |---|---|---|---|
  | controls: OREG31 08/09 (Table 2.2), OREG10 3F (p.40) | ok | ok | ok |
  | CDOFF: CR1-CR4 and HIRQ, at once and 1 s later | `FFFF` each | `0000` | `FFFF` |
  | CDOFF: CR1 after the host wrote 1234; Get CD Status | `FFFF`; CMOK at once (HIRQ reads FFFF), CRs `FFFF` | `0000`; no CMOK | as the console |
  | CDRES (OREG11 b6) after CDOFF / CDON | 0 / 1 | 0 / 1 | 0 / 1 |
  | CDON: CR1-CR4 and HIRQ at the disc's first look | `0000` | the signature, HIRQ `0FE1` | `0000` |
  | CDON: fields from the first look to "CDBLOCK" | 24, HIRQ `0BE1` | 0 | 24, HIRQ `0BE1` |
  | CDON: filter 0's range; the sector put; free blocks | `000000/000000`; gone; 200 | the same | the same |
  | CDON with the block on: a signature; filter 0 | none in 120 fields; kept | the same | the same |
  - What the native does now: `_cdHold` leaves every register reading `CD_HELD_READ` (FFFF) and drops writes;
    `_cdRelease` starts `CD_BOOT_FIELDS` (27) fields during which every register reads 0 and writes are dropped,
    counted by `cdPeriodic`; `_cdBootEnd` gives the constructor's registers (the signature, HIRQ 0BE1, which is what
    the console showed) and mounts the disc in the drive. The next field's periodic adds SCDQ (#234 read `0FE1` later).
  - `//?` Measured for CR1-CR4 and HIRQ only: the data register and HIRQ's mask read the same by choice. 27 fields is
    the console's time to its signature within a field or two (the disc counts from its first look, a few fields after
    CDON) with an empty drive; with a disc, and what a disc being read does through CDOFF, were not measured (SAROO
    leaves the console's drive empty). Writes while the block comes up: dropped, not asked.
  - Get Hardware Info answered `0002 0000 FF00` in CR2-CR4 before and after, where the native gives `0201 0000 0400`
    (Yabause's, which the BIOS needs to boot): #456.
  - The test, `emu/tests/smpc/commands.cpp` 0.2.3, section 17: held FFFF, 0 for 24 fields after CDON, the signature
    with HIRQ 0BE1 by 28. The control, the same test against the core of d3d71f50, fails those three.
- **Janus's start file is `janus-crt0.o`, not `crt0.o`** (27-11-2026, #191). The toolchain's picolibc (since
  43bda08) installs its own `crt0.o` in `sh2eb-elf/lib`, where an install of Janus puts its start files, and the
  README says to install Janus into the toolchain's own folder: there Janus's replaced picolibc's, and a program
  linked with `-specs=picolibc.specs` started with Janus's, which jumps to `__sys_init`. The source is
  `common/janus-crt0.sx`, so make's install and CMake's stage both name the object after it, and
  `janus-main.specs` (`janus-crt0%O%s`), `saturn.cmake`'s `LINK_DEPENDS` and `examples.py`'s port of a program's
  own specs and scripts (netlink-template, overlay) name it. `init.o` stays: nothing in the toolchain has its name.
  The check, `sdk/tests/install_collision.py`, installs the sdk and the host tools into a copy of the toolchain
  (1,445 files on Windows, 1,441 on Linux with WSL's pico toolchain): before the fix the install's 208 files wrote `sh2eb-elf/lib/crt0.o` and a program of
  picolibc alone did not link (`___master_stack` and `___sys_init` undefined, from Janus's crt0); with it none
  collides and the program's entry, 0x10000000, is in picolibc's `crt0.o`, on both. `--control crt0` puts Janus's back
  over picolibc's and fails the same way. The 205 programs of a whole build of the sdk, built before and after in
  the same source and build folders, are byte for byte the same (ELF, `.bin`, `A.BIN`, `IP.BIN`, libraries,
  objects); the 203 disc images differ only in the ISO 9660 dates of the build. The object's bytes hold no file
  name, so the source's new name changes nothing in them.
- **libmic3d splits each mesh's points between the two SH-2, and the faces stay on the master** (27-11-2026, #115, #14).
  Measured first, on the native, a scratch scene of four lit grids of 144 points and 121 faces each (484 faces):
  of the master's time a frame, the points (the transform and the vertices' colours) 43%, the faces 54%,
  render_end 3%. The choice among #115's three: a mesh's points in halves. A point's work reads only the point,
  its normal, the view matrix and the light's matrices, so the slave's half runs the same function
  (`__points_xform`) on the same values and the result is byte for byte the master's by construction. The faces
  stay on the master: the sort list, the command tables' pool and the Gouraud tables' pool are taken in face order
  and that order is the command list. Meshes handed to the slave from a queue would take them out of order; the
  transform on the slave and the faces on the master, a mesh behind, needs every mesh's state (flags, lights,
  texture list, matrices) kept until its faces are done, which `render_mesh_xform`'s API doesn't ask of a program.
  How: `render_cpus_set(RENDER_CPUS_SPLIT)` takes cpu_dual's slave entry. For each mesh the master fills the
  slave's job (`points_job_t`, with copies of the matrices) for the second half, rounded down, notifies the slave,
  works out the first half with the same function from its own job (pointing at libmic3d's matrices, no copies),
  waits on its own FRT input capture flag (on-chip, no bus traffic), and purges its lines of the slave's half
  (`cpu_cache_area_purge`, every line a range touches, #237) before the faces read them. The slave purges the job's
  lines and the program's points and normals of its half first: the SH-2's cache has no snoop function (SH7604
  hardware manual 8.5.2 and 8.5.3, p.227). `render_slave_perf_get` gives the slave's time for the last frame. The
  master's whole-cache purge on every mesh (`cpu_cache_purge()` before each transform, libyaul's e8952ad1, no
  reason given) went before the split: on the master alone nothing libmic3d reads is written by another CPU or a
  DMA it starts; the master's time a frame dropped 11 to 21% on the native on the mic3d test's discs. Results on
  the native: the 17 split twins of the mic3d test's discs leave VDP1 VRAM, VDP2 VRAM (but each disc's own times),
  CRAM and the frame byte for byte as their master-only discs; `sdk/tests/mic3d/dual.c`'s 32 steps, drawn both
  ways in counterbalanced order, have equal hashes in all 32, and the split master is faster in 32 of 32: master
  alone 13,789 us a frame, split master 11,271 us, slave 3,076 us, a speedup of 1.22. The hand-off's cost, from a
  sweep of four meshes of N points on the native, master's time split against alone: lit, 4 points +5.9%, 9
  -10.2%, 16 -13.5%, 36 -18.0%, 64 -18.7%, 144 -19.0%; unlit, 4 +3.8%, 9 +6.9%, 16 -7.0%, 36 -2.6%, 64 -9.3%. No
  bound bigger than 2 points is set: the mic3d test's meshes are 4 to 8 points and must split to be checked, and
  `render_cpus_set` changes nothing of the frame and costs nothing when it doesn't change, so a program splits only
  its big meshes, mesh by mesh. On the mic3d test's small meshes (4 to 8 points, about 600 us a frame) the master
  alone is 5 to 15% slower on the native than before the split's code, and still faster than before the purge
  went; the native moves these by 10 to 30% with where the code falls in the instruction cache, whose misses it
  charges (an always-inline copy of the points' body changed the master alone by under 2% and a split twin by 30%,
  and was left out). On the heavy scene the master alone is as before (-0.7%). What the native can't show: it emulates no data cache (#116), so a missing purge works
  there; the control, `mic3d_dual_stale` (slave.c built into the program without the job's purge), has equal lists
  there and must differ on the console. On the console (SAROO, photos of the four pages, 28-11-2026) `mic3d_dual`
  gives the native's lists: equal in 32 of 32 steps, first hash 37700DFE and fold hash 3CFD5AAC, the native's
  two, so the console's VDP1 list is the native's byte for byte (#14). The split master is faster in 32 of 32:
  master alone 17,077 us a frame (17,070 to 17,086 step by step), split master 14,066 us (14,047 to 14,074),
  slave 3,675 us (3,671 to 3,687), a speedup of 1.21. The ratio is the native's (1.22), but the native's times
  are short of the console's: 19% the master alone, 20% the split master, 16% the slave; a CPU whose data reads
  never miss is one way to be short (#116, #227), not measured. `sh2_cache`'s console run gave the area purge
  the split uses the new value (sdk/README.md). The control on the console (the same day, four pages):
  `mic3d_dual_stale` gives lists equal in 0 of 32 steps, first hash 32D4AE93 and fold hash 324F82F0, so the test
  sees a slave working from a job its cache holds stale, and the purge `mic3d_dual` keeps is what makes its lists
  equal. Its slave's time is 0 us in 15 of the 32 steps, about 3,655 us in 15 and 1,828 and 2,741 us in two (1,857
  us on average): what the slave did with the stale job is not measured. Its master's times (17,752 us alone,
  14,681 us split) are 4% over `mic3d_dual`'s: a different binary, and code placement moves these (above).
  After #136, #137 and #142 (the integration line 94cdeaa; the disc built on 8a390df) the lists are other ones:
  the native gives first hash 7AE2063A and fold hash 4B9F85C8, and the console (SAROO, photos of the four pages,
  29-11-2026) gives the same two, equal in 32 of 32 steps, so the console's VDP1 list is again the native's byte
  for byte and #14's test scene draws the same on both. The split master is faster in 32 of 32: master alone
  18,246 us a frame (18,238 to 18,257 step by step), split master 16,006 us (15,991 to 16,021), slave 4,534 us
  (4,523 to 4,552), a speedup of 1.13; the native gives 15,127, 12,719 and 3,603 us, 1.19, short of the console
  by 17% the master alone and 20.5% the split master and the slave. Against the 28-11 run the console's times
  are up 7% alone, 14% split and 23% the slave, the native's master alone 10%: which merge moved the hashes and
  the times, and why the two speedups agreed then (1.21, 1.22) and not now, is not measured. The console showed
  a blue screen before the first page; what draws it is not known (dual.c's back screen is black). Measured since:
  the next entry (#323).
- **#244 is what moved `mic3d_dual`'s split on the console; the slave's fetches from the bus pay its bus request,
  and a purge write costs 1.50** (29-11-2026, #323). A disc per side of each first-parent merge from 171b543 to
  94cdeaa, the console's page 1 (SAROO) and the native (one binary for all) beside each; us, master alone / split
  master / slave, speedup:

  | point | merge | console | | native before #323 | |
  |---|---|---|---|---|---|
  | 171b543 | base | 17,077 / 14,067 / 3,677 | 1.21 | 13,786 / 11,269 / 3,076 | 1.22 |
  | 1a03b75 | #136 | 16,573 / 13,573 / 3,682 | 1.22 | 13,776 / 11,261 / 3,074 | 1.22 |
  | 7a36a7b | #137 | 16,647 / 13,643 / 3,682 | 1.22 | 13,774 / 11,258 / 3,076 | 1.22 |
  | 0d9b6e9 | #142 | 18,024 / 14,832 / 3,828 | 1.21 | 15,136 / 12,541 / 3,176 | 1.21 |
  | b1a4cea | #244 | 18,247 / 16,006 / 4,535 | 1.14 | 15,127 / 12,719 / 3,606 | 1.19 |
  | 94cdeaa | #247 | 18,246 / 16,005 / 4,534 | 1.14 | the same | 1.19 |

  The hashes are the native's on every disc (37700DFE / 3CFD5AAC at 171b543, 7AE2063A and 9212618B at #136,
  7AE2063A / 4B9F85C8 from #137 on); 94cdeaa, b1a4cea's binary, repeats it within 1 us, as #14's 8a390df (two bytes
  apart, an assert's line numbers) did. #244 put `cpu_cache_area_purge` out of line at its cache-through address,
  so libmic3d's area purges (the slave's job, points and normals; the master's of the slave's results) fetch every
  instruction from the bus. What that costs, from bus_timing 0.2.0 on the same console (cycles an access; the
  native before this change in brackets): the master's NOPs from the cache-through partition with the cache on
  6.38 (6.40), the cache-off figure; the slave's 11.05 (6.39); a longword write to the associative purge partition
  1.50 (1.00), from the cache-through partition 6.89 (6.39); the slave's NOPs from there while the master reads high
  work RAM 18.21 (5.16); the master's reads while the slave runs those 14.26 (13.40). So the slave asks for the bus
  on a fetch as on a read: (11.05 - 6.38) * 8 cycles over the kernel's 11 fetches, 3.40 a fetch (its reads 3.21);
  and a purge write takes 0.50 past its state, the same from either partition, so it is the write and not its
  fetch. The native charges both (sh2.cpp's SH2_SLAVE_FETCH_REQUEST, SH2_PURGE_WRITE; the purge on writeLong only,
  a byte or word write there not measured; a line fill on the slave still charged as the master's, not measured).
  bus_timing passes with it (the slave's fetches under the master's reads 17.53, 3.8%, within the pairs' 5%); the
  master's reads against the slave's fetches stay 6% low, kept as known (#230). The native before fails the four
  new cases; --control flat is caught. After: the slave's step at #244 is the console's (+696 us, the console +707),
  `mic3d_dual` gives 13,788 / 11,273 / 3,083 at 171b543 (1.22, the control), 15,135 / 12,545 / 3,183 at 0d9b6e9
  (1.21), 15,127 / 12,844 / 3,879 at b1a4cea and 94cdeaa (1.18), every hash unchanged. The split master's step at
  #244 is not followed: the console +1,174 us, the native +299; the speedup 1.18 against the console's 1.14 is the
  gap left, #328 (what the master waits for on the console is not measured; two hypotheses dead, below). Also not
  followed: the console's master alone moves at #136 (-504 us) and #142 (+1,377 us) where the native's moves at
  #142 only, code placement as above. The ten test games (`build/i117_games_ab.py`, frames 900 to 3600 every 900, the
  native before against after): 31 of the 40 the same picture, 4 with no frame on either (as before), 5 moved:
  Daytona's 2700 and 3600 (before, the same picture at both, pixel for pixel; after, its attract mode goes on: another
  scene, then its ranking), Virtua Fighter 2's 2700 and 3600 (other frames of the same character intro), and X-Men
  vs. Street Fighter's 3600 (before, Ryu with #322's broken patch; after, whole). None broken.
  - **Merged into `emu-native-core` on 30-11-2026, with #227's cache contention in** (the round's coordinator): the
    purge's half cycle is #227's rule and not a charge of the write's own. The core already gave PURGE_WL 1.50 from
    the cache (the fetch three instructions after meets the purge in the cache, half the kernel's writes), so
    SH2_PURGE_WRITE is not added (it would give 2.00); what the core lacked was that owed cycle on a fetch that goes
    to the bus, which readInstr charges now, with the cache on. bus_timing 0.2.1 (the two 0.2.0s joined: #228's
    cases, then these) on the merged native, Windows and Linux: NOPS_CT 6.39, PURGE_WL 1.50, PURGE_WL_CT 6.89,
    S_NOPS_CT 11.06, S_NOPS_CT_M_HWRAM_RL 17.53 (the console 6.38, 1.50, 6.89, 11.05, 18.21); the control,
    `origin/emu-native-core` at efa86c6, gives PURGE_WL 1.50 already and fails PURGE_WL_CT 6.39, S_NOPS_CT 6.39 and
    S_NOPS_CT_M_HWRAM_RL 5.16. `//?` A load or store through the cache from code that fetches past it is charged the
    same owed cycle, not measured. `mic3d_dual`'s times on the merged tree can't be taken: the disc doesn't reach its
    end on the native since #329 (#346; the control the same). VDP1_FB_WLS fails on both, 2.25 against 2.06 (#347,
    from before the round). The ten games, efa86c6 against the round: 38 of 40 the same picture, Daytona's 2700 and
    3600 moved (its attract mode at another scene, as at #323's own run), none broken.
- **After the boot ROM's clock change the slave is off, and Janus starts it again** (27-11-2026, #238, #239).
  The SMPC manual (ST-169-R1, CKCHG352 p.30, CKCHG320 p.31) says that once the clock-change routine has been called,
  each LSI is left thus: VDP1, VDP2, SCU and SCSP at their power-on defaults; the master SH-2 resuming from the
  clock-change routine in the boot ROM; the slave SH-2 turned OFF; CD block and Work RAM kept; VRAM not kept. Janus
  started the slave in `__cpu_init`, before `user_init`, and `vdp2_tvmd_display_res_set` calls the routine whenever
  a mode's clock isn't the one in force: every 352 or 704 mode program, as every libmic3d program, ran `main` with
  the slave off on the console. The native and htmlsaturn didn't turn it off, so it didn't show. The master comes
  back from the routine with its FRT input capture interrupt on: TIER read 0x81 at `main`'s start on the native,
  where `cpu_dual_comm_mode_set` had left ICIE off; libmic3d's first hand-off hung on both emulators, its notify
  taken by `_master_ici_handler` (vector 0x64 at the slave's SINIT write, `--events`). Janus: `__cpu_dual_restart`
  after the routine starts the slave again with the entry and mode it had and sets the master's ICI again by its
  entry (`cpu_dual.c`, called from `vdp2_tvmd.c`). The native: CKCHG352 and CKCHG320 turn the slave off as SSHOFF
  does (`system_bus.cpp`); the ten test games give the same picture, pixel for pixel, at frames 900, 1800, 2700 and
  3600 (36 frames, 4 with no picture on either side); the mic3d test's slave answers no notify with the native
  fixed and Janus before #238 (0 ticks, 11 before #239), and does after it (10 ticks). The rest of the remarks
  (VDP1, VDP2, SCU and SCSP back to power-on values, VRAM not retained) stays a `//?` in the native. On the
  console (SAROO, 28-11-2026) `mic3d_dual`, a 352-mode disc (normal B, so `user_init` calls the routine) built
  after the fix, ran its 32 split steps with the slave at 3,675 us a frame and the split master faster in 32 of
  32 (above): the master's `cpu_dual_notification_wait` has no timeout, so every step it finished is a notify the
  slave answered after the clock change. Not measured on the console: the same disc before the fix (the control
  is the native's, with #239). A program that calls `bios_clock_speed_chg` itself gets the routine as it is, with
  the slave off: only `vdp2_tvmd_display_res_set` starts it again, and `bios.h` says how a program does it
  (`cpu_dual_comm_mode_set`, then its entries again). A 320-mode disc calls no clock change: the fix only moves
  where the code falls, and `field_length.py`'s 320-mode disc read one tick under the shared branch with it
  (8,422,573 against 8,422,574; the console 8,422,575), which #241 is about.
- **A write to CCR isn't in effect for the next load: Janus reads CCR back after it** (28-11-2026, #242). The SH7604
  hardware manual: a write to an on-chip module is reported done to the CPU before it lands, and a read of the same
  address waits until it has (7.11.2, pp.210-211); its own sequence that clears CE reads CCR back right after (3.2.5,
  p.57, "Dummy read"). On the console (SAROO, 28-11-2026, `sh2_cache` 0.2.0, one run and its control, photos):
  CE cleared by a byte write and X read by the next instruction gave the old value, the line the cache held (as
  0.1.0's cache-off case had); with eight NOPs between, the new value; with CCR read back between, the new value,
  and the read-back gave 00; `cpu_cache_disable` with its read-back, the new value. CE set and X read by the next
  instruction left no line (the second read new): that load didn't use the cache either. The control (its master
  writes the old value again) gave the old value in all seven new-value cases and held no line, so its old-value
  cases were open. Janus: `cpu_cache_disable` and `cpu_cache_enable` read CCR back before they return
  (`cpu_cache_ccr_sync`), and since 0.3.0 the disc judges the four CCR cases with what the console gave. Not
  measured: fewer NOPs than eight, and whether the read-back is enough after setting CE (the manual's word). The
  other CCR writers don't read it back yet (#243). The emulators model no data cache (#116), so the CCR write's
  delay doesn't show there: the case that wants the old value is open on them, as NONE and AREA_OLD are.
- **The native's SH-2 cache holds data as well as instructions; a CCR write lands one instruction late** (29-11-2026,
  #116). The SH7604 hardware manual's section 8 (pp. 213-229): 4 KB of mixed instructions and data, 4 ways of 64
  entries of 16 bytes, the pseudo-LRU of tables 8.3 and 8.4 (p. 223), write-through with no allocation on a write
  miss (8.4.2), a miss filled by four longwords with the missed one last (8.4.1), OD and ID (no replacement on a data
  or instruction miss, p. 215), TW (ways 0 and 1 the 2 KB of RAM, ways 3 then 2 replaced, bit 0 of the LRU between
  them, 8.5.4), the associative purge, the address array with CCR's W1-W0 (8.4.9) and the data array mapped way by
  way (8.4.8), TAS.B's read past the cache (8.4.4), and no snoop: each CPU's cache is its own (8.5.2). The native's
  instruction cache was kept apart from the data array until now; it is one array, `cacheData`, laid out as 8.4.8
  maps it. A reset leaves the arrays as they are (8.5.1); their power-on contents are not known (empty here). A CCR
  write lands at the end of the instruction after the one that wrote it, and a read of CCR waits for it: the
  console's `sh2_cache` 0.2.0 run (#242) gave the old value on the next instruction in both directions and the new
  one two instructions after `cpu_cache_purge`'s write; fewer than eight NOPs are not measured.
  - Checks: `emu/tests/sh2/cache.cpp`, 57 checks worked out from the manual and #242's console run: the slave's
    stale read across two CPUs (old without a purge; new after a line purge, through the cache-through mirror, and
    with CE = 0, the control), OD (and ID as its control), TW (and four-way mode as its control), the LRU's order, a
    write hit as a use, write-through and the cache-through write, TAS.B, the arrays, CP, and the four CCR cases.
    `sdk/tests/sh2_cache.py` on the native: all ten cases as the console gave them, OFF_NEXT's old value included;
    its control fails its 7 of 7. The SH-2 differential against htmlsaturn: 215,008 of 215,008.
  - `mic3d_dual` built at be84574 (the console's run, before libmic3d's #136, #137 and #142 changed the lists): lists
    equal in 32 of 32, first hash 37700DFE, fold 3CFD5AAC, the console's; `mic3d_dual_stale`: equal in 0 of 32, first
    32D4AE93, fold 324F82F0, the console's (`dual.py --console`). The native before #116 gives 32 of 32 equal on
    the stale disc and fails `--stale --console`, the control. Its slave's time is 0 in 16 of the 32 steps (the
    console 15), so `--stale` doesn't ask for a slave time. The current discs: the same hash with and without the
    cache (7AE2063A, 4B9F85C8: the lists are libmic3d's), and the stale one differs in 32 of 32.
  - The native's `mic3d_dual` times (be84574's disc): master alone 15,177 us, split master 12,690 us, slave 3,296
    us, against the console's 17,077, 14,066 and 3,675 (before #116 13,786, 11,271, 3,076): short by 11.1%, 9.8%
    and 10.3% where it was 19%, 20% and 16%. The rest is #227's to measure: a hit costs 1 state in the native and
    1.48 on the console.
  - `bus_timing.py`: the same figures but the one-access kernels', which the N run's first cache misses move (the
    #117 note): low work RAM's spaced write measured 1.81 with the data cache, so its write cost is calibrated
    again by #117's rule, 2.07 (1.94 measured, the console 1.93; 2.05 gave 1.91); colour RAM's now measures 2.03, the
    console's. The sweep measures 8.69 against 9.15 (it was 0.99): a miss costs its fill past a hit, and the hit's
    1.48 is #227's.
  - The ten test games against the native before (frames 900 to 3600 every 900): 16 the same picture, 20 different,
    4 with no picture on either side, none on one side only; the 20 are the same attract or demo at another moment
    (fade levels, demo positions, Touring Car's clock 12:00 against 12:01), none with missing or broken graphics.
- **A CCR write lands with the longwords fetched after it, not with the instructions** (04-12-2026, #422). The
  console's `ccr_way` 0.1.0 (SAROO): a tag in each way of one address array entry, way 1 selected and read back, way
  2 written to W1-W0, the entry read after none, one or two NOPs, the write at 4n and at 4n+2, the code run through
  the cache-through partition and from the cache (all hits). Through, the read saw the new way from the first longword
  fetched after the write's own; cached, only from the second (2 NOPs after a write at 4n+2); CCR read back and 16
  NOPs, the controls, gave the new way in both. The native lands a CCR write at the fetch of another longword when
  that fetch reaches the bus, at the second such fetch when they are cache hits, and after 16 instructions at most.
  It replaces "one instruction late" above, which #242's loads fit as well; it also gives sh2_cache 0.4.0's probe
  as the console did in both its discs (#243, #311), which "one instruction late" did not.
  - Checks: `emu/tests/sh2/cache.cpp` 82 checks, the console's sixteen cells among them; with the old landing (two
    steps, no fetch count) four of those fail. `sdk/tests/ccr_way.py` on the native: all sixteen as the console;
    `sh2_cache.py` passes and its control fails 7 of 7; `cache_timing.py` and `bus_timing.py` pass; the emulator's
    ctest 52 of 52.
  - //? Why a bus fetch lands it sooner than a hit (its time, most likely), a fetch that misses the cache, and a
    write with no other longword fetched after it are not measured. The console's address array words carry bits
    31-29, 3, 1 and 0 that figure 8.11 leaves out (E5000805, 6500080C, E5000807 for one tag); the native reads 0.
- **A cached access meets the instruction fetch three instructions on, and the fetch waits a cycle: the console's
  spacings decide it** (29-11-2026, #227). The SH7604 hardware manual gives the facts, not the rule: the cache answers
  one access a cycle (8.4.1, figure 8.3, pp. 216-217), an instruction fetch is a longword (BBRA's note, 6.2.3,
  p. 113), five stages (1.1, p. 2; figure 5.7, p. 101), and the tables' states grow with contention between fetch
  and data access (pp. 32, 41). The rule: a fetch that starts a longword in sequence and hits the cache, three
  instructions after one whose memory access went through the cache (a hit or a miss, the data or address array, a
  purge) or was a write with the cache on, costs a cycle; a branch target's costs nothing. The console decided it
  (`sdk/tests/cache_timing`, run 29-11-2026, the master alone, CCR 01; cycles an access from its ticks):
  | case | console | native | native before |
  | --- | --- | --- | --- |
  | cached loads, 0 / 1 / 2 / 3 NOPs after each | 1.48 / 1.99 / 1.48 / 1.98 | 1.47 / 1.98 / 1.48 / 1.98 | 0.97 / 0.98 / 0.98 / 0.98 |
  | data array loads, 0 / 1 / 2 / 3 NOPs | 1.50 / 2.00 / 1.50 / 2.00 | 1.50 / 2.00 / 1.50 / 2.00 | 1.00 each |
  | cached stores, 0 / 1 / 2 / 3 NOPs | 3.61 / 2.61 / 1.68 / 2.10 | 3.60 / 2.86 / 1.87 / 2.07 | 3.59 / 2.73 / 2.07 / 2.07 |

  The loads are the rule to a tick: half of them meet a fetch with 0 or 2 NOPs between, all of them with 1 or 3. A
  write meets it too, and #117's write figure, the spaced write's (a store and 15 NOPs, whose store meets the fetch),
  already holds that cycle: with the cache on the native charges the write its figure less the cycle and readInstr
  the cycle when the fetch is there (with the cache off the figure is kept whole, not measured). Charging both, as
  the rule's first version did (ede8280), gave the stores 3.73, 3.16, 2.57, 3.07. Stores with 1 or 2 NOPs after each
  keep the bus's pace on the console (a loop of 33 cycles, as with none), which the write model didn't carry over the
  loop's branch: #325, the next decision. Variants measured and left: the cycle absorbed by a bus wait of the two
  instructions between (loads at 0 and 1 NOPs fell to 1.22 and 1.49), and by the access's own wait (back-to-back
  writes fell to 3.47 against bus_timing's 3.60 and the holds would have to be fitted again for no case gained).
  - bus_timing: `HWRAM_CACHED_RL` 1.48 and `HWRAM_SWEEP` 9.15, the console's, out of the known list; the line fill
    calibrated again from the sweep, 7.13 (a miss's load is its fill, its state and the fetch's cycle), and low work
    RAM's spaced write by #117's rule, 2.05 (1.91 measured, the console 1.93; 2.06 and 2.07 measure 1.97).
  - `mic3d_dual` (be84574's discs): 16,021 / 13,360 / 3,482 us against the console's 17,077 / 14,066 / 3,675, short
    by 6.2%, 5.0% and 5.3% (11.1%, 9.8% and 10.3% with #116 alone), the console's hashes on both discs.
  - X-Men vs. Street Fighter's title loses part of its sprites with the rule (its VDP1 list ends at command 198 at
    frame 3620, against 489 without it), with this version and every variant tried (loads only, master only, half a
    cycle). The console pays the same cycle and runs the game whole, so the rule exposes another gap of the native:
    #326. The ten games' other changed frames with the first version were timing.
- **A write goes through the bus state controller's one-level buffer, and the master's refresh takes the external
  bus** (02-12-2026, #325; it replaces #117's "a write holds the bus B cycles from its start" and its fitted B).
  The SH7604 manual 7.11.2 (pp. 210-211): the BSC provides a single write buffer level, so a store completes for
  the CPU without waiting on the external cycle, and for reads the CPU must always wait until the operation ends.
  So a write waits only until the buffer is free, which is when the external bus starts the write in it,
  and a read or a fetch until every write has ended. 7.2.4 (p. 144) and 7.5.7 (p. 174, figure 7.25): a refresh
  requested during an access runs after it; with the BIOS's registers (MCR H'0078, RTCSR H'0088, RTCOR H'36) it takes
  six cycles every 216. The native works both from the master's registers, for both CPUs' writes.
  - **Since r6's join this is SDRAM's rule only** (the last decision of 03-12-2026, #228): outside high work RAM the
    buffer is free as the write ends, with the holds of before and no separate refresh.
  - **The holds are the console's figures, not fitted any more.** A hold is the area's 8-writes-in-a-row figure plus
    the loop frame's 4 states over 8 (0.50), less the refresh's share (210 / 216), which the bus adds back. High work
    RAM comes to 3.99 / 4.00 / 3.99: the SDRAM write's four cycles (figure 7.18, Tr Tc Trwl Tap).
  - Cycles a cached store, from `cache_timing`'s ticks (console 29-11-2026), N = 256:
    | NOPs after each | console | native | native before | native, N = 1024 |
    | --- | --- | --- | --- | --- |
    | 0 | 3.609 | 3.594 | 3.586 | 3.60-3.61 |
    | 1 | 2.605 | 2.602 | 2.859 | 2.61-2.62 |
    | 2 | 1.676 | 1.656 | 1.867 | 1.67 |
    | 3 | 2.102 | 2.074 | 2.074 | 2.09 |
    `CACHED_S1` and `CACHED_S2` pass and left the known list, which is empty; the build before fails the two
    (9.75% and 11.42%), and `--control flat` fails all 12. `bus_timing` passes, old and new. Its spaced writes moved
    a little (native before, after, console): high work RAM 2.00, 2.03, 2.00; low 1.94, 1.97, 1.93; VDP1 frame buffer
    2.06, 2.09, 2.06; colour RAM 2.06, 2.00, 2.03; sound RAM 15.44, 15.31, 15.37.
  - **#227 stays open:** its Done when asks for 1% of each figure, and at N = 256 two and three NOPs are 1.17% and
    1.30% off (they pass the test, whose tolerance is 1% and two ticks). The N = 1024 column is within 1%, the
    console's side of it not measured.
  - **Tried and dropped** (a simulation of the two discs' kernels): the buffer alone leaves two NOPs at 1.61
    (the console's 1.68); freeing the buffer later in the external cycle breaks one NOP; a start latency on an idle
    bus breaks one NOP; a longer hold without a refresh breaks zero and one NOP before two reach the console's.
  - `//?` Reads take no refresh of their own: their figures were measured with it running and keep it inside. The
    requests' phase is the system clock's multiples, not RTCNT's. Self-refresh takes nothing.
  - **The ten games** (frames 900, 1800, 2700 and 3600, 8e1ebd45's emulator against this one, 02/03-12-2026): 23
    pictures are the same and 17 differ. Each was upscaled and looked at against the open emulator issues; they are
    the same programs reached at other frames.
    - Daytona USA (1800, 2700, 3600) and its C.C.E. (2700, 3600): the cars elsewhere, "PRESS START BUTTON" in another
      phase of its blink. 3600's car textures are #365's matter on both builds.
    - Sega Rally (1800, 2700, 3600): the car and its dust elsewhere.
    - Virtua Fighter 2 (1800, 2700, 3600): the intro runs about four frames ahead at 2700. Its arm over the whole
      screen at 2688 and 2700 is the build before's 2692 and 2703 to 2705, pixel for pixel.
    - X-Men: Children of the Atom (900, 2700, 3600): the attract runs ahead, a few frames at 2640 and more by 3500.
      The black blocks at its 2640 are the game's own wipe (the stage gone at 2641, black at 2644; the build before
      is black at 2650).
    - X-Men vs. Street Fighter (1800, 2700, 3600): the build before is back in the BIOS's CD player (it returns there
      near frame 1340, from #279's and #281's SMPC rules); this one goes on into the game. Those rules weren't
      changed: only the timing moved, so these frames compare nothing.
  - **#404, why `CACHED_S3` moves with the layout:** a case's figure is the difference of two runs, each in FRT ticks
    of 8 cycles, and the tick's prescaler is not cleared by writing FRC, so where the code before lands moves each run
    by a tick. Twelve copies of the case in one disc gave 1,438 or 1,439 and 2,870 or 2,871 ticks. The first copy's N
    run gave 1,448: the N run also pays the kernel's cache misses when its lines aren't in the cache, which the 2N run
    doesn't, and that is subtracted from the figure. With N = 1024 the native gives 2.09 (console 2.102 at N = 256).
    With NOPs linked ahead of the kernels (`cache_timing.py --pad`: 4, 8, 12, 16, 32, 64, 1024, 4096, 8192, 8244
    bytes) the native gives 2.074 or 2.078 and passes all; the build before, whose model is the same for this case,
    fails it (2.070) with 32, 64 and 8192 bytes and passes with 4, 1024, 4096 and 8244.
    `//?` The console's own move with the layout isn't measured: its disc has to run with two
    layouts, so #404 stays open.
- **The 68000's address error frame stacks the full 32-bit access address; the native core and the
  differential's oracle both do now** (28-11-2026, #222). M68000UM (Motorola 1993, as Freescale serves it): the
  bus error frame saves "the address being accessed by the aborted bus cycle" (6.3.9.1, p.6-16) as two words,
  ACCESS ADDRESS HIGH and LOW (Figure 6-7, p.6-17), and an address error stacks the same (6.3.10, p.6-19); the
  address bus is A23-A1 (3.1, p.3-3). The manual says nothing of the top byte. fx68k, the 68000 rebuilt from the die's
  microcode, settles it: its address output buffer `aob` is 32 bits, the pins take `aob[23:1]`, and the bus
  error microcode puts `aob[31:16]` on the internal bus the frame is written from. So the frame keeps bits
  31-24; only the access is cut to 24 bits. //? not measured on a console's 68000.
  - The two cores disagreed with this and with each other. The native masked the address to 24 bits before
    `exception3`; htmlsaturn's EstyJs masks too, but its `ea.a > 0xffffff` is false for a negative JS int, so
    its frame kept the top byte only when the address came out negative. That is the issue's 114 printed
    cases (`75fdfa=00d94531` against `8fd94531`) and most of the 3,632.
  - The other faults, found by the same run: `EXT.W` set Dn's upper word to FFFF (the native's
    `extByteToWord` returned `int16_t`; 14 cases, the issue's 3 `EXT`). `LINK A7` pushed A7 before the
    predecrement (C++ leaves argument order unspecified, MSVC read An first; the JS reads it after; 3
    cases). A bus or address error while taking the trace exception escaped `runCode` in both cores
    instead of being taken and, failing again, halting (M68000UM 6.3.9.1 p.6-16, 6.3.10 p.6-19: only
    reset, bus error and address error halt when they fail; 15 cases, an odd SSP after `MOVE <ea>,SR`
    sets T; the issue's 3 `MOVE_2SR`). The oracle printed that escape as a bare `X:` (an `Exception23`
    has no message); it is printed as `X:Exception23_<num>` now.
  - htmlsaturn stays as it is: `export-differential.mjs` mends the two oracle faults in the copy it runs
    (the frame's address, the trace exception), each mend counting the places it changed, and the native
    core is fixed to the hardware.
  - Measured: the cases regenerated (Windows, node v24.14.0; WSL, node 18.19.1: the two files byte for byte the same).
    Against the 20-11 file, 16,547 lines differ: 16,532 in one frame long only, the old file's top byte
    00 where the address has 01-7F (15,784) or 80-FF (748: the JS address had come out positive), and 15
    the trace escape, now a double bus fault. The native: 262,144 of 262,144 on Windows (MSVC) and Linux (GCC, WSL), and the
    emulator's 14 tests pass on both. Controls: the native before the fix against the new cases, 19,424
    failures; the fixed native against the 20-11 cases, 16,550 (the 16,547 plus the 3 `LINK`, which the
    old file has as well). macOS not run; no game was run (the sound 68000 is the one that takes these).
- **The SCU DSP's ALU runs only for operation commands** (28-11-2026, #102). The SCU User's Manual (ST-097-R5,
  third version) gives an ALU field only to the operation command (Figure 4.5, p. 92, bits 29-26 under 00); in
  MVI, DMA, JMP, BTM/LPS and END those bits are other fields (Figures 4.6-4.12, pp. 120-156), and the command
  pages say they leave Z/S/C alone (every JMP "No change", pp. 142-152; LPS only LOP, p. 155; END only EX, p.
  157). The native ran the ALU on every word, as htmlsaturn's `scu.js` does, so a JMP took an ADD and a conditional
  JMP tested AC+P. MAME, Mednafen, Yabause and Kronos agree with the manual. `emu/tests/scu/alu.cpp` judges 17
  programs against results worked out from the manual (14 failed before, the three controls passed). Native
  only: htmlsaturn stays fixed, its fault is cheviman/htmlsaturn#1. Games, 3600 frames: the BIOS's DSP program
  never had a stray op move a flag; X-Men vs. Street Fighter's flipped 2,220 conditional JMPs, yet its VDP1/VDP2
  VRAM, CRAM, VDP2 registers, sound RAM and picture are the same at frames 600-4800. //? No console has run
  `jmp_z` and its control yet.
- **A sleeping SH-2's step charges the cycle its timers ran** (28-11-2026, #245). The FRT and the WDT run in SLEEP
  (SH7604 hardware manual: the on-chip peripheral modules keep running while the CPU sleeps), and `cycles` is the
  clock they run on. The native's step ran them one cycle for a sleeping CPU and returned without counting it,
  while `stepsBlock` charged the segment that cycle: the CPU's counter fell one behind the FRT and the field at
  every step a dry jump stops on, i.e. at every FRT event. Now a sleeping step adds the cycle, as an idle one
  already did. `field_length` 0.3.0's interrupt phase (the master asleep, VBLANK-IN's interrupt at the same PC
  each field, `--events=1340-1420`): before, 17 of the 80 gaps in `mc=` were 449,203 in 320 mode and 19 were
  478,659 in 352; after, all 80 are 449,204 and 478,660, 263 x 1708 and 263 x 1820. The FRT's ticks and the polled
  sums don't move (8,422,575 and 8,974,875; 8,422,574 and 8,974,876), and the README's ten frame checks give the
  same trace, `mc=` included, and the same picture as the build before; so do the ten test games over 1800 frames
  (Sonic 3D Blast has no video at 1800 on both, so no picture to compare). What still reads a sleeping CPU's
  counter is the traces, `--sci-out`'s cycles and the SCI's own timing.
- **The native SH-2's refresh timer counts, as the SH7604 manual's section 7 says** (28-11-2026, #229). RTCNT, 8
  bits, counts at the clock RTCSR's CKS2-CKS0 pick (000 off, then CLK/4 to CLK/4096, 7.2.5 p.147); the tick that
  makes it equal to RTCOR sets CMF and resets it to 0 (7.5.7 p.174), so from 0 the period is RTCOR ticks, a whole
  turn with RTCOR 0; CMF is cleared only by a 0 written after RTCSR was read with it at 1, and with CMIE the CMI is
  requested (IPRA bits 7-4, VCRWDT bits 6-0: 5.3.1, 5.3.3) and withdrawn when CMF or CMIE go to 0 before it is
  served. The BSC from BCR2 to RTCOR takes only longword writes with
  H'A55A in the upper half, and reads 0 there (7.1.4 p.133, table 7.2 p.134); a word write is not performed. A
  dry jump (runDry) stops before a match only when the match changes something (CMF still 0, or CMIE on): with the
  BIOS's master (CLK/4, RTCOR H'36, CMF set, CMIE off) a cap would end every jump within 216 cycles. Chosen where
  the manual is silent, with `//?`: a CPU write of RTCNT equal to RTCOR is no match (the manual's "RTCOR - 1"
  advice speaks of the count's), and the prescaler starts again when CKS2-CKS0 change. Not modelled: the refresh
  cycles' hold of the bus, and the CMI as a held level after it is served (#268, with the FRT's and the WDT's).
  `emu/tests/sh2/refresh.cpp` checks it against the manual (45 checks). `sdk/tests/bus_timing` on the native: the
  BSC is the console's on both CPUs (master RTCSR 0088, RTCOR 0036; slave 0000), every access figure identical to
  the build before's; the build before, the control, fails only master RTCSR (0008).
  The ten test games (frames 900 to 3600 every 900, against the build before): 36 of the 40 the same picture, pixel
  for pixel, and 4 with no video on either side (Daytona USA, Touring Car and Virtua Fighter 2 at 900, Sonic 3D
  Blast at 1800, as before). Whether any game reads RTCSR or turns CMIE on was not traced. Not run on macOS.
- **The per-line tables are read for the height the frame is drawn at** (28-11-2026, #170). The back screen and
  line color screen tables hold one entry per line of the frame, both fields' lines stored together in
  double-density interlace (ST-058-R2 Figures 7.2 and 7.4, pp.173-175). `Vdp2::configFromRegisters` read them for
  `this->height` before `render()` configured the resolution, so on the frame TVMD's VRESO or LSMD grew it the
  lines past the old height read past the tables' end (`_putPixelLayer`'s `lncl.lines[j]`, the back screen's
  `bs.lines[j]`; #168 had guarded `_lineColorSpriteLayer`'s, and that guard goes). `configFromRegisters` configures
  the resolution first, and `render()` reads a table again (`_fitLineTables`) when a cfg read before a TVMD write
  has another length. The line scroll tables and the rotation rows were already built inside `render()`, for its
  height. The headless configures the resolution at every frame's end, before it reads the registers, so the
  test discs never met the case.
  - Measured: `emu/tests/vdp2/line_tables.cpp`, 10 frames worked out by hand (224 to 240, 224 to 448 in double
    density, a TVMD write between the read and the draw; controls: two frames at 224, 240 to 224, and every first
    frame): 10 of 10; the core before fails the three that grow and passes the seven controls. The ten test discs
    (BIOS 1.00a (U) and 1.01 (J)): 37 frames of 40 (600, 1200, 2000 and 3000) the same pixel for pixel, the other
    three without video in both builds, and the ten 1200-frame traces byte for byte. Linux (WSL) the same: the tests,
    Virtua Cop's frame 2000 (352x240), Touring Car's 2000 (704x448) and Rally's trace. macOS not run.

- **The native SMPC's commands are the SMPC manual's: their times in microseconds at the clock in force, INTBACK's
  status in about 300 us, RESD set at power on, and OREG10's bit 4 a fixed 1** (28-11-2026, #276). Every command of
  ST-169-R1 was checked for its OREG31, SF, effect and time (`emu/tests/smpc/commands.cpp`, each case naming its
  page). What disagreed, and what was done:
  - The times are each command's page minimum (30, 40 and 70 us, 100 ms; p.22-46, Tables 2.1-2.3 p.12). bus.js
    kept them in SH-2 cycles at 26.8741 MHz, so in the 352 modes and on PAL they were other times. They are now
    kept in microseconds (`SMPC_TIME_*_US`) and turned into cycles at `clockHz()` when the command is issued, the
    clock before a CKCHG changes it. Whether the SMPC's own clock follows CKCHG is not stated (`//?`).
  - INTBACK's status ends about 300 us after the INTBACK command is issued, and the SMPC sends an interrupt request
    (p.17). bus.js gave it its 2000-cycle default (~75 us) because the only copy it had read the "320m" of p.12 as
    the status's time, which the games' ~0.8 INTBACK a frame ruled out; p.17 and p.36 make 320 ms the maximum of the
    whole INTBACK with its peripheral data. A peripheral batch keeps the 2000 cycles: on the console it waits for
    V-BLANK-OUT, which the native didn't until #281.
  - RESD: at power-on the setting is disabled by default (p.33, p.34) and "1: Reset disable (default)" (p.39);
    `smpcResetHab` started enabled (bus.js, a `//!wip` since 16-07-2026 for want of a way to measure the boot).
  - OREG10's bit 4 is "1B" in the manual (p.40), as bits 5 and 2; the native reported the slave there, as Mednafen
    does (Yabause keeps the 1). The manual is chosen over an emulator; a console reading of OREG10 with the slave off
    would settle it (`//?`).
  - The SMPC's register file starts at 0 (`smpc{}`): bus.js's Uint8Array did, the headless's static bus did, and a
    bus on the heap (the tests) read whatever was there. `scuRegs` and `cdRegs` have the same gap, left to their
    chips' sessions.
  - SETSMEM's page says "SMPC Interrupt Generation: Possible" (p.44); Table 2.2 gives it "Unused" (p.12) and Table
    2.4 makes it type C, whose flow has no interrupt (p.13, figure 2.3). Two places against one: no interrupt.
  - Open, each with its issue and a `//?` at the spot: SYSRES does nothing (#278); CKCHG leaves VDP1, VDP2, SCU and
    SCSP as they were and gives the NMI at the write, and what MSHON (type A) does to a master that issues it is not
    stated (#279); CDON and CDOFF don't reach the CD block (#280); the INTBACK peripheral session never ended and
    didn't wait for V-BLANK-OUT (#281). Also `//?`: commands the slave may not issue (Table 2.5, p.20) are executed,
    what the SMPC does then not being stated; SETTIME's day of the week is derived from the date, not kept.
  - Measured: `smpc_commands`, 78 checks and 4 open, passes on Windows and Linux (WSL), 25 of 25 tests each with the
    case files; macOS not run. The control, the same test on the core before: 6 fail, one or two per rule (SSHON's
    time at 352 and on PAL, RESD at power on, INTBACK's status time and its interrupt, OREG10). The ten test discs
    (`build/i117_games_ab.py`, frames 900 to 3600, `--jobs 1`): 32 of 40 frames the same pixel for pixel, 4 without
    video in both builds, and 4 differ: Daytona's 3600, Touring Car's 3600 and Virtua Fighter 2's 2700 and 3600, the
    attract mode at another point of its loop (the same screens, shifted). Both builds are deterministic (two runs
    each, byte for byte). A build with only the INTBACK status time back at 2000 cycles gives the before's four
    frames byte for byte, so the 300 us explain them; builds with only the clock conversion or only RESD and OREG10
    back give the after's.

- **The native SMPC's INTBACK peripheral session ends as ST-169-R1 says, and its batches come when the console's do**
  (02-12-2026, #281; the console's answer 04-12-2026).
  - **It ends three ways** (p.50): with all the data sent (once no peripheral data is left, the INTBACK command
    ends, p.53), at V-BLANK-IN when the time is over, and with BREAK. The native kept the session open after the
    last batch (NPE 0) and through V-BLANK-IN, so a continue after the last batch sent the stream again.
    `SystemBus::_intbackBatch` closes it with the batch that has no data left, `_intbackEnd` with BREAK or V-BLANK-IN.
  - **Collection begins at V-BLANK-OUT** (p.17, p.56). The native sent the first batch 2000 cycles after the status
    (or the command, peripherals alone) wherever in the frame it was; now a batch asked before V-BLANK-OUT waits for
    it, and one asked after it is sent at the command's latency. *Replaced on 04-12-2026 for OPE 0 by the console's
    answer below: that is p.56's collection not optimized.*
  - **SF stays busy between batches** (p.43: once the SMPC asks for an interrupt, SF switches to busy value '1'):
    the status or a batch with more to come leaves SF at 1 until the next continue or BREAK, as Janus's handler
    expects; the native cleared it with each interrupt.
  - `//?`: what the SMPC writes to SR and whether it interrupts when the time is over at V-BLANK-IN, and what an
    INTBACK issued between V-BLANK-OUT and V-BLANK-IN of another frame does, the manual doesn't say; a SAROO run
    of a probe disc would. *Answered on 04-12-2026, below: no interrupt; the INTBACK issued in the display is
    continued in the same field.*
  - Measured on Windows: `smpc_commands` 83 checks, 0 failed, 3 open (#278-#280); the control, this test on the core
    before (9212ad39), fails the five new checks. `smpc_peripherals` 37 of 37 on both. Janus's input layer
    (`sdk/samples/input`, the README's 14 cases, the pad, the Arcade Racer (`wheel`) and the 6P multitap (`tap1`,
    `tap2`) among them, one at a time) passes 14 of 14 on both builds. emu ctest 38 of 38. The games A/B (Virtua
    Cop, whose logo htmlsaturn kept the session open for, X-Men: Children of the Atom, Street Fighter Alpha and
    Daytona USA, frames 900 to 3600, `--jobs 1`): 16 of 16 the same pixel for pixel. Linux and macOS not run; no
    console run.
  - **The console's answer (04-12-2026).** `sdk/tests/intback_session` 0.1.0 (1190beea) through SAROO (BIOS on the
    console, a standard pad on port 1, port 2 empty, NTSC 320x224, the master's FRT at /128, 8 interleaved runs a
    case, run 0's figures on the screen and every run's interrupt count) issues INTBACK with IREG0 01H and IREG1 08H
    (status, then the peripherals, OPE 0) and times every interrupt and change of SF. Ticks of 128 cycles; the
    console's VCNT reads 485-511 in V-BLANK (#453), the native's 224-262, the display 0-223 on both.
    | case | console | native before (#426's 474229ea) | native after |
    |---|---|---|---|
    | status's interrupt, from COMREG | 56-57 ticks (~270 us) | 59-60 | 59-60 |
    | SR after the status | 6FH | 60H | 6FH |
    | SF from the status to the first IREG0 write | busy | busy | busy |
    | end: continue in V-BLANK; batch after it | 2992, VCNT 207 | 249, VCNT 2 | 3011, VCNT 209 |
    | end: a second continue after the last batch | nothing (2 interrupts) | nothing | nothing |
    | brk: BREAK after the status, SF falls | 6, no interrupt | 1, none | 9, none |
    | late: continue after the next V-BLANK-IN | none; SF fell at VCNT 224 | the same | the same |
    | disp: continue at display line ~109 | 1297, VCNT 206 | 25, VCNT 111 | 1332, VCNT 209 |
    | out: INTBACK at display line 16, continued | 2458, VCNT 206 | 3238, VCNT 2 (the next field) | 2492, VCNT 209 |
    | same: IREG0 01H again, bit 7 not reversed | no batch; SF fell at V-BLANK-IN | taken as a continue | no batch; SF at V-BLANK-IN |

    The three ends of p.50 hold. With OPE 0 a continue gets its batch at the optimized point (p.55-56), 931-1150 us
    before V-BLANK-IN as #426 measured for the INTBACK for the peripherals alone, wherever the continue was before
    it; the native now gives the first batch, at the command (peripherals alone) or at the continue, by one rule
    (`SystemBus::_intbackFirstBatch`, #426's code moved there). A continue is a reversal of IREG0's bit 7 against the
    INTBACK's own IREG0 (p.50). The status takes 270 us (`SMPC_TIME_INTBACK_STATUS_US`, p.17's "approximately 300
    us"), counted from the write, and leaves SR 6FH; BREAK lowers SF ~29 us later with no interrupt. The native's
    1-3 lines late (status 3 ticks, batches 19-35 ticks, BREAK 3) are the SMPC's end at the end of the CPU's segment,
    #454. `//?`: one run of eight on the screen for the times and SRs; the status alone (IREG1 PEN 0), a continue
    with OPE 1, one later than the optimized point and the next batches of a multi-batch collection are not measured
    (the native: as the INTBACK for the peripherals alone, and 2000 cycles); an INTBACK whose status came in the
    display with no continue isn't ended at that display's V-BLANK-IN.
  - Measured on Windows (MSVC Release): `smpc_commands` 118 checks, 0 failed; the control, the same test on #426's
    core (474229ea), fails the eight new or changed ones (the status's time and interrupt, its SR, BREAK's time, the
    three continues at the optimized point, the bit 7 reversal). `smpc_peripherals` 37 of 37; emu ctest 52 of 52.
    Janus's input layer (`sdk/samples/input`, 14 cases) 14 of 14 on both builds; `smem_intback`, `cart_intback`
    and `intback_drop` pass. intback_session on the native gives the table's last column. The ten games against #426's 474229ea
    (`build/i117_games_ab.py`, `--jobs 1`): 35 of 41 frames the same pixel for pixel, Virtua Cop's four among them; 6
    differ, each the same picture a few frames off, found by `--frame-hashes` on both builds: daytona 3600 (the
    before's 3594; the two first differ at frame 1758), sfa 3600 (3602; from 798), touring 900 (a black screen of
    another length; from 898), xmen 2700 (2698-2699) and 3600 (3596; from 838), and the scripted daytona-race 9000:
    from 1758 its frames are the before's shifted, so the presses of `daytona-race.json` fall on other moments of
    the menus and the race starts about 34 s earlier (lap time 0'34"10 against 0'00"00). Linux and macOS not run.

- **The native VDP2 composes the top image with its second image only, from the images it keeps at each pixel**
  (28-11-2026, #274). Checked against ST-058-R2's chapters 4 (bitmaps, transparent dots), 7 (back screen), 10-14
  (special function codes, priority, line color insertion, color calculation, shadow). Three disagreements, fixed:
  - **Color calculation is "between the top image and the second image"** (12.1, p.234). The native painted the
    screens back to front and each one with color calculation blended with whatever was already in the frame, so
    with three screens a translucent top took in the third through the second's own blend (a `//?` it carried,
    from htmlsaturn). Now `_putPixelLayer` puts each pixel among `VDP2_COMPOSE_DEPTH` (4) images kept per pixel
    from the top down (`Vdp2::_images`), and `_resolveImages` makes the frame once every screen is in: the top
    image, if its entry says so, blends with the image under it as it is, or with the line color screen where its
    screen's LNCLEN bit inserts it (p.231). The top image gives the pixel its priority, shadow bit, color offset
    (#132) and the ratio a sprite on it reads (#168), as before. `fbBeforeOffset`, the second image of a sprite
    that is the top image (#157), is now the VDP2's top image as it is, not its blend with what is under it.
  - **The extended color calculation was not done** (EXCCEN, p.236; Figure 12.3, p.237; Table 12.2, p.238). With
    the third and fourth images at hand, the second image is first mixed by Table 12.2's weights in quarters (each
    channel shifted right by 2 and multiplied, "a value that is 1/4 times the individual RGB data"), by the color
    RAM mode, the line color insertion, the enable bits of the second image's and third image's screens (LCCCEN for
    the line color screen) and the third's and fourth's formats; only in the normal TV modes and not with BOKEN
    (p.241). `//?`: color RAM mode 0's row with the line color screen and the third image both enabled reads 2:1:0
    in our copy, where modes 1 and 2 read 2:1:1; taken as written. An image that is not there (only the back screen
    under the top) is read as a palette image with its bit at 0, and the back screen as an RGB one: the table says
    neither.
  - **The special priority and special color calculation functions were not done** (11.2, pp.227-229; 12.3,
    pp.245-247; the special function codes, 10.3, pp.220-222). SFPRMD's mode 1 takes the priority number's LSB from
    the character's PR bit (a 2-word pattern name's bit 29, PNCN's N0SPR for 1-word ones, BMPNA's N0BMPR for a
    bitmap), mode 2 sets it on the dots of those characters whose color code is in SFSEL's code (SFCODE: bit k for
    the low 4 bits 2k and 2k+1); a number of 0 is transparent, so a screen whose register is 0 or 1 is drawn when
    its special priority can lift it. SFCCMD's modes 1-3 limit the top image's color calculation to the characters
    with the CC bit, to those dots, or to color data with its MSB at 1 (always for RGB). Since a pixel's place
    among the images is its own rank (the number, then Table 11.1's order, p.224), a dot's special priority can put
    it under a screen drawn after it. `//?`: what SFPRMD 3 ("selection not allowed") and modes 2 on RGB screens do
    is not in the manual: the register's number is kept, and an RGB dot is never in the code.
  Not disagreements and left as they are: the bitmap sizes, palette numbers and repetition (pp.93-111), NBG2/NBG3,
  the priority numbers and Table 11.1's order, the transparent code and its TPON bit (p.57, p.49), the normal
  shadow and BKSDEN (pp.256-259), the back screen (p.175); the ratio's arithmetic stays #169's.
  Opened: the MSB shadow (#292), the gradation calculation (#293), and the sprite as one of the images (#294):
  the VDP1 compositor still composes the sprite layer after the VDP2's frame.
  - Measured: `emu/tests/vdp2/compose.cpp`, 48 frames worked out by hand from the pages each names (bitmaps, NBG2
    and NBG3, priorities and special priority, color calculation, line color insertion, extended and special color
    calculation, transparent code, normal shadow, back screen; the ratio modes as relations, #169's arithmetic
    left out): 48 of 48 on Windows and Linux (WSL). The core before fails the 13 frames of the three fixes and
    passes the other 35; with special priority mode 1 reverted on purpose, its 3 frames fail and the 45 others
    pass. The ten test discs, frames 900, 1800, 2700 and 3600 (`build/i117_games_ab.py`, one at a time): 35 the
    same pixel for pixel, 4 without video in both builds, and Street Fighter Alpha's 3600 changes in 788 dots
    (x 119-220, y 202-214): it sets SFPRMD to 0010H (NBG2 per character) with NBG2 at 6, NBG3 at 7 and its
    sprites at 6, so the MAX gauges' characters, PR 1, rise to 7 and are drawn in front of the grey shadow ellipse
    that covered their lower edge before. macOS not run.

- **The native VDP2 does the gradation calculation** (29-11-2026, #293). ST-058-R2 12.2 (pp.238-239) and CCCTL
  (p.240): with BOKEN, BOKN's screen's dot at x is blended with its dots at x-1 and x-2, "1:1:2" in quarters of each
  channel (the extended calculation's shift right by 2), and where that screen is the top or the second image its
  shaded dot is forced to be the second image (Figure 12.4: screen C under B, and C over the back screen); the top
  image's own color calculation then shows it. Only in the normal TV modes with color RAM mode 0 (p.238). The
  screen's dots are kept at every pixel it draws (`Vdp2::_gradDots`), whether or not it ends up among the four
  images, since the dots to the right read them. Where the screen is the VDP2's top image, `fbBeforeOffset` (a
  sprite's second image, #157) holds its shaded dot too. `//?`, the manual leaves open: the line's first two dots
  and a transparent dot to the left ("correct calculation cannot be done by that boundary", p.239), where the
  nearest dot of the screen on the right is repeated; BOKEN in hi-res, the exclusive monitor or color RAM modes 1
  and 2, where nothing is shaded (EXCCEN stays ignored); the line color screen, which "cannot be inserted" with it:
  the shaded second image wins where it applies, LNCLEN is obeyed elsewhere; the sprite (BOKN 000) is not shaded,
  as it is not one of the VDP2's images (#294).
  - Measured: `emu/tests/vdp2/compose.cpp`, 6 frames more, worked out by hand from pp.238-239: Figure 12.4's three
    screens with NBG2 shaded, an RGB bitmap shaded, and the controls BOKEN 0, BOKN on NBG1 instead (its first two
    dots not compared), hi-res and color RAM mode 1 (the same frame as BOKEN 0, which pins the `//?` above). The
    core before fails the three gradation frames (40320, 17920 and 71232 of 71680 dots) and passes the controls;
    after, 54 of 54, and the emulator's 28 tests pass, on Windows and Linux (WSL). The ten test discs, frames
    900 to 3600 (`build/i117_games_ab.py`, `--jobs 1`): 40 of 40 the same pixel for pixel, so none of them shows a
    gradation at those frames. Not measured: the console, macOS.

- **The sprite is one of the VDP2's images: one rule composes it with the scroll screens** (04-12-2026, #294). The
  native composed the sprite layer in the VDP1 (`Vdp1::_composeOutput`) over the VDP2's finished frame, so a screen
  in front of a sprite blended with the VDP2's image under it and not with the sprite, which is its second image
  (ST-058-R2 12.1, p.234), and the extended color calculation (Figure 12.3, p.237, Table 12.2, p.238) never took the
  sprite in, as the top, second or third image. Now the VDP2 reads the sprite layer as the chip does, from the VDP1's
  frame buffer: `Vdp1::publishSpriteLayer` decodes the display bank's word under each screen pixel with SPCTL's type
  and color mode (chapter 9, pp.200-210) into a `Vdp2SpriteDot` (its color, the priority number its PR bits pick in
  PRISA-PRISD, the ratio its CC bits pick in CCRSA-CCRSD, its SPCCEN and SPCCCS/SPCCN condition, its RGB format, a
  sprite shadow's own darkening, or a normal or transparent shadow), the same decoding the compositor did, and
  `Vdp2::_spriteImages` puts each dot among `_images` with rank priority x 8 + 5 + 1, in front of RBG0 (order 4) at an
  equal number (Table 11.1, p.224). `_resolveImages` composes it as any screen: as the top image with its ratio,
  its second image (or the line color under SPLCEN, p.231), the extended color calculation and its color offset
  (SPCOEN/SPCOSL, the top image's, p.251); as the second image with its ratio under CCRTMD (p.235); as the second
  or third with its format and enable bit in Table 12.2. Each image carries its ratio, format and enable bit in its
  entry (`ComposeEntry::ratio`, `VDP2_COMPOSE_RGB`, `VDP2_COMPOSE_CC_BIT`), so the scroll screens and the sprite are
  read the same way. The normal and transparent shadows are no image: `_spriteShadows` halves the finished frame
  under them where the top image's SDCTL bit accepts it and the shadow's number is not under the top's, after the
  offset, as the compositor did. `machine::composeFrame` publishes the dots and renders; the VDP1 compositor,
  `Vdp1::compose`, `render` and `_mixWithVdp2` are gone. The save state's images grew a byte (STATE_VERSION 19).
  - `//?` Table 12.2 reads the second and third images' "color calculation enable bit": a sprite has SPCCEN and a
    condition per dot (p.205); a dot whose condition is not met is read as bit 0.
  - `//?` A sprite shadow's dot (MSB shadow, p.259) under another image is mixed in halved; as the top image it is
    halved after its color calculation and offset, as before. The manual orders neither.
  - `//?` The color calculation window (WCTLD) is not applied to the sprite, as the compositor never applied it.
  - `//?` The gradation of the sprite (BOKN 000, p.240) is still not done: the sprite is an image now, but its dots
    are not kept for the shading.
  - Measured: `emu/tests/vdp2/compose.cpp` gets 12 frames worked out by hand: 7 of the rule (a screen over a sprite
    blends with it; the sprite's offset not added where it is the second image; CCRTMD takes the sprite's ratio as
    the second image's; Table 12.2 with the sprite as the top image, 2:2:0, as the second image, 2:2:0 and with
    SPCCEN 0 4:0:0, and as the third image, 2:2:0) and 5 controls (the sprite under a screen without color
    calculation, the sprite in front at an equal number, its offset where it is the top image, EXCCEN off, the
    ratio changing the frame): 97 of 97 on Windows. Built with `-DCOMPOSE_BEFORE_294` against a7ac8da9's core, the 7
    fail (35,840 of 71,680 dots each, the sprite's half) and the 5 controls and the 85 frames before pass. `sprite_layer.cpp` (the sprite's offset, window and color
    calculation, #157/#159/#168) 27 of 27 on both cores (`-DSPRITE_LAYER_BEFORE_294` before); the shadows' frames of
    `compose.cpp` (#292) pass on both. `cram_mode2.cpp` now composes through the VDP2 over the back screen; its case
    with two equal 8-bit images is gone (the back screen has 5 bits a channel, p.176). ctest 52 of 52.
  - The ten test discs at 900, 1800, 2700 and 3600 and Daytona's race at 9000 (`build/i117_games_ab.py`, `--jobs 1`,
    a7ac8da9's control build before): 41 of 41 the same, so none of them blends a screen with a sprite under it at
    those frames.
  - The real program (#417): `py sdk/samples/hires/hires.py build/sdk/samples/hires` passes "hires blends", 26,880 of
    26,880 box dots blended half and half with the sprite behind them (NBG0's color calculation at 704 x 224 over
    the VDP1's 8-bit frame buffer), and all its other checks; with a7ac8da9's emulator the same discs fail it with
    22,619 of 26,880 dots off, as #417 reported.
  - Not measured: the console, Linux (the round's join runs it), macOS; a tie with RBG0 on a frame (the order is
    the constant, checked with NBG0).

- **The 2D layer turns the gradation calculation on for one screen and refuses what p.238 refuses** (29-11-2026,
  #308). `liblayer2d/gradation.h`: `gradation_set` writes BOKEN and BOKN (p.240) to Janus's register shadow, for
  NBG0 (or RBG1), NBG1, NBG2, NBG3, RBG0 or the sprite, and asserts on a hi-res or exclusive monitor mode, color
  RAM mode 1 or 2 (p.238) and the line color screen inserted (p.239), as read when it is called; `gradation_clear`
  turns BOKEN off. It is in the layer and not in Janus's `vdp2_scrn_cc.c` because the layer is where the SDK stops
  on what the hardware won't take; the register is the same. `//?`: a mode changed after the call is not caught,
  and the edge dots are the manual's open point, not the layer's.
  - Measured: `sdk/tests/gradation`, three discs worked out from `scenes.h` alone by pp.238-239 (Figure 12.4's
    screens, NBG2 shaded; the controls BOKEN 0 and NBG1 shaded instead, each also required to differ from scene
    0's frame). On the native built from this branch, 3 of 3 pass on Windows and Linux (WSL), the discs' A.BIN the
    same byte for byte on both (448 dots of scene 2 not compared: the first two of each line, where NBG1 is the
    second image and its shading reads off the line). On the native before #293, scene 0 fails in 40320 dots and
    scene 2 in 17920, and both controls give scene 0's frame. Not measured: the asserts (no disc runs a refused
    mode), the console, macOS.

- **The SCU's DMA levels, interrupt controller and timers follow its manual and Sega's SCU bulletin** (28-11-2026,
  #275). Checked against the SCU User's Manual (ST-097-R5, third version, htmlsaturn's
  `docs/SCU_Users_Manual_Third_Version_1994_Sega.md`), Sega's list of the latest SCU specifications (items 01-36,
  `docs/Sattechs.md`, "the bulletin") and Technical Bulletin #39 (06-05-1996). Where the manual and the bulletin
  disagree the bulletin wins: it is the later specification and says what it changes. Fixed in the native:
  - **The indirect table is the bulletin's** (item 25): three long words a transfer, byte number, write address,
    read address, with bit 31 of the last read address. The manual's Figure 2.8 (p. 23) is the earlier four-word
    table "with the read and write addresses reversed". The native already read it this way; now it says why.
  - **An indirect entry's byte number has 20 bits on every level** (Bulletin #39); levels 1 and 2 masked it to 12.
  - **A level with start factor 000-110 starts every time its factor occurs while its enable bit is 1** (p. 21 step
    7; the bulletin, item 21), and the start bit matters only with 111B (p. 45). Before, the level was armed only by
    a DxEN write with the start bit too, and ran once.
  - **The address update bits** (p. 21 step 7, p. 23): DxRUP and DxWUP keep in DxR/DxW where the transfer ended; in
    indirect mode DxWUP leaves DxW after the table's last entry. The native never wrote them back.
  - **The write unit is the bus's**: 16 bits on the B-bus with DxWA added after each, as the manual's VDP1 example
    (105H, 40H bytes to 32 command tables, Figure 2.10, p. 26) needs; a long word 4 bytes on elsewhere, where DxWA
    "should be set to 010B" (p. 43), and 000B effective in CS2. Before, DxWA 2 wrote words and any other value wrote
    long words DxWA apart, wherever the destination was.
  - **IST write 0 resets the interrupt** (Table 3.8, p. 59) and **IMS takes a waiting request back** (p. 57): the
    request latched while masked goes with the reset, and a request the SH-2 has not served yet is withdrawn when
    its source is masked or reset (`Sh2::withdrawInterrupt`, the queue's withdrawal the on-chip modules already
    used). Before, a masked source cleared in IST was still delivered when IMS unmasked it.
  - **Timer 1 fires at all**: its count was a `uint32_t` (the port of a JS number) and wrapped instead of going below
    0, so it fired only on an exact 0, which none of the ten games ever reached: the native's timer 1 never fired.
    The count is signed, and fires at each line only up to a line's dots less one (the bulletin, item 31: 1 to 1AAH
    in a 427-dot line, 1 to 1C6H in 455), a count equal to the line reaching 0 at the next H-Blank-IN, where it is
    not reloaded.
  Checked and already right: IMS's initial 0000BFFFH, Table 2.1's levels and vectors, IMS bit 15 for the A-bus, the
  byte number's 0 as the maximum in direct mode, timer 0's lines (the bulletin's item 30 table: T0C 0 at
  V-Blank-OUT, 1 to 263, 264 and up never, with the scheduler's V-Blank-OUT before the H-Blank-IN of the same
  cycle), T0C's 10 bits, T1S's 9 bits and its 0 as 512, T1MD's bit 8 and its enable bit for both timers. Open, with a
  `//?` at the spot: IST after the SH-2 takes an interrupt and item 07's forbidden IST write (#284), the DMA-illegal
  interrupt and the prohibited transfers (#286), timer 1 at its dot inside the line (#287), AIACK (#288).
  Measured: `emu/tests/scu/dma_levels.cpp` (17 cases), `interrupts.cpp` (9) and `timers.cpp` (12), each naming its
  page or item, pass on Windows and on Linux (WSL), with the whole ctest (27 of 27 on both, every case file
  generated). The control: 26 rules reverted one at a time in a copy of the source, each failing its own cases
  (10 of the DMA, 7 of the interrupts, 9 of the timers). The tests were first drafted by the local worker; its
  check turned up the unsigned timer 1 count, which every draft failed on.
  The ten test games (frames 900 to 3600 every 900, `--jobs 1`, against the build before): 26 the same picture,
  10 different, 4 with no video on either side (Daytona USA, Touring Car and Virtua Fighter 2 at 900, Sonic 3D
  Blast at 1800, as before). The build before against itself gives the same picture in all eight of the differing
  frames it was run on, so the native is deterministic and the ten are this change. A copy of the counters on the
  ten games (to frame 3600): no game starts a level by an event factor, writes the B-bus with DxWA other than 001B
  or anything else with one other than 010B, or makes an indirect entry longer than 4 Kbytes on level 1 or 2; Street
  Fighter Alpha updates a write address 5 times; timer 1 now fires in Street Fighter Alpha (2,911 times) and X-Men
  vs. Street Fighter (1,350) and changes none of their 8 frames; and every game masks or resets sources whose
  request was waiting (Daytona USA 818 IMS and 949 IST, Virtua Fighter 2 806 and 2,930). Without the withdrawal of a
  waiting request Daytona USA (1800, 2700, 3600), Sega Rally (1800, 2700, 3600) and X-Men (2700, 3600) are the build
  before's picture; Virtua Fighter 2 (2700, 3600) is it only without the IST reset of the latched request too. The
  ten pictures are the same scenes a few frames apart (an attract demo, a character select turning, a rally car's
  dust), each healthy on both sides. Not run on macOS.
  Merged with #276 (29-11-2026), X-Men vs. Street Fighter's attract draws Ryu with tiles missing (frames 3560-3640),
  and the IST reset of the latched request is the rule that changes it. It is not a request the console gives:
  without the rule the native delivers a stale DMA0 end at frame 737, after the game reset IST to 0 (F545) and
  unmasked DMA0 with IST bit 11 at 0. That one interrupt is the run's only difference (the same DMAs at the same
  frames; every memory the same at F1800), and the same broken picture comes without the rule too, with INTBACK's
  status at 150 or 180 us instead of 300 (with the rule: 265 to 315 us; both: 450). A timing window, #322.

- **The SH-2 taking an SCU interrupt clears its IST bit; a write to IST loses rises on the console, not yet on the
  native** (04-12-2026, #284). Measured on the console with `sdk/tests/scu_ist` 0.1.0 (Sebas's photo, SAROO,
  4 runs a case), against the native before the change:
  - **Timer 0 unmasked, taken on the SH-2's own vector**: IST bit 3 reads 0 at the handler's first read and after
    it returns, in 4 of 4 runs, whether the handler writes IST or not, and the handler runs once (no request held
    while the bit is 1). The native read 1 and 1 when the handler did not write it. The manual says only what a
    write does (Table 3.8, p. 59); the console says the acknowledge is what clears it, which is how a program that
    obeys the bulletin's item 07 is left clean.
  - **Timer 0 masked**: the bit rises to 1 (4 of 4) and 1s written keep it (4 of 4, Table 3.8's control); unmasked,
    it is taken once and reads 0 at the handler and after (the native read 1 and 1).
  - **Rule in the native**: `Bus::externalInterruptTaken`, called by the SH-2 when it takes an external interrupt's
    vector; the SCU clears the bit of the source with that vector, for the master SH-2 only. `//?` Only timer 0 was
    measured; every SCU source is cleared the same way, the acknowledge being the SCU's for the vector it gives. The
    A-bus ones also have AIACK (p. 61, #288).
  - **Item 07 is real**: masked H-Blank-IN reset and polled, with 1s written to IST between the reads, rose a line
    late in 87 of 1024 trials (most 103 ticks of 32 cycles, a line being 53); with reads only, 0 of 1024 (most 51).
    The native loses none: the window around a write is not measured, so it is not modelled (#457).
  Measured on Windows: `emu/tests/scu/interrupts.cpp`'s `acknowledge_clears_ist` (the SH-2 run on NOPs; its control,
  the request held by SR, keeps the bit at 1) passes, and fails both ways with the call taken out; the SCU's
  interrupts, timers and DMA levels and the SH-2's exceptions, IRQ level and IRQ hold tests pass. `scu_ist` on the
  native now gives the console's screen, `ist@ent` 00000017 included, but for the race row (#457). The ten test
  games (frames 1800 and 3600, Daytona's race at 9000, `--jobs 2`) against the same tree with the call taken out:
  21 of 21 the same picture. Not run on Linux or macOS.

- **The SCU's DMA refuses a direct transfer with work RAM-L at either end, or with both ends on one bus, with the
  DMA-illegal interrupt** (04-12-2026, 06-12-2026, 08-12-2026, #286). The manual only says the interrupt is raised for a DMA
  whose parameters it cannot carry out (p. 33); the console says which. `sdk/tests/scu_dma_illegal` on
  Sebas's console (0.1.0 on 04-12-2026, 0.2.0 on 06-12-2026, photos), direct transfers of 64 bytes on level 2:
  - refused (the illegal interrupt, no end interrupt, the destination kept all 16 long words): work RAM-H to work
    RAM-H (both discs), VDP1 VRAM to VDP2 VRAM, work RAM-L to VDP2 VRAM, VDP1 VRAM to work RAM-L. 24 to 26 FRT ticks
    of 8 cycles from DxGO to the handler.
  - made (the end interrupt, all 16 copied): work RAM-H to VDP2 VRAM, VDP1 VRAM to work RAM-H, VDP2 VRAM to work
    RAM-H (the bulletin's item 02 prohibits that read; the console did it), and DxRA 0 from work RAM-H, which wrote
    the first long word 16 times (item 16 allows DxRA 0 only in the A-bus I/O area). 31 to 37 ticks.
  The native refuses those when the engine gets to them (`_scuDmaIllegal`): work RAM-L at either end, both ends in
  work RAM-H, both ends on the B-bus. The B-bus is one pair measured, taken for the whole bus because the two
  one-bus pairs measured, one on each bus, were both refused; A-bus to A-bus and the CPU bus's other areas are made
  as asked. `emu/tests/scu/dma_levels.cpp` has every measured pair, refused and made, with the disc's addresses; the
  three refused pairs 0.2.0 added fail against the rule before it (work RAM-H alone). Its cases that copied work
  RAM-H to work RAM-H to test something else (counts, update bits, start factors) read from VDP1 VRAM now, and so do
  `dma_timing.cpp`'s into work RAM-H and `interrupts.cpp`'s (the native's time counts the writes alone, so each case
  means what it did).
  **An indirect entry with a pair the direct rule refuses holds the engine and the master** (0.3.0, 06-12-2026). The
  bulletin's item 24 says indirect mode raises no illegal interrupt; on the console an indirect work RAM-L to VDP2
  VRAM (lwr-in) raised none and never let the CPU out of its wait: the back colour the CPU writes stayed on the one it
  wrote before DxGO, while the same disc's time-out control (c-to: a start factor that never comes) timed out, was
  freed by a probe on level 0 and went on. The indirect work RAM-H to work RAM-H never came back on 0.1.0 or 0.2.0.
  Made, indirect: work RAM-H to VDP2 VRAM (c-in), VDP2 VRAM to work RAM-H (v2r-in), and the A-bus written, direct and
  indirect (abw-d, abw-in, item 01: ended at 104 ticks, what was written is not read back). The native: such an entry
  writes nothing and raises nothing, the level stays in operation (DSTA), what waits behind it never begins, and the
  master SH-2 stops for good, as on a TAS.B the console hangs on (#164) (`_scuDmaHold`, `dma_timing.cpp`'s
  `indirect_refused_entry_holds` beside a made control; it fails with the hold taken out). The state is version 30.
  `dma_levels.cpp`'s and `dma_timing.cpp`'s indirect cases that went work RAM-H to work RAM-H read from VDP1 VRAM now.
  **The indirect work RAM-H to work RAM-H is the same hold** (0.4.0, 08-12-2026): every case before it gave 0.3.0's
  answer again, and i-in stopped on the colour written before DxGO (magenta), not on the one a handler called without
  end writes (teal) nor the time-out's: the CPU held, no interrupt. `dma_timing.cpp`'s `indirect_wramh_to_wramh_holds`
  has it. The indirect VDP1 to VDP2 and work RAM-L written were not run (0.4.0's A and B); the native holds them by
  the direct rule, which the two measured indirect holds followed.
  Not measured: whether the slave SH-2 and the master's cache hits go on (an SCU that keeps the CPU bus would stop
  external accesses only), whether the hold ever ends, whether entries before a held one are made: #575, with the two
  indirect pairs not run and when the illegal interrupt rises.
  Not measured either: when the illegal interrupt rises (here when the engine gets to the transfer) and whether the
  update bits write DxR and DxW then (here they don't). The console's ticks to a legal end (29-37) are near twice the
  native's (17-20), interrupt dispatch included, and the A-bus writes' 104 against the native's 17: data for the DMA's
  time (#326), not used here. IST read 0004 (0.1.0, 0.4.0) and 0084 (0.2.0, 0.3.0) after each case, the bits a handler
  took not standing; the native reads 0084 since #284's rule (it read 0287 before): the one bit apart, 7, is the
  SMPC's, which the console itself showed on some runs and not on others, not the DMA's. 0.4.0 on the native gives the
  console's screen in every other column, the colour and the last row (case 13 i-in: run) included.

- **The native SCSP's slots, timers and MIDI follow ST-077-R2** (28-11-2026, #277). Checked part by part against the
  manual, and where they parted, the manual's rule:
  - **Decay 1 hands over to decay 2 when the level's top 5 bits match DL** (p. 43), not when they reach it: a decay
    1 that LPSLNK starts already past DL goes on to 3FFH and stays in decay 1 (p. 45, Figure 4.17). The console's
    envelope runs (#202) start decay 1 at 000H, where the two readings agree.
  - **The ALFO waves start at 0 (-0 dB)** and the sawtooth climbs (p. 78, Table 4.22, read from the PDF's drawing):
    the three were upside down, starting at FFH. **The PLFO square spans 7FH-80H** like the other waves (Table
    4.23): it stopped a quarter short. **The LFO's output is 8 bits** (ALFO[7:0], PLFO[7:0], p. 78), and the
    triangle's top is 7FH (it reached 80H positive).
  - **LFOF counts whole samples a step**: each of Table 4.21's 32 frequencies is 44,100 / 256 / j Hz for a whole j
    (1, 2, 3, 4, 6 ... 1020), so the LFO steps through its 256 positions one every j samples. The rounded 10.10 step
    it had put LFOF 02H at 0.210 Hz against the table's 0.23. //? The circuit isn't described, only the table.
  - **LFORE holds the LFO at its start** while it is 1 and lets it run from there (p. 77); before, it left the count
    where it was, stepped it back a fraction each sample and skipped the rest of $12. **The LFO runs whatever ALFOS
    and PLFOS are, and while the slot is off** (only LFORE stops it, p. 76-77). **The noise wave (ALFOWS or PLFOWS 3)
    is the slot's noise oscillator**, which LFORE and LFOF don't reach (p. 37, Figure 4.9), the same one SSCTL 01B
    plays; it was a table the LFO's rate and reset walked. //? Whether a key on restarts the LFO isn't in the manual.
  - **FM reads the stack generation Table 4.16 names** (p. 65): MDXSL/MDYSL 1CH-3BH the modulator's latest output,
    the rest the one before. The generation bit was dropped and every read took the older one. Which sample "latest"
    is on the chip for a modulator just before the carrier is #290. **The FM shift keeps 10 valid address bits**:
    past 1K words it goes back to 0 (p. 68), as the C remainder (sign kept; //? the bit form isn't given).
  - **SSCTL 10B is a slot whose data is 0** (p. 37, Table 4.12): its envelope runs and it ends like any slot; before,
    the slot was skipped whole. **SBCTL inverts the memory's data only** (p. 36, "source wave form data"), not the
    noise nor the zeros (//? the manual names only the memory's).
  - **MIDI-OUT sends from its 4-byte FIFO at 31.25 Kbps** (p. 89-92): MOEMP is 0 until the bytes are out, MOFULL 1
    with four in, and SCIPD/MCIPD bit 9 is raised when the FIFO becomes empty and cancelled when MOBUF is written
    (p. 98, Table 4.38). A written byte used to be out at once. //? Ten bits a byte is MIDI's framing, not the
    manual's. MIDI-IN stays empty: the Saturn has no connector (p. 89).
  - **Only a write that reaches TIMx's byte sets the timer's count** (p. 94); a byte written to TxCTL alone reloaded
    it.
  - Kept, and checked as they are: KRS on every rate (the console's release measurement applied to decay 1, decay 2
    and the attack), EGHOLD, LPSLNK's three cases, ALFOS's and PLFOS's depths (Table 4.24: the PLFO's at FNS 0
    match the table's downward deviation, //? its "±" can't hold both ways for a linear step), the sources and
    SBCTL, TL's bits (Table 4.18), DISDL/DIPAN and EFSDL/EFPAN (Tables 4.27-4.31), the timers' rates and periods,
    the interrupt bits, SCIRE/MCIRE, bit 5, SCILV's levels and the SCU's Sound Request.
  - Left as issues: the timers count from the count after the TIMx write and bit 10 comes once a segment, both
    waiting for the 68000 at sample grain (#289); which sample FM's "latest" reads (#290); write-only bits read back
    what was written, where p. 35 says 0 (#291). #174 (interpolation) and #221 stay their own.
  - Measured: `emu/tests/scsp/slots.cpp` (40 cases) and `timers.cpp` (10), each naming its page, pass on Windows and
    Linux (WSL), with the rest of the emulator's ctest (19 of 19). The controls: 39 rules reverted one at a time in
    the source, and each time the cases checking that rule fail (three first passed and were made to fail: the
    PCM8B control now flips the sign bit, as the 16-bit stack hid an unsigned read; TL's drops bit 7; the timer's
    first request is held to the one late count #289 names). The SDK's sound tests (`sound_pcm`, `sound_stream`,
    `sound_console`) and `scsp_envelope` pass before and after. The ten test games (frames 900 to 3600 every 900,
    `--jobs 1`): 36 of 40 the same picture, pixel for pixel, the other 4 with no video on either side (Daytona USA,
    Touring Car and Virtua Fighter 2 at 900, Sonic 3D Blast at 1800, as before); the audio is not part of that
    comparison.

- **gamemath's vec3 length and unit vector are worked out on the vector scaled into [16, 32)** (28-11-2026,
  #136). `fix16_vec3_normalize`, `fix16_vec3_normalized` and `fix16_vec3_length` scale a copy of the vector by a
  power of two until its largest component is in [16.0, 32.0), take its squared length there with
  `fix16_vec3_sqr_length` (under 3072, inside fix16 and inside the 48 bits mac.l keeps if SR's S bit saturates)
  and its root with `fix16_sqrt`, and make each scaled component times 2^48 / length, one DIVU division whose
  quotient is in (2^26.2, 2^28], rounded to the nearest step. libyaul's took the squared length of the vector
  itself, which overflows fix16 from a length of 181 on, and `fix16_sqrt` of it, which was exact only under 2^30
  (16384.0, a length of 128: modelled on its loop and measured, 160.15 for 173.2) until #301 made it exact for
  every fix16 (29-11-2026); and its 1.0 / length kept 16
  bits minus the length's integer bits, so even (30, 40, 0) came out 21.6 steps short. Measured on the native
  emulator (`sdk/tests/fix16_vec3.py`, 21 vectors from one step to the components +-32768): every component
  within 0.48 steps of the float unit vector and every length within one part in 2^19 of the float one, where
  libyaul's code failed 20 of the 21 (all but the zero vector). A length past fix16's largest (components near
  +-32768) gives that largest. The test runs on the emulator, not the PC as #136 first asked, because the three
  are the SH-2's own code (dmuls.l, mac.l, xtrct, the DIVU's registers) and a PC build would replace exactly that.
  `fix16_vec3_sqr_length` keeps its range (a length under 181), now documented. With `sdk/tests/mic3d/scene.h`'s
  camera looking at the origin again (223.6 away), the 26 mic3d commands of the SDK README pass on the native
  emulator; libyaul's code with that target fails `mic3d_f1` (50 failed checks), the control.
- **The C++ `start_normalization` / `end_normalization` pair stays, as the two halves of #136's unit vector**
  (29-11-2026, #304). The pair exists so a program works while the DIVU divides: a 64 / 32 division ends 39 cycles
  after DVDNTL is written, the CPU runs meanwhile what does not access the DIVU, and a read of the quotient is held
  until it ends (SH7604 Hardware Manual, 10.3.1, p.292; 10.4.1, p.293). Nothing in the tree calls it, but removing it
  would drop the only way to overlap that division, so it gets #136's method instead of libyaul's 1.0 / `length()`
  (a reciprocal of 16 bits minus the length's integer bits: 2 steps at 30000). `fix16_vec3_normalize` is split at
  the DIVU into `fix16_vec3_normalize_start` (scales the vector in place into [16, 32), its length, and writes the
  division of 2^48 by it) and `fix16_vec3_normalize_end` (reads the quotient, multiplies the scaled components),
  and the C++ pair calls them, so the method is written once. `start_normalization` is no longer `const`: the end
  needs the scaled components, the start can't pass them anywhere else (the DIVU keeps only the divisor, quotient
  and remainder, Table 10.2, p.294), and working the scale out again in the end would cost more than the 39 cycles
  the pair saves (the SH-2 shifts only by 1, 2, 8 and 16, Table 2.15, p.38, so a component's shift by the scale is a
  loop or a libgcc call; reasoned from the instruction set, not measured). Between
  the halves the vector holds that scaled copy, and nothing may use the DIVU. The zero vector starts no division
  and stays zero; any other leaves the start with its largest component at 16.0 or more, so the end tells them apart
  by the vector alone.
- **gamemath's cross product is exact, rounded once to the nearest step, and saturates at fix16's ends** (30-11-2026,
  #338). `fix16_vec3_cross` takes each component as the exact 64-bit difference of two dmuls.l products (#303's
  method for `fix16_vec3_cross_mag`, in units of 2^-32 and under 2^63), adds half a step (less one unit when it is
  negative) and keeps bits 16-47 with xtrct. A half step goes away from zero, not up, so v1 x v0 is -(v0 x v1) to
  the step. A component past fix16 is its largest or its most negative value, keeping its sign, as #136's lengths
  saturate; libyaul's `fix16_mul(a, d) - fix16_mul(b, c)` cut each product down to its step, so a component was up
  to a step off either way, and one past fix16 wrapped to the other sign. The result must not be an operand, as the
  `__restrict` says: libyaul's code as GCC built it wrote `result->x` before reading `v0->x` and `v1->x`, so a shared
  result never worked. The range check is an add and an unsigned compare: a `>> 15` of the high word was a libgcc
  call (the SH-2 shifts only by 1, 2, 8 and 16). Measured on the native emulator (`sdk/tests/fix16_vec3_cross.py`,
  34 pairs): every component exact; libyaul's code, compiled into the same disc as the control, passes the 8 pairs
  of whole steps and misses 19 of the 34 (one step on the parts of a step and the ties, a wrap past fix16). The cost,
  through a pointer, with an empty call's 16.4 cycles taken out: 132.4 cycles a call against libyaul's 68.2, every
  pass the same either order (not measured on the console). The look-at's crosses change by up to a step, and on
  the scene the mic3d discs draw that moves nothing: the README's 41 `mic3d.py` and 2 `gst_wait.py` commands pass
  before and after, with VDP1 VRAM and the frame the same byte for byte on all of them (and on `dual.py`'s two, which
  hang before and after on #346).
- **janus.h compiles in C++20 as in C++17, and a test reads its headers' warnings with -Wsystem-headers**
  (30-11-2026, #339). `fix16_mat33_t`'s nine-value constructor initializes `row` with braces: `row({...})` was
  ill-formed in C++17 (GCC took it with "list-initializer for non-class type must not be parenthesized") and C++20's
  aggregate initialization from parentheses (P0960) gave the whole list to `row[0]`, so no C++20 program could include
  janus.h. No other header had the pattern: a file holding only `#include <janus.h>` builds under both standards with
  a program's flags. Janus's headers reach a program from an `-isystem` folder, where GCC keeps their warnings to
  itself (the old constructor's C++17 warning showed only with `-Wsystem-headers`), so `sdk/tests/fix16_mat33_cxx.py`
  builds its two discs (`-std=c++20`, and the SDK's `-std=c++17`) with `-Wsystem-headers` and fails on any warning
  from gamemath, from the test, or from a place no issue names; the three left, `__noreturn` placed where C++'s
  `[[noreturn]]` does not go in `arp.h` and `bios.h`, are #353, the same under both standards. Measured on the native
  emulator: both discs put each of the nine values in its place (built at run time, at compile time and by
  `from_double`); the controls, the old form in a struct of the test's, fail to build (C++20 "could not convert",
  C++17 with `-Werror` on the warning), and the old header itself fails the test (the C++20 disc does not build, the
  C++17 one warns from `fix16_mat33.h:220`). The SDK still builds C++ with `-std=c++17`. The three-row constructor,
  declared and never defined, is #354.
- **With the display off the VDP2's frame is black, at the size TVMD's other bits give** (29-11-2026, #249). DISP 0
  suppresses the picture on the TV screen (ST-058-R2 p.267) and does not say what goes out instead; BDCLMD picks
  black or the back screen for the border area (p.15, Figure 2.2; p.267), which lies inside the vertical display
  period, and with DISP 0 TVSTAT's VBLANK always reads 1 (p.21): no display period, so no border to colour, and
  the blanking's black over the whole frame whatever BDCLMD and the back screen hold. That is a reading, not a
  measurement (`//?` at `VDP2_BLANKING_RGB` in `emu/src/vdp2/vdp2.cpp`); the other reading, the whole screen as
  border coloured by BDCLMD, is the console's to settle with `sdk/tests/dispoff`. `Vdp2::configFromRegisters`
  no longer returns null: with DISP 0 it gives a config with `displayOff`, the back screen black and no screens,
  `render()` draws it as any frame and hides the sprite layer (`spriteShown` 0), so `saturn_headless --png`
  writes that frame with exit 0 where it printed `FAIL no video configured` (htmlsaturn's `sdk/tests/frame.mjs`
  still does).
  - Measured: `emu/tests/vdp2/display_off.cpp`, 5 frames from registers (DISP 0 under BDCLMD 0 and 1 over a red
    back screen, a green NBG0 and a blue sprite; DISP 0 at 352x240; controls: the scene with DISP 1 under BDCLMD 0
    and 1): 5 of 5, and the other VDP2 tests unchanged. `sdk/tests/dispoff` on the native: frames 900 (green
    control), 1150 (DISP 0, BDCLMD 1), 1450 (blue control), 1750 (DISP 0, BDCLMD 0) give green, black, blue and
    black, 320x224, exit 0; the core before gives `FAIL no video` and exit 1 at 1150 and 1750. The ten test
    games (frames 900 to 3600 every 900, against 94cdeaa): 36 of 40 the same picture, pixel for pixel; the 4
    that had no video (Daytona USA, Touring Car and Virtua Fighter 2 at 900, Sonic 3D Blast at 1800) now write
    an all-black frame at their TVMD's size (352x224, 704x448, 704x448, 320x224) with exit 0. Linux (WSL): the
    emulator's 18 tests, `dispoff.bin` byte for byte as Windows', and the disc's four frames the same PNGs.
    macOS not run.
- **The CPU's access to VDP2 VRAM with the display on waits for a CPU timing of its bank, or for a blanking**
  (29-11-2026, #228; the buffer's depth and the window were fitted again on 03-12-2026, at the end of this file).
  ST-058-R2 3.3: while the screen is displayed the VDP2 reads VRAM in a cycle of 8 timings (4 in
  hi-res), the cycle pattern registers giving each bank's timings their access (p. 31), and the CPU's access "only in
  [the selected] timing", a read holding the CPU meanwhile, a write not while it fits in the buffer (pp. 35-36). The
  native (`SystemBus::slotWait`, `_vdp2VramOpen`): with the display off or in the V blank nothing is added; in a
  displayed line the access waits for its bank's next CPU timing (Vdp2::_readPatternsCycle's, #130), taken at once
  if the request falls in one, or, with none, for the CPU's window at the line's end; writes through a 2-word
  buffer (p. 36's "two word"), each word written when the bank lets it, the CPU held only when the buffer is full,
  a read waiting for the buffer to empty.
  - **The console's figures are one behaviour, not two.** sdk/tests/bus_timing 0.1.0 leaves no bank a CPU timing
    (the registers: CYCA0-CYCB0 all 0xF, CYCB1 0xFFF7 0xFFF3, NBG3's character and pattern name reads in T3 and T7),
    so #117's reading of B1's 105.87 as "two slots" is dead: B0 (238.75) and B1 (105.87) both wait for a blanking,
    and differ by where the beam stands as each N and 2N run starts and ends (each run is under two fields; the
    figure is their difference). -8.07 is not a run's noise: the N run filled the buffer and waited for the V blank,
    the 2N run went inside it. 5.62: both runs inside a V blank.
  - **Fitted**: `VDP2_CPU_HBLANK_WINDOW`, 265 cycles at the end of each displayed line (the native's HBLANK is the
    last 342). Disc 0.1.0 run on the native with the window from 250 to 340 cycles by 10 and 0 to 2 V blank lines
    closed at either end (90 runs), then 255 to 275 by 1: only 260 to 271 with the whole V blank open give the
    four (238.9, -8.2, 106.0, 5.60); every other setting misses a read by more than 1% (1.1% to 79%). 265 is the
    middle.
    The buffer's depth can't be told from these runs (2 and 4 words gave the same figures), nor a timing's length
    (4 cycles, a dot, `//?`): no case had a CPU timing.
  - **The figure moves by steps with the beam**: moving the native's beam origin by 100 cycles at a time moved the
    write figure by 0.69-0.72 and the B1 read by 1.36-1.37, by whole steps. So `bus_timing.py` gives these four
    cases a line each way (1708 cycles over the 2048 accesses, 0.83) on top of the 1%.
  - Measured (Windows, MSVC, BIOS 1.00a (U)): bus_timing.py 0.2.0 passes, ON_RL 238.95 (console 238.75), ON_WL -8.23
    (-8.07), B1_RL 105.95 (105.87), B1_WL 5.61 (5.62); the new case, B0 with every timing the CPU's (CYCB0 0xEEEE
    0xEEEE), 41.00 and 5.61, the display-off figures (40.97 and 5.57), which is what the manual makes it: the
    console's run of disc 0.2.0 is open on #228. The control, the native before (94cdeaa), fails ON_RL (40.97),
    ON_WL (5.61) and B1_RL (41.00); `--control flat` is still caught. emu/'s tests 17 of 17 on Windows and on Linux
    (WSL).
  - **The ten test games** (frames 900 to 3600 every 900, against 94cdeaa): 20 of the 40 the same picture, 16
    different, 4 with no video on either side (Daytona USA, Touring Car and Virtua Fighter 2 at 900, Sonic 3D
    Blast at 1800, as before). A counter of the accesses that waited (a build of the same tree with a counter,
    not committed) explains each one: every changed frame comes after waits (Sonic 3D Blast's intro movie, 3.8
    million waited writes by 3600, is behind where it was; X-Men at 3600 caught in the wipe from its title to the
    demo, which plays at 3640 and 3700; X-Men vs. Street Fighter's intro at another moment), and the frames with
    no wait before them are kept (Virtua Fighter 2's three with video; X-Men at 900). Some games wait and keep
    their frames (Touring Car, 1,355 waits during the boot; Virtua Cop, 17,795 waited reads by 3600): their loops
    have the time. Every game shows its picture at 3600. Not run on macOS; not measured: speed, the SCU's DMA and
    the VDP1 against these accesses, the other SH-2 held by them (#230), bus_timing.py on Linux.

- **An alert raised again at the same PC with the same fields is counted without formatting it** (29-11-2026,
  #219). A program in an exception loop raises one alert tens of millions of times: cJSON's `misc_tests` built with
  #196's SDK (4bb7b41, default stack) takes an instruction fetch address error at 0xCCCCCCCD 121,302,674 times in
  3,000 frames. `Sh2::_addressError` and `Sh2::_illegal` formatted the alert's head with `snprintf` and `_warn`
  built its fold key (#196, head and PC) as a `std::string` each time, only to find it folded and count it.
  `Sh2::warnLast` keeps the last alert's format, the values its head is made of, its PC and its entry in
  `warnFolded`; an alert equal in all of them is counted in that entry at once, which is what `_warn` would have
  done after formatting. Nothing of the CPU changes: the exception, its cycles and its bus accesses are the same
  code as before, only the text of an alert already written is not written again.
  - Profile (a sampling profiler on the Windows Release build, StackWalk64 on the emulator's thread, 3,000 frames,
    US BIOS 1.00a): before, `misc_tests` spent 59.4% inclusive in `_addressError`, of it 32.3% in `snprintf`
    (`_stdio_common_vsprintf`, 14.4% in its locale lookup) and 32.3% freeing and 9.4% allocating the head and key
    strings; `_exception` itself was 3.1%. After, `_addressError` is 4.2% and the loop's time is the emulation:
    `_takeAddressErrors` 24.8% inclusive (of it `_exception` 19.8%, its stack writes through `writeLong`),
    `advancePeripherals` 26.7%, the SCSP's DSP 17.4%, the FRT 10.2%; `parse_number` (no exceptions) has the same
    shape without the exception path (`advancePeripherals` 25.1%, the DSP 11.6%, the FRT 13.7%).
  - Identical: the 3,000-frame `--trace` of `misc_tests` and its stderr (the folded alerts and their counts) byte
    for byte before and after, and the controls `parse_number` (same SDK) and the current SDK's `misc_tests` and
    `parse_number`. The current SDK's `misc_tests` no longer loops: since #194 it stops with "Stack overflow
    (master)" and spins at 0x06010F06, so the loop is measured on #196's SDK. The emulator's 17 tests pass.
  - Time (Windows Release, 3,000 frames without `--trace`, four reps interleaved and counterbalanced, each build
    and disc in every position, the machine otherwise idle): `misc_tests` after 13.28-13.50 s against
    `parse_number`'s 16.24-16.43 s, 0.810-0.823 of it in all four reps (#219 asked for 1.2 or less); before,
    63.65-64.78 s, 3.85-4.00 times `parse_number`, so 4.77-4.88 times faster rep by rep. `parse_number` itself
    16.17-16.52 s before and 16.24-16.43 s after, within the reps' spread. Linux (WSL, gcc): the 17 tests pass and
    the 3,000-frame `--trace` of `misc_tests` is byte for byte the Windows one, in 22.4 s. macOS not run.
- **The BIOS's backup library, as the save API takes it** (29-11-2026, #35). Measured with `sdk/tests/save` on the
  native emulator and the US BIOS 1.01a; the console is still to run the disc.
  - The init call writes 12 bytes, one {16-bit number, 16-bit partition count} per device (internal, cartridge,
    serial), the number being the device's own plus one and 0 for none: `00 01 00 01 / 00 02 00 01 / 00 00 00 00`
    with a 4 Mbit cartridge in, and nothing past the 12 (the table filled with 0xA5 first); with the slot empty the
    cartridge's entry is `00 00 00 01`, so the count of a device that is not there means nothing. libyaul's `bup_init`
    handed the BIOS its 24-byte `bup_devices_t` (a 32-bit enum and a count per device) and subtracted one from
    words the BIOS never wrote as such: the internal memory came out as device 0x10000 and the cartridge read the
    serial port's entry, so a connected cartridge was "not connected". `bup.c` now takes the BIOS's layout and
    converts it.
  - Names and comments: all 255 bytes from 0x01 to 0xFF are written and given back by the directory as they were
    (a 1-byte file "CH" + the byte, comment "C" + the byte, through `bup_write`). So the save API checks only the
    lengths. //? How the BIOS's memory manager shows the bytes outside printable ASCII needs its screens.
  - The directory call takes a name as a prefix: asked for `SAVE_`, it counted SAVE_A_1234 and SAVE_B, on the
    internal memory and both cartridges. `save_find` compares the whole name in what comes back.
  - Sizes after the BIOS's own format: internal 32 KB, 64-byte blocks, 512 blocks of which 510 free; 4 Mbit
    cartridge 512 KB, 512-byte blocks, 1,022 of 1,024 free; 32 Mbit cartridge 4 MB, 1,024-byte blocks, 4,094 of
    4,096 free. In each, the format's signature fills block 0 exactly (save_image.py), and so it does in the 8 and
    16 Mbit cartridges (512-byte blocks, 2,046 and 4,094 free).
  - The native's already formatted cartridges had 64 bytes of signature whatever their size, Yabause's
    `FormatBackupRam` as htmlsaturn ported it (#340). Started from zeros, what the BIOS's format leaves differs from
    them in 448 bytes of the 4, 8 and 16 Mbit cartridges and 960 of the 32 Mbit one, all of them in the rest of
    block 0; the internal memory is the same byte for byte. `Cartridge::formatBackup` now fills block 0, and
    `save.py`'s four format cases compare both. They fail on the build before the fix for the four cartridges.
    //? Whether the BIOS's format clears a used cartridge past block 0, and a console's own, are not measured.
  - A button held from power-on changes the BIOS's boot: pad A held from frame 0 with the memories unformatted
    left the BIOS in a loop at 0x06032CCA with the display off and the disc never started (its trace leaves a
    formatted boot's at frame 78); the same unformatted memories with no button boot the disc. A held with the
    memories formatted was not run. //? Whether the console does the same is not measured; the test presses its
    buttons from frame 700.
  - **A console run from the SAROO does not measure the BIOS's library.** An earlier build of the disc, run from the
    SAROO, left its files in the SD card's own formats (read there, 29-11-2026), not the BIOS's "BackUpRam Format":
    the cartridge's in `SS_MEMS.BIN` (8,388,608 bytes, "SaroMems", 1,024-byte blocks; not a 32 Mbit cartridge), and
    what the program wrote as internal memory in `SS_SAVE.BIN`, in the 64 KB slot of the product ID "JANUS" and
    V1.000 (128-byte blocks). `ssfirm.bin` holds the texts of a backup library of its own (`bup_init: lib=%08x
    work=%08x`, `bup_stat`, `bup_write`...), and the public source (tpunix/SAROO, branch master,
    `Firm_Saturn/game_save.c`, read 29-11-2026) has that library. //? The card's firmware 0.9 may differ from that
    branch. #35's point on the console needs a run the SAROO's library is not in (#324 has the real drive).
  - **A cartridge file over 480 KB can damage the SAROO's memory, and the test's first pad files were.** In that
    source a cartridge file's block list starts at 0x40 of a 1,024-byte header, so it holds 480 blocks (491,520
    bytes), and neither the write nor the delete checks it. A pad file (786,432 bytes) lists 768: the write goes past
    the header, and the delete follows the list past it too, so it can free blocks that are not the file's.
    Its status call ignores the size asked for (`data_num` is half the free blocks), so `save_fits` always says
    yes there: the sizes the test worked out were too large, which is why neither run left SAVE_FILL. The next
    run's screen showed it on the internal memory: SAVE_LESS and SAVE_FILL "no space" with 477 blocks free.
    That run looked hung at "CARTRIDGE: RUN 1...", and the card says it went on: that line was the 28th and last the
    screen shows, and dbgio drops what is written past the last row (`cons.c`, `_cursor_row_exceeded`), so nothing
    after it could be seen. A copy of its `SS_MEMS.BIN` holds SAVE_B and ten pad files, and SAVE_A_1234, deleted
    after everything else is written, verified and read, is out of the directory. //? Only the listing after that
    delete and the last lines of text are not shown to have run.
  - The damage, checked on copies of the two files against that source (free counters, bitmaps, every save's blocks,
    with three controls the check had to catch): none found in the cartridge's structure, which holds the test's
    eleven files and no others. Each pad's header lists 480 of its 768 blocks, as the limit says; the other 288 follow
    them on the card, marked used, and all 786,432 bytes of the ten are what the test wrote. Deleting one on the
    SAROO is still unsafe. In `SS_SAVE.BIN` the five game slots with a header are consistent. Two have none and are
    all zeros. //? Whether they ever held anything is not known: there is no earlier copy.
  - So the disc fills a memory only with X held, and only when the library counts with the size: a 1-byte file must
    fit and one as large as the whole memory must not. Without X it writes A and B only. The pad files are 384 KB.
    It deletes a file only when it wrote it in that run or, with C, when its name and comment are both the test's.
    //? The refusal on a library that ignores the size has not been run: the native emulator only shows the other
    answer.
  - The eleven files were taken off the card on the PC, with Sebas's yes, by writing the first 8 KB of `SS_MEMS.BIN`
    as that source's format does (0 files, 8,056 blocks free), not by the SAROO's delete. Sebas says the pad
    files of the run before and, on purpose, the Daytona and Rally saves the memory manager had shown there were
    theirs to delete: their absence is not damage. //? There is no copy from before the runs.

- **`saturn` is one application in layers** (#261; Sebas, 28-11-2026: an end-user front, a development front and a
  recompilation front, "or the same one, scalable"). The user layer (window, video, audio, input, disc and BIOS) is
  always there; the development layer (#266) sits on top of it, built only with the CMake option
  `SATURN_DEV_LAYER`, so a build with it off proves the user layer stands alone; the engine behind both is the
  machine (`emu/src/machine/`), which the window talks to through a thread (`app/core_thread`) and which a recompiled
  runtime (#57) can stand in for. `saturn_headless` and the window share one machine and one disc loader: they moved
  out of `headless.cpp` as they were, and the headless's `--trace` of Sonic 3D Blast, Sega Rally Championship Plus,
  X-Men vs. Street Fighter (`.cue`) and Virtua Fighter 2 over 1,200 frames is byte for byte what it was before the
  move, as is the message and exit code of a missing disc.
- **A second power-on builds the machine anew; it doesn't reset it** (#332). `machine::build()` first takes apart the
  machine an earlier call built (`powerOff()`): the CPUs and the VDPs freed, the bus and the scheduler built again
  where they are, then the cartridge and the disc freed and `machine.cpp`'s own variables back to their start. Built
  again is destructor, storage zeroed, constructor: what the start of a process does to a static object. A list of
  fields to reset would have to follow every change to the bus (#329 had just added the SCU DMA's queue and the cycle
  its engine is free from); this way only a new variable of state in `machine.cpp` needs its line. The zeroing is
  needed: `SystemBus`'s constructor doesn't clear work RAM-L, work RAM-H or the sound RAM, which are 0 in a fresh
  process only because the object is static (`//?`: what the console's RAMs hold at power-on is not measured). What
  the console's battery keeps (backup memory, SMEM, the clock) comes from its files and the bus's constructor, as in
  a fresh process. A process's first power-on does nothing new. Measured against f2c4ca2 on Windows (MSVC) and Linux
  (gcc, WSL), 1,200 frames a game: ctest 31 of 31 on both; Sonic 3D Blast's `--trace` is byte for byte what it was,
  and the same on both systems. Sonic 3D Blast, Daytona USA, `model_house` and Sonic again in one process, and
  `model_house`, Daytona, Sonic and `model_house` again, give every frame hash and the end state (both CPUs, the
  memories' hashes, the clock) of each game alone in a fresh `saturn_headless`, run twice as the control; the
  sequences' hashes are the same on both systems.
- **Equal pictures don't show an equal power-on** (#332). Three mutations, on Windows, each fail both
  `machine_power_on_again` tests and the Sonic, Daytona, `model_house`, Sonic sequence. Without `powerOff()` the next
  game runs no frames (the count is still 1,200). Without the zeroing, or without `machine.cpp`'s counters going back
  to 0, **every frame hash is still the fresh run's**: only the end state tells, by the sound RAM and, without the
  counters, also by the master's cycles, one short in the last run. So `tests/compare/power_on_again.py` compares
  `--end-state` too.
- **The power-on again measured whole, and the window changing the disc** (#332, 04-12-2026, on a7ac8da9). What
  survives a power-on was listed from the compiler, not from a grep: every symbol in a writable section (`.data`,
  `.bss`, `.tls`) of the objects of `saturn_core`, `saturn_machine`, `saturn_headless` and `saturn` (dumpbin's
  symbol tables, demangled). The machine's mutable state is all in `machine.cpp` (the bus, the scheduler, both
  SH-2, the VDPs, the 68000, the disc, the cartridge, the frame counter, the PC ring and its counter, the field's
  lines and cycles, each CPU's overshoot, the two audio remainders, the regions, `m68kDied`, `built`), and
  `powerOff()` puts each back; `cartOverride`, `unformattedBackup` and `fullNamesDisc` are the caller's settings and
  stay. The rest is constant or rewritten before it is read: the SCSP's tables (built once at start-up from
  constants), the SH-2 cycle table, `SMPC_TIME_US`, the BIOS PAL regex, `EV_NAMES`, the cartridge-by-serial and
  region-name maps, `Cartridge::nameOfType`'s thread-local buffer, `CdReader::listFiles`'s `tempRoot` (its fields set
  at each call), the headless's trace field table. `saturn`'s own statics are the interface's (the dev layer's rate
  history, the keyboard's pad flag, the settings page's lists, the game bar's last move). No thread runs the
  machine but the core thread, which `powerOnWith` joins before the next power-on (`vdp1_worker` and `vdp2_worker`
  are built by no target; the library's, the covers' and the pictures' threads touch no machine state: `peekDisc`
  makes its own reader).
  `saturn_headless --power-on-first <disc>:<frames>` powers on with disc A and runs it, then powers on for its own
  run; `tests/compare/power_on_first.py` compares B's whole stdout (`--trace`, audio included) and frame hashes
  with B in a fresh process, and B twice fresh as the control. Daytona USA 600 frames then Sonic 3D Blast 1,200
  (BIOS 1.00a (U)), and X-Men vs. Street Fighter (its 1 MB RAM cartridge) 600 then Virtua Fighter 2 1,200 (BIOS
  1.01 (J)): both byte for byte, controls equal. Mutations: `powerOff` without building the bus anew fails from frame
  0 (trace and hashes); without the two audio remainders back to 0 it fails at frame 5 (`an=738` against 737), the
  pictures still equal. Without buildAnew's zeroing it now **passes**: since 7dea11b7 `SystemBus`'s constructor
  fills work RAM-L, work RAM-H and the sound RAM with 0 itself, so that zeroing guards only fields a constructor
  might leave out (a control that changes nothing, not a proof of anything).
  The window changes the disc from File > Open disc with a game going (the notice to restart went with #263's
  `powerOnWith`): `--pad-script`'s `open <disc>` gives the loop what the open dialog gives it, and `wait-game <n>`
  waits for the game's own frames. Daytona USA run 600 frames in the window, then Sonic 3D Blast opened over it:
  Sonic's 1,200 hashes are `saturn_headless`'s; X-Men vs. Street Fighter then Virtua Fighter 2 the same. Control:
  the window built with `powerOff` not building the bus anew gives Sonic hashes that differ from frame 1.
  `power_on_again.py` (Sonic, Daytona USA, Sonic again, 1,200 frames, `saturn`'s command line): 5 of 5. Windows MSVC
  Release only; Linux is the round's joint run, macOS not built.
- **SDL3, SDL_GPU and Dear ImGui** (#261): SDL3 (zlib) for the window, audio, gamepads and file dialogs; SDL_GPU to
  present (Direct3D 12 on Windows with Vulkan selectable, Vulkan on Linux, Metal on macOS); Dear ImGui (MIT, the
  docking branch, for #266's panels) through its SDL_GPU backend for every menu. Both are pinned submodules
  (SDL `release-3.4.20`, ImGui `v1.93.1-docking`).
- **The frame hash is taken before the GPU** (#261). VDP1 and VDP2 are drawn on the CPU (LLE) and composed by
  `machine::composeFrame`, the same code `--png` writes; the GPU only scales the composed frame and draws the
  interface over it. Composing every frame doesn't touch the machine: the 1,200-frame `--trace` of the four games
  above is byte for byte the same with `--frame-hashes` (which composes after every frame) as without it.
- **No shaders of ours** (#261): the frame reaches the swapchain through `SDL_BlitGPUTexture`, which scales with a
  nearest or linear filter and needs no shader, and ImGui's SDL_GPU backend carries its own compiled shaders. So
  #261's `//?` on SDL_shadercross (at build time or committed outputs) has no shader to apply to; a filter that
  needs one (sharp bilinear, a CRT pass) brings that question back with it.
- **Audio-led pacing** (#261): the core thread runs a frame whenever SDL's audio stream holds less than three
  frames of the SCSP's 44,100 Hz stereo, so the SCSP's sample clock sets the speed and the sound neither runs dry
  nor piles up; the window shows the newest frame at each vsync. Vsync-led pacing would tie the game's speed to the
  monitor's refresh (60 Hz against NTSC's 59.83 Hz field, 50 Hz PAL on a 60 Hz screen) and stretch or cut the
  audio to follow. The price is a repeated frame about every six seconds on a 60 Hz screen.
- **The interface's look** (#261; Sebas, 29-11-2026, against a dark blue-grey with an amber accent: "es ai slop"):
  a light theme from the Japanese Saturn's grey case, warm greys with charcoal text and one ink-blue accent; the
  development layer is the same family dark. The design is Sebas's pen.dev file (`local/ui.pen`, outside the
  repository); its tokens are `app/ui_theme.h`'s. Icons are Font Awesome 7 Free's solid set, drawn from the same
  `fa-solid-900.otf` the design takes its paths from; text is Inter, numbers and addresses JetBrains Mono. All three
  are OFL fonts embedded in the executable by a CMake script (`emu/cmake/embed.cmake`), so no build step needs bash
  or PowerShell.
- **The gallery knows a disc by its IP.BIN** (#263). A Saturn disc carries no picture; what it carries is sector 0's
  IP.BIN, read through the loader's own `CdReader::info()` from the first 32 sectors of track 1's file
  (`machine::peekDisc`, which resolves a cue's FILEs as `loadDiscFromCue` does). A file is a disc only when that
  header is there **and** an ISO 9660 volume descriptor follows at sector 16: a lone IP.BIN or a program `.bin` has
  the first and not the second. A CHD (#262) is read as the loader mounts it, every hunk decoded, so its first scan
  costs a load and the cache spares the next. A game's favourite, time played and pictures follow `product|version|device|title`,
  not the file (the title too because every Janus disc carries product JANUS, version and device alike: the ten
  test discs had one key without it). Janus's discs are the "Test discs" tab by their default product ID `JANUS` (#167), no game's.
- **A second start opens no disc** (#263): the scan keeps what each candidate's IP.BIN said in
  `library-cache.tsv`, keyed by the file's size and modification time as the folder's listing gives them (on
  Windows the listing's own data, no open), the cue's track file's too, and the files that were not discs as well,
  so they are not opened again either.
- **A game's picture, in this order** (#263; Sebas, 28-11-2026): the user's (an image named as the disc, beside it
  or in a `covers` folder), then the game's own last screen (written as a PNG when the play ends, by the headless's
  `--png` writer, now `machine/png`), then a cover downloaded on request. Downloads are off by default and happen
  only behind "Find covers": track 1's CRC-32 against libretro-database's Redump DAT (the first rom of each game,
  filtered by size first, so only a file of a size in the DAT is read whole), then libretro-thumbnails' box art by
  that Redump name. The request carries only the name; the HTTP is the system's `curl`, run by SDL's process API,
  so saturn links no network library and nothing touches the network outside that button.
- **The pad drives the gallery** (#263) with the design's buttons: A plays, Y marks a favourite, X goes to the
  details, B goes back, LB and RB change tab, Menu opens the settings and View the search's on-screen keyboard (a pad
  has no keys to type with). The dpad moves with Dear ImGui's own navigation, across the top bar, the grid and the
  details (three NavFlattened children). Every InvisibleButton of the gallery carries `ImGuiButtonFlags_EnableNav`:
  ImGui 1.92 adds an InvisibleButton as `ImGuiItemFlags_NoNav` otherwise (imgui_widgets.cpp), so the pad reached no
  card (measured with the null backend: the move submitted, `NavScoringDebugCount` 0; the cause found by #264's
  session). The grid's first card is the window's default focus, so ImGui's first focus doesn't land on a tab. The
  press that starts a game is held off the game until every button is let go, so the game's first frames see the
  same idle pad a command-line run does.
- **Measured for #263** (Windows MSVC Release and Linux gcc in WSL, BIOS 1.01a (U)): a library of ten Janus test
  discs and five games shows the fifteen with their IP.BIN titles; a virtual pad (SDL's virtual joystick, so the
  input takes the path a real pad takes) moves through the grid, types SONIC on the on-screen keyboard, marks it and
  starts it. The second start opens no disc file: on Windows with all 142 disc files locked it finds the fifteen
  from the cache (control: a fresh cache under the same locks finds none), and on Linux an LD_PRELOAD probe of
  open/fopen logs no disc file (the first start: 30, a cue and its track 1 each). With downloads off neither a
  program nor an Internet socket is seen (control, downloads on: curl six times and the five games' box art). Sonic
  3D Blast started from the gallery gives the same 1,200 frame hashes as from the command line (332 different
  frames), and Linux's are Windows's. The mouse alone, in the real window, selects a card, changes tab, opens the
  search and the settings and starts a game with Play; on Windows and on Linux. The headless's `--png` after the
  PNG writer's move is byte for byte #261's (Sonic 3D Blast, frame 900). macOS is not measured (not built).
- **A cue's FILE stays in its folder** (#263): the loader and the scan follow a FILE path only when it has no root
  (no drive, no UNC `\\host\share`, no leading separator) and no `..`; otherwise only its base name is looked for in
  the cue's folder. The gallery reads every cue of a library by itself, and a FILE naming a UNC path would have
  Windows contact that host with the user's credentials. Test: a cue pointing at `../../outside.bin`, which exists,
  gives no disc; without the rule the same test finds it.
- **Measured joining #263, #264 and #332** (29 and 30-11-2026, on 186e456; Windows MSVC Release and Linux gcc in WSL,
  BIOS 1.01a (U), 1.00a (U) for the backup memory): ctest 41 of 41 on both. Sonic 3D Blast's 1,200-frame `--trace`
  and hashes are 186e456's (that one run twice is the control), and Linux's are Windows's. The gallery's scripts (the
  pad, the mouse, the Settings page) have no failure on either; Sonic started from it gives the command line's and
  the headless's 1,200 hashes. The second start opens no disc: on Windows, with the 142 disc files locked, the
  fifteen come from the cache (control: a fresh cache finds none); on Linux the probe sees one file that looks like a
  disc, the BIOS's `.bin`, which #264 checks as it starts, and no socket or program. Downloads off, no connection or
  program on either (control, on: `curl` and the five covers). `library.ini` gives the fifteen discs with none opened,
  twice, and is left as it was. `power_on_again.py` (Sonic, Daytona USA, `model_house`, Sonic) has 7 of 7 on both.
  `save_state.py`, 500 frames from 1,000: Sonic and Virtua Fighter 2 in the headless and Sega Rally in `saturn`, the
  frames and the whole state at the end the same, on both. `window_backup.py` passes on both. On Windows the last
  three ran before the log's, the gallery's focus's and the minimised run's fixes, which don't touch the machine; the
  trace was taken again with the last build, and Linux's are all its. Not measured: a game changed for another in
  the window (#332 stays open for it), the full-screen setting, coming back to the gallery from the guide or a game
  in the window, a real pad, anyone looking at the Settings page, macOS.
- **A loose image given is the one mounted** (#263). `loadDiscFromCue` took a `.cue` or a `.chd` by its name, but for
  an `.iso`, `.bin` or `.img` it mounted its folder's first cue or first image, so the gallery started another game
  than the one chosen when a folder held several (found by `app_core_thread`: it mounted the test's `bios.bin`, not
  the disc beside it). Now the image given is mounted, or the cue that has it as a track, with its audio. A folder
  still mounts its first cue, CHD or image. `app_library` mounts every disc a scan of a mixed folder lists.
- **The gallery's keyboard keeps the theme's spacing** (#263; Sebas, 29-11-2026: "tenes los botones pegados"): the
  gallery lays out its grid with no item spacing, and the search's keyboard, a popup begun inside it, takes the
  theme's padding and spacing back, at least 8 points between controls; the keyboard's keys are 48 by 48
  with 8 between them (44-48 points and 8 apart, the ui-ux-pro-max guideline for targets a pad and a pointer share).
- **The gallery's pointer and pad share one focus** (#263; Sebas, 29-11-2026, after navigating it by hand): the
  pointer moving onto a card takes the pad's focus too, so the card focused before no longer takes the selection
  back while the mouse stands still (it flickered). The hint bar explains the pad's buttons only while a pad is
  connected; tooltips are a charcoal pill under the item; a play's last frame of one colour (the display off, the
  boot's black) doesn't replace the game's picture. The gear and Menu open #264's Settings page on its Library section, where the
  folders, the covers and their downloads are; the gallery's own settings panel is gone. While the page covers the
  window the gallery isn't drawn or driven. When it comes back (from the page, the guide or a game) the focus goes to
  the card left: ImGui gives the window that appears a first focus of its own on the next frame, on the first card,
  and while the grid asks for the focus that one isn't the user's choice. Without it the first card was selected.
- **A game run for its hashes from the gallery ends with the window minimised too** (#263). The loop waited for a
  minimised window before it looked whether the run had ended, and the game ran on past its frames for ever: one
  measured run was closed after ten minutes that way. A run minimised by the pad script ends with the command line's
  1,200 hashes; with the check after the wait it was still going after 90 s. That the first run had been minimised
  isn't known; its symptoms are the same, and seven more runs, not minimised, ended by themselves.
- **One way to start a game in the window** (`powerOnWith`, #263, #264, #332): the command line's disc, the open
  dialog's and the gallery's. It closes the game going as Stop does: its thread ends and writes its backup memories,
  its time and last frame go to the library, its own settings stop applying. Then the machine powers on from a fresh
  process's state, and the new disc's settings apply from its mount. A disc asked for without a BIOS waits for one.
- **The SCU DMA takes its time** (#329, from #326). A transfer used to end, and raise its end interrupt, the moment
  its GO bit was written. Now it ends when it has made its writes, one a cycle (a 16-bit word on the B-bus, a long
  word elsewhere: SCU manual p. 43, Figure 2.1 p. 16), and a level started while another runs waits on standby and
  runs after it (one engine, p. 47; Sega's SCU bulletin, item 22). The end is an event (`EV_SCU_DMA`), and the frame
  loop (`machine.cpp`) cuts the master's segment at it, so the interrupt lands on its cycle and not at the end of
  the line. A write a cycle is the best case, not a measurement: Mednafen's `scu.inc` charges a VDP1 or VDP2 write
  one cycle too. The CPU's own figure for a VDP1 VRAM write (11.12 cycles, bus_timing) was tried for the DMA and
  cut X-Men vs. Street Fighter's intro short (its 24 KB list took 75 lines and the game skipped from the factory
  scene to its demo). Not modelled, each a `//?` in `system_bus.cpp`: the levels' priorities (item 35), the CPU off
  the A/B-bus during a DMA (item 08), the CPUs against the DMA in work RAM-H, and the slave's DMA starts, which land
  up to a segment late. Measured on Windows against 980cb76 and again against ec74dfd (#234
  in): ctest 35 of 35, and `scu_dma_timing` fails its four timed cases with the write's cycle set to 0 (the control). In the ten test games at frames 900, 1800, 2700 and 3600,
  37 frames are the same and 3 change: X-Men vs. Street Fighter at 3600 is the fix (the holes go); Sonic 3D Blast at
  2700 (its intro movie) and Street Fighter Alpha at 900 (the Capcom logo) are the same animation shifted. With
  `--frame-hashes`, all 280 and 12 changed frames of those two runs are frames of the base's run within three frames
  of their place, and the last one is the base's previous frame.
- **libmic3d's split twins hung on a notification the native lost, and the console doesn't: a 0 clears one of
  FTCSR's flags only after it was read as 1** (30-11-2026, #327). What `split.py` called a difference was a twin that
  had stopped: its VDP1 VRAM is the same at frames 740, 900 and 1200. The discs it found are those that turn the
  scene for 68 frames before holding it (`mic3d_f2`, `mic3d_fov0` to `2`); the others hold frame 0 or 18, before the
  hang. The traces put the two SH-2 waiting for each other from frame 710 of `mic3d_fov0_split`: the master in
  `__slave_job_wait`'s `cpu_dual_notification_wait`, the slave in its own polling loop.
  - **The cause**, found with a probe in the emulator at 5ebffd2 that reports each 0 that clears a flag never read as
    1. `mic3d_fov0_split`, `1` and `2` each have one, the same: the master at cycle 319,741,072, in
    `cpu_frt.c`'s `_frt_ovi_handler` (the write at 0x06005E16), and `mic3d_f2_split`, which passes, has none.
    The handler clears OVF with `ftcsr &= ~0x02`: it read 0x0E (at 0x06005E10), the slave's notification
    set ICF before the write three instructions later, and the write of 0x0C cleared it too. The SH7604 hardware manual
    says ICF (likewise OCFA, OCFB and OVF, 11.2.5, pp. 300-301) is cleared only after a read while set to 1 is followed
    by a 0 write; the console keeps that ICF. `cpu_perf` turns the overflow interrupt on, about every 20 ms
    on each CPU, so which frame's notification falls there moves with the layout and with anything that moves
    the emulator's timing (#227).
  - **So it is the emulator, not libmic3d**: neither `render.c` nor `slave.c` changes, and the handler is right as
    it is. The native now keeps which of FTCSR's flags were read while they were 1 (`frt.flagsRead`), as it does with
    RTCSR's CMF (#229), and a 0 clears only those. The save state keeps it (version 4). //? A flag raised again while
    it is still 1 and already read can still be cleared by the next 0; the manual doesn't say what the chip does.
    The other modules' flags have the same rule and the native doesn't follow it: #360.
  - **What the job system (#49) changes**: only when the notifications come. The master still waits on ICF
    (`cpu_job.c`'s `_idle`), so a notification lost the same way stops it even though the slave's count of jobs done is
    in memory; `split.py` passing on it says nothing. `cpu_job.c` gets no workaround, since the console doesn't need
    one.
  - **Measured** on Windows (MSVC, BIOS 1.01a (U)). The test `sh2_ftcsr` is the manual's rule case by case, the
    notification between the read and the write among them: it fails 6 of its 13 cases with any 0 clearing (the
    control), and ctest passes 38 of 38. `split.py`, on one emulator build at 5ebffd2 with and without the rule:
    5ebffd2 28 of 31 without (`mic3d_fov0`, `1` and `2` at 0x00080, 0x00081 and 0x00086, as the issue says) and 31
    of 31 with it; 15c1f4b 30 of 31 without (`mic3d_f2` at 0x00083, as the issue says) and 31 of 31 with it; 657bf2c
    21 of 21 both ways, its tree having the ten discs of #143 and #145 less. With the layout moved on purpose (a
    function of 8, 36, 96, 256, 1036, 2060 or 4100 bytes before libmic3d's slave code, and none), `mic3d_f2` and
    `mic3d_fov0` to `2` at 5ebffd2: without the rule 17 of the 32 pairs differ, a different set from one layout to another and all four at 2060, and
    they are exactly the 17 with a write in the window; with it all 32 are the same, with the same 17 writes there. The
    padding counts only if `nm` shows the hand-off's functions moved: a first version, which the linker dropped,
    moved nothing and gave the same result for every size. On this tree, merged with c80a1d8, `split.py` passes, and
    the four pairs are the same at five layouts (0, 36, 256, 1036 and 4100) with the rule and without it: no write
    falls in the window there, so that control tells nothing apart. `save_state.py` on `mic3d_fov0_split` and
    Virtua Fighter 2, saved at frame 700: the next 200 frames and the whole state at 900 are the same. Nothing
    of the SDK changes, so the fix needs no new console run of `mic3d_dual` or its control.
  - **Daytona USA stopped the same way.** Three games ran 2400 frames on two builds that differ only in the rule:
    Virtua Fighter 2 and Virtua Cop give the same frames, and Daytona's last 17 differ. Without the rule its demo
    stops at frame 2382 and the picture never moves again (to frame 2700): the master is at 0x0600C11A in 196 of the
    211 frames from 2390 on and the slave at 0x06034F34 in 210. With it the demo goes on to "PRESS START BUTTON".
    //? Which of the game's notifications was lost wasn't looked for. The other seven games of the ten, Linux and macOS
    not run: a game that clears a flag without reading it now finds it still set, as on the console.
- **A game's sound is QOA, decoded on an SH-2; Vorbis, FLAC and the 68000 are measured out** (30-11-2026, #50).
  `sdk/tests/audio_codecs.py` runs each candidate at each lowered setting on one SH-2, with nothing else running, and
  checks its samples by a hash of them all against the host's decoder, and QOA's against the reference decoder too.
  On the native (Windows, BIOS 1.01a (U)), the first 3 s of Daytona USA's CD track 3 on the discs; the bit rate and
  the quality are the mean over 10 s of four CD tracks (Daytona USA 3, Sonic 3D Blast 4, Sega Touring Car 5 and
  Virtua Fighter 2 10), all 44.1 kHz; only their figures are in the repository. CPU is of one SH-2 and start is what
  comes before the first 1020 samples, them included. Program is the decoder's code, tables and fixed buffers, less
  what any disc has:

  | candidate | kHz, channels | kbps | CPU | start | program, heap, stack | SNR | NMR | disturbed |
  |---|---|---|---|---|---|---|---|---|
  | QOA, SH-2 assembly | 44.1, 2 | 285 | 20.9% | 5 ms | 8.4, 0, 0.1 KB | 28.4 dB | -12.3 dB | 10.8% |
  | QOA, SH-2 assembly | 39.6, 2 | 256 | 18.7% | 5 ms | the same | 26.2 dB | -11.0 dB | 19.6% |
  | QOA, SH-2 assembly | 32, 2 | 207 | 15.1% | 5 ms | the same | 23.5 dB | -8.5 dB | 51.1% |
  | QOA, SH-2 assembly | 44.1, 1 | 143 | 10.5% | 2 ms | the same | 29.6 dB | -11.3 dB | 21.9% |
  | QOA, SH-2 assembly | 32, 1 | 104 | 7.6% | 2 ms | the same | 25.0 dB | -7.7 dB | 59.0% |
  | QOA, SH-2 assembly | 22.05, 1 | 71 | 5.3% | 2 ms | the same | 21.1 dB | -5.5 dB | 99.9% |
  | QOA, 68000, C | 44.1, 1 | 143 | 294% of the 68000 | | 7.1 KB of the SH-2's | as above | | |
  | QOA, 68000, C | 32, 1 | 104 | 214% of the 68000 | | the same | as above | | |
  | QOA, 68000, C | 22.05, 1 | 71 | 147% of the 68000 | | the same | as above | | |
  | Vorbis, 256 kbps asked | 44.1, 2 | 285 | 226% | 492 ms | 101, 229, 3.8 KB | 27.2 dB | -16.1 dB | 0% |
  | Vorbis, 128 kbps asked | 44.1, 2 | 133 | 182% | 423 ms | 101, 176, 3.8 KB | 17.5 dB | -6.3 dB | 45.6% |
  | Vorbis, quality 1 | 32, 2 | 74 | 128% | 345 ms | 101, 148, 2.6 KB | 13.3 dB | -2.6 dB | 98.9% |
  | Vorbis, quality 2 | 32, 1 | 64 | 68% | 349 ms | 101, 140, 5.2 KB | 18.2 dB | -6.3 dB | 83.6% |
  | Vorbis, quality 0 | 22.05, 1 | 36 | 45% | 353 ms | 101, 123, 5.2 KB | 13.4 dB | -1.9 dB | 100% |
  | FLAC, level 8 | 44.1, 2 | 981 | 168% | 170 ms | 47, 40, 4.3 KB | exact | none | 0% |

  - **QOA runs on an SH-2, not on the 68000**, which the issue expected. libcodec's C needs 1.5 of the 68000 for
    22.05 kHz mono. No assembly makes room for the sound driver: a sample takes four MULS.W of 38 to 70 cycles each
    (38 + 2n, M68000UM's standard instruction times), 30% to 55% of its 11.29 MHz at that rate before anything else.
    It costs an SH-2 5.3%. A channel depends on nothing of the other, so the job system (#49) can give the slave
    one or both, but that split, and the SCU DSP, weren't measured.
  - **The SH-2's loop is in assembly** (`qoa_sh2.sx`) because it takes 11% less time than GCC's C (209 ms against
    235 ms a second of 44.1 kHz stereo) and gives the same samples and state. It shifts by 13 once, after clamping,
    and turns the predictor's four samples among four registers (`qoa.c` says why each number comes out the same).
    The host's decoder is the same C. One of the clamp's two constants is in the stack and not in MACH, which costs
    0.8%: the SH7604 hardware manual says a MULS.W writes MAC and not whether it leaves MACH (table 2.13, p. 36).
  - **The weights are 16 bits in each product**, which is what a frame's header stores; the reference keeps 32. The
    encoder holds them under that by a penalty, not by a bound, so satasset decodes each file with both and refuses
    one they don't agree on. No file measured here was refused.
  - **256 kbps is QOA at 39.6 kHz**, not a variant of the format: 3.2 bits a sample and the frames' headers come to
    6.4625 bits a second for each Hz of stereo. It loses the band from about 18.6 to 20.7 kHz and, as measured,
    quality at 256 kbps against 285.
  - **Vorbis at the rate it needs doesn't fit** (2.3 SH-2, and half a second and 330 KB to start). Its mono settings
    fit only whole menus that can give it most of an SH-2, and at 32 kHz mono QOA's noise is further under the mask
    at 8% of one. It shapes its noise better at 285 kbps (NMR 4 dB lower). //? Tremor's lowmem branch (89a7534),
    smaller and slower, crashes on a 64-bit PC and never finished its first clip on the native; why wasn't looked for.
  - **FLAC stays the reference of exact quality**: its 123 KB/s fits the drive, its CPU doesn't. //? dr_flac is
    portable C that reads 64 bits at a time, and a decoder for the SH-2 would cost less; none was written.
  - **CD-DA is free**: no CPU, no RAM and the disc's own quality, with the drive busy (#13). Nothing was measured.
  - The quality: SNR can't put in order a codec that keeps the waveform and one that shapes its noise, so it goes
    beside a noise to mask ratio after ITU-R BS.1387-1 (`codecs/host/quality.c` says what it leaves out). Its
    control puts the same noise beside a tone, which hides it (-26 dB, no frame disturbed), and far from it (+25 dB,
    every frame), at the same 41.9 dB of SNR. It puts settings in order and says nothing of whether one is heard:
    that is the ABX listening's, from satasset's `--wav` and `--pcm`.
  - The other controls: `audio_codecs.py --control flip` flips a byte of one clip on the disc, and only that clip's
    hash changes. The sound that `saturn_add_asset`'s `FORMAT qoa` encodes and links decodes to the same samples as
    the same setting read from the disc.
  - Third parties: QOA's reference code (MIT) is in `tools/third_party/qoa`; Tremor 820fb32 (BSD), libogg 1.3.6
    (BSD) and dr_flac dfbebc3 (public domain or MIT-0) are cloned by `--fetch` at those commits, for the measurement
    alone, and nothing of theirs is in the repository or in a game.
  - Not done: the console's column, the ABX listening, and Linux and macOS. //? On the native the 68000 has sound RAM
    to itself, with no slot playing, so a console's figures can only be worse there. The issue's purposes (menu
    music, in-game music, effect, cutscene) aren't an option yet: `RATE` and `CHANNELS` are given by hand, and
    the listening will say what each purpose can do with.
- **Vorbis at the issue's 256 kbps doesn't fit either, and each use of sound has its setting** (05-12-2026, #50).
  The table above asked libvorbis for 256 kbps and got 285. `audio_codecs.py`'s `V236` asks 236k, which comes to 258
  over the same four tracks. The run: the native (round 9's shared build of 9b621fac, BIOS 1.01a (U), Windows), the
  same four tracks' 10 s and Daytona USA's first 3 s on the discs, `--disc qoa --disc vorbis`:

  | candidate | kHz, channels | kbps | CPU | start | program, heap, stack | SNR | NMR | disturbed |
  |---|---|---|---|---|---|---|---|---|
  | QOA, SH-2 assembly | 39.6, 2 | 256 | 18.8% | 5 ms | 8.5, 0, 0.1 KB | 26.2 dB | -11.0 dB | 19.6% |
  | Vorbis, 236 kbps asked | 44.1, 2 | 258 | 213.5% | 457 ms | 101, 216, 3.8 KB | 25.5 dB | -14.5 dB | 0% |

  - At the same rate Vorbis keeps its noise 3.5 dB further under the mask and disturbs no frame, and it takes 11.4
    times QOA's time: more than both SH-2 together. It stays out, as at 285. The other rows came out as on 30-11,
    QOA's CPU within 0.1 point; Vorbis's `V256` took 221.7% against 226% then (another build of the toolchain and of
    the native), in the same order.
  - **The metric** is `codecs/host/quality.c` (SNR and an NMR after ITU-R BS.1387-1, the entry above): a host tool
    that `audio_codecs.py` builds with CMake and the machine's own compiler, no shell. Its control passed again (the
    same noise beside a tone -26.1 dB and 0% disturbed, far from it +25.3 dB and 100%). Run on Windows; Linux and
    macOS weren't run in this round.
  - **A setting for each use**, from the table's three limits: an SH-2's time, the drive (2x: 300 KB/s, which a
    stream shares with the game's loads) and sound RAM (512 KB, where the slots play from):

    | use | setting | why |
    |---|---|---|
    | menu music | QOA 44.1 kHz stereo: 285 kbps, 20.9% of an SH-2 | a menu has the SH-2s and the drive to itself: QOA's best, NMR -12.3 dB, 10.8% of frames disturbed. Vorbis is better and takes 2.2 SH-2 |
    | in-game music | QOA 39.6 kHz stereo: 256 kbps, 18.8%, on the slave (#49) | 2.1 points of an SH-2 and 29 kbps less than 44.1, at 19.6% disturbed against 10.8%. 32 kHz saves 3.6 points more and disturbs half the frames (51.1%): only for a game that can't give 18.8% |
    | effect | 16-bit PCM in sound RAM, mono (`FORMAT pcm`) | a slot plays it from sound RAM as often as it's asked, with no SH-2 time: no codec. QOA would only shrink it on the disc, decoded once when it's loaded |
    | voice | QOA 22.05 kHz mono: 71 kbps, 5.3% | the cheapest stream, beside the music. `//?` The table's quality is music's (99.9% disturbed at 22.05 kHz, 59% at 32): how much of speech's narrower band it disturbs wasn't measured, and the listening decides between it and 32 kHz mono (104 kbps, 7.6%) |

    Music and a voice streamed at once is the issue proposed in #17 (the entry on more than one streamed sound,
    below). An effect's rate is what its band needs: not measured.
  - **The listening (ABX) is Sebas's.** `audio_codecs.py <build> --music <wav>... --disc qoa --disc vorbis --keep
    <folder>` leaves each setting's sound of each track decoded by the host's decoder, as the table measured it, in
    `<folder>/sound<i>/<setting>.wav` (the tracks in `--music`'s order), beside the 10 s originals. In foobar2000 with
    the ABX Comparator (`foo_abx`): an original against `Q44S.wav`, 16 trials; 12 or more right is p < 0.05, a
    difference heard. Then `Q39S` (in-game music), `Q32S`, and `Q22M` and `Q32M` against a voice. Each file plays at
    its own rate (39.6, 32, 22.05 kHz), which the player resamples for the output, as the SCSP's slots do to 44.1 kHz.
    Not done: the listening, and a voice track to measure and listen to.
- **Streamed sound is QOA from the disc, through a ring that the 68000 clears behind the slots** (30-11-2026,
  #17). `codec/stream.h` plays one sound at a time, looped to the sample; under it, `scsp_sound_feed_*`
  (`scsp.h`) plays what a program writes. The costs are the native's (Windows, BIOS 1.01a (U)), at 26.8 MHz and for
  44.1 kHz stereo; nothing is measured on the console yet.
  - **What each part costs** (a scratch disc that timed each one 16 times, not kept): decoding takes 20.7% of an SH-2
    (2.35 us a sample, #50's figure); decoding straight into sound RAM adds 4.3%, a copy of words 8.0% and one of
    longwords 5.6%. On the console a longword written there takes 33.80 cycles and a word 18.54 (#117), so the order is
    the same. **The copy of longwords is used**, for 1.3% over decoding straight into it: the ring's end, a block's edge
    and a loop's sample can be at any sample, where the decoder writes 20 at a time, and the slave can decode. A command
    to the CD block takes 0.38 ms and a sector 0.95 (two commands and 0.19 ms to move it), so the partition is looked
    at every 4 updates while it has sectors. The emulator's SCU DMA (0.05 us a sample) isn't believed: the DMA's
    timing is open there, and it wasn't tried on the console.
  - **Who decodes**: the master, in the update, or the slave, as a job (#49). `audio_stream.py`'s cost discs, 600
    updates at 60 a second: 30.2% of the master (5.0 ms an update, 8.2 the longest) or 10.4% (1.7 and 5.2) with the
    slave. One run gave 1,278 s for a call and passed: a torn reading of FRC, worked out and not traced (#395). The
    test now reads the count until two agree, and a time that can't be fails it. An update decodes what plays between two, and twice that when it's behind.
  - **The buffers, and why three**: the CD block's own RAM holds 32 to 64 sectors of the file (1.8 to 3.7 s of
    285 kbps) and costs the program nothing; work RAM holds 8 sectors, which a frame can't outgrow however it lies, and
    the piece being decoded, 33 KB in all; and sound RAM holds the feed, 8 blocks of 4,096 samples (128 KB, 743 ms).
    The first is for the drive being late and the last for the program. A whole second buffer in work RAM would only
    repeat the first.
  - **The margin from the real drive's rate**, not the emulator's nor the SAROO's (7 times faster, #34): 17.4
    sectors a second of the 150 a 2x drive reads. The next 32 take 213 ms each 1.8 s, so the drive has 1.6 s to seek to
    them, and with another read's 32 in between, two seeks have 1.4 s. //? How long a real drive's seek takes is in
    no manual we have and isn't measured: it takes a CD-R (#324). The native's takes 7 ms.
  - **A late program or drive is heard as silence, and never as old sound.** Only the 68000 can do it while the SH-2 is
    busy, so the driver (0.6.0, `FEED_OPEN` and `FEED_START`) clears the ring when it opens it, and
    each block once its slot has left it. It shares two counts with the SH-2, the block the slot is in (CA, p. 88) and
    the blocks cleared, and the SH-2 writes only in clear blocks that are two or more ahead of the slot's. The two
    never write in the same place, so there is nothing to lock. After a silence the sound goes on from its next sample,
    three blocks ahead: with two, it stopped again after 3,600 samples. One silence is one underrun, however many times
    the program comes to write during it.
  - **The two slots of a stereo feed start at the same sample**, with one KYONEX (p. 35). Two plays in a row start a few
    samples apart (#106's mix has 6).
  - **The other reads go on**, and `cd_block_sector_read()` and `cd_block_sectors_read()` have a hook for it
    (`cd_block_read_hook_set()`). It couldn't be only new functions: those two connect the drive to their filter before
    they give it their range, so a sector of the sound that comes in between would be taken for their file's first, and
    `fopen()`, `cdfs` and `fs_load()` all read through them. While a sound plays, the stream reads for them: it stops
    the drive, waits until the drive says it has stopped, reads 32 sectors at a time while it keeps decoding, and goes
    back for the sound when it has under 32 sectors. With no hook, as without this, they do what they did. Each 0x63
    this code sends is for one sector, for the SAROO's sake; `cd_block_sectors_read()`'s own still asks for more (#392).
  - **What is lost is found out by counting.** The sectors are a sequence, and each is known by its place in it. If the
    partition has fewer than it had (the first `fopen()` calls `cd_block_init()`, #394) or more than were asked for,
    or a command fails, or a frame's header isn't the one the file must have there, the drive is stopped, the
    partition emptied, and the sequence read again from the next sector needed. The order matters: while the
    first version emptied it with the drive still reading, sectors of the old range went in as the new one's (15 reads
    again of a broken frame, where 3 are made).
  - **The loop goes to the sample**: the frame with `loop_start` is read and decoded from its first sample, and the ones
    before it aren't heard, in the same share of time an update has for any other. So a loop has a frame (5,120
    samples) or more. //? A short loop also makes the drive seek at each turn.
  - **The test** (`sdk/tests/audio_stream.py`): the reference is the file decoded in Python by the specification's
    decoder. First sound RAM: the program reads back each block once it's written, the first 32 are compared whole and
    all by a hash, and the ones ahead of the slots in the emulator's dump too. Then the output, sample for sample:
    the sound is 44.1 kHz, so no output is between two samples and no model of the interpolation is needed (#376's
    models aren't used). Each must be its sample times one gain, fitted to the first block, within 2 steps of 16 bits.
    The loop disc gives 150 blocks of stereo and 588,465 samples in order, twice through the loop. With other reads (1
    MB with `cd_block_sectors_read()`, 12 sectors far apart, the first `fopen()` and 1 MB with `fread()`, `fs_load()` of
    60,000 bytes, and a `cd_block_init()` on purpose) there are 1,622,668 in order, no silence, and the bytes read are
    the files'. With the delays there must be 0 underruns after 433 ms without an update, 1 after 1.5 s, the same 1 with
    the drive held 1.7 s, and 2 after 7 s, the two silences where they are counted, and nothing lost or repeated.
  - **Its controls**, each held to the failure it's for: a loop that begins a sample later fails in sound RAM and in
    the output at the first sample of the second pass (the output at that very sample, sound RAM in its block); the late reads, checked as a sound that isn't late, fail as
    underruns and as silences; and the same delays with a driver that doesn't clear are heard repeating an old lap.
  - **What was there against 99fb11aa's SDK**, the same emulator and tools, the whole `--audio` of 13 discs: 5 are the
    same bytes, 3 of them with no sound of their own. Another 5 have the same sound, moved whole: the two with the
    16-bit long sample by 3 samples, and #106's three by 737, about a frame. The other 3, the songs, aren't the same
    bytes. `song.py` passes with its controls, against the .mid and the .sf2. `song_play` has the same 332 events
    with the same registers, but for the samples' address (the driver grew 2,180 bytes), and its key ons and offs
    come up to 4 samples earlier against the first, of a 256-sample tick. The control, 99fb11aa's driver with a
    short wait before its loop, moves 9 of the 160 by up to 3 samples either way. That is the loop's place against
    the samples, and it explains part of this. `slot_key_on`, `stream_fill_step` and `song_key_off_voices` are the
    same instructions. The mailbox's version stays 4: with a 5, satasset refused the test's driver, and the new
    commands change nothing that a song uses.
  - **The 80 notes that looked a sample early aren't** (01-12-2026, the joined round). The comparison counts from the
    first note, whose timer tick the driver answers 8 samples in and the base's 7. So against it 110 of the 160 key ons
    and offs move, 80 of them by 1. Against the shift most of them have, 80 stay, 50 come 1 sample later, 2 come 1
    earlier, 21 come 2 and 7 come 3, with no drift (-106 at the first group and -107 at the last). All five drivers in
    the test play the same 160 in the same order. The disc, the SDK's tree and the emulator (b6a2778e's) were the
    same, with only `driver.c` changed: 93b2dc19's, the new one, and 93b2dc19's with one change each.
    - The `feed_mask` test alone in the polling loop moves 15, and a short wait before the loop 10, both from -3 to 3.
      So when the loop looks at the timer moves a few notes by itself.
    - `slot_key_on` split in two functions, as the new driver has it, gives 93b2dc19's driver byte for byte.
    - //? Why it's those 50 and 30 in the new driver wasn't traced. The song's code is inlined in `start()`, which
      changed.
  - Not done: the console, Linux and macOS; more than one sound at a time; and a compressed format other than QOA. #17
    stays open.
  - **Video is its own issue, #400** (01-12-2026, Sebas). #17's title asked for STM and Cinepak, but #50 rules them
    out: Cinepak is only the yardstick. #17 is only streamed audio now. #400 is the player, for the codec of our
    own that #50 has to design, and it waits for that. Nothing of it is started.
- **After a key on the driver follows CA only once it has given 0** (02-12-2026, #403). The driver finds where a
  slot reads by its CA: a stream's ring is in block 0 or 1 by it, a feed's slot in block 0 to `blocks - 1`, and each
  block the slot leaves is refilled or cleared (#175, #17). Right after a key on, CA could still be the last play's:
  ST-077-R2 says KYONEX executes the key on of every slot whose KYONB is set (p. 35, Figure 4.8) and that CA gives how
  far from SA the slot's output is, in units of 4096 samples (p. 89, the register on p. 28), and neither page says
  when, after KYONEX, CA gives the new play's. No console run has measured it. The native's key on puts it at 0 at
  once (`ScspEngine::_keyOn` sets `fcnt` to 0), so the native can't show what the console does.
  - **What changed**: `feed_service()` and `stream_service()` take the slot to be in block 0, where every play starts,
    until CA has given 0 since the key on (`ca_is_new()`, `driver.c`). A play is in block 0 for its first 4096
    samples, 93 ms at 44.1 kHz, and the driver reads a slot's CA at every pass of its loop, far more often. Before,
    a feed replayed on a slot stopped in block 2 would have taken an old CA of 2 as two blocks played: it would have
    cleared blocks 0 and 1 of the new play while the slot played them, and counted them in ENTERED, which the SH-2
    writes by.
  - `//?` If the console kept the old CA for longer than a play's first block, no reading of CA could tell the two
    plays apart, and the driver would need another clock (timer A counts samples). That is the console's run in
    #403's Done when: a slot played until CA isn't 0, keyed off and on, its CA read again and again right away, with a
    slot that never played beside it.
  - **The check**, `sdk/tests/sound_replay.py` (native only): a sound played on slot 0 at 0.75 of its rate, stopped
    in the ring's block 1 (a stream) or 2 (a feed of 6 blocks), and played again on slot 0 on the left beside slot 1,
    which never played, on the right. Both channels must be the sound from its first sample, interpolated (#376), from
    the frame they were keyed on. Four builds of the driver each: as programs have it; as it was before #403
    (`SOUND_DRIVER_TEST_CA_UNWAITED`); with a model of an old CA (`SOUND_DRIVER_MODEL_CA_STALE`: after a key on, the
    first 4 reads of a slot's CA give the last read before it); and the control, the model with the driver as it
    was, whose left channel must lose the replay's start and whose right channel must not. The model is not the
    console: it shows that the driver doesn't depend on when CA changes, and that the check sees it when it does.
  - **The run** (native emulator, BIOS 1.01a (U), Windows, 02-12-2026, 1,600 frames a disc): every channel of the
    three builds that must pass is the sound from its first sample to its last, in 23 blocks (the stream) or 14 (the
    feed), the worst block's residual 5.5e-05 against the 0.001 bound, the floor model 0.66 off (#376). The driver as
    it was before #403 passes too: on the native it can't lose a replay's start. The control's replayed slot loses
    it, the left: the stream's first block 0.72 off the sound (45 failures), the feed's 1.0 (22 failures, its first
    blocks cleared under the slot); its right channel, the slot that never played, is the sound whole, as in the
    other builds. So with a CA that keeps the last play's for 4 reads, the driver of #403 starts the replay from its
    first sample and the driver before it doesn't.
  - Measured on the way, on the native: a stream's command keys its slot on after copying the ring's first block, so
    the second of two `STREAM`s sounded 1,034 outputs (23 ms) after the first; a feed of 6 blocks was ready to key on
    5 to 6 frames after its open (the driver clears 256 samples a pass), and two opened together 10 frames after.
    `scsp.h` says "some 10 ms a channel for 8 blocks": `//?` the native is about ten times that, and whether the
    native's 68000 or the figure is wrong isn't known (the console's own time isn't measured).
  - **Linux** (WSL, gcc, its own tools and SDK, round 3's native): the same result, and the 8 discs' `A.BIN` and the
    4 drivers byte for byte the Windows ones. `sound_stream`, `song`, `audio_stream` pass on both as before; on
    Windows `sound_pcm`, `cdda`, `fs_load` and `audio_stream`'s three controls too.
  - Not run: the console (#403's Done when, above); macOS.
- **The console's run for #403 is a disc of its own, `sound_ca`** (05-12-2026, #403). Its 68000 program
  (`sdk/tests/sound_ca/probe.c`) asks the console what the entry above couldn't: after KYONEX (ST-077-R2 p. 35), how
  many reads of the word at $408 (MSLC, CA, p. 88-89) still give the last play's CA. Three cases, each read for 24
  ticks of timer A (6,144 samples) right after its key on, as fast as its loop goes, every change of CA kept with its
  read and its tick: slot 31, never played since power on (the US BIOS keys only slot 0, the native's `--scsp-keys`;
  `//?` the other BIOSes weren't looked at); slot 1 played to CA 2, keyed off, 8 ticks for its release and keyed on;
  slot 2 played to CA 2 and keyed off and on at once, after its registers, as `slot_prepare()` does. A read's time is
  the case's own: the reads from its first tick to its last over 23 ticks.
  - **The check on the native**, `sdk/tests/sound_ca.py`: the 68000 ran to the end; each replay was at CA 2 before
    its key off; slot 31 gives 0 from its first read (a play starts at SA, p. 89); and every case's CA goes to 1 at
    tick 15 or 16, 4,096 samples after its key on (p. 89's unit), which says the probe reads CA's bits and counts its
    ticks right. The control, `sound_ca_model`, built with `SCA_MODEL_STALE` 4, gives the last play's CA for the first
    4 reads after a key on (as `SOUND_DRIVER_MODEL_CA_STALE`); the check must find 4 stale reads in both replays and
    none on slot 31. `nm`: the model's probe has its three `model_` variables, the plain one none.
  - **The run** (native, round 9's shared build of 9b621fac, BIOS 1.01a (U), Windows): passed. The probe: 0 stale
    reads in the three cases (the native's key on puts CA at 0 at once), 496 reads a tick (1.94 a sample), CA to 1 at
    read 7,931 to 7,932, 16.0 ticks. The control: 4 stale reads in both replays, 2.75 samples at its 372 reads a tick,
    none on slot 31.
  - Found on the way, in the probe: the case keyed off and on at once found timer A's request from its play still
    pending and counted it as a tick at its first read (CA to 1 at tick 17); it clears it before the key on now,
    without waiting for a tick. And a calibration loop that did nothing with CA went 1.8 times as fast as the reads'
    loop (911 reads a tick against 496): the compiler had dropped the comparison. Each case's own reads give the time
    now.
  - **On the console** (#439): boot `sound_ca.cue` (`sound_ca.py build/sdk --build-only --keep <folder>`) and
    photograph the screen once it says "done", about a second after the program starts. What it answers: a replay
    whose first change is to CA 2, then 0 at read N, kept the old CA for N reads, N / (reads a tick) x 256 samples. If
    every case's first change is to 0, the console's CA is the new play's from the first read, as the native's. If the
    old CA lasted a whole block (4,096 samples), CA alone can't tell the two plays apart and `ca_is_new()` needs
    another clock (the entry above's `//?`). `//?` The console's 68000 reads $408 at its own speed: the 496 reads a
    tick are the native's.
- **A song's tick waits for one slot's step of a feed or a stream, not for all of them** (05-12-2026, #17). The
  driver's loop gives each streaming slot a step (256 samples copied or cleared) and then looks at timer A's request
  (`song_service()`, polled: scsp/song.h). The review of 01-12 guessed that notes could start up to 26 samples late
  while a stereo feed plays; it was never run. `sdk/tests/song.py`'s fifth disc, `song_feed`, plays `song_play`'s song
  while a stereo feed of 8 blocks plays on slots 30 and 31, written at every frame (never an underrun).
  - **Measured** (the native, round 9's shared build of 9b621fac, BIOS 1.01a (U), Windows): the first key on or off of
    each of the song's 49 ticks came up to 7 samples after the tick in `song_play` (median 1), and up to 70 in
    `song_feed` (median 15). A tick's 17 events take some 89 samples one after the other in both, so its last came
    149 samples in. The cause: both slots' steps come before the look at the timer, and one channel's step took up
    to about 35 samples of output on the native's 68000.
  - **What changed**: `song_service()` is called after each slot's step too (`driver.c` 0.7.1), so a tick waits for
    one step at most, however many feeds and streams play: the first event of a tick now comes up to 47 samples in
    (median 7), the last of the 17 at 102. A pass longer than a tick would have lost a tick and moved the rest of the
    song; four stereo feeds at the old rate would have come near it. //? The console's 68000 step isn't measured;
    the fix doesn't depend on it.
  - **The check's tick** (`song_analysis.py`'s `tick_phase()`): it took the earliest line within half a tick of the
    first, which holds only while every line comes less than half a tick after its own. With the feed, before the
    fix, they spread over 149 samples and a chord late in its tick was read as the next tick's: four failures, none
    of them the driver's. It now puts the tick right before the first line after the longest stretch of the tick with
    no line. Its control: the old rule fails on that run (4 failures) and the new one passes; on `song_play`,
    `song_tempo` and `song_tracks`, and on `song_feed` with the new driver, both give the same tick.
  - `song_play`, `song_tempo` and `song_tracks` keep the same 160, 160 and 154 events in the same order with the new
    driver; their places in the tick move from -2 to +2 samples (the driver's code moved, as in the entry above). The
    other checks of the driver pass with it: `audio_stream.py` and its five controls, `sound_replay.py`,
    `sound_stream.py`, `sound_pcm.py`, `music_sample.py` and its control.
- **`audio_stream.py` checks the play's gain against the manual's level math** (05-12-2026, #17). It fitted the gain
  and checked only that it was above 0. Now: the slot's sample times what each stage leaves, the envelope at the top of
  its fastest attack held there by D1R and D2R at 0 (p. 40-41), TL (p. 72, Table 4.18), DISDL 7 (p. 86, Table 4.27, 0
  dB), DIPAN on its own side (Table 4.28, 0 dB) and MVOL 15, within half of TL's finest step (0.2 dB). //? The manual
  gives no levels for MVOL: 15, the loudest, is taken as 0 dB. The native gives -0.0085 dB on every disc that plays at
  TL 0. Its control, `--control level`, plays the loop at TL 0x10 (6 dB down, half the wave, p. 72, Figure 4.50): held
  to TL 0 it fails at -6.038 dB, held to its own TL it passes.
- **satasset's resampler reads each channel's samples in a row and adds stereo's two sums in one pass** (05-12-2026,
  #17). It was slow above 48 kHz because a kernel has as many taps as the input's rate asks (419 at 96 kHz, 836 at
  192 kHz, 105 at 48 kHz), each one tested against both ends of the sound, and the samples interleaved. Now the taps
  past either end are left out before the loop, each channel is copied in a row (the interleaved samples freed first,
  so it takes no more memory), and stereo's two sums are added in the same pass, each in its own order. The bytes
  are the same: the QOA file and `--wav`'s output of 30 s of stereo noise at 48, 96 and 192 kHz to 44.1 kHz, 12 runs
  of each interleaved and counterbalanced with the old build, every run the same hash; and one run each of 48 kHz to
  39,999 Hz (the kernel worked out at each sample), 96 kHz to mono and 48 kHz to 22,050 Hz mono. The time of a whole
  `satasset qoa` (Windows, MSVC, the emulator running beside it): 1.55 to 1.0 s, 2.43 to 1.25 s and 4.6 to 2.0 s, the
  new one faster in every pair. `satasset_test.py` passes.
- **More than one streamed sound at a time is its own issue** (05-12-2026, #17): `codec/stream.h` plays one sound
  through one partition of the CD block and one read ahead, and the drive reads one place at a time. Two sounds from
  the disc need either the read ahead to take turns between two files, with a seek each time, or the two interleaved
  in one file at build time, with none. Proposed as an issue with its Done when, not built.
- **A modern video decoder doesn't fit in two SH-2 at a size worth playing** (30-11-2026, #50). `sdk/tests/video.py`
  encodes a clip with x264 as H.264 baseline (one I frame, then P frames with one reference), decodes it on the
  native with h264bsd (Android's decoder, 42bcb5d, Apache 2.0, cloned by `--fetch` and only measured) and checks the
  hash of every frame against ffmpeg's decoder: H.264 decodes to the same bits in all of them. Windows, 2 s of a
  fractal being zoomed into, so the whole picture moves; the time is decoding alone, every frame after the first;
  "fastdecode" is x264's tuning, with no deblocking and no weighted prediction. Beside each one, ffmpeg's Cinepak at
  the same rate, the issue's yardstick, measured for quality and never decoded:

  | size | frames a second | tuning | kbps | ms a frame | longest | CPU of one SH-2 | heap | SSIM | Cinepak's SSIM |
  |---|---|---|---|---|---|---|---|---|---|
  | 320x224 | 15 | none | 989 | 677 | 737 | 1016% | 278 KB | 0.896 | 0.860 |
  | 320x224 | 15 | fastdecode | 991 | 570 | 637 | 855% | 278 KB | 0.896 | 0.860 |
  | 176x128 | 15 | fastdecode | 307 | 193 | 212 | 289% | 92 KB | 0.900 | 0.843 |
  | 160x112 | 10 | fastdecode | 154 | 151 | 168 | 151% | 75 KB | 0.986 | 0.865 |
  | 96x64 | 10 | fastdecode | 55 | 55 | 60 | 55% | 31 KB | 0.980 | 0.741 |

  The colour conversion and the copy to VRAM come on top, and only 96x64 at 10 frames a second leaves room for them.
  //? h264bsd is portable C: motion compensation and the transform in assembly, and the work split between the two
  SH-2, would lower it, but 320x224 at 15 needs a decoder 8.5 times faster just to take one whole SH-2. The clip moves
  everywhere, which is worse than most film and better than a cut; a real film is measured with `--movie`, and
  none was. So the next step is the issue's other road, a codec made for the Saturn: cells or paletted bitmaps,
  vector quantization and repeated blocks, palettes per scene, half a frame to each SH-2. Nothing of it is designed
  yet. The control: with a byte of the first clip flipped on the disc, its frames aren't ffmpeg's. The console, Linux
  and macOS not run.
- **Janus's job system: one table, only the master hands work out, and the slave's queue is two deep** (30-11-2026,
  #49). `cpu/job.h` (`cpu_job.c`). The master keeps the table of posted jobs (32) and is the only one that hands
  them out; the slave has a queue of its own that the master fills and the slave empties, and the DSP one job at a
  time that the master starts and collects. Every shared word has one writer and lives in the cache-through
  partition (`__uncached`), so no lock is needed: TAS.B between the two SH-2 is not relied on. Each side tells the
  other through the FRT's input capture (cpu_dual's notifications), so a waiting master watches a flag on its own
  chip and leaves the bus to the slave. The flag only says "look": what the slave has done is a count in memory, and
  the master reads that count again after it clears the flag, so two notifications that become one lose no job.
  Two jobs deep is enough for the slave to go from one to the next while the master runs its own; deeper leaves
  the slave with work an idle master can't take back at the end of a batch.
  - Coherence at the hand-off (the SH-2's cache has no snoop function, SH7604 hardware manual 8.5.2 and 8.5.3,
    p.227): the slave purges the job's argument block before it runs it, and the master what a job says it writes
    when it sees it done. Two coherence probes run before the steps and are what the controls fail; the workload
    goes through each cache several times over and shows no stale line.
  - The DSP's programs: `satdsp` assembles and disassembles the manual's command pages (`tools/dsp`), its test
    checks 2013 commands against a model of the manual's figures, and `saturn_add_dsp_program` runs it in the
    build. `saturn_headless` dumps, traces and breaks on the DSP with the same disassembler. The test found
    that the native's DSP left RA0 and WA0 as its memory had them: 0 now, a `//?`.
  - libmic3d's split posts each mesh's second half as a job only the slave may run, so a program and libmic3d share
    the slave. `render_cpus_set(RENDER_CPUS_SPLIT)` starts the job system unless the program already has, and
    nothing gives the slave's entry back; the slave must be one of `cpu_jobs_workers_set`'s workers while a mesh is
    drawn split. `mic3d_dual_stale` leaves the purge out of `cpu_job.c` now, not out of libmic3d's `slave.c`, so its
    lists need a new run on the console; `mic3d_dual`'s must still be equal in 32 of 32.
  - Measured on Windows (MSVC, the native, BIOS 1.01a (U)), on the merge with c80a1d8: `jobs.py` and its two controls
    pass; a step takes 9,762 us on the master alone and 6,518 us with the slave (1.50, faster in 24 of 24), and with
    the DSP 2,889 us (3.38), a figure that is the native's alone, since it runs a DSP program in no time. At 186e456
    plus #49 the same on Windows and on Linux (9,763, 6,452 and 2,832 us), with `dual.py`, `dual.py --stale` and
    `split.py` passing on both. `mic3d_dual` on the merge is in #346's entry below. macOS not run.
    //? On the console nothing is measured yet: the speedups, the DSP's DMA add number 2 between work RAM and its
    data RAM (`transform.dsp`), and what polling the DSP's end costs the slave (`cpu_job.c`). The disc is ready
    (`sdk/README.md` says what its first page must show), and #49 stays open until it runs there.
- **The performance meter compiles Janus's `vdp_sync.c` again, with its waits renamed, because ld's `--wrap` does
  nothing with LTO** (30-11-2026, #29). libmeter (`sdk/janus/libmeter`) has to time the waits, the start of the VDP1's
  drawing and Janus's V-blank handlers in any program, liblayer2d's and libgame2d's calls among them, and a program
  without it can't change by a byte, so there can be no hook in `vdp_sync.c`. `janus_vdp_sync.c` includes the same
  file with ten calls renamed, and `perf_meter.c` defines them under their own names. `-lmeter` goes before
  `-ljanus`, so ld takes this copy and never needs libjanus's object. The first way, `--wrap`, linked with no
  warning and timed nothing: GCC 14.3 ties the calls in the LTO step, before ld 2.44 sees them. `perf_meter.py` found
  it, with the waits at 0 and no drawings. Linking without LTO would have measured another program.
  - The master is always in one of four parts (work, Janus's handlers, waits and the meter), and each tick of its
    FRT goes to the one it is in, so they add up to the frame. Janus's wait for line 0 is the handlers', so #357
    doesn't change the work. Measured: the whole of `perf_meter.py` also passes on a copy of 99fb11aa's native, not
    committed, where VCNT counts from the display's first line. There, a frame that took two fields takes one, the
    handlers go from about 386,000 cycles to 2,700, and the work of 80,000 cycles is 82,300 on both.
  - The VDP1's end is the sprite draw end interrupt, and CEF is read once a field, at VBLANK-IN. That interrupt's
    level is 2, so VBLANK-IN's handler would go first if the two came together, as they always do on the native. A
    VBLANK-IN inside VBLANK-OUT's handler says nothing about a drawing that isn't over, because that handler may be
    waiting after the change that cut it. The first version didn't know this, and for `cut` it gave 812,864 cycles
    as the least, where the change was 363,354 after the start.
  - Hidden, the meter leaves NBG3 off and the program's 16 colours where dbgio puts its own. It changes both in one
    VBLANK-IN (#345, #355).
  - Measured on Windows (the native b6a2778e, whose `emu/` is 99fb11aa's; BIOS 1.01a (U)), each figure against the
    emulator's own cycles: the frame within 7 cycles, and equal to the sum of its parts; the four parts within
    1,900 (the meter's own time in each call and handler it times, which is in no mark); the slave within 100; the
    VDP1's interval within 340. Apart from those, 2 to 4 of the 112 frames, depending on the build, had a figure 256
    ticks off, from the native's reads of FRC with no TEMP register (#313). The four controls fail, each for its own
    reason. The 15 binaries compared are byte for byte 99fb11aa's, Pong, layer2d, text, mic3d_dual and the planes'
    among them.
    //? Linux, macOS and the console not run. The native's drawing takes the same time whatever its list (#387),
    so the test checks that the meter gives the machine's interval, and only a console can say what a list takes.
    Its work also found #388 (the zones with no count), #389 (RAMCTL's mode lost at start), #390 (the job counters)
    and #391 (`cpu_dual_slave_set` after the notification).
- **DSTA is read from the SCU DMA engine's own queue** (30-11-2026, #346). #329 gave a transfer its time and left
  the DMA status register (25FE007CH) reading 0, "stopped", so Janus, which asks DSTA whether a level is free
  (`scu_dma_level_wait`), started a level's next transfer over the one still running, and `mic3d_dual` waited for its
  list's end for ever. A read of DSTA now gives the operation bit (D0MV, D1MV, D2MV) of the level whose transfer runs
  and the standby bit (D0WT, D1WT, D2WT) of each one behind it, and 0 from the cycle a transfer's time is up (SCU
  User's Manual Figure 3.13, pp. 48-49). It is worked out from `scuDmaRuns` at each read and stored nowhere, so the
  read changes nothing and the save state, which keeps those transfers (below), keeps DSTA too, with no new version.
  `scu_dma_timing` checks the bits at the cycles before and after an end, on standby, after a save and a load, and
  that the state is the same after a read as before it; with the write's cycle set to 0 (the control) it fails the
  three cases that must see a bit. Not modelled, a `//?` in `system_bus.cpp`: the interrupted bits (D0BK, D1BK), the
  bus access bits (DACSA, DACSB, DACSD) and the DSP's (DDMV, DDWT). Measured on Windows: `dual.py` on `mic3d_dual`
  passes (17,436 us alone, 15,251 us split, 1.14, the hashes 7AE2063A and 4B9F85C8 as before #329), and the emulator
  at 186e456, with no DSTA (the control), doesn't reach its end in 2400 frames; ctest 37 of 37; the README's 47 mic3d
  and projection checks pass on the merge with c80a1d8, with #327's rule in the emulator too. The ten games at
  frames 900, 1800, 2700 and 3600, 186e456 against the same change on it: 40 of 40 the same picture.
- **X-Men vs. Street Fighter's missing sprites are a race in the game, not an early END** (#326, same phenomenon as
  #322). The sprite-stream decoder (0x06023210/12) does `MULS.W` and later `STS MACL`; the Timer 0 handler uses MACL
  too, and the game's interrupt dispatcher (0x060008F4) doesn't save MACH/MACL, so a Timer 0 interrupt between the
  two clobbers the product and the decoder writes a short command list. With #227's contention rule and an instant
  SCU DMA, Timer 0 fell in that window four times between frames 2300 and 3620; with the DMA's time (above) it falls
  there none, and the title at 3600, 3620 and 3800 is whole (225 commands at 3620, 652 at 3800; the issue's "about
  489" is the run without the rule, another moment of the same animation). Timer
  0's long path still lands inside the decoder about 576 times in that stretch, so the race can come back with other
  timing, as it can on the console.
  - **The console draws Ryu whole** (04-12-2026, #427): three boots of the attract on Sebas's Saturn (SAROO, the
    game's 4 MB RAM cart), each power-cycled and filmed with a phone from the "バトル!!" screen to the title logo (50,
    152 and 253 frames at ~29.5 fps, through WhatsApp), read frame by frame on a crop of Ryu's left side: his left
    edge and lower left are whole in every frame of the red and the yellow handshake, with no 16x16 hole showing the
    background. The native at a7ac8da9 agrees (frames 3517, 3560, 3600 and 3640 whole). Three boots do not rule out
    the race on the console, only show it is not the common case; #322's capture-card take stays the finer test.
    Not measured: a PAL console, a real drive's load times (the SAROO reads ~7x a 2x drive, so the attract reaches
    the scene with other timing than a disc would).
- **The picture edge to edge** (#261; Sebas, 29-11-2026: "no dejes margen de la pantalla con el output"): while a
  game runs in a window, the window keeps the picture's 4:3, so the picture touches every edge, and the in-game bar
  (play or pause, stop, development, full screen) floats over it and hides two seconds after the pointer stops.
  Whole-multiple scaling is an option, not the default, since it leaves a border; "Stretch to fill" covers a wide
  screen in full screen. None of it touches the frame hash (Virtua Fighter 2's 1,200 frames equal the headless's).
- **The save state is every chip's members, walked one way for saving and loading** (#264). Each chip has a
  `serialize(StateIo&)` (`<chip>_state.cpp`) that names every data member of its class: the ones that change while
  the machine runs are walked, the rest (wiring, configuration, caches, diagnostics) are named in a comment with the
  reason, so a member added later is a decision and not a silent gap. The list came from the class definitions
  themselves (a script over the headers), not from memory. `StateIo::io` takes only trivially copyable values and
  refuses a pointer at compile time; the caches are built again after a load (the bus's page table, the SH-2s'
  fetch shortcut). The state is taken between frames only, on the core thread. Its header names the version, the
  disc's product number and the BIOS's hash, so a state of another disc or BIOS is refused; a failed load puts the
  machine back as it was. The bytes are the host's (all three platforms are little-endian). The measure is
  `emu/tests/compare/save_state.py`: the run saved at frame N and the run loaded from that state give the same frame
  hashes past N and the same whole state at the end, with the uninterrupted run twice as the control.
- **A save state is untrusted input** (#333): a file players pass around. Every walk checks what it reads that a chip
  later uses as an index, a count, a position, a shift, a divisor or a length against what it indexes, with `StateIo`'s
  `require`, `ioIndex`, `ioCount`, `ioFixed`, `ioSized`, `ioMax`, `ioEachFixed` and `ioEachMax`; a value outside it is
  a `StateError`, and `loadState` puts the machine back. A length is checked before anything is resized. The format
  doesn't change and neither does what a valid state loads to. Checked:
  - Every `bool` is read as a byte of 0 or 1, and saved as one; every vector's length fits the bytes left.
  - **SH-2** (both): the PC history's position; the fetch shortcut's offset in the cache's data, its entry and way;
    the FRT's, WDT's and refresh timer's shift (under 32) and period (1 shifted by it).
  - **SCU DSP**: PC, TOP, the jump address (-1 or a program address), the data RAM's page and read address, CT0-3.
  - **68000**: the interrupt mask (0-7).
  - **Scheduler**: the queue's length (one event a type) and each event's type; the line count (0, as before
    the first frame, to 313) and the line.
  - **Machine**: the field's lines (0 to 313) and cycles; the master's PC history (its length, its count). With
    VRESO at 11B, the VDP1's height no taller than the VDP2's, whose buffers its composition reads.
  - **Bus**: the VDP1's VRAM, frame buffer and registers, the VDP2's VRAM, registers and color RAM at their sizes;
    the sprite window's length; the SCU's interrupt table (its length, each bit under 32) and each DMA transfer's
    level; every controller's kind; INTBACK's position in its collection; the line's cycles and the field's lines
    (`latchFieldTiming`'s values); the VDP2's timings a cycle (4 or 8) and write buffer (2 words); the MIDI-OUT count.
  - **CD block**: the sector buffers', partitions', filters' and TOC's lengths (a block the load itself makes gets
    them too); the free list's and each partition's length and buffers; the filters' and the drive's connections
    (none or 0-23); the first and last track; the transfer's list (its length, each buffer, none virtual in a write),
    position, filter, and the words left against the buffer they are in; the file system's partition and buffer
    position; the file table's count (254).
  - **Cartridge**: the memory's length, which its type fixes.
  - **VDP1**: the output's size and buffer; both banks (256 KB); the bank geometry (TVMR's three); the interlace
    step, color RAM mode, character size and command count.
  - **VDP2**: the size and every buffer of the frame by it; each composed image's screen; the field, first line, line
    step, band and forced field; the 32-bit view's and the rotation latches' lengths, each latch's table and line colour.
  - **SCSP**: the ring's positions and count; each slot's number, attenuation, attack accumulator, MDL, ISEL, IMXL,
    frequency shift, LFO position, waveforms and sensitivities; the DSP program's IWA, EWA, MASA and CRA; the CDDA
    ring's write offset and pending bytes; RBL and RBP.
  Not checked, because every use masks them or compares them only: addresses (VRAM, RAM, the DSPs' and the SH-2's),
  the VDP1's drawing position and return, the SCSP's modulation sources and TEMP addresses, switch values with a
  default. The SCSP's decoded program is zeroed when the engine is made: before the first decode a state carried the
  host's memory in it. A field added to a walk gets its check with it.
  Measured (02-12-2026, Windows, `emu/tests/machine/state_corrupt.cpp`, ctest `machine_state_corrupt`): 140
  corrupted states are each refused with the machine's state byte for byte as before, one more on a CD the load makes
  itself, and the machine's own states load (before the first frame too). Under AddressSanitizer the same, with no
  report. The control, that build with `StateIo::require` checking nothing: 137 of the 140 are accepted, and the bad
  CD the load makes; the other 3 are still refused by #264's length check. Running 3 frames on each of the 137
  (`--use`): 12 write outside their buffers by AddressSanitizer's report (the VDP1's frame buffer, output and display
  bank, 9 of the VDP2's buffers), a band step of 0 hangs the run, and 124 run with no report. Why each of those 124 is
  silent wasn't looked at one by one //? (an array inside a larger object, which the sanitizer doesn't guard, or a
  field 3 frames of an idle loop never use). `save_state.py` (saved at frame 1000, compared to 1400) is the same on
  ten games, seven of them on the US BIOS 1.00a and three on the Japanese 1.01: frames and final state byte for byte.
- **The save state keeps the SCU DMA's transfers in flight** (version 3; #264, #326): the merge of #264 with #329
  compiled and left them out, since nothing makes a new member part of the walk. A loaded run would then have lost
  the end interrupt of a transfer still running, and started the next one before the engine was free.
  `scu_dma_timing` loads a state with one transfer running and one on standby and checks both ends and the wait of one
  started after the load. `scuDmaTime` and `segmentCut` hold nothing between frames and stay out.
- **A frame handed to the window is ordered by its own count, not by the machine's frame number** (`Frame::order`,
  #264). The number goes back when a state of an earlier frame is loaded, and the window took only a higher one, so
  the picture stayed still until the game passed the frame it had been at: over a minute after going from frame 5,000
  back to 1,000. `app_core_thread` checks the frame a load hands over and the one after it.
- **Full screen by Alt+Enter or the menu changes the setting too** (#264): the settings apply again when a game starts
  or closes, and would otherwise take the window out of full screen.
- **The player's files live in SDL_GetPrefPath's folder** (#264), or `--data`'s: `settings.ini` (a global section, a
  section per game by product number whose keys override the global ones, hand-editable; the gallery's folders,
  downloads and BIOS too, taken over once from the `library.ini` of #263's first commits, which stays where it was), `logs/saturn.log` with the run before
  kept as `saturn.previous.log` (std::cerr, std::clog and SDL's log, line by line with the time), `states/<product>/`
  and `backup/<product or shared>.internal.bkr` and `.cart.bkr`. A pad's mapping is keyed by its SDL GUID in the
  global section: it follows the pad, not the game. The region is the SMPC's area code: the BIOS header's as before,
  the disc's (only J, U and E: `mapRegions` and the SMPC's table disagree on 'A'), or forced.
- **The log writes the stream's own buffer under its lock too** (#264): `TeeBuf` passed each piece on before taking
  it, and that buffer needn't take two threads at once. In `app_log_file` it is a string's, and its two writers
  corrupted the heap in 15 of 60 runs on Windows (0xC0000374 or 0xC0000005); with it under the lock, in none of 200.
- **The known BIOSes are the dumps in htmlsaturn's `bios/`** (#264): their FNV-1a 32 hashes, measured on
  29-11-2026, name a BIOS the emulator was measured with; any other file with the dump's "BTR" header at 800H is
  accepted as a Saturn BIOS and said to be unmeasured; anything else is refused.
- **Settings is a page of the whole window, not a tab of the guide** (#264, Sebas 29-11-2026: "hacelo pantalla
  full completa, para bios, controles, expansion, directorios de trabajo"). It follows local/ui.pen's "Settings ·
  Video" and "Settings · Controllers": a 280-point side bar of sections with the Global / game switch, and groups of
  rows. The guide's Settings and Controllers tabs open it on a section; a running game stays paused under the guide
  while it is open, and B or Esc goes back. The cartridge (Expansion) is a setting per game too: the disc is
  mounted first, so the window puts the game's cartridge in the slot again before the first frame
  (`machine::chooseCartridge`), the same path `--cart` takes.
- **The pad goes in and out of every Settings section** (#264, found joining #263). Dear ImGui's own Right only
  crosses to a row level with the section's name, so the pad entered two of the nine sections with rows; now Right or
  A on the name goes to its first row. Left with nothing at its left goes back to that name, and a Left that lands on
  another section's name does too, so it doesn't change section. The page opened again on a section used to go back
  to the one it was left on: ImGui gives the window that appears a first focus of its own on the next frame, so the
  name's focus is set until a frame starts with it. It is set with `SetFocusID`: a focus asked for with
  `SetKeyboardFocusHere` is cancelled when the row that still has it is drawn after the request. `app_settings_page`
  checks the ten sections, in both directions; each rule taken out fails it.

- **The disc's compressed files are LZSA2, provisionally: the unpacking is the console's, the load time waits for
  a real drive** (29-11-2026 and 30-11-2026, #34). Seven ways of putting a file on the disc were measured with
  `sdk/tests/compress.py`, on the native emulator and on the console: the file as it is (`copy`, memcpy), libbcl's
  four decoders as they were (RLE, LZ77 and Huffman by Marcus Geelnard, zlib licence; PRS by fuzziqer, no licence
  written, only his word that it may be used with credit), LZ4 1.10.0's block format (BSD-2-Clause, its HC
  compressor at level 12) and LZSA 1.4.1's LZSA2 (zlib; its compressor's match finder CC0 and libdivsufsort MIT,
  host side only). The host tool is `satpack <format> <in> <out>` (`tools/pack`), which decodes every stream with
  the decoder the SH-2 runs before it writes it.
  - **The corpus** is what the SDK's tools write, from the samples' sources: satasset's sprite4, sprite8 and
    sprite16, tile4 and tile8 with their maps, two PCM files, a mesh and its texture, and `hello`'s A.BIN (12
    files, 195,945 bytes). PCM8 (a generated tone) and MTEX (a flat texture) are synthetic and compress as no game
    file does; the samples' pictures are small (32 to 4,096 bytes), so A.BIN (88,248), the one real program, is
    the file the choice is read from.
  - **The method**: each file's stream is read from the disc with cdfs (`cd_block_sectors_read`) and unpacked to
    high work RAM, VDP1 VRAM and VDP2 VRAM, 7 reps, the candidates' order rotated each rep so each takes every
    position; master SH-2 alone, cache on and purged before each unpack, interrupts masked, the display off; times
    by the FRT (#114). Every read and every output is checked against the file's CRC (Janus's `crc`, CRC-8), the
    first rep's output byte for byte too (a CRC-8 misses one damage in 256), and 64 guard bytes after each output.
  - **Every output is the file, on both**: the 84 outputs, no read failing its CRC, no guard touched, on the
    native (Windows and Linux) and on the console (disc 0.2.0 `N-34 compress a75929a6`, SAROO firmware 0.9, read
    from 12 photos of its pages, SPR8's page not photographed). The SAROO's reads of many sectors at once (A.BIN,
    44 sectors in one `cd_block_sectors_read`) gave the right bytes.
  - **A.BIN, the emulator (disc 0.2.0) and the console (the same disc)**, cycles per byte of the file:

    | candidate | bytes | of the file | HWRAM emu | console | VDP1 emu | console | VDP2 emu | console | load ms emu (2x) | console |
    |---|---|---|---|---|---|---|---|---|---|---|
    | copy | 88,248 | 100.0% | 2.02 | 2.2 | 3.69 | 3.0 | 2.16 | 2.2 | 295.7 | `//?` #324 |
    | RLE | 41,456 | 47.0% | 8.44 | 8.4 | 9.69 | 9.5 | 8.71 | 8.7 | 175.2 | `//?` #324 |
    | LZ77 | 33,114 | 37.5% | 11.27 | 11.3 | 47.56 | 52.8 | 39.88 | 41.2 | 157.1 | `//?` #324 |
    | Huffman | 47,965 | 54.4% | 197.58 | 205.3 | 197.58 | 205.3 | 197.58 | 205.3 | 814.8 | `//?` #324 |
    | PRS | 32,016 | 36.3% | 12.66 | 12.7 | 52.21 | 56.2 | 43.97 | 45.3 | 155.9 | `//?` #324 |
    | LZ4 | 31,769 | 36.0% | 15.32 | 15.3 | 68.83 | 71.6 | 56.55 | 58.3 | 163.8 | `//?` #324 |
    | **LZSA2** | 27,826 | 31.5% | 20.10 | 20.7 | 72.09 | 75.1 | 60.94 | 61.9 | 162.0 | `//?` #324 |

    Into high work RAM the decoders agree within 3% (Huffman 3.9%; the copies are read off the screen to one
    decimal, 2.2 against 2.02); into VRAM the console is 1.6 to 11% slower for the LZ decoders (their back
    references read VRAM, #117), and the copy to VDP1 is faster on the console (3.0 against 3.69).
    **The load time can't be read from the console's run**: the SAROO is not a drive. It reads A.BIN as it is in
    41.9 ms (the emulator's 2x drive 296.1; ~1,050 sectors a second against 150), so on the SAROO the loads (read +
    unpack to high work RAM) are copy ~49 ms, RLE ~49, LZ77 ~55, PRS ~59, LZ4 ~68, LZSA2 ~84, Huffman ~700: there
    no LZ pays for A.BIN, where on a 2x drive every one does. The column waits for a real drive (#324).
  - **The whole corpus on the emulator** (0.1.0's run, each file's median summed; load = read + unpack to high work
    RAM): copy 100.0%, 750.9 ms; RLE 75.6%, 701.7; LZ77 18.1%, 317.9; Huffman 67.0%, 2,282.3; PRS 18.3%, 313.7;
    LZ4 17.4%, 335.6; LZSA2 15.1%, 303.9. The sums favour LZSA2 in time through the synthetic PCM8 and MTEX (LZSA2
    unpacks their long matches at 5.2-5.5 c/B, LZ4 at 9.4-9.6): on A.BIN the order is the other way. The per-file
    table (84 rows, with spreads and how many of the 7 reps each load beat the copy's) is what `compress.py`
    prints and writes to `table.md`; the console's per-file figures are the next bullet's.
  - **The whole corpus on the console, file by file** (0.2.1's run, 30-11-2026, read off its 12 pages; the emulator's
    figure beside each is c80a1d8's run of the same program on Windows, `build/merge-1130/one-77.log`; 7 reps each, the
    median; the stream sizes and ratios on the pages are the build's, all 84 checked):

    Into high work RAM, cycles per byte of the file, emulator / console:

    | file | copy | rle | lz77 | huffman | prs | lz4 | lzsa2 |
    |---|---|---|---|---|---|---|---|
    | SPR4 | 3.6 / 4.1 | 18.1 / 18.4 | 16.5 / 16.8 | 166 / 171 | 18.3 / 18.6 | 25.2 / 25.6 | 37.5 / 37.9 |
    | SPR8 | 2.8 / 3.0 | 17.4 / 17.5 | 13.8 / 14.0 | 491 / 500 | 15.2 / 15.3 | 13.8 / 14.0 | 10.1 / 10.2 |
    | SPR16 | 2.1 / 2.3 | 15.2 / 15.2 | 8.0 / 8.1 | 219 / 227 | 8.5 / 8.5 | 11.1 / 11.1 | 8.2 / 8.5 |
    | TIL4 | 6.1 / 6.8 | 16.8 / 17.5 | 19.9 / 20.6 | 321 / 324 | 23.5 / 24.2 | 19.8 / 20.6 | 17.6 / 18.6 |
    | MAP4 | 5.1 / 5.7 | 17.7 / 18.3 | 21.1 / 21.8 | 99.0 / 102 | 22.9 / 23.4 | 37.7 / 38.3 | 45.4 / 46.3 |
    | TIL8 | 2.5 / 2.8 | 11.5 / 11.6 | 14.2 / 14.3 | 179 / 185 | 15.4 / 15.5 | 21.8 / 21.9 | 29.1 / 29.7 |
    | MAP8 | 14.2 / 16.3 | 29.5 / 31.8 | 30.8 / 33.0 | 152 / 155 | 39.0 / 41.0 | 44.5 / 47.3 | 61.8 / 64.0 |
    | PCM8 | 2.0 / 2.2 | 16.6 / 16.5 | 6.6 / 6.6 | 304 / 315 | 6.9 / 7.0 | 9.4 / 9.4 | 5.2 / 5.3 |
    | PCM16 | 2.1 / 2.3 | 16.6 / 16.6 | 6.8 / 6.9 | 262 / 271 | 7.2 / 7.2 | 9.7 / 9.8 | 10.7 / 11.6 |
    | MESH | 2.7 / 2.9 | 14.9 / 15.0 | 11.7 / 11.9 | 95.2 / 98.9 | 11.7 / 11.8 | 20.1 / 20.3 | 18.7 / 19.3 |
    | MTEX | 2.0 / 2.2 | 16.6 / 16.5 | 6.7 / 6.7 | 128 / 132 | 7.0 / 7.0 | 9.6 / 9.6 | 5.5 / 5.7 |
    | ABIN | 2.0 / 2.2 | 8.4 / 8.4 | 11.3 / 11.3 | 198 / 205 | 12.7 / 12.7 | 15.3 / 15.3 | 20.1 / 20.7 |

    Into VDP1 VRAM, cycles per byte of the file, emulator / console:

    | file | copy | rle | lz77 | huffman | prs | lz4 | lzsa2 |
    |---|---|---|---|---|---|---|---|
    | SPR4 | 5.3 / 4.9 | 19.2 / 18.4 | 50.9 / 52.6 | 166 / 171 | 56.6 / 58.3 | 86.1 / 86.6 | 97.8 / 98.1 |
    | SPR8 | 4.5 / 3.9 | 17.6 / 17.5 | 39.7 / 40.8 | 492 / 500 | 40.9 / 42.1 | 44.2 / 43.9 | 24.1 / 24.2 |
    | SPR16 | 3.8 / 3.2 | 15.9 / 15.4 | 58.5 / 63.9 | 219 / 227 | 58.8 / 62.6 | 62.9 / 65.5 | 32.0 / 33.4 |
    | TIL4 | 7.8 / 7.5 | 17.9 / 17.9 | 35.0 / 36.1 | 321 / 324 | 39.0 / 40.1 | 37.4 / 36.3 | 36.3 / 37.3 |
    | MAP4 | 6.8 / 6.4 | 19.2 / 18.4 | 60.3 / 62.3 | 99.0 / 102 | 66.9 / 68.8 | 126 / 126 | 117 / 117 |
    | TIL8 | 4.2 / 3.6 | 12.8 / 12.4 | 49.4 / 51.2 | 179 / 184 | 53.4 / 55.3 | 87.5 / 88.5 | 90.5 / 91.5 |
    | MAP8 | 16.0 / 16.8 | 31.8 / 31.8 | 54.8 / 57.0 | 152 / 155 | 74.8 / 77.8 | 88.0 / 88.5 | 99.8 / 101 |
    | PCM8 | 3.7 / 3.0 | 16.8 / 16.5 | 58.2 / 66.6 | 304 / 315 | 58.2 / 63.9 | 60.1 / 66.0 | 22.2 / 24.0 |
    | PCM16 | 3.8 / 3.2 | 16.9 / 16.6 | 57.7 / 65.4 | 262 / 271 | 57.8 / 63.1 | 59.6 / 62.5 | 57.5 / 61.3 |
    | MESH | 4.4 / 3.8 | 16.9 / 15.8 | 61.2 / 64.1 | 95.2 / 98.8 | 61.7 / 64.5 | 84.7 / 86.5 | 56.2 / 58.0 |
    | MTEX | 3.7 / 3.1 | 16.8 / 16.5 | 58.6 / 66.5 | 128 / 132 | 58.7 / 63.9 | 60.7 / 64.0 | 25.3 / 26.7 |
    | ABIN | 3.7 / 3.0 | 9.7 / 9.5 | 47.6 / 52.8 | 198 / 205 | 52.2 / 56.3 | 68.8 / 71.6 | 72.1 / 75.1 |

    Into VDP2 VRAM, cycles per byte of the file, emulator / console:

    | file | copy | rle | lz77 | huffman | prs | lz4 | lzsa2 |
    |---|---|---|---|---|---|---|---|
    | SPR4 | 3.8 / 4.0 | 18.1 / 18.4 | 43.8 / 45.2 | 166 / 171 | 48.9 / 50.4 | 71.1 / 73.1 | 84.4 / 86.0 |
    | SPR8 | 2.9 / 3.1 | 17.4 / 17.5 | 34.2 / 35.2 | 491 / 500 | 35.5 / 36.5 | 36.0 / 37.1 | 19.4 / 19.4 |
    | SPR16 | 2.3 / 2.3 | 15.2 / 15.2 | 47.9 / 49.8 | 219 / 227 | 48.2 / 50.1 | 52.1 / 53.9 | 27.3 / 27.3 |
    | TIL4 | 6.2 / 6.8 | 16.9 / 17.6 | 31.8 / 32.8 | 321 / 324 | 35.8 / 36.8 | 30.8 / 31.9 | 30.5 / 31.3 |
    | MAP4 | 5.2 / 5.8 | 17.8 / 18.3 | 52.4 / 54.1 | 99.1 / 102 | 58.2 / 59.9 | 105 / 107 | 101 / 103 |
    | TIL8 | 2.7 / 2.8 | 11.7 / 11.8 | 42.0 / 43.3 | 179 / 184 | 45.6 / 47.0 | 72.0 / 73.9 | 77.1 / 78.7 |
    | MAP8 | 14.5 / 16.3 | 29.8 / 31.8 | 49.5 / 52.3 | 152 / 155 | 68.0 / 71.0 | 75.8 / 78.8 | 91.8 / 93.8 |
    | PCM8 | 2.2 / 2.2 | 16.6 / 16.5 | 47.2 / 49.2 | 304 / 315 | 47.3 / 49.2 | 49.8 / 51.7 | 18.9 / 18.9 |
    | PCM16 | 2.3 / 2.3 | 16.6 / 16.6 | 46.8 / 48.7 | 262 / 271 | 47.0 / 49.0 | 49.4 / 51.2 | 48.3 / 48.5 |
    | MESH | 2.8 / 3.0 | 14.9 / 15.0 | 50.9 / 52.7 | 95.2 / 98.8 | 51.3 / 53.2 | 70.2 / 72.2 | 48.2 / 48.7 |
    | MTEX | 2.2 / 2.2 | 16.6 / 16.5 | 47.6 / 49.5 | 128 / 132 | 47.7 / 49.6 | 50.3 / 52.2 | 21.5 / 21.5 |
    | ABIN | 2.2 / 2.2 | 8.7 / 8.7 | 39.9 / 41.2 | 198 / 205 | 44.0 / 45.3 | 56.5 / 58.3 | 60.9 / 61.9 |

    The reads, ms (the median of 7), the emulator's 2x drive / the SAROO (a stream's sectors: its bytes over 2,048, rounded up):

    | file | copy | rle | lz77 | huffman | prs | lz4 | lzsa2 |
    |---|---|---|---|---|---|---|---|
    | SPR4 | 9.9 / 0.3 | 11.4 / 0.3 | 11.5 / 0.2 | 10.7 / 0.2 | 14.1 / 0.2 | 10.7 / 0.2 | 10.3 / 0.2 |
    | SPR8 | 9.6 / 0.4 | 10.4 / 0.4 | 9.5 / 0.3 | 9.2 / 0.5 | 8.7 / 0.3 | 9.1 / 0.3 | 13.0 / 0.3 |
    | SPR16 | 18.6 / 2.0 | 19.4 / 1.8 | 13.7 / 0.3 | 17.7 / 1.4 | 14.1 / 0.3 | 11.0 / 0.3 | 9.5 / 0.2 |
    | TIL4 | 12.2 / 0.2 | 12.2 / 0.2 | 12.2 / 0.2 | 12.2 / 0.2 | 8.8 / 0.2 | 12.2 / 0.2 | 12.2 / 0.2 |
    | MAP4 | 11.0 / 0.2 | 12.2 / 0.2 | 12.2 / 0.2 | 11.8 / 0.2 | 11.0 / 0.2 | 11.5 / 0.2 | 11.1 / 0.2 |
    | TIL8 | 10.7 / 0.5 | 9.1 / 0.4 | 14.9 / 0.3 | 13.3 / 0.3 | 14.1 / 0.3 | 12.9 / 0.3 | 11.0 / 0.3 |
    | MAP8 | 12.2 / 0.2 | 12.6 / 0.2 | 12.9 / 0.2 | 12.5 / 0.2 | 12.2 / 0.2 | 12.6 / 0.2 | 12.6 / 0.2 |
    | PCM8 | 274.8 / 38.6 | 271.4 / 38.6 | 11.9 / 4.1 | 237.3 / 34.2 | 10.1 / 1.0 | 15.3 / 0.5 | 15.3 / 0.4 |
    | PCM16 | 23.2 / 2.1 | 25.5 / 2.1 | 12.2 / 0.2 | 17.4 / 1.7 | 9.9 / 0.2 | 10.3 / 0.2 | 9.5 / 0.2 |
    | MESH | 14.5 / 0.4 | 9.9 / 0.3 | 9.5 / 0.2 | 14.1 / 0.2 | 11.0 / 0.2 | 14.1 / 0.2 | 13.3 / 0.2 |
    | MTEX | 57.6 / 11.0 | 65.9 / 10.1 | 13.7 / 4.0 | 27.2 / 6.4 | 14.1 / 0.3 | 13.3 / 0.2 | 9.1 / 0.2 |
    | ABIN | 296.1 / 41.9 | 147.5 / 21.3 | 119.7 / 18.3 | 166.5 / 24.6 | 113.1 / 17.1 | 113.5 / 17.6 | 95.6 / 15.9 |

    Of the 252 unpack figures the console is within 5% of the native on 199 and within 10% on 233. The LZ decoders:
    into high work RAM the console is 0 to 8.6% slower (LZSA2 on PCM16 the 8.6%), into VDP1 VRAM up to 14.4% slower
    (LZ77 on PCM8, MTEX and PCM16: the long matches read back from VRAM, #117) and 3% faster at most, into VDP2 VRAM
    0 to 5.7% slower; Huffman 1 to 4% slower on every file and destination; RLE within 2% but on the tiny files. The
    copies (memcpy, the source not in the cache) are where the two differ most: into high work RAM the console is 8 to
    14% slower (2.2 against 2.02 on the big files, 16.3 against 14.25 on MAP8's 32 bytes) where the control, whose 2 KB
    source is in the cache, agrees within 0.6%, so the gap is in the uncached reads (`//?`, evidence for #116 and #117,
    not posted); into VDP1 VRAM the console is 12 to 19% faster on every file of 512 bytes or more (3.0 against 3.69 on
    A.BIN, 0.2.0's finding, on PCM8, MTEX, PCM16 and SPR16 too), into VDP2 VRAM within 2% on the files over 4 KB and up
    to 12% slower on the tiny ones.
  - **Reps and spread** (the slowest rep less the fastest, over the median): on the emulator, of the 252 unpack
    figures 231 spread 1% or less and 241 under 5%; the 11 others are a single slow rep, on files of 140 bytes or
    less but one (PCM16's copy to VDP1, 12.8%; `//?` why, interrupts are masked). The reads spread more on small
    files (up to 74%): a read waits for its sector to come round. On the console single reads of tiny files were
    sometimes very slow (MAP8's LZSA2 stream once ~29 ms for a 0.2 ms read, a 14,375% spread; MAP4's LZ77 2,655%):
    the medians aren't moved, and the trace disc's run (below) didn't show them, so they are the SAROO's, now and
    then, not the file's. **0.2.1's run** (30-11-2026): of the console's 252 unpack figures 218 spread 1% or less, 243
    2% or less and 251 5% or less (the one over: MAP4's RLE into VDP2 VRAM, 13.7%, a single rep; `//?` read off the
    photo with doubt). The reads: 70 of 84 within 5%; MTEX's four big streams over 30% (copy 33.8%, Huffman 57.6%,
    LZ77 92.1%, RLE 97.8%, `//?` the digits read with doubt, the tens are clear), and three one-sector streams with
    one read of 3 to 13 ms against their 0.2 ms median: MAP8's copy (1,561%), MAP4's LZ77 (2,651%) and MAP8's LZSA2
    (6,204%). MAP4's LZ77 and MAP8's LZSA2 were 0.2.0's two as well, so the slow read belongs to the stream and not to
    chance (`//?`: the SAROO fetching the next block of the image from its SD, probably; not measured, and the SAROO's
    in any case). Of a piece: PCM8's and MTEX's LZ77 streams, one sector each, read in 4.0 and 4.1 ms every rep
    (spreads 0.3% and 92%) where every other one-sector stream reads in 0.2 to 0.5 ms.
  - **Why LZSA2 still, on the console's CPU figures**: of the two decoders bounded by the output's size (the only
    ones that refuse a damaged stream instead of writing past the output, #34's flipped byte), LZSA2's stream is
    smaller than LZ4's on 10 of the 12 files (A.BIN 27,826 bytes against LZ4's 31,769, 12% less; the corpus 13% less),
    which is less disc to read and a smaller buffer for the stream. It costs CPU: on A.BIN the console unpacks it
    35% slower than LZ4 into high work RAM (20.7 against 15.3 c/B, 17.7 ms more at 26.85 MHz) and 5-6% slower into
    VRAM, the slowest of the four LZ decoders on A.BIN in every destination (0.1.0's "fastest into VRAM" came
    from the corpus sums, above). On a 2x drive the load is a wash: LZSA2's two sectors less are ~13 ms at 150
    sectors a second against its 17.7 ms more of unpacking, so LZ4 by ~4-5 ms of ~160 by the nominal rate, LZSA2 by
    1.8 ms on the emulator's drive (163.8 against 162.0 ms). The break-even is a read cost of ~121 cycles a stream
    byte (5.4 c/B × 88,248 over 3,943 bytes): a drive slower than that per byte favours LZSA2, a faster one LZ4
    (a 2x drive's nominal rate is 87).
    So LZSA2 stays for its size while the load is even; **LZ4 is the choice if the real drive (#324) loads it
    faster, or if loads happen during play where the CPU time counts**. The switch is `FS_PACK_FORMAT`, one line
    (`sdk/janus/libbcl/fs_pack.h`, #34's API, 91b38c5). LZ77 and PRS unpack fastest but aren't bounded, and PRS
    has no written licence for an MIT SDK; RLE's load is behind every LZ's on A.BIN (175 ms, emulator) and beats
    the copy's on only two files more (TIL8, MESH); Huffman loads slower than the copy on every file.
  - **The decision after the console's 0.2.1 run (30-11-2026): LZSA2 stays, `FS_PACK_FORMAT` unchanged.** The console's
    CPU figures are 0.2.0's again: on A.BIN LZSA2 unpacks at 20.7 cycles a byte into high work RAM against LZ4's 15.3
    (35% slower), 75.1 against 71.6 into VDP1 VRAM, 61.9 against 58.3 into VDP2 VRAM; over the corpus (each file's
    median, weighed by its bytes) the two are even into high work RAM (12.70 against 12.26) and LZSA2 well ahead into
    VRAM (48.8 against 68.4 into VDP1, 39.8 against 54.9 into VDP2: PCM8's and MTEX's long matches), with 13% less
    disc. What would switch the line to LZ4 is #324's measurement alone: the same disc on the console's own drive
    loading A.BIN faster as LZ4. The break-even is ~121 cycles a stream byte; a 2x drive's nominal rate is 87 and the
    SAROO's ~13 (A.BIN as it is in 41.9 ms), so on the SAROO no LZ pays on A.BIN (the copy loads in 49 ms with its
    memcpy, LZ4 in 68, LZSA2 in 84) and every LZ pays on the four compressible files (SPR16, PCM8, PCM16, MTEX; LZSA2
    loads fastest on three, 0.7 ms behind LZ77 and PRS on PCM16); the one-sector files cost 0.2 ms either way. A load
    during play, where the CPU time is the cost, is LZ4's case whatever the drive.
  - **Into VRAM an LZ decoder is 3.8 to 6 times slower than into high work RAM** (the console 3.6 to 4.7 times on
    A.BIN's VDP1 column): its back references read what it wrote, and a VRAM read costs 40 to 46 cycles (#117).
    So an LZ file meant for VRAM is better unpacked to high work RAM and copied (by the CPU or the SCU's DMA),
    which this test did not measure.
  - **The controls**: the flipped byte (file 0's middle byte of the stream) is caught by both bounded decoders, on
    the emulator and the console alike (LZ4: its output fails the CRC; LZSA2: the stream refused). **The memcpy
    control's reference is the console's run**: newlib's longword loop (`L_al4both_loop`, the linked code
    checked) takes 6.16 cycles an iteration to high work RAM, 12.16 to VDP1 VRAM and 6.22 to VDP2 VRAM (display
    off) on the console. 0.1.0 predicted 6.48, 11.70 and 6.57 from the SH7604's states and #117's figures (a
    spaced store holding the CPU for its whole time): the console is 4.9%, 3.9% and 5.3% off it and the native
    within 0.7% of the console (6.12, 12.21, 6.21), so the prediction, a sum of figures measured apart, was what
    was wrong (below the console on VDP1 VRAM, above it on the other two), and the native's write model is right
    with three instructions between two stores. #325 asks about one or two, which this doesn't tell. Since 0.2.1 the
    control checks against the console's figures within #34's 1%: the native passes (0.2.1: 6.12, 12.21 and 6.24,
    0.58%, 0.37% and 0.37% off). The console's own run of 0.2.1 (30-11-2026) gives 6.16, 12.17 and 6.22, 0.00%,
    0.08% and 0.00% off its reference: the figures hold from one run and disc to the next (0.2.0's 29-11, 0.2.1's
    30-11).
  - **The display on, the trace disc** (`P-34 trace 6693c028` on the console): the same outputs and controls;
    memcpy to high work RAM 6.15 and VDP1 12.18 (the display doesn't touch them), to VDP2 VRAM 28.16 with the
    display on against the native's 29.53. Into VDP2 VRAM with the display on the LZ decoders agree within ~3%,
    but what writes without reading back is slower on the native: Huffman's isolated byte writes cost the console
    ~45 c/B over its high work RAM figure on A.BIN, the native ~134 (PCM8 ~13 against ~176, MTEX ~85 against
    ~155), RLE 12% slow on A.BIN, the memcpy 4.9%. That is #228's model (the CPU's VDP2 VRAM access with the
    display on waits for the cycle patterns' slots): the native makes an isolated write wait far longer than the
    console does. Evidence for #228, not posted there yet.
  - **Bugs found on the way**: libbcl's PRS compressor read past its input in its last two bytes and, when what lay
    there matched, wrote a copy past the file's end, which the decoder then wrote past the output (satpack's guard
    caught it on SPR16); its search now checks the bounds before it compares. LZSA's `lzsa_decompress_inmem` bounds
    a block by what is left of the output plus the window, so a damaged block could write the window's size past
    the output; Janus's `bcl_lzsa2_decompress` bounds it by what is left. libbcl's PRS decoder kept a pointer in a
    `uint32_t`, which the host's 64 bits cut. satpack's output buffer is zeroed: libbcl's Huffman writes only the
    bits it uses, and its last byte kept what the buffer held (MAP8's stream ended 0x1D on Linux, 0x01 on
    Windows). A file page's rows went past the screen's 40 columns when a figure had more digits (Huffman's
    three-digit c/B, MAP4's VRAM rows) and wrapped, cutting the read: 0.2.1 prints a field whole when its decimal
    doesn't fit.
  - **Linux** (WSL, gcc, its own build of the tools, the native and the SDK): 0.1.0's checks, tables and record
    word for word the Windows one; the 84 corpus files, `corpus.h` and the disc's program byte for byte the same,
    0.2.0's two programs too; the ISOs differ only in their dates (sectors 16 and 20 to 22: the run doesn't set
    `SOURCE_DATE_EPOCH`). macOS not run.
  - **The console's runs and the discs**: 0.1.0 (`K-34 compress a978da75`) measured with the display off from the
    start and drew nothing before the end; on the console it stayed black far longer than the emulator's two
    minutes, and whether it hung or was only slow is open (`//?`: how long it was given isn't known). 0.2.0 puts
    bars on the back screen (a colour a line, CPU writes between the phases: the phase's colour on top, white,
    yellow, cyan, green, magenta for boot, memcpy, open, measure, flip; below, a bar a corpus file) with the
    display on for the first 3 s, and the trace build (`COMPRESS_TRACE`) keeps the display on and names each step.
    On the console N-34 showed the bars for the 3 s, then black while it measured, the SAROO's light blinking,
    then its pages, after **about 3 minutes** (Sebas, by eye) against the emulator's ~2, though the SAROO's reads
    are ~7 times faster and the unpacking within a few %. **0.2.1's run, timed by hand (30-11-2026): 1:58 from the
    SAROO's launch to the first page**, a few seconds either way, so there is no extra minute: 0.2.0's three were the
    eye's. Of those 118 s the record times 66 (the reads 2.3 s, the unpacking 64.1 s, Huffman's 37.8 of them); the
    rest is the boot (the BIOS's and the SAROO's, the 3 s of bars), the checks the record doesn't time (CRC-8 over
    33 MB, memset over 29 MB, memcmp over 4 MB) and the 84 opens with the CD block's commands between the reads. On
    the native the timed part is 82 s (the reads 20.1 s on its 2x drive, the unpacking 61.6 s). So with the
    display off the console shows black even with BDCLMD 1 and a back screen of a colour a line (#249's question,
    for this case: the native's black). 0.2.0 against 0.1.0 on the native: the sizes, statuses, flipped byte and
    failures the same, the unpack medians 245 of 252 within 1% (at most 1.75%), the reads 1% on average (up to
    47.6% on a small file): not the same record, as the code moved and the 3 s move every read on the disc's turn.
    0.2.1 (the console's memcpy reference, the 40 columns) was `Q-34 compress 3d69dead` on the SAROO's SD until the SD
    was cleaned after the 29-11 hang. **The console ran 0.2.1 on 30-11-2026** as `R-34 compress af55f4f0`, built from
    c80a1d8 (the 30-11 merge): its ISO differs from Q-34's in 486 bytes, all in sectors 16 and 20 to 22 (the dates,
    which satdisc takes from the build's clock, and #315's year byte); the program and the 84 corpus files are byte for
    byte the same. `files 12 failures 0`; the memcpy control 6.16, 12.17 and 6.22 against its own reference (0.00%,
    0.08%, 0.00%, `ok`); the flipped byte LZ4 1 (the CRC), LZSA2 2 (refused); all 13 pages photographed (SPR8 included
    this time), every status `00`. A.BIN's column is 0.2.0's to the tenth (PRS into VDP1 VRAM 56.3 against 56.2 read
    in 0.2.0: one tenth, a reading off a photo), Huffman's 205 now printed whole. The bars, then black with the SAROO's
    light blinking, then the pages, as 0.2.0, the first page at 1:58 from the launch (by hand). The photos are beside
    the disc in `build/console-1130/34/photos` (outside the repo).
  - Not measured: the load time on a real drive (#324); macOS; the slave SH-2 or the SCU's DMA beside the unpack;
    LZSA2 and LZ4 with other settings (LZSA's favour-speed flag, LZ4's levels); files over 88 KB; ZX0 (LZSA2 was
    taken for the "LZSA2 or ZX0" slot); the native's run to the second (compress.py runs 6,000 frames and doubles
    them, so its ~2 minutes is between 100 and 200 s).
- **A `COMPRESSED` file on the disc is a 16-byte header and the stream, and `fs_load` loads only those** (29-11-2026,
  #34's API). `saturn_add_disc(... COMPRESSED <file>...)` runs `satpack file`, which writes libbcl's `fs_pack.h`
  header and then the stream as `satpack lzsa2` writes it alone; `fs_load(path, destination, destination_size,
  &size)` (libbcl's `fs_load.h`) reads the file whole with cdfs and unpacks it.
  - **The header**, big-endian: "SPK" (bytes 0-2), the version 1 (3), the format (4: 1 LZSA2, 2 LZ4), the stream's
    CRC-8 (5), two zero bytes (6-7), the size unpacked (8-11), the stream's size (12-15). The format is named in one
    place, `FS_PACK_FORMAT` in `fs_pack.h`: satpack packs in it and `fs_load` compiles in its decoder, so the
    console's verdict is that line. Only formats whose decoder takes the output's size can be named (LZSA2, LZ4):
    libbcl's RLE, LZ77, Huffman and PRS take none, and a damaged stream would write past the destination.
  - **Why a header and not a table from the build**: an LZSA2 stream doesn't say how many bytes it gives, and
    `fs_load` must know it before writing one, to refuse a destination too small; a file that says it by itself
    needs nothing linked into the program, so the data's build and the program's don't tie each other. Its cost:
    16 bytes, a sector more only when the stream ends within 16 bytes of a sector's end.
  - **Why the stream's CRC**: the LZSA2 decoder refuses a stream whose frames don't add up, not one whose literals
    changed (a literal is copied as it is, so a changed one gives another byte and no error). Janus's CRC-8 (polynomial 0x07)
    is of degree 8, so it sees every damage within 8 consecutive bits: every byte of the stream changed alone. It is
    taken over the stream, the smaller side, before unpacking; the output isn't checked again (satpack decoded it
    on the host with the same decoder before writing).
  - **Why only packed files**: a file without the header is refused (`FS_LOAD_NOT_PACKED`), not copied, so a header
    damaged in its magic can't make `fs_load` load the header and the stream as the data, and say it went well.
  - The statuses: `FS_LOAD_NOT_FOUND`, `FS_LOAD_READ_FAILED`, `FS_LOAD_NO_MEMORY` (the stream's buffer is
    `malloc`'s, freed before the return), `FS_LOAD_NOT_PACKED`, `FS_LOAD_OTHER_FORMAT`, `FS_LOAD_SIZE_MISMATCH` (the
    file's size against the header's stream size, or the bytes unpacked against its size unpacked),
    `FS_LOAD_BROKEN` (the CRC, or the decoder refused) and `FS_LOAD_DESTINATION_TOO_SMALL`.
  - **The check** (`sdk/tests/fs_load.py`, native emulator, BIOS 1.01a (U)): a disc built from scratch with the 12
    files of the measuring half's corpus as `COMPRESSED` (195,945 bytes, 29,783 packed with their headers, 15.2%);
    every file loads with `fs_load` into a destination of its size exactly, equal to the same file as it is on the
    disc byte for byte and to corpus.h's CRC, the 64 guard bytes after it untouched, and `fs_load_size` gives its
    size. The controls each give their named status: the header's size one byte more and the file one byte longer
    `FS_LOAD_SIZE_MISMATCH`, the stream's middle byte inverted `FS_LOAD_BROKEN`, a destination one byte short
    `FS_LOAD_DESTINATION_TOO_SMALL`, a file not packed `FS_LOAD_NOT_PACKED`, a path the disc lacks
    `FS_LOAD_NOT_FOUND`. **Linux** (WSL, gcc, its own tools, native and SDK): the same result, and the 12 packed
    files, the three control files and the disc's A.BIN byte for byte the Windows ones.
  - Two files gain nothing packed, with the header: MAP8 comes out bigger (32 to 42 bytes) and TIL4 the same (96 to
    96). Both read in one sector either way, so the build packs what it is given and doesn't choose.
  - **The console** (US Model 2, SAROO firmware 0.9, 29-11-2026, the disc `L-34 fs_load 3f135eed`, the ISO built by
    the check above; read from a photo of its screen): `files 12 failures 0`, every control's status the
    emulator's, and every file `FS_LOAD_OK` with no failed check. The photo is skewed and A.BIN's bits (`00`)
    can't be read in it for certain; the failure count, which counts any file with a bit set, is clear, and 0.
  - Not run: macOS; `FS_LOAD_READ_FAILED`, `FS_LOAD_NO_MEMORY` and `FS_LOAD_OTHER_FORMAT`, which no control
    reaches. A real drive (#324): the SAROO reads about 7 times faster than a 2x drive, so the console's run says
    `fs_load` is right there, not what a load costs.
- **The high-level API is `libgame2d`, over liblayer2d, with raylib's shape** (30-11-2026, #46; its names are
  camelCase by Sebas's decision, in the issue). `game2d` and not `game`, so `<game2d.h>` can't hide a game's own
  `game.h`. `LIBRARIES game2d` adds liblayer2d after it on the link line (`saturn.cmake`). It uses liblayer2d's
  `draw_list`, `sprite_vram`, `sprite_format`, `text` and `scroll_plane`, libjanus's `input.h` and `scsp.h`, dbgio's
  font and satasset's formats, and nothing of the SGL face. `game2d.h` is the reference; this is why it is as it is.
  - **The frame is always open.** `initGame` opens it and `endFrame` closes it and opens the next, so there is no
    call outside a frame. Everything is drawn at one depth of the draw list, `GAME_DEPTH`, so the list keeps the
    calls' order without a sort, and a game's own `draw_list` commands go under, between or over them by theirs.
  - **The VDP1 draws while `endFrame` waits**, and the frame buffers change at the first VBLANK-IN after it ends
    (`vdp1_sync_interval_set(-1)`). Janus's default changes them every field. It would cut a list longer than a field,
    and put a new list in VRAM while the last one could still be drawn. The price: the game's code and the drawing
    come one after the other, not at once. While the game runs the VDP1 is idle, so the CPU copies sheets, fonts and
    the text's lookup tables to its VRAM directly.
  - **The VDP2 changes with the VDP1**: `vdp1_sync_render_set`'s callback runs at the VBLANK-IN that finds the list
    drawn, where Janus asks for the change, and commits the VDP2's registers there (`__vdp2_commit`). `vdp2_sync`
    would commit them at the first VBLANK-IN, a field ahead of a list that took longer. Called from the callback it is
    lost, as the handler has read its flags by then. The background takes two words of VRAM in turn, so the one on
    the screen is never written. The first way tried, waiting for EDSR's CEF and then asking for both syncs, was left
    because the native draws a list at the field's end (`Machine::runFrame`), so there CEF would come too late for
    that VBLANK-IN. `//?` That is read from its code: with #357 both ways measured two fields a frame.
  - **The erase**: the variable change erases in the vertical blank, which on NTSC reaches 58,812 dots of
    320 x 224's 71,680 (ST-013-R3, Table 4.5). It erases 176 lines, and the list's first command is a polygon of
    colour 0000H over the other 48, as p. 49 says. `//?` The native erases the whole rectangle whatever its size, so
    it can't show that the blank is long enough; the console can.
  - **A circle is boxes.** The VDP1 has no circles, and the manual doesn't say which dots a slanted edge takes. The
    dots are those with dx^2 + dy^2 <= r^2 + r. The rows of one width are a polygon with level and upright edges:
    the middle's, and two for each other width. So the shape is exact, every dot is drawn once, and it costs about
    1.17 x r commands (35 at radius 30). Discarded: a polygon of slanted quadrangles (7 commands for 16 sides,
    edges by the VDP1's own stepping), a line a row (2r + 1 commands), and the same boxes overlapping (half the
    commands, but the dots are drawn up to r times over).
  - **A line is one VDP1 line**, both ends drawn. On a slope that isn't a diagonal, which dot each step takes is the
    VDP1's own (`//?`, ST-013-R3, 7.9). The check asks for one dot a step, on one of the two nearest. A line by
    level runs would be exact, at a command a run.
  - **Past a limit, a named assert; off the screen, nothing.** A command with no dot on the screen isn't added. A
    rectangle and a circle's boxes are cut to the screen, which changes no dot. A line or a scaled sprite that
    reaches past the vertices' -1024 to 1023 stops the program, as cutting it would move its other dots. The asserts
    are the library's, so they are in a program's Release build (#103).
  - **Text has no palette**: each colour is a lookup table of VDP1 VRAM, 16 of them. One used in this frame is never
    taken for another colour, and the 17th colour of a frame stops the program.
  - **Text is cut glyph by glyph** (#373). A glyph with a dot of its box on the screen takes a command and no other
    does, so a string can run past -1024..1023, which stopped the program on draw_list's assert. The pen is in 64
    bits: a place minus the camera's doesn't fit an int. liblayer2d's `text_vdp1_draw` is kept, as its users depend on
    its limits, and each line's run on the screen goes to it: the sprites are its own, and the primitives' frames and
    the Pong's 3,000 frame hashes came out the same as before, but the run is walked twice, 9,922 cycles for 10
    characters against 7,634 (`cost.py`). #379 asks liblayer2d for the cut.
  - **A load keeps the frame's maps** (#374). `loadTileMap` places every plane again (`plane_layer_set`, which puts
    them at scroll (0, 0)), and cleared what the frame had drawn, so a map drawn before a load in the same frame
    went off at its end. Now only `endFrame` clears it, and the load puts the maps drawn before it back at their
    scroll. Both halves are needed: with the scroll left at (0, 0), `map_load.c`'s frame had 16,822 dots wrong, and
    on 99fb11aa's library 12,693 (the far map gone). A load in a scene's `enter`, or after `unloadTileMaps`, worked
    before and still does. The scripts' controls name their failure: an asserting control and one that doesn't
    boot passed `features.py` before, and an emulator that wrote nothing passed `features.py` and `limits.py` on
    the last run's files; each output is deleted before its run now.
  - **A sound takes a slot while it plays**, and played again it starts over on it. Its end is worked out from its
    length at 60 frames a second, plus 4 frames for the driver, so nothing reads the SCSP. The music takes the last
    slots, as many as the voices of the loaded song with the most. When the driver's queue is full the call waits,
    so no command is lost.
  - **The maps' names are all in VRAM-B1**, with timings for the CPU (p. 35), as `drawTileMap` writes the tiles that
    come into view whenever it is called. Names read from one bank keep to p. 33's limit of two, and dbgio's are in
    that bank too, so an assert's screen reads its names from B1 alone (#344). `loadTileMap` turns the display off
    while it writes, because the other banks have no timing for the CPU. A map is shown in the frames that draw it.
  - **Two limits of other parts**: satasset's frames started on 8 bytes and the draw list wants 20H (#352), so
    `loadSprite` copied them one by one until satasset padded them to 20H (02-12-2026). The native's VCNT counts from VBLANK-IN (#357), so Janus's wait for line 0
    holds the CPU for the display. A loop that only waits closed 100 frames in 200 fields on the native and on
    htmlsaturn, and 200 on a scratch copy of htmlsaturn whose VCNT counts from the display's first line, its one
    change. So a frame is one field when its work fits. `//?` Not measured on the console, nor on a native with that
    change. The tests don't depend on how many fields a frame takes, and `features.py` prints it.
  - Six sheets of 64 KB loaded through `sprite_vram_load`'s queue ended in an illegal instruction on the native, with
    the callback list in work RAM damaged. `//?` With no DSTA (#346) Janus can write the queue's table again while
    the SCU still reads it, which would explain it; that wasn't measured. The CPU's copy doesn't use the queue.
  - **What was checked**, on Windows with the native (the main checkout's `emu-msvc` of 30-11 09:26) and BIOS
    1.01a (U): every script of `sdk/tests/game2d`, with its controls (`sdk/README.md` has the commands). The
    costs in `game2d.h` are `cost.py`'s; its control took 16,040 cycles, 15,998 of them the loop's by the SH7604's
    manual. Not run: the console, Linux, macOS, htmlsaturn and the GNU make build.
  - **`cost.c` times each pass with the SH-2's interrupts masked** (04-12-2026, #281). Every pass starts right
    after endFrame, at the same point of the frame, so the least of eight doesn't leave out an interrupt that comes
    there. Since #281 the native sends the batch of Janus's INTBACK continue (OPE 1) from V-BLANK-OUT plus the 300
    us #426 measured on the console for the peripherals alone; before, 2,000 cycles after the continue. Its
    interrupt (SCU vector 47) moved from 3,419 cycles after V-BLANK-OUT, while the program waits, to 8,542, inside
    the pass, and the control took 17,232 cycles. Measured on Windows (MSVC Release, the native of f4ddd0b8 and of
    #426's 474229ea): the masked test 16,048 on both; the old one 17,232 on f4ddd0b8 (FAIL) and 16,048 on
    474229ea. Every other row of the masked test is within 9 cycles of the old test on 474229ea; the old test on
    f4ddd0b8 also had the interrupt in a tile map's column (27,414 cycles; 21,797 masked, 21,806 on 474229ea).
    `//?` The continue's own time with OPE 1 isn't measured on the console.

- **A misaligned access reaches the bus at the address its size aligns, and a longword in area 0 as two words at A
  and A|2** (30-11-2026, #233). The SH7604 manual leaves a misaligned word's or longword's data open ("the data
  accessed cannot be guaranteed", 2.2.2, p. 18), shows the aligned cycles alone (7.3, figures 7.2-7.4, p. 148) and
  takes the address error after the bus cycle (4.3.2, p. 72), so the cycle is made with something. The console (US
  Model 2, SAROO 0.9; `sdk/tests/sh2_exceptions` 0.4.2, photos of pages 4 and 5, 30-11-2026): a cache line of 80-8F,
  one access at +4 + the row's offset, a longword of C1C2C3C4, a word of D1D2, the 8 bytes from +4 read back through
  the cache-through partition after the handler, R3 for a read, R6 the ADDs that ran before the exception (#162):
  | access | high work RAM: cache-through (53-62) and cached, the line loaded (63-72) | low work RAM, cache-through (73-82) |
  |---|---|---|
  | MOV.L write at +5, +6, +7 | `C1C2C3C4 88898A8B`: the longword at +4 | +5: `C1C2C3C4 88898A8B`; +6 and +7: `8485C3C4 88898A8B` |
  | MOV.W write at +5, +7 | `D1D28687 88898A8B`, `8485D1D2 88898A8B`: the word at +4, at +6 | the same |
  | MOV.L read at +5, +6, +7 | R3 `84858687`: read at +4 | +5: `84858687`; +6 and +7: `86878687` |
  | MOV.W read at +5, +7 | R3 `FFFF8485`, `FFFF8687`: read at +4, at +6 | the same |

  Every row vector 9, the guard bytes and the cache's view as memory (F blank), R6 = 1 but the word writes' 2. The
  native before this entry (the bytes at the address as given, #72's `//?`) differed on all 30 rows; Mednafen's
  rule (align down on every bus) gives low work RAM's +6 and +7 rows wrong.
  - **The rule, the native's since this entry** (`Sh2::_busRead`, `_busWrite`, `_cacheRead`, `_cacheWriteHit`): the
    address bits an access's size doesn't use are dropped, A0 for a word and A1-A0 for a longword, on the bus and in
    the cache alike (the cached group gave the cache-through group's bytes, and its line stayed as memory). In area 0
    (A26-A25 = 00, CS0: the BIOS ROM, the SMPC, backup RAM and low work RAM, a 16-bit bus) a longword is two word
    cycles, the upper half at the address with A0 dropped and the lower at that address with A1 set, not + 2: with A1
    already set both reach the same word, so a write leaves the lower half (`8485C3C4`) and a read gives the word
    twice (`86878687`). An aligned longword is the same either way (A|2 = A + 2), so an access that doesn't err reads
    and writes as before.
  - `//?` Only low work RAM was measured of area 0; the split is the bus state controller's per area, so the whole
    area takes it. Not measured: the A-bus and B-bus (the SH-2 makes one 32-bit cycle there and the SCU splits it; a
    longword at the CD block's CR4 reached the register A5-A2 pick, #234, which both rules give), the on-chip modules
    and the cache's arrays (the address as given, as before), the DMAC's transfers, the stacking with R15 off a
    multiple of four (the same rule).
  - **A word write at an odd address takes its address error two instructions late** (R6 = 2 in rows 56, 57, 66, 67,
    76 and 77, on both buses), where #162's row 09, a MOV.W at an odd address too, took one, and every longword write
    and every read one. What differs between row 09 and these rows: the MOV.W's place in its fetch longword (row 09's
    at H'060042D2, the second half; the rows' at H'06004840, the first, with the ADD after it fetched with it) and the
    loads before it (row 09 loads R1 PC-relative; the rows load R2 and R1 from memory with the two MOVs before). The
    native takes the first (`AE_LATE_WORD_WRITE`, `Sh2::_aeLate`): a word write's error is seen one cycle after a
    longword's, and that cycle lets the next instruction complete when it came with the write's fetch and not when
    its own fetch waited on the write's bus cycle; so a word write whose PC has A1 clear is two late, one with A1
    set, and a longword write at either half one (rows 53-55, 63-65, 73-75 are at the first half). `//?` Chosen, not
    measured, the rule between the two; a disc with MOV.W at both halves and the same loads before it would settle
    it.
  - **The checks.** `emu/tests/sh2/exceptions.cpp` 0.4.0 (ctest `sh2_exceptions`) runs the 30 rows on the native's
    system bus against the console's values, with the rule before #233 as the control, which fails all 30; its word
    write at an odd address runs at both halves of a fetch (one late at the second, row 09's; two at the first). Disc
    0.5.0 judges rows 53-82 by the console's values (`_mis_expected`): on the native it is green at 1900 frames and
    its control red; on the native before #233 it is red (rows 25 and 28 red at 1900 frames). The ten games of
    `build/i117_games_ab.py`, 900, 1800, 2700 and 3600 frames, the native at c80a1d8 against this one:
    the 40 frames the same picture (same 40, differ 0). The emulator's ctest: 36 of 36 pass on Windows (MSVC Release).
  - **Merged into `emu-native-core` on 30-11-2026 with #34's and #16's console runs** (the round's coordinator:
    33c51f2, 8f29abd, 03a8500, then 6e5d92b's sgl_math start at 7a072ef and #34's timing at 199c047). Built on Windows
    in its own `build/emu-msvc-b`, because the shared `build/emu-msvc` binary was open by another session's test while
    the round linked (LNK1104); the shared one stays the previous round's until the next rebuild. ctest 47 of 47 (41,
    and the six trace tests once their case files and `cd-listing.iso` were copied beside them, as the emulator's
    README makes them). The README's and the round's 84 commands: the failures are the known ones, `mic3d_dual` and
    its stale control (#346), VDP1_FB_WLS 2.25 against the console's 2.06 (#347), the exceptions control red as it
    must be, `satdisc_test` 77 without xorriso; `sgl_math` printed nothing at 03a8500 and gives 23 of 30 with 6e5d92b
    in, the 7 of #256 (slInversMatrix and its #1, #2, #4, #5, slLookAt#3 and #4). The ten games of
    `build/i117_games_ab.py` at 900, 1800, 2700 and 3600 frames, c80a1d8's binary against this one: the 40 frames the
    same picture. A power cut at about 17:20 stopped the block at command 74 of 84; commands 1-74 had each printed
    their result on this tree, and 75-84, the games and the hashes ran after it on the same tree. Linux (WSL, GCC,
    Ninja, from a copy of this tree at 199c047): tools, emulator and window build, ctest 41 of 41 (the six trace tests
    have no case files there), the SDK's 282 programs byte-identical to Windows's (sha256), and the round's 20
    commands with the same failures and no other: VDP1_FB_WLS 2.25 (#347), sgl_math 23 of 30 (#256), the exceptions
    control red, mic3d_dual and its stale control (#346). macOS not measured.
  - **Row 41 hangs the console still.** After pages 4 and 5 of 0.4.2 the run went on and the console hung, as 0.4.1's
    video showed on row 41 (TAS.B to the cache's address array, H'60003000); no video this time. `//?` The cause is
    not known (main.c's header): the code moved between 0.3.0, which passed it, and 0.4.0, and a TAS.B that writes
    the address array may leave a line valid that the handler's path then hits. A disc that runs row 41 first, with
    the cache purged before and after, would tell whether the row or its place hangs it.

- **The SDK's round of 30-11-2026, eight branches joined and verified once for each platform** (#26, #46, #49, #50,
  #147, #319, #327, #334, #335, #336, #337, #338, #339, #343, #344, #345, #346, #351). Each session wrote and checked
  its part; the joined tree, b6a2778e (03a8500 and 6e5d92b under it), is what ran. af1b9d6b was merged in after the
  runs (befc9fdf), and outside `docs/` it added nothing to that tree; after it, only `sdk/ASSETS.md`'s row for
  `house_tri.obj` (b916f3eb, the check and its control pass). A power cut at 17:42 came before the runs. Every object
  in git was checked, and the merge it had interrupted was done again from its start.
  - **The DSTA read (#346) goes in before #147's subdivision discs**: without it 5 of the 12 cases of `subdivide.py`
    give an empty frame, measured on c80a1d8 with and without it.
  - **Windows** (MSVC Release, BIOS 1.01a (U) for the SDK's tests). The emulator's ctest, 43 of 43, and by hand, with
    the main build's case files, the six that a new build folder leaves out: sh2_differential 215,008 pass, 0 fail, 64
    not compared; m68k_differential 262,144 and 0; vdp2_cells, vdp1_hss, scu_dsp_dma and cd_listing too.
    scsp-dspfloat has no case file. The whole SDK and an installed Janus (new_project, program_specs, builtin_assets
    and asset_rebuild pass on it), the eight host tests, 223 commands (the README's and the top-level scripts'), and
    the save state on mic3d_fov0_split and Virtua Fighter 2.
  - **What ended with an error on Windows, 19 steps, each one looked at:** ten controls that must fail, each for its
    own reason (`rebuild.py --control stale`, fade's, install_collision's and relink's seven, whose first FAIL line
    names each one's step); cc_ratio's control, 12 FAIL, all sprite row A (#316); sgl_math, #256's seven cases;
    make_ip.py, for lack of the libyaul submodule and for MSYS2's cmake (34 of 34 with both put right);
    assets_cc0.py and its control, fixed here; and four that aren't the round's. Of those, stream_sample.py,
    sound_stream.py and `tls.py --control shared` (7 of 10) also fail with the base's programs, on 03a8500's emulator
    and on others. stack.py's unguarded disc doesn't end: it was stopped after over 1000 s of CPU, and the round's
    disc stalls between frames 680 and 700 on 03a8500's emulator as well as on this one. Apart from these, the
    exceptions control is red as it must be, and satdisc_test gives 77 without xorriso. mic3d_dual and its stale
    control, which failed before (#346), pass.
  - **The ten games** (`build/i117_games_ab.py`, frames 900, 1800, 2700 and 3600, 03a8500's emulator against this
    one): 38 of 40 frames are the same picture. The other two are Daytona USA's 2700 and 3600. Before, they were one
    and the same picture, the demo frozen; now it goes on to "PRESS START BUTTON" and "Ranking". "Neither frame
    looks broken" was wrong: 3600's "Ranking" pass has #365's garbage-textured cars (corrected 03-12-2026, see
    round 4's entry). It is #327's FTCSR rule, which its session measured on its own (a freeze at 2382
    before). Whole traces weren't compared, so #351 stays open for that part of its Done when.
  - **`VDP1_FB_WLS` (#347) passes, and that doesn't close it.** The console gives 2.06. The base's program gives 2.25
    on 03a8500's emulator and 2.22 on this one, and the round's gives 2.09 and 2.06, so most of the change comes from
    the program. //? Why the program moves it isn't known.
  - **#343**: fix16_sqrt, fix16_vec3, fix16_vec3_cxx, fix16_vec2, fix16_cross, memalign and lwram give 12 programs,
    byte for byte the same with and without `SATURN_BUILD_TESTS=OFF`. Its scripts ran here with no new failure: tls's
    control gives the base's 7 of 10, stack.py's control doesn't end, and sgl_math gives #256's seven.
  - **Linux** (WSL, GCC, from a copy of the same tree): the tools, the emulator and its ctest (0 fail), the whole SDK,
    its **372 programs byte for byte Windows's**, and the host tests pass. With the round's commands: 176 steps ok,
    the exceptions control red, and three that end with an error. They are sgl_math (the same seven), stack.py (its
    unguarded disc, stopped at 309 s) and sgl_registers.py. The last one fails to link 26 functions libsgl doesn't
    have and passes 17; af1b9d6b's output is the same, the linker's temporary names aside.
  - **Reviewed joined, by reading:** the emulator, libjanus with the build, and the drawing libraries with their
    tests. Nothing found stops the merge, and what was found is in its own issues.
  - **Not measured:** macOS; the console, which #46, #49 and #50 wait for (its discs' commands are in `sdk/README.md`
    or their sessions' notes); #50's audio and video measurements on Linux (no ffmpeg there); #26 over the cable.
    `spec/` takes nothing from the joined run: see the next point.
  - **The spec side's #270 and #271 (99608bf) came in after it**, once Sebas had given the clean room's review of
    `spec/` (30-11-2026). The branch changes only `spec/`: scroll.md, sprite.md, polygon.md, its README and the
    records. `py spec/check.py` and libsgl's three generators (`--check`) pass on Windows. On Linux, on the same code,
    `sgl_registers.py` gives the same with the old `spec/` and with the new one: 17 functions ok, 26 that don't link,
    no difference. It doesn't replay #270's records yet: for 13 of the 14 functions it goes from "sequences cut" to
    "no record of registers alone", because it doesn't read their new form. So #270 stays open for the implementation
    side.
- **The stream checks interpolate, as the slots do since #174** (30-11-2026, #376). `stream_sample.py` and
  `sound_stream.py` failed because their model had the sample at the integer part of the phase, what the native played
  until 2d49add1. The sound is right: no emulator, driver or libjanus code changed.
  - **What moved them is 2d49add1, and only it.** The emulators of f181f686 (its parent; only `scsp.cpp`, `scsp.h` and
    `slots.cpp` differ) and 2d49add1 (MSVC Release, BIOS 1.01a (U)) ran the same discs, hashed before and after.
    99fb11aa's checks pass on the first (worst residuals 3.2e-5 and 3.1e-5) and fail on the second with the figures of
    99fb11aa's emulator: 0.0443, 0.9271, 734 block failures and 12 others. On the two, the key ons (`--scsp-keys`) and
    the slots at the end are the same on the six discs, and only the audio differs.
  - **0.93 and 0.04 are one cause.** The old model's error is the difference between a sample and the next one:
    long8.wav's are close, and the LCG's 16 bits are white noise. At 0.75 the slot reads at the fractions 0, 1/4, 1/2
    and 3/4, so over unrelated samples the old model's gain is their first weights' mean, 0.625: 0.625 / 32768 is
    1.91e-5, the issue's 1.9e-5. The old check run on the manual's line itself, worked out from the LCG, the WAV and
    the key on's output with no emulator, gives what it gives on the audio of 99fb11aa's and 2d49add1's emulators, the
    count and the range of the failed blocks: 201 of `stream` (0.0252 to 0.0443), 33 of `stream_s16` (0.8329 to
    0.9271), 196 of `stream_s8_loop` (0.5225 to 0.5717) and 59 of the 8-bit side of `stream_both` (0.5250 to 0.5697),
    with the same 0, 12, 37 and 12 gains off. Its onset comes out an output or two early, the nearest the old model
    gets to the line, and so does its end: that is `not silent after end`. Sound RAM held every sample, and the slots
    the step, `LSA` 0 and `LEA` 8192.
  - **The model's source is the manual:** "44.1KHz fixed, primary interpolation" (ST-077-R2 p. 11), the Interpolator
    (p. 15) and OP4 after the read (p. 56). The models and what tells them apart are `sound_analysis.py`'s (#174). With
    it the onset is the key on's output in each play, worked out from the sound alone, the ends and the ring's laps
    match, and the sound is within 1.8 LSB of the line. //? The fraction's bits and the rounding aren't in the manual,
    and no console run has measured the interpolation: #174's figures are the native's against the manual.
  - **The bounds.** A block's residual is at most 1e-3, #174's (it was 0.01): the worst right block is 5.5e-5, 18 times
    under, and the closest wrong one, long8.wav's without interpolation, 0.025, 25 times over. In the attack, 2 LSB
    for the two products' rounding. A block's gain is compared with the first block's, not the whole play's, so only
    the blocks that are wrong fail.
  - **Every control fails for its own reason.** Any failure was enough before, so the controls passed on the model's
    own: the stream sample's control disc failed at sample 6, not where its part ends. Now its first failure must be
    the block that starts at 64518 and holds that end, and each of `sound_stream.py`'s must say its own reason or fail
    first in the block that holds the sample where it goes wrong. `model_failures` says that the slot does not
    interpolate only when the floor model fits: two of `sound_pcm.py`'s controls said it with neither model fitting
    (a residual of 1 and one of 0.11), and now give the linear model's residual.
  - **The control without interpolation.** `sound_stream`'s fifth disc, `stream_held`, plays a sample an output, where
    there is no fraction, the 16-bit sample held as a slot that doesn't interpolate plays it at 0.75. On 2d49add1 its
    100,000 outputs are, one for one, `stream_s16`'s on f181f686 (0 differ; against `stream_s16` on 2d49add1 itself,
    74,999 do). The check refuses it, "the slot does not interpolate", and the floor model fits it whole (3.1e-5), so
    nothing else is wrong with it. Both checks also refuse their own play without interpolation, worked out, and both
    fail on f181f686's emulator with that reason.
  - **The other sound tests** (99fb11aa's emulator, before and after): `sound_pcm.py` gives the same figures, apart
    from those two controls' reason; `pcm_sample.py` and its control, `song.py` and `sound_console.py` give the same.
  - **Not measured:** Linux, macOS and the console. On the console, `stream_s16` and `stream_held`, both in
    `sound_stream`'s build, would tell whether the chip interpolates: from the attack on, their first 100,000 outputs
    are the same if it doesn't. `--discs` takes a kept build's discs, so two emulators can run the same ones.
- **The SDK's round of 01-12-2026, joined and verified once for each platform** (#17, #18, #25, #29, #111, #250, #251,
  #270, #331, #361, #367-#378, #381). Eight implementation branches over 93b2dc19, each one's measurements in its own
  entries, plus the spec side's second round and #381's row, which Sebas asked to add. ad87af2f is the tree that ran
  whole on each platform. Two commits came after it, 26e8a865 and 80c9ae3f, and what they change was run again.
  - **The joint run found that no program with libsgl linked.** The crash's code named `__sys_init`, which libsgl's
    start doesn't have (#269), and neither the crash's session nor the SDK's whole build links a program with libsgl.
    26e8a865 makes it a weak reference. With it, the SDK's **532 programs are byte for byte ad87af2f's, on Windows and
    on Linux**, so what ran on them holds. The tests that build their own programs aren't among the 532. Of those,
    these were run again on Windows with the fix: crash.py, stack.py, log.py and cxx_runtime.py, all ok. libsgl's
    were run again on both: sgl_events, sgl_system and sgl_list (with its control) pass, and sgl_math gives #256's
    seven. A scratch program with libsgl that crashes three calls deep names each function, file and line down to
    main; its list ends with libsgl's start and "?".
  - **Windows** (MSVC Release, BIOS 1.01a (U) for the SDK's tests, ad87af2f): the emulator's ctest, 49 of 49, with the
    six case files that a new build folder leaves out copied in; the whole SDK, an installed Janus, the eight host
    tests, 248 commands (the README's and the top-level scripts') and the save state on mic3d_fov0_split and Virtua
    Fighter 2. Of 283 steps, 264 end ok. Another 13 give what's expected: 12 controls that must fail, each one for its
    own reason, and satdisc_test's 77 without xorriso. The other 6 are libsgl's link, five times, and
    `cache_timing.py`.
  - **`cache_timing.py`'s `CACHED_S3` fails by one tick (#404, open).** It gives 2.070 cycles a store, and the console
    2.102; before, 2.074, which passed. 93b2dc19's emulator and this one give the same with each disc. What moved it is
    the program: 93b2dc19's disc with 1024 or 8192 bytes of padding also fails, and with eight other sizes it passes.
    //? Why the layout moves it, and if it moves the console's figure too, isn't known. The margin wasn't touched, and
    Sebas agreed to merge with it open.
  - **The ten games** (frames 900, 1800, 2700 and 3600, 93b2dc19's emulator against this one): the 40 pictures are the
    same. Whole traces weren't compared.
  - **`VDP1_FB_WLS` (#347)** gives 2.03 and passes against the console's 2.06, but it was already known to depend on the
    program, so that doesn't close it.
  - **libmic3d**: `modes.py` passes all 64 modes on both platforms, and on Windows its 89 discs have #146's known
    difference in 20 and none from #381. `split.py` passes. mic3d_dual's hashes are 8495AA7A and E476C468. From the
    joined tree without #381 to ad87af2f, the 245 programs of libmic3d change (241 tests, three models and the viewer),
    and the other 287 are the same bytes.
  - **Linux** (WSL, GCC, from a copy of ad87af2f): the tools, the emulator and its ctest, the whole SDK, whose **532
    programs are byte for byte Windows's**, and the host tests pass. Of 213 steps, 205 end ok, and one control fails
    as it must. The other 7 were libsgl's link, four times; `CACHED_S3`; assets_cc0.py, as the copy has no
    repository; and satsym_test.py. In a clone of 80c9ae3f, assets_cc0.py gives 28 of 28 and satsym_test.py passes.
    sgl_registers.py, sgl_list.py on the PC, and their controls pass too, with the new `spec/`.
  - **satsym_test.py already stopped on Linux before this round.** 93b2dc19's own satsym and test stop at the same byte.
    The test damages tables on purpose, a byte that isn't UTF-8 lands in a name, and Python refused to read it. Now
    the test replaces it (80c9ae3f). Windows's code page reads it, so it passed there. satsym was right.
  - **The spec side's second round (ad3e7ece) came in once Sebas had given its review** (01-12-2026, for
    99608bf..ad3e7ece, which changes only `spec/`). claude/spec-259-sci-verdict (#350) isn't in: it hasn't been
    reviewed. `spec/check.py` and libsgl's three generators (`--check`) pass. sgl_registers.py gives the same with both
    versions, the line numbers aside. sgl_math.py, sgl_events.py and sgl_system.py expect the same values with both.
    sgl_list.py refused `list_turns.txt`, whose sprites turn, as libsgl doesn't draw them yet: it now counts that file
    as left out (#401). event.c hasn't been compared with #331's answers (#402).
  - **Reviewed joined, by reading**, before the spec and #381 came in: the drawing libraries, the meter and the tests;
    the audio, libsgl and the tools; and the crash, libjanus, the emulator's SCI and the build. They found nothing that
    stops the merge, and missed libsgl's link. What they found is in its own issues, or in comments on the open ones.
    One is for the console: when CA stops giving the last play's value after a key on (#403).
  - **Not measured:** macOS; the console, which #17, #25, #29, #111 and #381 wait for (their discs' commands are in
    `sdk/README.md` or in comments on those issues); the make build; #50's audio and video measurements on Linux, as
    there is no ffmpeg there; and #376's interpolation on the console. After the fix, the whole run wasn't repeated:
    only what's named above.

- **After an exception, the console does not display NBG3 under libsgl's base state, and does under Janus's own;
  the native displays it under both** (30-11-2026, #348). The measurement: `sdk/tests/exception_screen` 0.2.0
  (4532799), four discs that take s9's address error on purpose (#16: a MOV.L at A5A5A5A9) and run
  `__exception_assert`'s steps with a colour in the back screen after each and a verdict after the commit, read
  back from the chips: the font's glyph 'A' at VRAM 0x7C820, palette 127 at colour RAM 0xFE0, the page's row 0 at
  0x7E000 and the legend's last row; then, 2 s later, a row of pattern names written by the CPU into the page, no
  DMA. On the US Model 2 with the SAROO (Sebas's videos, 30-11-2026, the ISOs `aa4cc0de`, `5e567480`, `780e2f23`,
  `558d244e`):
  - **`sgl`** (slInitSystem, 8 frames, the error; the handler as Janus runs it): bright green, the verdict "all in
    the chips", and **nothing on NBG3**: not the legend, not the CPU's row 2 s later.
  - **`sgl_wait2`** (SCU DMA level 2 waited after the flush, before the commit): the same. The handler reached the
    verdict there (the wait before the commit returned, or the TV would not have changed), and its green is the
    same colour as `sgl`'s on camera, so `sgl`'s is the verdict too, not `__reset()`'s green 7.
  - **`sgl_noflush`** (the control, no flush): blue, "page row 0 missing", and no CPU's row either.
  - **`janus`** (the handler's steps under Janus's own state, no SGL): bright green **with the legend and the
    CPU's row**, in yellow (the font's colour 11).
  - The native (build/emu-msvc, BIOS 1.01a U, 1200 frames): the first three bright green with the legend and the
    row, `sgl_noflush` blue with the row alone, the SCI's `font ok pal ok page ok tail ok` (`page missing tail
    missing` on the control), both back words 83E0 (FC00).
  - So the page's DMA, the font and the palette all land (the verdict), the 12-bit D2C moves the whole page (the
    last row), and a wait on level 2 changes nothing: what the console does not do is show NBG3 under the
    registers libsgl's base state leaves and `__reset()` and dbgio don't write. The final state of `sgl` is s9's
    word for word (TVMD 8100, RAMCTL 1327, BGON 0008, CYCA0/A1/B0 FEEE EEEE, CYCB1 0447 55F3, CHCTLA 1010, PNCN3
    C0EC, MPABN3 3F3F, PRINB 0702, SPCTL 0023, windows (0,0)-(27E,1BE)); `janus`'s differs in RAMCTL 0301, the
    cycle patterns FFFF (B1 FFF7 FFF3), CHCTLA 0000, TVMD 8000, SPCTL 0020, PRINA 0101, PRIR 0001, windows 0, and
    NBG0 to NBG2 and RBG0's pattern name control and maps 0. The 18 other discs of #16 show their pages on the
    console under libsgl's state with NBG0, NBG1 and RBG0 on (BGON 001B): the state that fails is theirs with those
    three off. ST-058-R2 says the rotation data bank bits apply only while the rotation scroll screen shows
    (p. 147) and colour RAM mode 1 is the mode those 18 run under, so neither is the rule on paper.
  - **Which register: the cycle patterns of the banks NBG3 doesn't use.** `exception_screen_sgl_sweep` (0.3.0,
    7dfdcda) runs, after the verdict, each of those differences alone from the handler's state, 3 s under its own
    colour, then all together, in a loop; the native shows the legend under every step. The console (Sebas's
    video, 30-11-2026, the ISO `5a5b04c5`): the legend and the CPU's row show under **CYCA0, CYCA1 and CYCB0 at
    FFFF FFFF alone** (black), under BGON 001B (magenta: RBG0 back on, and its RDBSxx banks are those three, whose
    cycle patterns the chip then ignores, ST-058-R2 p. 31) and under all together (rose); under none of the other
    nine (the rotation data bank bits, colour RAM mode 0, CYCB1 with NBG3 alone, CHCTLA, TVMD, SPCTL, the
    priorities, the windows, the maps). So: **with RBG0 off, the "CPU read/write" timings (E) libsgl's base state
    leaves at T1 to T7 of VRAM-A0, A1 and B0 keep NBG3, whose reads are in B1 (T3 character, T7 pattern name),
    from being displayed on the console**; with those three banks at no access it is displayed. That is why #16's
    18 other discs show their pages: RBG0 is on there, and the three banks are its rotation data banks. The manual
    says of the CPU timing only that the VDP2 "approves access only in that timing" and that when the CPU asks for
    none, VRAM is not touched at any timing (p. 35), and draws it set in the same timings of both halves of a
    divided bank (Figure 3.7, p. 37); the display rule is the console's.
  - **Which banks and which timings: the other half of the same VRAM, at the same timing, and only the CPU
    command.** `exception_screen_sgl_sweep2` (0.4.0, 94cbff2, the ISO `971d5358`; Sebas's video, 01-12-2026, the
    text read by the frames' texture, 0.5 to 0.7 without it and 2 to 24 with it): from the handler's state (A0, A1
    and B0 at FEEE EEEE, B1 at 0447 55F3, NBG3's reads at T3 and T7 of B1) the legend shows with **B0 alone at no
    access** (A0 and A1 still CPU at T1 to T7), with the three at CPU everywhere but T3 and T7, with the three at
    NBG0's pattern name command (0) in every timing, and with the three at no access whatever B1 holds beside
    NBG3's reads (CPU at T1 and T2, or nothing); it does not show with A0 and A1 at no access while B0 keeps its
    CPU timings, with A0 alone or A1 alone at no access, with the three at CPU only at T3 and T7, or at CPU in
    every timing. So the console's rule: **in a VRAM divided in two, a "CPU read/write" command (E) in one half at
    timing T takes that timing from the other half: a screen's read set there at T is not performed, and a screen
    left without the reads it needs is not displayed.** A0 and A1 take nothing from VRAM-B; a timing with no
    access (F) or with another screen's read takes nothing; a CPU timing elsewhere in the same half takes nothing.
    That is the manual's Figure 3.7 (p. 37) read as the chip does: the CPU timing drawn in the same T of both
    halves of a divided bank is one timing of the bank. Not measured: B1 taking from B0, VRAM-A's halves, an
    undivided VRAM (its second register is ignored, p. 40), and what the chip draws for a screen whose reads are
    taken (the console showed the back screen, so nothing).
  - **Janus** (`kernel/reset-internal.c`, 747e6e5): `__reset()` clears every bank's cycle pattern after it turns the
    screens off, so the exception screen and an assert put dbgio's NBG3 up in a VRAM whose other banks hold no
    access. **The console** (01-12-2026, Sebas's videos): `L-348 s9-fix 178aed8b` (#16's s9 with the fix) shows
    Janus's exception screen with the registers; `K-348 exc-sgl-fix 62e9ef10` (the probe's `sgl` with the fix)
    shows the legend and the CPU's row. **Linux** (WSL, 30-11-2026): the probe builds and its `sgl` disc on the
    Linux headless ends `font ok pal ok page ok tail ok` with CYCA0/A1/B0 FFFF FFFF and CYCB1 FFF7 FFF3. macOS not
    built.
  - **The native** (`Vdp2::_checkCycles`): a read of one half of a divided VRAM at a timing the other half gives
    the CPU is not counted, with a `cpu-timing` line in `--vdp2-reads`; the screen then lacks its reads and is
    left out of the frame as the other short counts are. Banks RBG0 takes are no access there already
    (`_readPatternsCycle`), so their CPU timings take nothing: #16's 18 discs keep their pages. Verified
    (01-12-2026, build/emu-msvc of the worktree, MSVC, BIOS 1.01a U): `test_vdp2_cycles` 35 cases, the five of
    this rule among them; and the console's discs at a frame inside each step read from `--vdp2-reads`'s last
    frame, 19 of 19 as the console: #16's s9 without the fix green alone (`cpu-timing` at t3 and t7, then the
    short counts), the first sweep's base and RDBS steps left out and its black, magenta and rose steps drawn,
    the second sweep's eleven steps as the video, and the probe's `sgl` and #16's s9 with the fix drawn.
- **The SDK's third round of 01-12-2026, joined and verified once for each platform** (#353-#356, #359, #379, #383-#385,
  #389, #391, #393, #394, #397, #405, #406, #408-#410; #392 too, which stays open). Five implementation branches over
  63de62c5, each one's measurements in its own commits: the CD block and loading (#392-#394, #409), the CPUs and the
  link (#353, #354, #359, #391), the tools and the checks (#397, #405, #408, #410), the game libraries (#379, #385,
  #406) and the VDPs and dbgio (#355, #356, #383, #384, #389). None changes `emu/`, so the emulator is 63de62c5's
  (the main checkout's build/emu-msvc-b on Windows, the same source built on Linux) and its ctest and the ten games
  weren't run again. 9efb4ecc is the tree that ran whole; 459ae41b came after it and what it changes was run again.
  - **The joint run found that libmeter's programs differed between Windows and Linux** (#29). Its copy of
    vdp_sync.c was included as `"../libjanus/..."`, Linux's GCC kept the `..` in the asserts' `__FILE__` (12 bytes
    more) and Windows's didn't, so the rodata after it moved. No program of the SDK's build linked libmeter until
    #406's five `game2d_meter_*` discs. 459ae41b includes it by name: on Windows the **559 programs are 9efb4ecc's,
    byte for byte**, and on Linux they are **Windows's, byte for byte**. On Linux, perf_meter.py and game2d/meter.py
    were run again with it.
  - **Windows** (MSVC tools, Ninja SDK, BIOS 1.01a (U)): the SDK's build, 590 s, with no RWX segment (#359); an
    installed Janus; the host tests; the README's commands and the round's own (cd_load, text/cut and its control,
    game2d/meter, crash, audio_stream); and the save state on mic3d_fov0_split. Of 296 steps, 279 end ok and 14 give
    what's expected: the controls that must fail, sgl_math's seven (#256) and satdisc_test's 77 without xorriso. A
    power cut stopped the run at step 258 and it went on at the same tree. The other 3 fail, none from this round:
  - **`cache_timing.py`'s `CACHED_S3`** (#404, open), on both platforms, as it moves with the layout.
  - **`log.py`'s `log_buffer` and `perf_meter.py`'s `light_marked`: #313, the native FRT's missing TEMP** (open). The
    field with nothing to do took 56,406 ticks in debug and 55,894 in release where the others took 56,150: 256 off,
    an FRC read across a carry of its lower byte. In perf_meter, frame 8's parts add up to 2^32 + 112,293 ticks, a
    part read 256 low wrapping below 0. Round 2's discs gave 56,150 and 56,151: the round's code moved where those
    reads land. Both fail the same on Linux with the same bytes; perf_meter passed there only while libmeter's
    discs differed.
  - **Linux** (WSL, GCC, from a copy of 9efb4ecc): the tools, the emulator built with `-DSATURN_WINDOW=OFF` (the copy
    has no SDL), the whole SDK and the host tests. Of 234 steps, 229 end ok and 2 give what's expected (sgl_math's
    seven and sh2_exceptions' control). The other 3: `CACHED_S3`; `log_buffer` (#313); and assets_cc0.py, as the
    copy has no repository, as in round 2.
  - **Not measured:** macOS; the console, which #392's one sector per read, #393's filters and #394's loading under
    a sound wait for; the make build; the emulator's ctest on Linux. The whole run wasn't repeated after 459ae41b:
    only what's named above.
- **The SDK's fourth round of 02-12-2026, joined and verified once for each platform** (#221, #268, #281-#283, #285,
  #289, #291, #295, #313, #352, #357, #358, #360, #363, #382, #388, #390, #396, #398, #401-#403, #407, #411). Seven
  implementation branches over 056effe5, each one's measurements in its own commits: the native SH-2's on-chip modules
  (#221, #268, #313, #360), the bus, the VDP2 and the SCSP (#289, #291, #295, #357, #363, #382), the native VDP1 and
  SMPC (#281-#283, #285), the CPUs and the kernel (#358, #390, #407, #411), the libraries (#396, #401, #402), the
  tools (#352, #388, #398) and the sound driver (#403). bd3c9ff0 is the tree that ran whole, emulator included: this
  round changes `emu/`, so its ctest and the ten games ran again.
  - **Windows** (MSVC emulator and tools, Ninja SDK, BIOS 1.01a (U)): the emulator's ctest (56 of 56), the SDK's
    build, the host tests, the README's commands and the round's own, the 14 input cases, and the save state on
    mic3d_fov0_split. Of 303 steps, 286 end ok and 14 give what's expected (the controls that must fail, sgl_math's
    seven (#256), satdisc_test's 77 without xorriso). Of the other 3, log.py failed in its own build (`ranlib`
    denied on libfiber.a, a file in use) and passed when run again; the two left are pong's.
  - **Linux** (WSL, GCC, from a copy of bd3c9ff0): the tools, the emulator and its ctest, the whole SDK and the host
    tests. Of 244 steps, 239 end ok and 2 give what's expected. The other 3: pong's two, and assets_cc0.py, as the
    copy has no repository, as in rounds 2 and 3. The **566 programs are Windows's, byte for byte**.
  - **The ten games, A/B against 056effe5's emulator:** 29 of 40 frames are the same and 11 are another moment of
    the same attract mode. **Corrected on 03-12-2026 (Sebas): Daytona USA's 3600 shows a fault, on both emulators.**
    The cars near the camera on the "Ranking" pass are drawn with garbage texture, and that is #365's error, in the
    attract demo, with no input script. It was first called "no fault" here. It isn't round 4's: 9212ad39's emulator
    draws it too. The Championship Circuit Edition draws its cars right. The other differing frames (Sega Touring
    Car's clock a minute apart, Virtua Fighter 2's and X-Men vs. Street Fighter's attract further along) show none.
    The attract moving in time isn't checked against the console.
  - **Pong fails on both platforms, and it is #423, not a bug of the game library.** #357 made VCNT count from the
    display's first line, so game2d runs at one field a frame (60 a second) where it ran at 30. Janus's INTBACK
    doesn't start while the program hasn't processed the last result, so at 60 the pads were read every second field,
    and pong.py's model, which reads them every frame, finds the match apart at frame 79. 962dafa7 (on
    `sdk-r4-pads-423`, not in this round) double-buffers the OREGs so an INTBACK runs every field: with it pong passes
    with one input delay for the whole match, pong_control fails at frame 147 as its model predicts, and the input
    cases, game2d, text, save, smem_intback and perf_meter pass on both platforms. But music_sample.py and its control
    then fail on both platforms and on 9212ad39's emulator too: the left channel's QOA decode goes wrong from output
    sample 6478, a smooth decaying error as one wrong input byte gives. That is #424, open, with what was ruled out;
    #423 waits for it.
  - **Not measured:** macOS; the console, which #281's collection from V-BLANK-OUT, #282, #283 and #285's VDP1 dots,
    #289's timers and #295's zeroed RAMs wait for; the make build.
- **Every SCU interrupt handler runs through an entry of Janus's that keeps MACH and MACL** (#424, 580c6568,
  03-12-2026). `scu_ic_ihr_set` keeps the program's handler in a table (`scu/scu_ic.c`) and gives the BIOS that
  vector's entry (`scu/scu_ic_entries.sx`), which saves PR, MACH and MACL around a JSR to it. The SH-2 saves only SR
  and PC when it takes an interrupt (SH7604 hardware manual 4.1.2, p. 66), the BIOS's trampoline R0-R7, PR and GBR
  (scu/ic.h has its disassembly), and GCC's SH ABI leaves MACH and MACL to the caller.
  - **The cause of #424:** with #423's two buffers, `_system_manager_handler` indexes `_oreg_buf[_oreg_fill]` with
    `mul.l r4,r1; sts macl,r0` for each byte it copies (music.elf's objdump), and the QOA decoder's prediction
    (`libcodec/qoa_sh2.sx`, MULS.W then STS MACL) took the handler's product when the interrupt came between the two:
    one wrong sample, carried by the LMS some hundred samples. It is why the double buffer failed with the old cadence
    too, and why the buffer merely doubled (no index, no multiply) passed. The stream's window held MUSIC.QOA byte for
    byte at frames 688-712 (580c6568's measurement).
  - **Measured on Windows** (24864852's emulator built in a worktree, BIOS 1.01a (U); the shared `build/emu-msvc` was
    from 30-11, before #357, and runs game2d at 30): music_sample.py passes with #423's input and its loop control fails
    at the loop; `music_mac_control`, the SMPC's handler set straight in the BIOS's table, fails at its start.
    scu_mac: no wrong sum of ~100,500 across 120 interrupts, its control 114. pong.py passes with one delay, 2 fields,
    for the whole match (566 frames), and pong_control fails at frame 147.
  - **Entries only for the vectors `scu_ic_interrupt_t` names**, where the BIOS's call took any vector: 40H-4DH at
    580c6568, and the A-Bus's external ones too since #425, below.
  - **Not measured:** Linux (the round's join), macOS, the console; other BIOS revisions.
- **The A-Bus's external interrupts are named in `scu_ic_interrupt_t`, 50H-5FH, and a vector outside it stops the
  program in every build** (#425, 03-12-2026). SCU user's manual Table 2.1, p. 27: external 00-03 at level 7, 04-07
  at 4, 08-15 at 1; bits 14 and 15 of the table have no factor, so 4EH and 4FH are no interrupt.
  - **Named, not a raw vector:** the argument's type is the enum, the manual numbers the sixteen, and a raw vector
    would need a cast at every call. One table of 32 entries covers 40H-5FH; the two in the middle are never set.
  - **The refusal is `__assert_func`, not `assert`:** built with NDEBUG, `assert` is gone and a vector outside the
    table would write past it. A libjanus with `assert` in and one with NDEBUG stop with the same text.
  - **AIACK is the handler's:** once an A-Bus interrupt is taken, the others have no effect until the program writes 1
    to AIACK (3.6, p. 61). //? Not seen on a console, and the native doesn't model it: with SAROO no A-Bus interrupt
    reaches the SH-2 (#288, below).
  - **libyaul's `SCU_IC_IST_EXTERNAL_` names number IST's bits 16-31 the other way** from the manual's external
    numbers. They weren't changed.
  - **Measured** (Windows, `build/control-8e1ebd45`'s headless, BIOS 1.01a U). `scu_mac`, whose second phase takes
    external interrupt 0 from the CD block's Q subcode updates: no wrong sum in 101,320 across 120 interrupts
    (101,324 in a libjanus built with NDEBUG), its control 115 wrong; timer 0's phase, 0 and 115. The two refuse
    discs stop with the assert's text on the SCI, in both builds. Their control, the same discs on f657af67's
    `scu_ic.c` with NDEBUG, goes past the call and writes nothing.
  - **Not measured:** the console, with its AIACK and its CD block; external interrupts 01-15, which nothing on the
    native raises; Linux, macOS.
- **`saturn_add_program`'s `CRASH_SYMBOLS` default follows each configuration, and needs satsym only when it builds**
  (#25, 03-12-2026). The default is `$<CONFIG:Debug>`, the rule libjanus's flags follow, in place of
  `CMAKE_BUILD_TYPE`, which a multi-config generator doesn't set. satsym only runs on the built `.bin`, so a Debug
  configure without it goes on, and building a defaulted `.bin` stops, naming satsym, before objcopy writes it. A
  program that asks for the symbols (`CRASH_SYMBOLS ON`) still stops the configure. Not chosen: a Debug `.bin` with
  no symbols and no word about it, whose crash screen would give addresses alone.
  - **Measured** (Windows, this tree's host tools): `sdk/tests/crash_symbols_default.py`, 19 of 19: the Debug build of
    `plain.bin` without satsym fails and writes none, and with it `plain.bin` is 124,692 bytes against objcopy's
    88,196. Its control, f657af67's `saturn.cmake`, fails 4: the Debug configure without satsym, the same under Ninja
    Multi-Config with `CMAKE_BUILD_TYPE=Debug`, `fix16_mat33_cxx`'s, and Multi-Config's Debug `.bin`, which got no
    symbols.
  - **The SDK doesn't build under Ninja Multi-Config:** libjanus is written to `janus/lib/<config>/` and the link asks
    for `janus/lib/libjanus.a`. So the rule under it is checked in the configure and in ninja's commands, not in a
    build.
  - **Not measured:** make, macOS, Linux, the console.
- **libmeter shows a frame of more than 999 fields as ">999"** (#29, 03-12-2026): the field count has three columns,
  and ">" is the meter's own mark for "at least". `perf_meter_frame_get` gives the count. libmic3d's build with
  `MIC3D_PERF=1` resetting the meter's counts is fixed by #415 (round 6, ec3d138e): `__perf_init` starts the FRT only
  when it isn't counting. Nothing in libmic3d changed here.
  - **Measured** (Windows, `build/control-8e1ebd45`'s headless, BIOS 1.01a U): `sdk/tests/meter_limits.py`. A frame of
    999 fields reads `999` (16,698,410 us) and one of 1005 `>999`; on f657af67's libmeter the second reads `us1005`.
    A frame of 12 fields takes 200,576 us with and without `mic3d_init` in it, with #415's libmic3d applied over this
    tree; without #415, and in the control disc, which puts the count back to 0, the frame with it reads 1,278,413,6xx
    us. So the test passes only once round 6's #415 is under it. `perf_meter.py` passes without #415 and its four
    controls are caught.
  - **Not measured:** Linux, macOS, the console.

- **The VDP1's compositor takes palette sprites from colour RAM as the VDP2 does** (#316, 02-12-2026): one read,
  `Vdp2::colorOfCram`, so colour RAM mode 2 keeps its 8 bits a channel (ST-058-R2 3.4, p.42: the colour RAM's data is
  used for scroll screens and palette format sprites alike). `_cram5` cut them to 5.
  `emu/tests/vdp1/cram_mode2.cpp` takes its values from the manual (adding and equal images, so none depends on #169's
  arithmetic); with the shift put back its 4 mode 2 cases fail and the mode 0 one passes. `cc_ratio.py --control`
  passes (the base 056effe5 fails its 12 sprite patches of row A). Ten games, 40 frames: all the same as the base's.
  Not measured: Linux and macOS (the round's coordinator), the console.
- **A line is cut only when it is longer than the vertex range** (#146, 02-12-2026): -1024..1023 (ST-013-R3 6.7,
  p.105), so 2047 dots an axis, and the quad's edge buffers hold 2048. The 999-dot cut was htmlsaturn's; htmlsaturn
  is legacy and keeps it. `emu/tests/vdp1/long_shapes.cpp`: with 999 put back 8 of its 10 cases fail and the two
  999-dot ones pass; with the old 1024-entry edge buffers alone the two shapes over 1024 rows fail.
  `mic3d_ortho1`'s table 5, which the console draws and the base left black, is drawn; `mic3d_ortho4` (control) gives
  the base's frame. `mic3d.py` no longer excuses a face over 999 dots: the 18 modes whose discs had one pass
  (the base fails modes 2 and 14 with the check strict). Ten games, 40 frames: all the same.
  //? A vertex outside the range (bits 15-11 not copies of bit 10) is taken as 16 bits and its long lines are cut;
  the manual doesn't say what the VDP1 does, and the console is unmeasured.

- **`saturn_headless --trace` hashes color RAM and VDP2's registers every frame** (02-12-2026, #272). The line ends
  with `cr=` and `r2=` after `au=`: FNV-1a of color RAM's 4 KB and of VDP2's 0x200 register bytes, the bank `--dump`
  writes as `vdp2-regs.bin` (so what it holds in the read-only registers, #363, is what both give). `--trace
  <frame>` writes the two blocks as `cr_cpp_<frame>.bin` and `r2_cpp_<frame>.bin`. The earlier fields keep their
  places; `perf_meter.py` reads `f=` and `mc=` by name, `power_on_again.py` compares up to ` an=`, and htmlsaturn's
  side (`trace.mjs`) ends at `au=`.
  Measured on Windows, 2400 frames of Daytona USA, Street Fighter Alpha and Sonic 3D Blast: every line equals the
  build before's up to ` cr=`; on five frames where both fields change, a run of N+1 frames with `--dump` gives
  line `f=N`'s `cr=` and `r2=` and not `f=N-1`'s; `--trace 1717`'s two blocks hash to their line's. ctest 38 of 38
  (a fresh build, the generated case files absent). Not run: Linux (the round's joint run) and macOS.

- **SCU timer 1's interrupt comes at its dot, as a scheduler event** (02-12-2026, #287). Loaded at H-Blank-IN and
  counted down one per dot (SCU User's Manual p.31): `EV_SCU_TIMER1` is set at the load's cycle plus the count left
  times the dot's cycles, carried across lines when the count is longer than one, and a DMA level with start factor
  100B starts there. TENB and the mode bit are read when the count reaches 0 (`//?`, the manual doesn't say), and the
  SCU's own delay from the 0 to the SH-2 is taken as none (`//?`, not measured on the console). Save states are
  version 5. Without a scheduler (unit rigs) the interrupt stays at H-Blank-IN.
  Measured on Windows: `timers.cpp` 21 of 21; with the event replaced by the H-Blank-IN placement, eight of the nine
  cycle cases fail (the ninth, a count of 427 dots, ends on the next H-Blank-IN, where both rules agree) and the
  twelve of #275 pass both ways. ctest 38 of 38. A save state at frame 1500 of Street Fighter Alpha gives the same
  300 frames and the same state at 1800. Ten games at four frames against 056effe5, with #272: 39 the same picture,
  Street Fighter Alpha's 900 different. On that frame the rule off gives the base's picture and its 900 trace lines;
  the event alone, with the interrupt left at H-Blank-IN, gives the full rule's picture: the title's animation is at
  another phase once a CPU slice is cut at the timer's dot (traces part at frame 691, the first timer 1 interrupt).
  Not run: Linux (the round's joint run), macOS, the console.

- **The native's SH-2 cache address array is the manual's, and #243's CCR-to-array delay is not modelled**
  (02-12-2026, #311). The array landed with #116 (figure 8.11, p. 226; the way from CCR's W1-W0, 8.4.9, p. 225; a
  write goes to the selected way, with no tag compare). `emu/tests/sh2/cache.cpp` now also checks table 8.3's LRU
  bits through it and the written way (66 checks; with the partition sent to the bus, 24 fail). `sdk/tests/sh2_cache.py` on the native: its way read passes (ways 0 to 3 hold lines 3 to 0), and
  the control disc's fails (way 0 holds none of the lines). `//?` The probe
  (W1/W0 written, the array read on the next instruction): the console gave the way before in the control disc and
  the way just selected in `sh2_cache`; the native gives the way before in both. The difference is inferred from
  the two layouts (a fetch between the write and the read in one), not measured on its own, so it stays named at
  `_addressArrayRead`.
- **The native SH-2 accepts no interrupt right after LDC, STC, LDS or STS** (02-12-2026, #413). SH7604 hardware
  manual 4.6.2 and table 4.10 (p. 75): right after an instruction that disables interrupts (LDC and LDC.L, STC and
  STC.L, LDS and LDS.L, STS and STS.L) interrupts are not accepted, though address errors are; 6.3.2 items 3 and 4
  (p. 121) say the same of the user break. Each of the 24 handlers sets `Sh2::irqHold`, so it holds in a delay
  slot and in a translated block too, and `_stepBegin`, the one acceptance point, takes it down at the next
  boundary: no NMI, no request, no user break there. It is the core's boundary that is held, not the request's
  model. A CPU marked idle with something to accept runs the held instruction. The flag is in the save state
  (version 5). A delayed branch and its slot were already one step (4.6.1). Checks: `emu/tests/sh2/irq_hold.cpp`
  (42 checks; with the hold taken out of `_stepBegin`, 34 fail and the 8 controls pass. `ubc.cpp`'s two "the break
  is taken once LDC lowers the mask" cases encoded the old rule and now expect the PC one instruction later; with
  the hold out, 4 of their checks fail). ctest 39 of 39 on Windows. The ten test games against 056effe5 (frames 900
  to 3600 every 900): 40 of 40 the same picture. Console: not run; the disc #413 asks for is still to be written.

- **The native's SYSRES, clock change and CDOFF/CDON reach the chips** (02-12-2026, #278, #279, #280;
  ST-169-R1).
  - **SYSRES** (p.29) powers the console on again when its 100 ms end: the machine takes the chips apart and wires
    them as power-on does (#332's code, `machine.cpp`'s `systemReset`) and carries over the backup RAM, the SMPC's
    SMEM and clock (only a cold reset clears them, p.44), the boot ROM, the region, the disc, the cartridge and the
    controllers. The frame in progress ends there. `//?`: a RAM cartridge reads 0 after it and a backup cartridge
    keeps its contents (p.29 names only the internal backup RAM); what the console's RAMs read is not measured.
  - **CKCHG352/320** (p.30-31) put VDP1, VDP2, SCU and SCSP at their power-on values and the master gets its NMI
    when the command ends (a type A command, p.13); work RAM, backup RAM and the CD block are kept. The power-on
    values are the bus constructor's, copied from a bus built then. `//?`: where within the 100 ms the chips are
    reset (here at the end; dotsel and the slave change at the write); what "VRAM: Not retained" reads as (zeros,
    the framebuffer and the colour RAM with it); the sound RAM and the 68000 are in neither of p.30's lists and are
    left as they are.
  - **The VDP1's write-only registers keep what they held through the clock change; PTMR goes to 00B** (ST-013-R3,
    section 4: apart from PTMR, the write-only registers hold undefined values following a reset or power-on; see
    4.3 for PTMR). `//?`: what they hold on the console. Zeroing them was tried and dropped: Street Fighter Alpha
    (one CKCHG352, at 316.6 M master cycles) then showed a band of stale sprites from frame 3480 to 3750; leaving
    them alone gave the picture of a run without the chips' reset.
  - **CDOFF** (p.28) holds the CD block: its state and buffer are dropped, its registers read 0, writes are lost.
    **CDON** (p.27) releases a held block from the power-on state, the disc found as at power on. The block is on at
    power on (p.2, Table 1.1), so only CDOFF holds it. `//?`, none of it measured on the console: what the block
    does while held, the state and time CDON leaves. Janus's `__reset()` (crash and assert screens) sends CDOFF and
    reads nothing from the disc after it.
  - MSHON stays doing nothing: p.13 makes it type A and p.22 says only "Turns on master SH-2"; what a master that
    issues it sees is not stated (`//?`).
  - The save state is version 5 (the held CD block and the command pending its end).
  - **Measured** (Windows, MSVC Release): `smpc_commands` 102 checks, 0 failed, 1 open (#281); ctest 39/39. Controls,
    each put back alone and each failing: SYSRES doing nothing (4 checks), the clock change's reset left out (4), PTMR
    left as it was (2), the NMI at the write too (3), the VDP objects kept (1), CDOFF only moving CDRES (3), the backup
    RAM not carried over (1), SMEM not carried over (1).
  - **The ten games** against 056effe5 (`build/i117_games_ab.py`, `--jobs 1`): 19 frames the same, 21 differ (daytona
    1800/2700/3600, daytona-cce 2700/3600, rally 1800/2700/3600, sfa 900/3600, vcop 900/1800/2700/3600, vf2
    1800/2700/3600, xmen 2700, xvsf 900/2700/3600). All 21 are the NMI's time: with the NMI back at the COMREG write
    and the rest as now, the 21 are 056effe5's pictures; with the NMI at the command's end and no chip reset, the 21
    are this version's, pixel for pixel. The game starts at least 100 ms (6 NTSC fields) later, so a sampled frame of
    a moving scene is another moment of it (xvsf 2700 goes from a white screen to the fight). No sampled frame changes
    from SYSRES, CDON/CDOFF or the chips' reset.
- **An INTBACK for the peripherals alone issued with the display active doesn't wait for the next V-BLANK-OUT**
  (03-12-2026, #281,
  #279; found under #322). A regression of the round 5 join (8e1ebd45): X-Men vs. Street Fighter went back to the
  BIOS CD player at frame ~1340, so its 1800/2700/3600 frames in every A/B were the BIOS menu.
  - Bisected by building each merge of the join: 24864852, 41bfd27b, 970bcef3 and e4c18169 reach the game, and so
    does the smpc branch alone (18899322, without round 4). It is #281 and #279 together.
  - The cause, from `--events`: after its CKCHG352 (NMI at frame 1328) the game's V-BLANK-OUT handler issues an
    INTBACK for the peripherals alone (IREG1 08H). #281 answered it at the next V-BLANK-OUT, 478,700 cycles later
    at 28.6 MHz. #279's NMI at the command's end moves the game's phase, so its main loop's wait on SF (about
    18 x 14,560 cycles) starts in the middle of the field. It gives up at 602,646,268, ~6,000 cycles before the
    answer, sends SSHOFF and calls the BIOS.
  - ST-169-R1 gives the INTBACK a window, V-BLANK from 300 us after V-BLANK-IN to V-BLANK-OUT. That is p.17,
    figure 2.5 and p.56's paragraph on the optimized collection; p.56's paragraph on the collection not optimized
    says "after 300 us prior to V-BLANK-IN", the one place that reaches into the display, so three against one.
    Collection begins at V-BLANK-OUT for an INTBACK issued in the window (#281, kept). One issued outside it is
    not described.
  - The game is the evidence for that case: it runs on the console, so the console answers well within its wait,
    well before the next V-BLANK-OUT. So an INTBACK for the peripherals alone issued with TVSTAT's VBLANK at 0
    (ST-058-R2 p.22, `BUS_TVSTAT_VBLANK`) collects at once, its batch at `SMPC_LATENCY_CMD` as every batch.
    `//?`: the exact time; the game's wait is its upper bound. The continue of an INTBACK with the status still
    waits for the next V-BLANK-OUT (no program seen that needs otherwise).
  - Measured on Windows: `smpc_commands` 108 checks, 0 failed, 0 open; round 4's case (issued in V-BLANK, waits
    for V-BLANK-OUT) now issues its INTBACK after `vblankIn()`, the window it names, and passes. The control, the
    old rule put back alone (always wait for V-BLANK-OUT), fails the new case ("no interrupt without a
    V-BLANK-OUT") and passes the rest. emu ctest 49 of 49 (the six tests with generated case files not
    registered; none is the SMPC's).
  - The ten games against control-8e1ebd45: (`build/i117_games_ab.py`, `--jobs 1`): 37 frames the same, 3 differ, all X-Men vs. Street Fighter (1800, 2700, 3600): the BIOS CD player before, the game after (loading, the fight, the attract); the rule is the change's only one. xvsf 3560-3640 on this build are byte for byte the frames of the diagnostic switch #322 used..
  - **The console's time, measured (04-12-2026, #426), replaces "at once, at `SMPC_LATENCY_CMD`".**
    `sdk/tests/intback_display` 0.2.0 through SAROO (BIOS on the console, a standard pad on port 1, port 2 empty,
    NTSC 320x224, the master's FRT at /32, 8 interleaved runs a case) issues the INTBACK at a line counted on the FRT
    from TVSTAT's V-BLANK edges and times the SMPC interrupt and SF's fall. In FRT ticks of 32 cycles from COMREG:
    | case | console | native before | native after |
    |---|---|---|---|
    | OPE 0, display line 16 | 10139-10310 | 58-60 | 10307 |
    | OPE 0, display line 112 | 5063-5235 | 95-96 | 5219 |
    | OPE 0, display line 200 | 396-561 | 75-76 | 555 |
    | OPE 0, display line 222 | 380-381 | 83-84 | 404 |
    | OPE 0, 2 lines into V-BLANK | 12971-13111 | 2082-2084 | 13131 |
    | OPE 0, 16 lines into V-BLANK | 7419-12276 | 1340-1341 | 12389 |
    | OPE 1, 16 lines into V-BLANK | 1484-1491 | 1339-1341 | 1500 |
    | OPE 1, display line 16 | 370-371 | 58-60 | 379 |
    | OPE 1, display line 112 | 370 | 95-96 | 415 |
    SR C0H and OREG F1 02 FF FF in every case, on both; one interrupt a run, no BREAK needed, no wait timed out.
  - **So IREG1's OPE (bit 1, ST-169-R1 p.38) decides it.** OPE 0, the acquisition time optimized: the interrupt
    comes 931-1150 us before V-BLANK-IN, wherever in the field the INTBACK was issued, in the next field when issued
    in V-BLANK; issued later than that point (line 222), 452-454 us after the command. That is p.55-56's
    optimization, which places the start of peripheral data collection near V-BLANK-IN with a 1 msec margin. OPE 1,
    not optimized: issued in V-BLANK, 298-307 us after V-BLANK-OUT (p.56: collection starts there); issued in the
    display, 441-442 us after the command, wherever. X-Men vs. Street Fighter's INTBACK is IREG1 08H, OPE 0: on the
    console it answers about 1 ms before V-BLANK-IN, inside the game's wait.
  - **The native takes these** (`SMPC_PERIPH_COLLECT_US` 300, `SMPC_PERIPH_AT_ONCE_US` 441,
    `SMPC_PERIPH_OPTIMIZED_MARGIN_US` 1000, `SMPC_PERIPH_OPTIMIZED_AT_ONCE_US` 453; the next V-BLANK-IN from the
    scheduler, the frame's end), with the part of the CPU segment run before the COMREG write added: the SMPC's time
    is ticked by segment, and without it the batch came up to a line early. It still comes at the end of the segment
    it falls in, up to a line (53 ticks) late, as every SMPC command's end does (#454). A line after the switch
    overwrote the batch's time with `SMPC_LATENCY_CMD` once the only batch had closed the phase; it now asks IREG1's
    PEN. The save state is version 19 (the time from V-BLANK-OUT to the first batch).
  - `//?`: the manual's optimization measures a first collection unoptimized and places the next ones (p.56); every
    INTBACK of the disc, its first included, answered at the optimized point, so the native has no first
    unoptimized one. Issued 16 lines into V-BLANK with OPE 0, the latest run answered at the optimized point but
    the earliest about 90 lines before it, which isn't explained. Only one pad measured: a port's collection time by
    kind and number of peripherals isn't. The INTBACK with the status and its continue keep `SMPC_LATENCY_CMD` from
    V-BLANK-OUT (#281's console run measures that path).
  - Found on the way: 0.1.0 waited for VCNT 240 and 226 and never left "measuring..." on the console: its VCNT
    reads 0-511, the native's 0-262 (#453).
  - Measured on Windows: `smpc_commands` 114 checks, 0 failed, 0 open; its seven #426 cases check the console's
    ranges with the scheduler connected, and the control (d3d71f50's core with this test) fails those seven and
    passes the rest. The round-4 case (issued in V-BLANK, waits for V-BLANK-OUT) now asks OPE 1, the not-optimized
    collection it describes. emu ctest 52 of 52. The ten games against d3d71f50 (`build/i117_games_ab.py`,
    `--jobs 1`): 38 frames the same, 3 differ, all X-Men vs. Street Fighter (900, 2700, 3600): the same scenes at
    another moment (the intro's burst, a super in the attract, Ryu and Cyclops), each picture whole, looked at 2x;
    its INTBACK now answers ~1 ms before V-BLANK-IN instead of 75 us after the command, which moves its phase.
    Linux and macOS not run.

- **`cpu_instr_trapa` and `cpu_reg_vbr_set` are compiler barriers** (03-12-2026, #414; #358's class). TRAPA calls
  the handler of its vector (SH7604 hardware manual 4.5.2, p. 74), which reads and writes memory GCC can't see, and
  after `ldc ...,vbr` every exception and interrupt reads its vector from the new table (4.1.3, table 4.3, p. 69), so
  the table's stores have to be done by then. Both asms now clobber `"memory"`; the SH-2 needs nothing more, as it
  executes in order.
  - **Seen with LTO** (`sh2eb-elf-gcc -m2 -mb -O2 -flto`, a partial link of a function for each, old header and new):
    `shared = 1; trapa(32); shared = 2;` lost the store of 1 and started with the `trapa`; now it stores 1, traps and
    stores 2. `table[67] = first; vbr_set(table); table[67] = second;` put the `ldc` first and stored only the second;
    now first, `ldc`, second.
  - **No SDK program calls either one** (only the definitions; tests/sh2_exceptions writes its TRAPA in assembly), so
    nothing built changes: the 2333 `.bin` files of the SDK's Release build are byte for byte the same before and
    after, with no new warning.

- **libmic3d starts the FRT's counting only where it isn't running** (03-12-2026, #415; #390's rule). `__perf_init`
  and the slave's start ask `cpu_perf_counting()` before `cpu_perf_init`, which puts that CPU's count of FRC wraps
  back to 0; the slave's own copy of TIER's OVIE is gone. `__perf_init` is empty unless libmic3d is built with
  `MIC3D_PERF=1`, which nothing in the build sets, so the master's side only showed in such a build.
  - `tests/mic3d_perf.py` (a build with `MIC3D_PERF=1`): the interval across `mic3d_init` gave 4294714377 ticks
    against 336901 before (9 wraps lost), and 336894 against 336890 now; the control, which calls `cpu_perf_init`
    after `mic3d_init`, loses its wraps both times.
  - `mic3d/split.py`, `mic3d/dual.py` (also `--stale`) and `perf_meter.py` pass before and after, with the same
    verdicts. Their times moved both ways (measured with #416 in the same build, so not isolated): split's master
    alone by -97 to +84 us a disc, its split frames by -68 to +142 us, its slave by -7 to +4 us; dual's speedup 1.14
    both times.

- **`vdp2_tvmd_vblank_in_next_wait` counts fields with the display off** (03-12-2026, #416). With TVMD's DISP 0,
  TVSTAT's VBLANK reads 1 all the time (ST-058-R2, TVSTAT, p.21), which is what the native does; the wait skipped
  VBLANK-OUT then and found VBLANK-IN's flag set. It now asks the V counter when the display is off, latched by a read
  of EXTEN (p.19; VCNT p.24), against VRESO's 224, 240 or 256 lines (TVMD, p.17).
  - **Chosen over documenting that it can't**: the V counter is the VDP2's own, needs no interrupt and no timer of the
    program's, and Janus's start-up already waits for its line 0 with the display off (`_vdp1_init`). //? That it runs
    with DISP 0 is not in the manual and not measured on a console: `tests/field_wait` shows it on the screen, and
    #416 stays open for that run.
  - **Janus's start-up takes longer**: `_vdp1_init`'s two waits of a field before each frame buffer change are made
    with the display off and waited for nothing. They wait now, as their comment says; `vdp1_sync_interval_set` and
    the crash screen wait too when the display is off.
  - `vdp2_tvmd_vblank_in_wait` and `vdp2_tvmd_vblank_out_wait` keep reading the flag; `vdp2/tvmd.h` says what they do
    with the display off.
  - `tests/field_wait.py` on the native: six fields with the display off took 80 FRT ticks before and 336897 now,
    336898 with it on; the control, the old wait, still takes 81. `jobs_perf.py`, `frt_perf.py` (and `--control slot`),
    `field_length.py` (and `--control swapped`), `crash.py` and sh2_exceptions' disc pass; the SDK's build adds no
    warning. The rest of the SDK's checks, which a boot two fields longer could move, weren't run.

- **Every scheduler event is dispatched at its own cycle** (03-12-2026, #418). The frame loop runs the CPUs from
  event to event, but after a segment `runFrame` added it to the clock without starting the segment's count again
  (`markSegment`), so `cycleAlive()` counted the segment twice: a handler, and everything it started, saw its event
  one segment late (on Street Fighter Alpha's H-Blank-IN about a line, 1709 cycles). #287 had worked around it for
  timer 1 alone, with a `markSegment` in its handler; now `runFrame` starts the count again after every segment and
  after the frame's last catch-up, and timer 1's own call is gone. The events themselves were already queued at their
  cycles: what moved is what a handler reads as "now" (an event-factor SCU DMA's start, the write-time of what it
  raises). The fix is the loop's, so it is the same for all six event types (H-Blank-IN, V-Blank-IN/OUT, CD sector,
  SCU DMA end, timer 1); the test reaches three of them.
  `//?` A segment that overshoots its event (`masterAhead`, an instruction longer than the cycles left) is still
  dispatched at the overshoot's cycle, as before.
  Measured on Windows (MSVC Release): `emu/tests/machine/event_cycle.cpp`, an SCU DMA level 0 started on V-Blank-IN,
  V-Blank-OUT and timer 0 (SCU User's Manual p. 163), its first write read back from the run's progress: 0 cycles off
  in all three; with the two `markSegment` calls taken out of `runFrame` (the control), all three fail, 1368 and 1369
  cycles late. In the first field timer 0 counts from its power-on 0 (no V-Blank-OUT has cleared it yet, p. 55), so
  its compare value N is met at line N - 1's H-Blank-IN. ctest 50 of 50. The ten games against 8e1ebd45 (four frames
  each, `--jobs 1`): 40 of 40 the same picture (X-Men vs. Street Fighter's 1800 to 3600 are the BIOS CD player on
  both sides, so only its 900 says anything). Speed: 89 fps before and after over the 80 runs (-0.2% of the time;
  per game from -9.6% to +7.9%, the runs' own spread: before and after alternate but are not counterbalanced).
  Not run: Linux, macOS, the console.

- **The VDP1 draws its list on the system clock, from its trigger** (03-12-2026, #387). Before, the whole list was
  drawn in one go at the frame's end, and CEF and the draw end interrupt came with it. Now:
  - **The start.** A drawing starts at the PTMR write with PTM 01B (`Vdp1::trigger`, from the bus's PTMR hook), or
    at the frame change with PTM 10B (`Vdp1::plot`), "starts drawing automatically with frame change" (ST-013-R3
    4.3, p. 45). 10B starts only when the frame actually changes: X-Men: Children of the Atom (10B, FCM and FCT
    written in its V-Blank-OUT handler once it reads CEF) stopped on a black screen when 10B started at every field.
  - **The time.** Each table's fetch starts at the cycle the tables before it took: `VDP1_FETCH_CYCLES` (15) a
    table and `VDP1_DOT_CYCLES` (1) a dot walked. Both are `//?` in `vdp1.h`: the manual gives no figure and the
    console hasn't been measured (an issue of its own). COPR moves at each fetch (4.8, p. 55). The draw end
    command's fetch ends on `EV_VDP1_END`, which sets CEF and raises the interrupt (4.6, p. 52).
  - **Each table is read at its fetch's cycle** (`Vdp1::walkTo`). The SCU DMA is brought to that cycle first
    (`SystemBus::scuDmaCatchUp`), and the next fetch is `EV_VDP1_END`'s wake. The first try walked the whole list at
    the start, ahead of the clock. It missed Sega Rally's list: the game writes it by SCU DMA from V-Blank-IN, and
    its 10B drawing starts a line later. The car was missing at frames 1800 and 2700 of the ten-game A/B; with the
    walk on the clock it is back. `//?` A table's dots are put when its fetch starts, not one at a time.
  - **The change** is at the H-Blank-IN one line after V-Blank-IN (`VDP1_CHANGE_LINE`). ST-013-R3 gives that line
    for the VBE switch, the one that ends the display of a line right after the V-blank IN interrupt (System
    Register Settings Switch Timing, p. 35). `//?` It is taken for the frame change too, because the programs bound
    it from both sides:
    - Janus's sync reads CEF in its V-Blank-IN handler and needs the change not done yet. With the change at
      V-Blank-IN, perf_meter's disc never wrote its record.
    - X-Men reads CEF in its V-Blank-OUT handler and needs the change done by then. With the change at V-Blank-OUT,
      it stopped on a black screen.
  - **A drawing the change finds unfinished is cut**: no interrupt, and BEF <- CEF (0) (4.6, p. 52-53). With FCM 1
    and no change asked for, the drawing goes on in the next field (4.2, p. 39). A list that links to itself never
    ends.
  - **The order at the change**: the banks are swapped, then the new bank is erased and the 10B list is drawn into
    it ("Erase by V-blank and change in next field", 4.2, p. 39). The first try drew before the swap, so the new list
    was displayed at once, one frame ahead of the console.
  - **VDP1 VRAM is kept across the clock change** (`SystemBus::_clockChangeReset`). `//?` Not measured on a console.
    Street Fighter Alpha writes PTMR=1 after its CKCHG352 and counts lines until CEF; with VRAM cleared to zeros the
    list has no draw end command (4.6, p. 53), and the game hung.
  - **Without a scheduler** (a test's rig) the whole list is still drawn in `plot()`, as before.

  **Measured** on Windows (MSVC Release):
  - **`emu/tests/vdp1/draw_time.cpp`**: 13 of 13. Lists of 0, 8, 64 and 400 polygons take 4, 146, 1134 and 7062
    loops of the program to their draw end. A list longer than its field is cut with no interrupt and EDSR 0. The
    same list with no change asked for ends in the next field with CEF. A list that links to itself never ends.
    The control (the draw at the frame's end: `plot()` always taking the rig's path, and the PTMR hook's start left
    out) fails 7 of 13.
  - **ctest**: 51 of 51.
  - **`perf_meter.py`** passes. The VDP1's time from the start to the draw end interrupt, in cycles: END 67, FEW
    2228, MANY 108460, CUT more than 746653, automatic 386528 (the meter 382624).
  - **The ten games** against the #418 build (`--jobs 2`): 25 frames the same, 15 different. Each different frame
    was looked at, and every one is a whole picture:
    - Sega Rally 1800: the car is there on both sides; the dust is another moment. Rally 2700 and 3600 are another
      moment.
    - Daytona USA 1800, 2700 and 3600, and Daytona C.C.E. 2700 and 3600: the attract demo at another moment (3600's
      ranking screen comes up earlier).
    - Street Fighter Alpha 3600 and Virtua Cop 2700: the demo at another moment.
    - X-Men 900: the same intro, a frame on.
    - X-Men vs. Street Fighter 900: the intro at another moment. On the #418 build its 1800, 2700 and 3600 are the
      BIOS CD player (it falls back about field 1340). With #387 they are the game: NOW LOADING, and the
      Ryu/Cyclops handshake at 3600.
    - Both X-Men games run.
  - **Speed**: the #418 build 108.9 fps, this one 107.1 (-1.6%), over Rally, Daytona and Street Fighter Alpha at
    1800 frames, interleaved ABBA.
  - Not run: Linux, macOS, the console. The fetch and dot costs are not a console measurement.

- **VDP1_FB_WLS holds the console's 2.06; the 2.25 of 30-11 is not reproduced** (03-12-2026, #347).
  `bus_timing.py`'s spaced longword write to the frame buffer measures:

  | build | BIOS | VDP1_FB_WLS | off the console's 2.06 |
  |---|---|---|---|
  | 8e1ebd45 | US | 2.06 | 0.12% |
  | #418 | US | 2.06 | 0.12% |
  | #387 | US | 2.06 | 0.12% |
  | #387 | JP | 2.09 | 1.64% |
  | #387 | EUR | 2.03 | 1.40% |

  - The JP and EUR figures are within the test's slack (1% plus two ticks). EUR fails the four VDP2 beam cases,
    the same before #387: PAL boots, NTSC figures.
  - With today's disc, the builds the issue named measure 2.03, not 2.25: c80a1d8, b6a2778e, c49f80b8 and 056effe5.
    So the 2.25 went with the 30-11 disc, not with the emulator. `//?` Which part of that disc moved it is not known.
  - One count of the case's timer (the FRT, 8 cycles over 256 iterations) is 0.031 an access. The spread from boot
    to boot is that one count, and it is the same in every *_WLS case. Nothing that belongs to the VDP1 moves it.
  - The frame change no longer comes at the frame's end (#387), and the case is unchanged by it.
  - Not run: Linux. No fix was made, so there is no control that fails.
- **#80, libyaul-examples' cd-block listing: the corrupted rows were the example's, and libmenu broke lists of more
  than 128 entries (03-12-2026).** The example printed entries past `entries_count`, uninitialized `malloc` memory;
  upstream had fixed that (libyaul-examples 5b430f1), and with today's example the listing is the disc's, name by
  name. With the bounds check removed and the pool filled with `#`, rows 8 to 23 of an 8-entry disc fill with `#`.
  - **Decided:** `menu_cursor_t`, and `scroll_menu`'s `view_height`, `top_index` and `bottom_index`, are `int16_t`.
    With `int8_t` and 154 entries `bottom_index` went to -103: after 1, 2, 3 and 4 taps of Down the screen held 16,
    0, 16 and 0 names. By reading the code, not run, it also lets `menu_update()`'s loop end past 127 entries. The
    example is ported to `sdk/samples/files`.
  - **Upstream's cdfs, compiled into the program (libyaul 06cd7d07), has three faults Janus doesn't:** the packed
    `_sector` can land at an odd address and be written 16 bits at a time (CPU address error on every test disc;
    #195); 11-character names cut a 30-character one at 24 and overwrite the entry (`ISO9660_FULL_NAMES`); and
    `_dirent_walk` skips a record that ends at offset 2048 (51 of 52 entries). The patch and PR text for them and for
    libmenu are written, not sent.
  - **Measured, on the emulator of 8e1ebd45:** `sdk/tests/files_sample.py`, discs of 8 and 154 entries, passes; its
    control (the SDK of 65586d8e) passes the first listings and shows the scrolled 154-entry listing wrong.
  - **Not measured:** the console.
- **#79, libyaul-examples' vdp1-software-blending: Janus and libyaul called the VDP1 render callback again at every
  VBLANK-IN until the frame buffer change (03-12-2026).** The fixed and variable modes' VBLANK-IN handlers copy
  `_state.vdp1.flags`, call the sprite end, which sets `VDP1_FLAG_LIST_COMMITTED` and runs the callback, and wrote
  the stale copy back: 2 calls a synced list with -2, 3 with the fixed 1. The example's additive flare was added to
  itself. The example's own faults: April 2023's revision aborts at boot (a `NULL` env_coords made a trap by GCC 14;
  upstream fixed it in 5801e5b, and with only that it shows both flares), and today's clamps y to 512 - 64, writing
  past the 256-line frame buffer (ST-013-R3's map, 25C80000H-25CBFFFFH).
  - **Decided:** the handlers read the flags again after each sprite end call. The example is ported to
    `sdk/samples/blend` with its own -2, clamped to the screen. The patches and PR texts for libyaul (the flag) and
    libyaul-examples (the clamp) are written, not sent.
  - **The sample waits one VBLANK-IN after `vdp1_sync_wait()` for the native emulator's sake,** marked `//?`: it
    changes the frame buffers at the end of its frame, after drawing a list written to PTMR since the VBLANK-OUT, and
    its manual erase (FCM 1, FCT 0) erases the buffer being drawn, where ST-013-R3 p.38-39 erases the one being
    displayed and changes in the next field. Without the wait it shows only the VDP1's sprite. The double call hid
    it. An emulator issue is proposed.
  - **Measured, on the emulator of 8e1ebd45:** `sdk/tests/vdp1_callback.py`, 20 lists per mode: 20 calls in 0, -1,
    -2, -3, 1 and 2. Control (65586d8e): 0 and -1 20 for 20; -2 3 calls and stuck after 1 list; -3 4 and stuck after
    1; 1, 40 for 20; 2, 41 for 20. `sdk/tests/blend_sample.py` passes at start, after Down and after Down and Right;
    with the SDK of 65586d8e the moved frames are 3096 dots wrong, with the example's clamp 3434 and 3096. The pad
    that the fixed 1 lost with the blend in the callback (1 pass read Down held, of ~25) is read in all 51.
  - **Open, an SDK issue is proposed:** with the ~190-line blend in the callback, which runs from VBLANK-IN, 0 never
    returns from `vdp1_sync_wait()` (the CPU stays in the VBLANK-OUT handler's `vdp2_tvmd_vcount_wait(0)`, by the
    trace), and -1 reads no pad (0 passes, against 100 with an empty callback). The pad's cause is inferred to be the
    same wait holding the SMPC's interrupt, not measured; #423 changes that collection and was not tried. In the
    automatic mode a list synced inside the V blank completes at the VBLANK-OUT without the callback (19 for 20).
  - **Not measured:** the console, for all of it.
- **#321, libyaul-gdbstub's stack symbols are its host's, read from the host's build (03-12-2026).** The stub has
  no stack of its own (`gdbstub.x` places none in its 8 KB; it runs on the R15 of the program that loads it), and
  the four symbols reach its link only through libjanus's `cpu_dual.c` (assert, `__reset`, the slave's restart).
  - **Decided:** `program_specs.py --gdbstub` takes `--gdbstub-host`, the host's folder (libyaul-examples' gdb),
    and reads the two tops from its Makefile and the sizes from the installed Janus's `saturn_add_disc` defaults,
    which the host's port takes; nothing is written as a constant. A host Makefile with its slave at 0x06001C00
    gave `___slave_stack=0x06001c00` and `___slave_stack_end=0x06000c00`.
  - **The stub still doesn't link, and that is #91's (its port), not this check's:** the step expects the failure
    and prints `fails: #91` while ld names none of the four; the day it links, it fails with `builds now`.
  - **Measured, Windows, Janus of this tree installed into a copy of the toolchain, the fork at 84cfb4e:** the
    check passes (`fails: #91`); ld still names `___end`, `___slave_tls`, `__init_tls`, `__set_tls`, `_memcpy` and
    `_memset`, and `.uncached.function` overlaps `.header` at 0x202FE000. Control (`--gdbstub-control`, the stub with
    no stack symbols): ld names all four. The previous `program_specs.py` (constants) fails the run at
    `gdbstub.elf` (exit 1) on the same link.
  - **Not measured:** Linux and macOS; the stub on the console (#91, the link).
- **#433, the SDK builds under a generator with several configurations (Ninja Multi-Config, 03-12-2026).** libjanus
  and the libraries of its tree are compiled with each configuration's flags (Debug's, or Release's with `-DDEBUG`),
  so a Debug program must link a Debug libjanus. CMake put each configuration's archive in `janus/lib/<config>/`
  and the link asked for `janus/lib/libjanus.a`.
  - **Decided:** under such a generator each configuration's archives and start objects go to
    `janus/lib/<config>/` (`SATURN_JANUS_STAGE_BUILT`), which a program's `-B` and `-L` put ahead of `janus/lib/`;
    the specs, scripts and headers stay where they were. A program's `.bin`, `.map`, CD files, image, cue and audio
    tracks go to `<config>/` beside the `.elf` CMake puts there, so Debug and Release don't write over each other;
    the IP.BIN and the packed files are shared. `cmake --install --config <c>` puts that configuration's archives in
    `sh2eb-elf/lib/`. With one configuration every path is the one it was.
  - **Measured, Windows:** `crash_symbols_default.py` builds `plain` (libjanus) and `sgl_plain` (libsgl) in Debug
    and Release under Ninja Multi-Config: each map takes `libjanus.a`, `libsgl.a` and the start file from its
    `lib/<config>/`, whose Debug and Release archives differ; Debug's `.bin`s carry a table (36512 and 38288 bytes)
    after the program and its anchor written, Release's are objcopy's byte for byte with the anchor's size 0; the
    install puts Release's `libjanus.a` in `lib/`. Control (the tree before #433): neither configuration builds
    (`janus/lib/libjanus.a ... missing and no known rule`). `-G Ninja`, the sdk tree with samples and tests and
    `sgl_math`, Release and Debug, before and after: the same 631 `.bin` and 631 `.elf` in each. The archives and
    `init.o` differ between any two builds of the same tree, not by this change: GCC names an object's LTO sections
    with a random suffix (`init.c` compiled twice with one command: `.gnu.lto_.decls.3d41cef2` and `.3d4187ff`).
  - **Not measured:** Linux and macOS (#19), Visual Studio and Xcode, which have several configurations too.

- **The SCU's external interrupts are named by the manual's numbers, 00 to 15 (03-12-2026, #434).** IST's bits 16-31
  are external interrupts 00 to 15, vectors 50H-5FH (SCU User's Manual Table 2.1, p.27; Table 3.8, p.59); libyaul's
  names counted Figure 3.22's callouts, 1 to 16 from bit 31 down, so its `_01` was bit 31 and external 00's bit was
  `_16`. `SCU_IC_IST_EXTERNAL_00` is bit 16 and `_15` bit 31; the old names are gone, with no alias, and nothing in
  `sdk/` used them.
  - **The check is scu_mac's external interrupt 00** (the CD block's Q subcode updates): its handler reads IST,
    without writing it (the SCU bulletin's item 07 prohibits that; on the native an IST bit stays 1 until a 0 is
    written, #284), and counts the entries with the named bit set and with another external bit set.
    ✖ **Dead since #284's console answer (04-12-2026, #462):** the SH-2 taking an SCU interrupt clears its IST bit
    (`scu_ist`, timer 0), and the native does so since 08b51b2d, so the handler read 0 in all 120 entries and
    `scu_mac`, `--control` and `--ist-control` failed in con-r2-join. Since 9edc458a the program samples IST 120
    times after both phases with the A-Bus masked in IMS, each sample a new rise after a Q subcode update.
    **Measured** on a134ea13's native (chevoz_headless, Windows, 05-12-2026): `scu_mac` named 120 of 120, other 0;
    `scu_mac_ist_control --ist-control` named 0, other 120, and without the flag it fails; `scu_mac_control
    --control` 118 and 117 wrong sums; the refuse discs pass. **Not measured:** whether an A-bus source's IST bit is
    cleared by the acknowledge as timer 0's is (the `//?` in `SystemBus::externalInterruptTaken`); the console.
  - **Measured, on the emulator of 8e1ebd45:** `scu_mac` passes, external 00's handler 120 entries, the named bit set
    in 120, another in 0. The control, `scu_mac_ist_control`, names it as libyaul did (bit 31): the named bit set in
    0, another in 120, and it fails; objdump shows the two handlers test 0x00010000 and the carry of `shll` (bit 31).
    `scu_mac_control` (`--control`) and the refuse discs pass as before.
  - **Not measured:** the console.

- **AIACK reads the A-Bus's request as IMS lets it through, not what was written (06-12-2026, #288).** The manual has
  AIACK's bit 0 read and written (Figure 3.23, Table 3.9, p. 61); the console doesn't read back the write. The native's
  read is `SystemBus::_scuAiack`: bit 0 is 1 while the CD block's request (HIRQ & HIRQ_MASK, the A-Bus's one source
  here) is up and IMS bit 15 is 0, and 0 otherwise; a write is kept and not read back.
  - **Measured on the console** (US Model 2, SAROO in the CD block's place, cold power-on, `sdk/tests/scu_aiack`):
    0.1.0 (91881767) read 0 at the program's start and after a write of 1; 0.2.0 (77646b8b), seven steps twice: with
    the request off (HIRQ_MASK 0) a write of 1, 0, 1 read 0, 0, 0 (the manual: 1, 0, 1); with it on, 0 with IMS bit 15
    masked and 1 with it open, with no write before; off again, a write of 1 read 0. At the start HIRQ 0FC1, mask 0000.
  - **No A-Bus interrupt reached the SH-2 on the console with SAROO**: with the request up and unmasked for ~4.8 ms,
    with SR open, IST's external bits stayed 0000 and the handler never ran, in both discs and every repeat. SAROO's
    FPGA drives its line as `(HIRQ & HIRQ_MASK) != 0` (tpunix/SAROO `FPGA/SSMaster.v`), which the AIACK read above
    follows, and decodes no acknowledge cycle (it never looks at FC0), so it supplies no classification data: why
    nothing is raised is not settled.
  - **Not chosen:** AIACK as a stored bit, the manual's reading (the console didn't read the write back); holding the
    A-Bus's delivery on AIACK, or stopping it as SAROO's console does: the native's CD block is the console's own,
    whose line and classification data are not measured, so it delivers as before. //? Whether the last write gates
    the read is not measured (every step that read 1 followed a write of 1); bits 1-31 read 0 with the request down.
    The hold and the delivery are #518.
  - **Measured on the native** (Windows, this tree): `emu/tests/scu/interrupts.cpp`'s `aiack_reads_the_request`
    passes with the console's steps (11 of 11 cases); scu_aiack 0.2.0 reads AIACK as the console does in every step
    but `cpu`, where the native delivers the interrupt and its handler takes the request away (the console: no
    entry). The ten test games, before and after at 900/1800/2700/3600 (Daytona's race at 9000): 45 frames the same,
    none differ. Not measured: Linux, macOS.

- **libmic3d's `MIC3D_PERF` counters are removed (03-12-2026, #430).** `perf.c` and `perf.h` kept two master counters
  in `render.c`, `_transform_pc` and `_sort_pc`, built only with `MIC3D_PERF=1`, which nothing in the build set but
  two tests; nothing read them (`__perf_str` was in a comment). A program times libmic3d with `cpu_perf` around its
  calls, as `tests/mic3d`'s `frame_time.h` does, and its slave with `render_slave_perf_get`, so the code went rather
  than a test of its own. `mic3d_perf` and `meter_limits_mic3d` keep their checks without the definition.
  - **Measured:** viewer's and hires' five discs built before and after in the same folder: every `.bin` differs in
    exactly 2 bytes, two literal-pool words that are `render.c` asserts' `__LINE__` (0x9C6 to 0x9BB, 0x955 to
    0x94A: the 11 lines removed); the symbol tables are equal, LTO had already dropped the counters. `mic3d_perf.py`
    passes (B 336899 ticks against A 336909; the control loses about 9 wraps) and `meter_limits.py` passes, its
    mic3d control failing as it must.
  - **Not measured:** the console; Linux and macOS.

- **A VDP1 render callback longer than the V blank (03-12-2026, #437).** The callback runs in the VBLANK-IN handler,
  at level F, above VBLANK-OUT's E and the SMPC's 8 (SCU User's Manual Table 2.1, p.27). One of ~190 lines holds the
  VBLANK-OUT handler past the field's line 0, and the handler's `vdp2_tvmd_vcount_wait(0)` then waited a whole field
  more at level E. In the automatic mode the next VBLANK-IN ran the callback again over that line 0 and the wait never
  ended (#79's "0 never returns"). In -1 the SMPC's interrupt came after the next VBLANK-IN, when the INTBACK's
  collection is over (time over, ST-169-R1 p.50): no answer, Janus's `_intback_pending` stayed set and no INTBACK went
  out again, so the pads stayed as the last collection left them. Separately, the automatic mode ended a list synced
  inside the V blank at the VBLANK-OUT without its callback.
  - **Decided, in the SDK:** the VBLANK-OUT handlers wait for line 0 only while the V counter is still in the blank
    (`__vdp2_tvmd_vcount_blank`, the old VCNT read of `_vblank`, which reads TVSTAT's VBLANK with the display on). The
    fixed and variable modes mark a frame buffer change written after VBLANK-OUT (TVSTAT's VBLANK 0, ST-058-R2 p.21):
    FCM and FCT are taken at the field change (ST-013-R3 4.2 p.38), so that change comes at the field's end, and the
    VBLANK-OUT that runs late leaves the sync and VBE to the next VBLANK-OUT. The automatic mode calls the callback
    once a committed list, and its VBLANK-OUT doesn't end a list synced but not yet committed. `vdp1.h` says it
    before `vdp1_sync_render_set`. //? A callback longer than a whole field is not measured; where in the V blank
    the console changes the buffers is not in the manual (the native, one line after VBLANK-IN, #387).
  - **The pad's check reads a release:** Down held and read at every list proves nothing, since a collection that
    stops leaves Down as it was; the long discs (`tests/vdp1_callback`) sync more lists after the counted 20 until
    they read Down released at frame 900.
  - **Measured, on the emulator of 8e1ebd45:** `vdp1_callback.py build/sdk` passes all 13 discs: 20 callbacks for 20
    lists in every mode, base, long and vblank; in the long set Down read in 20 and its release at list 81 (48 for
    -3 and 2). Against the SDK of a25d33d8 (before #437), `--set long` fails: 0 writes no `done`, -1 never reads the
    release (-2, -3, 1, 2 pass); `--set vblank` fails with 0 callbacks for 20 lists. The blend sample built with -1:
    before #437 Down held from 1000 to 1500 leaves the frame at 1600 as with no pad, after it the flare moves.
    `blend_sample.py` passes and its `--control-clamp` fails as before (3434 and 3096 dots).
  - **Open, an SDK issue is proposed:** a lost INTBACK answer leaves `_intback_pending` set for ever; Janus should
    give up on it at the next VBLANK-IN rather than stop reading the pads. Done in #443, below.
  - **Not measured:** the console; Linux and macOS.

- **A lost INTBACK answer is dropped at the next VBLANK-IN and issued again (03-12-2026, #443).** Janus's VBLANK-IN
  handler issued no INTBACK while `_intback_pending` was set, and only the SMPC's handler, at the answer's end,
  cleared it: an answer that never came (the SMPC's interrupt masked, or held past the INTBACK's time as #437's was)
  left the pads unread for the rest of the program.
  - **The limit, from the manual:** the INTBACK that acquires peripheral data ends when the collection of that data
    is not finished by V-BLANK-IN, that is, time over (ST-169-R1 p.50, termination condition 2), and its collection
    starts at V-BLANK-OUT (p.17): one issued at a VBLANK-IN is over, complete or not, by the next. So
    `INTBACK_TIME_OVER_FIELDS` is 1, counted at each VBLANK-IN from the issue. The command table's 320 msec maximum
    (p.35) is the longer time the manual gives; it is not taken because p.50 is the condition of this use of the
    command, and p.17 has the status alone end ~300 us after the issue. The drop also waits for SF ready (section
    2.2): an INTBACK the SMPC still runs is never dropped, whatever the count, so nothing here assumes a time the
    manual doesn't give.
  - **Decided, in the SDK (`smpc_peripheral.c`):** at that VBLANK-IN, pending, past the limit and with SF ready, the
    INTBACK is dropped: IST's System Manager bit is reset with a 0 (SCU User's Manual Table 3.8, p.59), so a request
    of the lost one the SH-2 hasn't taken never reads the new INTBACK's OREGs as the rest of the old, the handler's
    offset (a static inside it before, now `_oreg_fill_offset`) goes back to 0, and the INTBACK goes out again. The
    VBLANK-IN handler (level 15) can preempt the SMPC's (level 8, Table 2.1 p.27), so the SMPC's handler takes the
    INTBACK's issue count at entry and answers (complete, or CONTINUE) only if it is unchanged, with the SR's mask at
    15 around that answer.
  - **//? Open:** a lost INTBACK's last batch (NPE 0) that comes just before the VBLANK-IN and waits behind its
    handler is dropped too, one field's pads: the manual doesn't say what SR reads after a time over, so it can't be
    told from a collection cut short. The SCU bulletin's item 07 warns that writing IST can keep another bit from
    rising; which and when is not stated.
  - **Measured, on the shared emulator of cce4f0e9 (Windows):** `intback_drop.py build/sdk` passes: the drop disc
    (SMPC interrupt masked across one VBLANK-IN) reads Down, 60 of the 60 fields after the drop complete a
    collection, the release is read 58 fields after them; the none disc the same. Against the SDK of ec6e180b (before
    #443) the drop disc fails, no collection in the 60 fields and the release never read, and the none disc passes:
    the control changed only what the mask does. A variant without the IST reset also passes: the test doesn't reach
    the stale request the reset is for, which rests on Table 3.8 alone. `pong.py` passes and `pong_control` fails at
    frame 147 as it must; the 14 input cases pass; `vdp1_callback.py --set long` passes with #437's numbers (release
    at list 81, 48 for -3 and 2); the host `smpc_test` passes.
  - **Not measured:** the console; Linux and macOS.

- **libyaul-examples' reads of `held` are rewritten as the edge they were (03-12-2026, #438).** libyaul computed a
  digital pad's `held` as `diff & pressed`, the press's first read; Janus's has been a level since #36,
  `pressed & previous.pressed`. Upstream's menus read `held` to act once a press: built against Janus they act at
  every read the button stays down, and a press of one read never acts. `examples.py` rewrites each read as the SDK's
  own edge, `pressed.button.X && !previous.pressed.button.X` (`held.raw` as `pressed.raw & ~previous.pressed.raw`),
  as a ported program would be changed, and lists them after the table: 33 lines in 12 examples (cd-block,
  dbgio-menu, scsp-ponesound-pcm8, vdp1-balls, vdp1-drawing, vdp1-interlace, vdp1-st-niccc, vdp1-uv-coords,
  vdp1-zoom-sprite, vdp2-all-nbgs, vdp2-back-screen, vdp2-effect-tunnel; upstream 66b648e). A read of `held` the
  entries don't match (after `.` or `->`) fails the check, since it builds and keeps the level. Upstream needs no
  patch: its `held` is right for libyaul.
  - **Measured, on the emulator of 8e1ebd45:** cd-block built by `examples.py --only cd-block` against an installed
    Janus of this tree, its root listing four files, Down from frame 1000, shot at 1040: a one-frame tap moves the
    cursor from A.BIN to ABS.TXT, and Down held moves it one entry too. The control, the same build without #438's
    entries (34 reads left, exit 1): the tap moves nothing, Down held runs the cursor to CPY.TXT, the last entry.
  - **Measured too:** the 12 build (`--only` with the 12: built 12, 0 reads left). **Not measured:** the other 11
    run, the whole build of the examples, the console.

- **#425's refusal stops through an entry of its own, not `__assert_func` (03-12-2026, #425).** The refusal of a
  vector outside `scu_ic_interrupt_t` called `__assert_func` in every build, so a program built with NDEBUG
  (`-DLIBJANUS_DEBUG_RELEASE=0`) linked `assert.o`, its `Assertion "` text and `scu_ic.c`'s name, and `log.py`'s
  noassert check failed in the round 5 and 6 joint runs (Windows and Linux). Of the two sides the check is right: a
  build with NDEBUG has no trace of libjanus's asserts, and a refusal in every build is no assert. `scu_ic_refuse.sx`
  takes the caller's registers as `abort`'s entry does (`call_registers.inc`), and `scu_ic.c`'s crash title says
  "Vector refused: 0000004EH is not one of scu_ic_interrupt_t's (SCU User's Manual, Table 2.1, p.27), in
  scu_ic_ihr_set": the vector, which the assert's text didn't give, and no file or line. The NMI entry lists its
  range with abort's and `__assert_func`'s (#411). The refusal stays in every build, as #425 decided.
  - **Measured, on the emulator of 8e1ebd45:** `log.py build/sdk` passes, its noassert check among them ("no assert.o,
    none of the 104 expressions, no file and no message"; the release build's control has assert.o, 30 expressions,
    14 files). `scu_mac_refuse_set` and `_get` stop with the new text, in the Release build and in one with NDEBUG,
    whose disc has no `__assert_func` (nm); `scu_mac`, its control and its IST control give what they gave.
    `crash.py build/sdk` passes, its NMI checks (#411) among them.
  - **Not measured:** Linux and macOS, the console.

- **The VDP1 charges no time until the console gives it; #428's disc measures it** (03-12-2026, r6-join's fix, #428).
  Sebas, on the 15 cycles a table and 1 a dot of #387: "el costo de hardware por algo que inventamos, no tiene que
  existir, tiene que ser como dice el hardware, porque sino no sirve como referencia para el emu".
  - **What the native does until the console is measured.** `VDP1_FETCH_CYCLES` and `VDP1_DOT_CYCLES` are 0
    (`vdp1.h`, `//?` #428). A list is walked whole at its start (the PTMR write, or the change with PTM 10B), its
    tables read on that cycle after the SCU DMA is brought to it, and its draw end (CEF, COPR, the interrupt) comes
    on the same cycle. No change finds a list unfinished, so none is cut.
  - **A loop needs a bound, not a time.** A list that links back has no draw end to fetch. With no time a table, the
    walk on the clock never reached the change and never returned: Sonic 3D Blast (all four frames) and Sega Rally
    (2700, 3600) stopped the native in the A/B. The walk now stops after `VDP1_VRAM_TABLES` tables, the 16,384 that
    VDP1 VRAM holds (tables every 20H, VRAM to 7FFFFH, ST-013-R3 5.4): past that the list has gone round. The drawing
    waits, unfinished and CEF 0, for the change or a new start, as the console's does (4.6, p. 53). `//?` The console
    draws a loop's parts again until the change; here 16,384 tables' worth (a half-transparent part can differ).
  - **Why this invents the least.** The options, measured on r6-join (499f1f38) with each:

    | option | what an unmeasured figure decides | measured |
    |---|---|---|
    | #387's 15 a table and 1 a dot | which tables a change cuts, when CEF and the interrupt come, which CPU and DMA writes a table sees | mic3d's near-clipped pieces lost (near1, near3, ortho0-3, subdivide, modes); a pre-clipping model (no time outside the area, the other field's lines free) brought mic3d back, but modes 21 and 22 still lost mesh 6's piece, by 786 cycles |
    | the time kept, no cut at the change | when CEF and the interrupt come, which writes a table sees | not built: it keeps a figure the manual doesn't give |
    | no time (chosen) | nothing | modes 89 of 89 (21 and 22 included), the mic3d steps, the ten games whole |

    What it breaks of the manual: transfer-over (4.6, p. 52-53), a list too long for its field, never happens, and
    LOPR at the change is always the draw end's table. A program that needs a drawing to take time (one that starts
    a list and writes it after, or arms what the draw end interrupt sets only after its PTMR write) is not served:
    the ten games have none.
  - **What of #387 stands without a time, and what waits for one.**
    - Stands: the start (PTMR 01B at its write, 10B at the change only when the frame changes), the change at
      `VDP1_CHANGE_LINE`, BEF and LOPR at the change, the order at the change (swap, erase, draw), VDP1 VRAM kept
      across the clock change, each table read on its fetch's cycle with the SCU DMA brought to it first. Sega Rally's
      car (its list written by SCU DMA from V-Blank-IN, its 10B drawing a line later) is there at 1800, 2700 and 3600:
      the DMA has landed by the change.
    - Street Fighter Alpha writes PTMR=1 after its CKCHG352 and counts lines until CEF: it needs an order (CEF does
      come), not a time. Its four frames are the same.
    - Waits for a time: COPR's progress (it goes from the list's top to its draw end on one cycle), the draw end's
      moment, transfer-over and the cut at the change. The walk on the clock (`Vdp1::walkTo`, `EV_VDP1_END`) is kept:
      the console's figures go into the two constants.
  - **The pre-clipping and interlace rules of the first fix are dropped.** They charged no time to dots outside the
    system clipping area (Pclp 0, Figure 6.6, p. 83) and to the other field's lines (DIE, 4.2, p. 39). With no time at
    all they change nothing, and how the console judges them is #428's disc's question (cases RIGHT, STRAD, BELOW and
    ENTER, Pclp 0 and 1).
  - **#428's disc** (`sdk/tests/vdp1_timing`, `sdk/tests/vdp1_timing.py`): 41 cases, three runs each, timed from the
    PTMR write to the read that sees CEF on the master's FRT (phi/8), interrupts off, frame buffers in manual mode
    (FCM 1, FCT 0) so no change cuts a drawing: the preamble and draw end alone (the floor), 16 to 1024 skipped tables
    and local coordinate commands, polygons of 8 to 128 dots a side, 64-dot sprites in colour modes 0-5 and smaller
    ones, shadow, half-luminance, half-transparency, Gouraud and mesh, polygons right of, across, below and coming
    into the area with Pclp 0 and 1, and the 64-dot polygons with the poll loop slowed (16, 64, 256): the control that
    the CPU's reads don't slow the drawing. COPR's changes are kept for SKIP_64, POLY_64 and SPR64_M5. On the native:
    with #387's figures it gives them back (POLY_64 65,792 cycles, COPR every ~4,096); with none, every case ends at
    16-32 cycles. `--control` (no draw end command) times out on all 123 runs. On the SAROO card as
    `E:\SAROO\ISO\V-428 vdp1 timing` (vdp1_timing.iso SHA-1 83ad1f1f); its version line, "vdp1_timing 0.1.0 (#428)",
    is on every page.

  **Measured** on Windows (MSVC Release), the fix against r6-join (499f1f38):
  - `emu/tests/vdp1/draw_time.cpp` 10 of 10: lists of 0, 8, 64 and 400 polygons reach their draw end at the same
    count of the program's loops (1); ten screen-sized polygons in 1-cycle mode end in their field with BEF 1; a
    self-linked list leaves CEF 0 and the machine runs on. The control, #387's figures, fails 5 (146, 1134 and 7062
    loops; the ten polygons cut, EDSR 0). The control for `VDP1_VRAM_TABLES` is the A/B above: without it Sonic 3D
    Blast and Rally never return a frame (600 s).
  - ctest 57 of 57.
  - `modes.py`: 89 discs passed (NTSC 0-27 with 21 and 22, and the rest); `--control`: caught.
  - The mic3d steps (mic3d.py's 41 cases and the 11 other steps, subdivide): 52 of 52 as expected (the 6 that must fail fail, the 46 that must pass pass); subdivide passes.
  - `perf_meter.py`: passed. The VDP1 time from the start to the draw end interrupt is now about 66 cycles for every list but the endless CUT one (the meter 376: its own reads); the automatic list, started at the change, 386,475 (the meter 382,632).
  - The ten games, r6-join against the fix (`--jobs 2`): 30 the same, 10 different, each looked at, every one a
    whole picture at another moment: Daytona USA 2700 and 3600 (3600: the ranking screen on r6-join, the demo on
    the fix), Daytona C.C.E. 3600 (the same ranking over another moment of the track), Sega Rally 1800, 2700 and 3600
    (the car there; the dust, the credits' background), Virtua Fighter 2 1800 and 2700 (the intro's other shots),
    X-Men 2700 (the same attract, a frame on), X-Men vs. Street Fighter 3600 (r6-join's Ryu/Cyclops handshake with
    Cyclops cut, the fix's demo fight: see below).
  - **X-Men vs. Street Fighter's Cyclops** (cut at 3600 on r6-join) is the game's own race, not the VDP1's: its
    Timer 0 handler clobbers MACL between the MULS.W at 06023210 and the STS MACL at 06023212, and its dispatcher
    (0x060008F4) doesn't save MACH and MACL (#322, #326). #325's write buffer and refresh moved Timer 0 into that
    window (one hit, at mc 1663541490, frame about 3553; Cyclops whole at 3552, cut at 3556). On a build with the
    knobs: holding Timer 0 off that window, or the write buffer off, gives the whole Cyclops; the VDP1's figures
    halved give r6-join's picture byte for byte (de6e1902). The VDP1 doesn't decide it. With this fix the game is at
    another moment at 3600.
  - Not run: Linux, macOS, the console (the disc waits for Sebas's photos).

- **The VDP1 takes the console's time for what #428's disc drew, and its table's time for the rest** (06-12-2026,
  #428; it replaces the first bullet of the decision of 03-12 above: "no time until the console gives it" now holds
  only for what the disc didn't draw).
  - **The figures.** `vdp1_timing` 0.1.0 on the SAROO console, 06-12-2026: 41 lists, three runs each, from the PTMR
    write to the read that sees CEF on the master's FRT (phi/8, so cycles are FRT ticks x 8). The table, transcribed
    from Sebas's photos, is on #428 and in `sdk/tests/vdp1_timing.py`'s CONSOLE (least, most, reads). One pass of a
    case's poll loop is its least over its reads, about 96 cycles (132 for the COPR timeline runs). That pass is what
    the console can't tell apart.
  - **The arithmetic** (`vdp1.h` has each figure beside its macro, in ten-thousandths of a cycle, `VDP1_COST_UNIT`).
    The walk keeps the fraction between tables (`_drawFrac`, in the save state: `STATE_VERSION` 27).
    - **A table: 16.471 cycles**, whatever it holds. SKIP_n and LOCAL_n end together at 16, 64, 256 and 1024. A
      least squares line through their least figures gives residuals of 13, -10, -4 and 2 cycles. That is about one
      16-bit word of the table's 16 a cycle (VRAM read "using burst transfer", ST-013-R3 2.2). SKIP_64's COPR
      timeline steps 10 tables in 152-160 cycles.
    - **A colour lookup table: one more table's fetch.** SPR64_M1 is 288 cycles over SPR64_M0, 18 a sprite.
    - **A Gouraud table: a quarter of a table** (8 bytes, read once a command, 3.1 step 5).
    - **A part: 19.346**, and **a line: 12.175 + 1.2027 a dot walked.** POLY_64 (64 lines of 64 dots, 5,724.8 a
      polygon), POLY_128 (21,282.8) and ENTER_PC1 (64 lines of 472 dots, all walked, 37,129.8) solved together.
      POLY_64's COPR timeline steps 5,727 a polygon on average.
    - **Short lines take longer.** A line takes the longer of that time and a front time:
      - 29.52 + 0.520 a dot for a polygon's line;
      - 34.77 + 0.520 a dot for a sprite's line.
      Both come from POLY_8/16 and SPR8_M5/SPR16_M0, with the same slope from both pairs. At 32 dots the sprite's
      front time is the longer and the polygon's the shorter. Colour modes 0-5 cost the same; mode 1 adds its table.
    - **Shadow and half-transparency: 8.306 a dot walked**, in place of 1.2027. POLY64_SHAD and POLY64_HTRN both
      take 557,400: the frame buffer's dot is read before it is written (6.4).
    - **Half-luminance and mesh cost nothing extra.** POLY64_HLUM and POLY64_MESH end with POLY_64 (91,888): the dots
      walked count, not the dots written.
    - **Gouraud: 4.717 a line.** POLY64_GOUR is 306 a polygon over POLY_64; that less its table, over 64 lines.
    - **Clipping** (Pclp, CMDPMOD bit 11, Figure 6.6 p. 83):
      - With pre-clipping on (Pclp 0), a line that never enters the area costs 20.616 (RIGHT_PC0, BELOW_PC0).
      - Dots before the area aren't walked: ENTER_PC0 is its 72 dots inside plus 5.660 a line.
      - A line that leaves the area is not walked further, Pclp 0 or 1: STRAD_PC0 and STRAD_PC1 end together, the
        dots inside plus 3.846.
      - With pre-clipping off (Pclp 1), a line that never enters is walked whole: BELOW_PC1 is 89.06 a line, the
        model's 89.15.
    - **The CPU's polling doesn't slow the drawing.** POLY64_GAP16, GAP64 and GAP256 (the poll loop slowed) are 8,
      240 and 1,472 cycles over POLY_64. Each is within one pass of its own loop (254, 731 and 2,593 cycles).
    - **The frame buffer guess was wrong.** The guess was "64 x 64 = 4,096 dots ≈ 92,000 cycles ≈ 22 a dot", but
      91,888 is for 16 polygons: 5,725 a polygon is 1.40 a dot, lines included, and the dot itself is 1.20. That is
      about the manual's "1 pixel at a time" (1.1) on the VDP clock.
      - The frame buffer is DRAM ("VRAM and frame buffer (both DRAM)", 2.2). A read before the write (shadow,
        half-transparency) adds about 7 cycles a dot.
      - The table's 16 cycles are VRAM's burst: one word a cycle.
      - Nothing in ST-013-R3 gives a figure: these are the console's.
  - **What the model fits.** 38 of the 41 cases within the console's pass plus the native's. Two are not fitted (`//?`,
    `NOT_COMPARED`):
    - **POLY_32:** the model is 248-261 cycles under (16 a polygon). No rule found fits it with the 8, 16, 64 and 128
      cases.
    - **RIGHT_PC1:** 85.96 a line, 3.19 under the model (3,277-3,312 cycles of the case). Why a line right of the area
      costs less than one below it is not known, and one case is no rule.

    END isn't compared either: its one read saw CEF already set.
  - **What the disc didn't draw costs its table only** (`Vdp1::_partTimed`, #524). The figures are charged to a
    polygon or a normal sprite drawn into a 16-bit frame buffer without double interlace, with user clipping and MSB
    on off: the setting of every case (TVMR 0, FBCR 2, CMDPMOD without bits 10 and 15). These cost a skipped table's
    16.471 and nothing more, as lines and polylines do:
    - scaled and distorted sprites;
    - 8-bit frame buffers;
    - double interlace;
    - user clipping;
    - MSB on.

    The first version charged them the polygon's and sprite's figures, and the measurements turned that down:
    - **mic3d's `modes.py`: 18 checks failed.** It lost mesh 6's last piece in the 16 modes with an 8-bit frame buffer
      (NTSC 14-23, PAL 48, 51, 54, 57, 60 and 63): the list ran past the change. This is 65670194's failure again,
      from figures the console didn't give for that buffer.
    - **Daytona USA's race at 9000 came out with the player's car and the condition map garbled.** The textures were
      already wrong at 6500, when the race starts, and stay wrong.
    - **What the Daytona hunt found**, on a diagnostic build (not committed):
      - The texture data the CPU reads from the CD block is the same in both runs: 1,712 transfers, the same words,
        no read with no transfer open.
      - No SCU or SH-2 DMA writes the texture area during the load.
      - With the costs divided by 2, 4 or 100 the textures are right.
      - The race, started from a state with good textures, draws right with the full costs up to 7000.
      - Full costs only in a window: only cycles 0.90-1.96 G (frames about 1,960-4,100) break it. There the game
        restarts a list of 376 distorted sprites with user clipping every field. On those figures the list took about
        500,000 cycles, so the change cut it every field at table 338 (1,764 cuts), and its draw end never came.
      - The game reacts to that later: the race's textures land in other places. How it reacts was not traced.
      - Making the loop bound unlimited changed nothing: the CPU never rewrites table 338 in the field.
  - **What stays `//?`** (`vdp1.h`):
    - why a line has two times, and the two misses above;
    - shadow, half-transparency and Gouraud measured at one size;
    - clipping measured on 64-dot lines and the right, left and bottom edges;
    - whether a part wholly outside is rejected at once (its lines are charged);
    - slanted parts, high speed shrink, end codes and transparent dots, charged by the dots walked;
    - everything in #524.

    A table's dots are still put when its fetch starts (a host grain).
  - **The checks** go against the console's numbers, not the native's own output:
    - `emu/tests/vdp1/draw_time.cpp` builds the disc's lists and checks each case's time over SKIP_16's against the
      console's least over SKIP_16's, within the two cases' passes. It also checks two lists against SKIP_16's: POLY_64
      as distorted sprites, and POLY_64 with user clipping.
    - `vdp1_timing.py` compares the native's min and max with the console's, within the console's pass plus the
      native's.

  **Measured** on Windows (MSVC Release), the change against 53936a8e (base: no time):
  - `draw_time.cpp`: every check passes. The control (the same test on the base core) fails 36:
    - 34 of the 35 cases compared (LOCAL_16 passes, 0 against 0);
    - the ten screen-sized polygons' two (they end in their field).
    The self-linked list and the two untimed lists pass on both.
  - ctest 57 of 57.
  - `vdp1_timing.py`: passed, 38 of 41 within the console's figures (POLY_32 -248 and RIGHT_PC1 +3,312 not compared, as above; END not compared). POLY_64's COPR steps 5,737 a polygon on the native, 5,727 on the console. `--control` (no draw end command) timed out on all 123 runs; it ran on the first version (the rule above doesn't touch that disc's lists).
  - The mic3d steps on sdk-r9-join's discs: `mic3d.py`'s near 0-6 and ortho 0-4, `subdivide.py` and `split.py` pass; `modes.py` 89 of 89 (the first version: 18 checks failed, above; its `--control` was caught).
  - `perf_meter.py`: passed (the VDP1's time to the draw end: 5,196 cycles for the light lists, 256,572 for MANY, the meter within 310 of each). `vdp1_callback.py`: passed (20 callbacks for 20 of 20 lists). `modes.py`: passed (64 scenes).
  - The ten games, base against the change (`--jobs 2`): 42 the same, 3 different. Each was looked at, and every one is a whole picture at another moment:
    - Daytona USA 3600: the same ranking, the flyover a frame on.
    - X-Men 2700: "PRESS 1 OR 2 START BUTTON" in the other half of its blink.
    - Daytona's race at 9000: the car whole and its textures right; some of its dots differ, and the rev counter's needle.

    The first version: 38 the same, 7 different, the race garbled (above).
  - **Re-checked from 65670194:**
    - mic3d's near-clipped pieces: near 0-6, ortho 0-4 and subdivide pass, and mesh 6 is whole in all 89 of `modes.py`'s modes.
    - Sonic 3D Blast and Sega Rally: the same picture as the base in all eight frames; neither stops.
  - **Not run:** Linux, macOS; the console for #524's cases.

- **A crashed program runs at a steady time per frame: the alerts written are bounded, and the doorbell's bursts
  have a budget** (03-12-2026, #318, part 2; part 1, SSHON on a running slave, waits for the console). The issue's
  disc is the spec side's (SGL linked), so the storm is a program of our own: both SH-2s on an undefined code from
  every vector (`emu/tests/machine/exception_storm.cpp`), measured with a sampling profiler (StackWalk64 on the
  emulator's thread, Release with symbols; WPR needs elevation here). With R15 on a multiple of four the storm
  already ran flat (about 2 ms a frame for 1,000 frames, folded alerts). Two costs of the emulator's own appeared:
  - **The log.** With R15 2 off a multiple of four every loop takes an address error at an address no one named
    before, so no fold of equal alerts catches it: each was written whole with its dump (about 4 MB of stderr a
    frame; profile: 46.6% in `NtWriteFile`, 12.9% in `warnFlush`, which walked up to 4,096 kept entries for each new
    one, the rest formatting and freeing the strings). To NUL the frame stayed at 45-166 ms with no trend; **with the
    output captured by the process that ran it, as the sweep runner does, it grew from 106 ms to 588 ms a frame in
    400 frames** (2.2 GB captured), which is the issue's growth. //? That the SGL storm itself had a misaligned R15
    is not shown: its report names address errors, and its disc is not run on this side.
    - Now, for one kind of alert at one PC, the first 16 heads are written and the rest only counted; past 4,096
      heads in all, new ones are counted (before, written whole and not kept, #196); `warnFlush` reads only the
      entries with a count. Alerts under those limits are written as before.
  - **The doorbell's burst.** Past that, the walk showed 3.4 s a frame from frame 890: the master's stack was
    crossing 01000000H-017FFFFFH, where each write raises the slave's input capture and the bus runs the slave up to
    400 instructions at once, beside its own time (the burst that lets a slave see two doorbells apart). About
    28,000 exceptions a frame rang it without end: in one frame the slave ran 563,717,489 cycles against the
    master's 449,184 (profile: 99.9% inclusive under `SystemBus::_mmioWriteDevice`).
    - The bursts of one frame now get a frame's worth of SH-2 cycles at most; past it the write only raises the
      capture. The most any of the ten games used in a frame (3,600 frames each) is 11,002 cycles (Sega Rally), and
      Daytona USA's race 4,458, against a frame's 449,000: no game reaches it. The count is a frame's own, reset at
      its start, so the save state is unchanged. //? On the console the slave runs beside the master all the time;
      the burst stands for that and is not measured.
  - **Measured** (Windows, MSVC Release): the storm's 1,000 frames take 1.45 to 3.2 ms a frame per block of 100,
    18 KB of alerts. Controls: the same test against the base's `sh2.cpp` fails on the log (407 MB of alerts in the first 100 frames, 139 ms a frame); with the
    bound and without the budget it fails on time (3,381 ms a frame in the last block against 1.6 in the first).
    ctest 56/56; the ten games against 8e1ebd45 (`build/i117_games_ab.py`, `--jobs 1`): 40 frames the same, 0 differ;
    Sega Rally's 3,600-frame `--trace` byte for byte. Not run on Linux or macOS here; nothing on the console.
- **Daytona USA's race does not reach the console's rate on this machine; profile-guided optimisation is what moves
  it, and it is an option of the build** (03-12-2026, #366, part: the rate in the window stays open). AMD Ryzen 9
  5900XT, Windows 11, MSVC Release; #365's input, the race on screen by frame 9000. The heavy queue runs two jobs at
  once here, so single runs vary a lot: runs interleaved and counterbalanced, signs read rep by rep.
  - **The cause** (own sampling profiler, StackWalk64: WPR needs elevation), frames 8400-9600 of the core. Without
    composing every frame: the SH-2s 51.9%, VDP1's plot 28.7%, the SCSP 5.8%, the 68000 3.0%, other 10.4% (mostly
    the state's load). Composing every frame, as the window does: the SH-2s 39.8%, VDP1 23.1%, VDP2's composition
    21.4%, the SCSP 4.2%, the 68000 2.2%, other 9.2%. The race gives every chip more work at once and all of it runs
    on one thread: both SH-2s instruction by instruction, VDP1 pixel by pixel in line, then the composition. No one
    function stands out: by self time `Sh2::step` with `_stepBegin`, `_stepEnd` and `readInstr`, VDP1's per-pixel
    path (`_lineColumn`, `_figureDot`, `_getpixel`, `_putpixel`, `_drawLine`, `_iterateLine`, `_readPattern16`) and
    `ScspEngine::_executeDsp` (4.5%). Nothing in the profile is a cost without a purpose that a local change removes.
  - **Link-time optimisation alone** (frames 7800-9600, 6 reps, medians with the state's load): 52.8 against 57.4 fps
    not composing (5 of 6 reps faster), 46.2 against 44.0 composing, and no difference in the window. Not made the
    default.
  - **Profile-guided optimisation.** `-DSATURN_EMU_PGO=GENERATE`, build, run it on discs of one's own **composing
    every frame** (`--frame-hashes`; with MSVC `pgort140.dll` beside the program), `-DSATURN_EMU_PGO=USE`, remove the
    program, build. Off by default: the profile is made from discs that aren't in the repository. Trained with `--png`
    only (it composes the last frame alone) it gave 75.0 against 52.8 fps not composing and nothing composing (46.3
    against 46.2): code the training never ran is optimised for size.
  - **Measured** (trained on Sega Rally 2,400 frames, Virtua Fighter 2 1,800 and Sonic 3D Blast 1,800, never on
    Daytona). The race alone, frames 9000-9600, 4 reps, median seconds with the state's load: 21.36 against 16.04 not
    composing, 25.99 against 20.04 composing; PGO faster in every rep. Per frame, the state's load taken off (2.68 s
    and 2.53 s with one frame, 6 reps): the core alone 31.2 ms (32 fps) without PGO and 22.6 ms (44 fps) with it;
    composing and hashing every frame, 38.9 ms (26 fps) and 29.2 ms (34 fps). The window's runs below, at another
    moment's load, are faster than the composing headless ones.
  - **The window** (`saturn --dev --rate-log --load-state`, from frame 7800, sound on at volume 0; each build twice,
    medians of the one-second lines): frames 7830-8180, 41.6 and 40.4 fps without, 54.8 and 53.8 with PGO; frames
    8300-9000, 59.8-59.9 both, paced, 32-40 ms of sound queued ahead and no gap; the race from frame 9100, 36.3 and
    36.5 without, **44.2 and 44.9 with PGO**. In the slow stretches the queue is empty at every frame (lead 0, one gap
    a frame): the paced path (`core_thread.cpp`: 3 frames ahead, `CORE_WAIT_MS`) only waits while the queue is full,
    and the limit is the core. **So the race neither plays at the console's rate nor keeps the sound whole here.** It
    needs about 1.36 times this machine's single-thread speed with PGO (60/44), 1.7 times without, or the core
    splitting VDP1 and VDP2's composition off the SH-2s' thread, which is not done. //? Neither is measured on a
    faster machine.
  - **The development layer** shows the sound queued ahead and the gaps beside the rate (the second's lowest, in ms,
    and the frames whose sound found the queue empty; a pause or a loaded state counts none). `--rate-log` writes them
    once a second; `--load-state` without `--frames` starts the window's first game from a state.
  - **The picture and the machine unchanged:** the PGO build against 8e1ebd45, the ten games 40 sampled frames the
    same, 0 differ; Daytona's 9,600-frame `--trace` from power-on
    byte for byte (9,617 lines). The window's test `app_core_thread` passes, and the new row was seen on screen.
  - Found on the way, not fixed: a state saved past about 2^31 master instructions (Daytona by frame 7800) is refused
    on load ("master PC history count is out of range": `historyPcWritten`, an int32, wraps negative). The timing
    runs that load a state were built without that check.
  - Not run on Linux or macOS (their PGO flags either); nothing on the console.
- **The emulator's fifth round and round 6 of 02/03-12-2026, joined and verified once for each platform** (#146,
  #228, #247, #272, #278, #279, #287, #311, #316, #318, #322, #325, #333, #347, #365, #366, #387, #404, #413-#416,
  #418, #423, #424, #431, #432). emu-r5's five branches over 24864852 (the SH-2, the SMPC, the SCU's trace, the native
  VDP1, the save state) and round 6's eight over them (pads and QOA, the SDK, the events at their cycle and the VDP1
  over time, speed, Daytona, X-Men vs. Street Fighter, the SH-2's writes, the VDP2's slots), each one's measurements
  in its own commits, plus three fixes made at the join: the VDP1 charged no draw time until the console measures it
  (65670194, #428: #387's guessed costs cut libmic3d's near-clipped pieces), the PC history's count in 64 bits
  (33b559a4, #431), and #325's write-buffer rule kept to SDRAM (48edaf58, #228: compress.py's VDP2 control). 6ea59972
  is the tree that ran.
  - **Windows** (MSVC, VS 18 2026 x64, no window, no development layer): the emulator's ctest, 58 of 58.
  - **Linux** (WSL, GCC, Ninja, from a copy of 6ea59972): the host tools, the emulator and its ctest (52 of 52: the
    six tests on generated case files exist only in Windows's build folder), and the whole SDK (571 discs).
  - **The ten games and Daytona's race, A/B against emu-r5's join (8e1ebd45):** 19 of 41 frames the same, 22 differ,
    each looked at frame by frame: other moments of the same attract modes, none showing a fault. X-Men vs. Street
    Fighter plays from 1800 to 3600, where 8e1ebd45 fell back to the BIOS's CD player (#281's INTBACK answered at the
    next V-BLANK-OUT; fixed in round 6), and Cyclops is whole at 3600 (#427 is the game's own race). Daytona's race at
    9000 looks the same on both: #365 stays open.
  - **Not measured on this tree:** macOS; the console, which #404's cache_timing discs, #428's VDP1 timing disc,
    #426, #427 and #432 wait for; the SDK's README run (the SDK round on top of this one runs it); bus_timing,
    cache_timing and compress.py --trace, which passed on 48edaf58's branch with the same emulator code.

- **On a screen of 640 or 704 dots dbgio's planes B and D are a blank page** (03-12-2026, #444). The cause: a normal
  scroll screen's map is planes A and B over C and D (ST-058-R2 p. 84, Figure 4.15), and dbgio put all four on its one
  page of 64 cells, 512 dots, so dots 512 to 703 showed the page's first columns again. A blank page needs 2000H bytes
  on a multiple of 2000H (p. 83) in VRAM-B1, where NBG3's pattern names are read, and dbgio's 4000H bytes have none:
  on a wide screen it takes the 2000H below them (`DBGIO_VDP2_WIDE_SIZE`, `dbgio_vdp2_default_size`), and the 2D layer
  keeps them, also for planes set before dbgio with its default reserve. A narrow screen is as before. The text stays
  64 columns on a wide screen. A window over NBG3 would take no VRAM, but takes one of the program's two windows.
  - `//?` A program that goes from a narrow mode to a wide one with dbgio started has what it put in those 2000H bytes
    written over at dbgio's next print.
- **dbgio's opaque background is the default font on entry 8** (03-12-2026, #445). The font's 0 bits are code 0,
  transparent (ST-058-R2 p. 57). With `dbgio_vdp2_background_set` the next font load draws them in entry 8 of dbgio's
  own 16 colours, which no dot of the font reads, and writes the colour there. Cells nothing was written to stay
  transparent.
- **Pattern names are read from two banks at most, and the console drops the A bank's** (04-12-2026, #342). ST-058-R2
  p. 33 (Figure 3.3) allows pattern name reads in one of VRAM-A0 and B0 and one of A1 and B1. What the chip does
  when a program breaks it is not in the manual; the console, with `cc_ratio`'s scene (four NBGs at 16 colours, each
  with its pattern name read at T0 and its character read at T1 of one bank, VRAM divided):
  - NBG k in bank k (`cc_ratio` 0.1, 168ebb2, photos of 29-11-2026, #169): NBG0 (A0) and NBG1 (A1) lose their
    pattern names; NBG2 (B0) and NBG3 (B1) are drawn.
  - VRAM-A and VRAM-B swapped (`cc_ratio_swapped`, d3d71f50's build, ISO sha1 `e0403f6a…`, SAROO folder
    `342a-ccswap d3d71f5`, both pages photographed 04-12-2026): NBG2 (A0) and NBG3 (A1) lose theirs (no NBG3 strip,
    marker or white balance grey, no NBG2 patch on page 0), NBG0 (B0) and NBG1 (B1) are drawn. **So the A bank of
    the pair loses, whichever screen reads there.** The control, the same scene keeping the rule (`cc_ratio`,
    `a30bc67a…`, `342b-ccrule d3d71f5`), draws every patch, strip, marker and grey on the console, as the native.
  - **The native** (`Vdp2::_checkCycles`): when both banks of a pair hold pattern name reads of displayed screens,
    the A bank's are not counted, with a `pattern-name-bank` line in `--vdp2-reads`; the screen is then short and
    left out of the frame, as the other short counts. `test_vdp2_cycles` `pn-four-banks` and `pn-four-banks-swapped`
    (the two photos) fail without it; `pn-two-banks` is the control. Ten older cases (Table 5.2's two, p. 61's eight) had
    pattern names in A0 and B0 and now keep p. 33, with the same answers.
  - The ten test games (`build/i117_games_ab.py`, MSVC, before d3d71f50 and after): 41 frames the same, none differ.
  - `//?` Not measured: reads at different timings of a pair (both photos have T0 in both banks), an undivided
    VRAM, a screen with reads in both banks of a pair, a pattern name command of a screen that is off (not counted).
  - `//?` What the losing screen draws: on 29-11 NBG0 drew stripes, `00200200H` (the blank pattern name at address
    0) as dots, as if its pattern names read as 0; on 04-12 NBG2, with the same word at address 0 and its character
    reads in A0 as well, drew nothing. The native draws nothing, as on 04-12 and as NBG1 and NBG3 did both days.

### Libraries and start files are the same between two builds (#442, 03-12-2026)

- `libjanus.cmake` gives every source of Janus's libraries and start files `-frandom-seed=<its path inside
  sdk/janus>`. The only thing that changed between two clean builds of one tree was the random suffix `-flto`
  puts on each object's bytecode sections: `init.o` and the 11 libraries differed, `janus-crt0.o` and
  `sgl-crt0.o` (assembly) didn't, and the archives' dates and owners are already zero (`gcc-ar`'s default, `D`).
- Measured on Windows: with the seed, two clean Release builds give the same 186 files of the stage, and two
  Debug ones too; without it (`sdk/tests/reproducible.py --control seed`), the same 12 files differ. The 581
  `A.BIN` of the full build are identical before and after, and between two builds before it. Linux and macOS:
  not measured.
- **The same tree includes the same build folder.** Built into two different folders, those 12 files still
  differ: `-g` records the build folder (`.debug_str` of `init.o`, the one string seen to differ), and the
  checkout's own path is in the debug information on purpose (`-fmacro-prefix-map` maps only the macros, #103).
  A before-and-after comparison of library hashes is made in one folder.
- **The CD block stays high level until its firmware is in hand; then it goes low level through a clean room**
  (04-12-2026, Sebas, #9). The CD block is an SH-1 (Hitachi SH7034) running Sega's firmware from its own ROM. We have
  no dump of that ROM (`htmlsaturn/bios` holds only the SH-2 BIOSes), and it is Sega's code: neither shipped nor
  read by the implementation side. Ymir's low-level CD block needs that ROM from its user and ships none.
  - **Until the ROM is in hand, the native's CD block is high level**: its commands answered by C++ as today. This is
    the one place where the emulator is not LLE, said here so it is not taken for a shortcut: each rule it follows
    names its source (the replies' layout, #236), and what no source settles is a `//?`.
  - **With the ROM**, the CD block is done as SGL is (`docs/cleanroom.md`): the spec side reads the firmware and
    measures the console (the SAROO stands on the drive's side, so both edges of the CD block can be watched) and
    writes the CD block's behaviour into `spec/`; the implementation side writes **our** firmware for the SH-1 from
    `spec/` alone, and the native runs it on an emulated SH-1 with the board around it. The judge: the same disc on
    the native with Sega's firmware (on the spec side's machine) and with ours gives the same frames and state hash.
    #9's Done when stays: the ten games boot with the SH-1 running a firmware, ours.
  - The high-level CD block is kept after that as an option, not removed, until ours boots the ten games.
  - **Changed 05-12-2026 (Sebas, #9): the board and our firmware are built now.** Dumping the ROM from our console
    means desoldering the SH-1 or a fake MPEG card (how the known dumps were made, `research.md`), and neither will
    be done.
    - **The board in the native is LysergicWarp's Sega-Saturn-CDB-Emulator** (BSD-3, `research.md`): the SH7034
      from Renesas' manuals with its on-chip modules, the interface chip, the buffer DRAM, the MPEG card, the drive
      link and a drive. Reused, not redone (#464, #465); what it lacks against the native's LLE (its README: DRAM
      refresh and DMA take no cycles, the drive's timing is a guess) is measured and added there, with its issue.
      MiSTer's `YGR019.sv` and `saturncdd.cpp` and srg320's captures are second readings: what only they say is a `//?`.
    - **Our firmware** (#466) is written from `spec/cdblock`, which the spec side writes by `docs/cleanroom.md`; a
      command `spec/` does not cover yet is answered as the high-level CD block does, with that rule's source.
      It is C for the SH-1 behind a thin hardware layer, so its logic is also tested on the host.
    - **The judge**: #9's Done when, the frames of the ten games A/B against the high-level CD block, the spec
      side's checks, and what the console shows from the SH-2's side (command answer times, the periodic report).
      A delay of our firmware nobody measured is ours, not the console's, and says so with a `//?`; the same holds
      for the high-level one today.
    - **The toolchain generates no SH-1 code**: `sh2eb-elf-gcc -m1` is "not supported by this configuration"
      (05-12-2026, GCC 14.3.0, one multilib), and `-m2` code uses SH-2-only instructions (`mul.l`, `dt`).
      `sh2eb-elf-as -isa=sh` does reject them, which is how a firmware image is checked to hold SH-1 code only.
      **No 32-bit tools** (06-12-2026, Sebas): `host-i686-pc-linux-gnu.config` (a toolchain hosted on a 32-bit
      Linux) and its helper, both from libyaul-build-scripts, were removed; the toolchain has the native Linux
      and the Windows-hosted (x86_64) configurations only.
      Since #463 the two sh2eb-elf configurations build an `m1` multilib (`"m1,m2"`, `m2` still the default),
      with two patches of ours to GCC: without them the `m1` libgcc does not assemble, on SH-2 instructions that
      GCC's sources write by hand (`_movmem_i4`, and `braf` in `crtstuff`'s calls). `sdk/toolchain/sh1/check.py`
      is the check (`sdk/toolchain/README.md`).

- **The colour calculation ratio is the manual's table: ratio n blends top : second = (31 - n) : (n + 1) in 32nds**
  (04-12-2026, #169; ST-058-R2 pp. 243-244, the Color Calculation Ratio Register's table, 00000 = 31:1 to 11111 =
  1:31). The native blended with titan.c's 8-bit alpha, (((~n & 31) << 1) + 1) << 2 | 3: one step of 1/32 above the
  table at every ratio, and ratio 0 opaque. Both compositors now carry the ratio as the top image's share in 32nds,
  31 - n (`Vdp2::_alphaOfRatio`, `Vdp1::_readRatiosSprite`), with 32 (`VDP2_ALPHA_OPAQUE`) for no colour calculation,
  and `Vdp2::colorCalc` blends (top * share + second * (32 - share)) >> 5.
  - **Measured on the console** (Model 2, SAROO, photos of a TV, 04-12-2026): `sdk/tests/cc_ratio` at d3d71f5 (disc
    `169a-ratio d3d71f5`, ISO SHA-256 e6fbcb046ff5...). Each patch sits between a strip of the table's value (left)
    and one of titan.c's (right), drawn by NBG3 with no colour calculation, so the camera's response is in the same
    photo. In all 12 mid-tone patches (ratios 15 and 16, layer and sprite, rows white over black and black over white,
    both pages) the patch is the left strip and the step falls between the patch and the right strip, with the sign
    the table gives: the right strip brighter in row A (+5 to +14 photo levels), darker in row B (-8 to -28). The
    uniform 128 grey of the same photos, read the same way, shows no step on its right (+0.1, +1.1), and edge halos
    would give the opposite sign on both rows. The ends (ratios 0, 1, 30, 31) are not read: 8 levels of 255 near
    black or white sit under the TV's reflections and clipping. The control `169b-control` (every colour calculation
    off) shows every patch as its top image, as the native does.
  - `//?` **The rounding is open**: a photo can't tell one level of 255. `colorCalc` truncates the sum once;
    `cc_ratio.py` accepts the floor or the ceiling of the table's value. A lossless capture would settle it.
  - Measured on the native: `cc_ratio.py` passes the 24 patches (all within the table's value rounded down) and the
    control; titan.c's blend (the build before) fails all 36 patch readings. `emu/tests/vdp2/sprite_layer.cpp`'s six
    ratio frames are worked out again from the table (27 of 27; the core before fails those 6).
  - Games (`build/i117_games_ab.py`, the build before and after on the same tree, BIOS 1.00a (U)/1.01 (J)): of the
    41 frames of the ten test discs none changes pixel by pixel; no game blends by ratio at 900-3600. The BIOS's boot
    animation does: frame 340 (Sonic 3D Blast and Daytona USA C.C.E., the same BIOS frame) changes in 9,806 pixels,
    the Saturn logo fading in over black, at most 6 levels darker (84, 90, 96 -> 78, 84, 90): the table's one step of
    1/32 below titan.c's. Frames 400 and 500 are the same.

### The debugging core and its MCP face (#11, 04-12-2026)

- **The contract's calls are one C++ API**, `emu/src/debug/debugger.h`: free calls that observe the machine between
  two frames (memory, the SH-2s' registers, the screenshot, memory writes), for whoever runs the loop (the window,
  #152's pipe), and a `Session` (load, run, pause, resume) for a face with no loop of its own. `saturn_headless
  --mcp` is the first face: MCP over stdio, one tool per call. No new dependency: the JSON parser `--input` had
  (#154) moved to `machine/json.cpp`, with a writer.
- **Memory is read from the chips' stores, never through the bus**: a bus read can move a chip. Register blocks give
  their stores (a bit computed at the read, TVSTAT among them, is not what a program reads); the CD block's
  registers and the SH-2s' own areas are refused, not made up.
- **A screenshot saves the machine and puts it back.** Composing writes into members a save state keeps: measured,
  the state was 71,680 bytes longer after a shot of a 320x224 frame (`bus.vdp2SpriteWin`, a byte a dot), and with
  that alone put back 931,848 bytes still differed (the VDPs' output buffers). With `saveState`/`loadState` around
  it, a run read and shot at every frame ends in the same state, byte for byte, as one nobody looked at
  (`tests/debug/observe.cpp`; its controls: composing alone changes the state, one written byte changes the run).
- Measured over MCP (`tests/debug/mcp.py`), against the command line's `--dump`, `--trace` and `--png`: on its own
  counting ROM at frames 120 and 240, and on Sonic 3D Blast (BIOS 1.00a (U)) at 1800 and 3600, every memory read
  and both screenshots are the same bytes.
- The ten games A/B against `a7ac8da9`'s headless (04-12-2026, Windows): 41 of 41 frames the same picture. It says
  nothing moved, not that the frames are right: they were not reviewed for faults they already had.
- **A client's paths are bounded**, since a client may have the tools allowed without asking: `screenshot`'s file
  must be a new `.png` (it replaces nothing), and `load` takes only a 512 KB file as the BIOS, because what is
  loaded there is read back from address 0. A new `.png` can still be written in any folder, and any 512 KB file
  can still be read that way. The test's three refusals fail against the server without the bounds.
- **Not served yet**: stepping one instruction, breakpoints, the 68000's and the DSPs' registers, writing registers,
  input, save states over MCP, loading an ELF or a bare binary (a disc folder is how a program runs), and filing
  what is missing as an issue (#11's second part).
- **The frame is composed on a thread apart from the core; the VDP1 draws where it did** (04-12-2026, #441, for
  #366). `emu/src/vdp2_worker` held an unbuilt draft port of htmlsaturn's `vdp2-worker.js` (bands of lines among web
  workers); it is replaced by `FrameComposer`: one thread that composes the whole frame (since #294's join, the
  sprite's dots read from the VDP1's display bank and then the VDP2's frame over them and its screens).
  - **What it gets:** at submit() the core waits for the frame before, copies what the composition reads (VDP2 VRAM,
    colour RAM, VDP2 and VDP1 registers, the VDP1's framebuffer and display bank, the rotation tables as each line
    read them) into a bus, a VDP2 and a VDP1 of the thread's own, and goes on. A source added to `Vdp2::render` or
    `Vdp1::publishSpriteLayer` goes into `submit()` or the chips' `copyComposeInput`.
  - **The save state** holds the VDPs' output buffers: they stay in the thread's chips until `finishFrames()`, which
    `saveState()` calls, so the state is byte for byte the one of composing in line.
  - **Its life** is in `machine.cpp`: it starts at the first frame composed apart and ends in `powerOff()`; the other
    places that replace or load the VDPs (`vdpPowerOn`, SYSRES, `loadState`) invalidate it. The window composes every
    frame this way, and `--frame-hashes` in the headless (`--compose-inline` composes on the core's thread). `--png`
    composes its one frame in line.
  - **The VDP1 did not move.** Its drawing is on the system clock (EDSR, COPR, the draw end, #387): the program reads
    it while it runs. Not measured.
  - **Daytona, 9,600 frames from power-on** (`build/daytona-race.json`), a7ac8da9 against this, and this with
    `--compose-inline`: the `--trace` (9,621 lines), the 9,600 frame hashes and the state saved at frame 9000
    (9,814,511 bytes) byte for byte the same in the three.
  - **The race headless, composing every frame** (frames 8901-10100 from one state, 6 reps interleaved and
    counterbalanced, the load's time taken off, Ryzen 9 5900XT with two other jobs of the heavy queue running): median
    26.7 fps before and 33.7 after, faster in 6 of 6 reps (1.19 to 1.33 times); the 1,200 hashes the same in all 12
    runs. Not composing, the core runs what it ran: this changes nothing there.
  - **Controls:** `ctest`'s `vdp2_compose_thread` (200 frames with a write right after each submit() give the state's
    frame; the same write made before it changes the hash); and on Daytona, a build that handed the thread the colour
    RAM one frame late changed frame 5987's hash within 6,700 frames.
  - **The ten games** (`build/i117_games_ab.py`, against a7ac8da9): 41 of 41 pictures the same. Every frame hash of
    the ten, 3,600 frames each, through the thread: 36,000 hashes the same, 0 differ; the
    window's own `--frame-hashes` (3,600 frames of Daytona) the headless's.
  - **The paced window** (`saturn --dev --rate-log --load-state` from frame 8900, volume 0, no PGO, nothing else in
    the heavy queue; before/after interleaved, three runs each), frames 9060-9900: median 45.1, 44.7 and 44.7 fps
    before, with the sound queue empty at 742-763 frames of about 820; 59.5, 59.6 and 59.6 after, with 28-37 empty
    frames, all before frame 9540 (57-60 fps, the rolling start), and about 20 ms queued from there on. In one of the three runs a short slow
    stretch near frame 11000-11800 emptied it again for a few frames. So on this machine the race plays at the
    console's rate but for those stretches (#366).
  - Windows only (ctest 59/59). Linux and macOS not run here; nothing on the console.
  - **Joined over #294, #332 and #11** (04-12-2026, `emu-r8-join` bdd9ae1f): the thread publishes the sprite's dots and
    renders, and `--compose-inline` runs the same function. ctest 62/62, the window's subset 12/12, `vdp2_compose`
    97/97, `sprite_layer` 27/27, #417's "hires blends" 26,880 of 26,880.
      - Daytona 9,600 frames: trace, frame hashes and the state at 9000 the same, thread and in line. The ten games'
        every frame to 3600: 36,000 the same, thread and in line; `i117_games_ab.py` against a7ac8da9: 41 of 41.
      - Against a7ac8da9 the trace is the same and six boot frames of each disc differ (336-341 with the US BIOS,
        344-349 with the Japanese): the BIOS logo's shards show over its dark shape, where a7ac8da9 drew the shape
        alone. They are #294's: its own build (26c306e8) gives the merge's hashes. Not checked on the console.
      - The race headless composing (8901-10100, interleaved; reps 3-6, the first two spoiled by a 16-20 s disc
        load): a7ac8da9 41.0-43.9 fps, the merge in line 39.4-41.3 (#294 costs about 5%), the merge with the thread
        50.5-57.8, 1.26 to 1.40 times in line.
      - The paced window, frames 9060-9900: a7ac8da9 44.2, 43.3 and 43.7 fps with 768-854 empty-queue frames; the
        merge 59.7, 59.5 and 55.7 with 34, 59 and 143. The third run's shortfall is not explained.

### The native emulator is chevoz (#459, 05-12-2026)

- **"saturn" was a generic name** for the program (Sebas, 04-12-2026), the same word as the console it emulates.
  The emulator is **chevoz**: the window `chevoz`, the headless `chevoz_headless`, the CMake project `chevoz_emu`,
  the targets `chevoz_core`, `chevoz_machine`, `chevoz_imgui` and `chevoz_stb_image`, and the build options
  `CHEVOZ_WINDOW`, `CHEVOZ_DEV_LAYER`, `CHEVOZ_PROGRAMS`, `CHEVOZ_PGO` and `CHEVOZ_CORE_BEFORE_1FD8DA5` (they
  were `SATURN_WINDOW`, `SATURN_DEV_LAYER` and `SATURN_EMU_*`). The window's title and brand, its messages'
  prefix, its log (`chevoz.log`), its library cache's header and its data folder
  (`%APPDATA%\saturn-fullset\chevoz` and the same under Linux's and macOS's data folders) change with it.
- **What stays "saturn":** what names the console. Every "Saturn" in the docs, the SDK's tools and presets
  (`cmake --preset saturn`, `saturn.cmake`, `SATURN_*` of the SDK's build), the repository, and the C++
  namespace `saturn`. The namespace is the emulated machine's (`saturn::machine`, the chips), not the program's,
  and renaming it would move every source file for no change in behaviour.
- **History keeps the old names:** the entries above and the SGL spec's records quote the commands as they ran.
- **The old data folder is not moved:** a window that ran before finds an empty `chevoz` folder (settings, library
  folders, save states and backup memories start over). Moving `saturn-fullset\saturn` to `saturn-fullset\chevoz`
  by hand keeps them; the library cache rebuilds by itself, as its header changed.
- **Measured, 05-12-2026:**
  - **Windows** (MSVC): the build gives `chevoz.exe` and `chevoz_headless.exe` and no `saturn*`, and ctest
    passes 67 of 67. The SDK README's emulator commands pass on `chevoz_headless`, over round 8's SDK build:
    `files_sample`, `blend_sample`, `vdp1_callback`, and `framecheck` through `emulator.ini` (sh2_exceptions,
    input's pad). `power_on_first` passes on Daytona then Sonic. The ten games and Daytona's race match
    a03f59c9's `saturn_headless`: 41 of 41 frames the same picture.
  - **Linux** (WSL, GCC): the build gives `chevoz` and `chevoz_headless`, ctest passes 61 of 61 (the six tests
    that need the generated case files don't register there), and `power_on_first` passes.
  - **Not measured:** macOS; the SDK's full joint run, which the rename doesn't change (no SDK program).

### The crash screen's open questions, settled on the native (#25, 05-12-2026)

- **The slave's wait for SF outlasts the SMPC's longest command.** ST-169-R1 (table 2.1, p. 12) gives SYSRES and
  CKCHG "100 msec +", and the console took 101.2 ms for a CKCHG352 (#421's 362,162 FRT ticks at phi/8). A pass of
  the loop is MOV.B, TST #imm, BT/S, DT and BF taken, 7 states at least (SH7604 manual, table 2.17), more by the
  SMPC's bus cycle, which no manual gives (`//?`). 300,000 passes (ANSWER_PASSES) were 73 ms at the fastest clock,
  under the console's figure, so the SF wait has its own count, SF_PASSES = 1,000,000: 244 ms at that bound. The
  wait for the master's answer keeps 300,000 (NMIREQ is 30 us). Not measured per pass on the native or the console.
- **The boot ROM's clock change doesn't write vector 11.** `crash_clock_vector` reads the whole table at VBR past
  the cache before and after a change to 352 dots and back to 320, on the native's LLE run of the US BIOS 1.01a:
  vector 11 stays Janus's NMI entry on both, and its control (a write of vector 11, read back) is seen. The one word
  that changes is the table's 201st, 0x06000324: the ROM's own work area under VBR 0x06000000, 1 at 352 and 0 at
  320. The console's run of the same disc is left (the photo the README's table describes).
- **A crash takes 716 bytes of stack in Release and 760 in Debug** (-Og), below the failure's sp, for an address
  error and an assert (`crash_stack_address`, `crash_stack_assert`: the master's stack painted below main, read back
  through the MCP after the crash). CRASH_STACK_ROOM's 1024 stays. The earlier ~650 was read from unwind rows.
- **A program's own master entry no longer takes the failed slave's notification.** After four unanswered NMIs the
  slave uses `cpu_dual_master_notify()`; `cpu_dual.c`'s handler now calls `__crash_slave_check()` before the
  program's entry (`cpu_dual_master_set`), as the job system's waits do. `crash_slave_own_entry` shows the slave's
  crash; on 9b621fac's sdk the same disc stays on `the program runs` (the control).
- **The make build builds and shows the crash.** It had never been run: libjanus's install needed the IP.BIN's
  blobs from the libyaul submodule (`LIBYAUL_IP_DIR`, as CMake takes them), and no program linked, as `ip.bin.mk`
  gave no `___master_stack_end`/`___slave_stack_end` (#194's stack guard); both added, with saturn_add_disc's
  default sizes and its multiple-of-0x100 rule. `build.post.bin.mk` runs `satsym embed` with `CRASH_SYMBOLS=1`,
  off by default (make has no Debug of its own for a program). `tests/crash/make/Makefile` builds crash_address's
  case with and without symbols, and `crash.py --make` checks them as the CMake discs. Controls: a symbol limit
  below the program fails and leaves no `.bin`; a stack size of 0x2210 stops the build. Built on Windows with
  devkitPro's MSYS2 make 4.4.1; not on Linux or macOS. `make tools` stops at satconv, which Janus doesn't copy.
- **Measured, 05-12-2026** (Windows, the round's chevoz_headless at 9b621fac): `crash.py build/sdk` passes every
  check, Release and Debug, every control failing its own; `crash.py --make` passes; the control
  `crash.py --sdk <9b621fac>/sdk --only crash_slave_own_entry` fails as above. Not measured: the console, Linux,
  macOS.

### The performance meter on PAL, in Debug, by make and beside libgame2d (#29, 05-12-2026)

- **PAL:** `perf_meter.py --bios eur` stopped at 112 frames recorded and 89 in the events: the window of
  `--events` started at frame 640, and the program's first mark comes at about the same time on both standards
  (310.8 M master cycles on PAL, 305.2 M on NTSC), so near frame 582 at 50 fields and 680 at 60. The window starts at
  530 on PAL, chosen by the BIOS (the EUR file), and the run's own `detected region` line must agree. The
  microseconds are checked at PAL's 320-dot clock, 26.6875 MHz (ST-169-R1 p. 3, table 1.1), as the meter itself
  turns ticks by the console's clock (cpu_perf.c).
- **Debug:** the test walked the high work RAM heap from `___end`, where a Debug build's symbols are
  (CRASH_SYMBOLS, #25), and found 5,152 free bytes for the meter's 716,748. Janus starts the heap after them
  (`__mm_init`: `__end` plus `__crash_symbols`' size), so the test reads that size from the same dump: 0 without
  symbols, and the Release figures didn't move (815,712 free, as before).
- **make:** libmeter, liblayer2d and libmic3d build and install with make; `tests/meter_limits/make/Makefile`
  builds the fields and mic3d discs, and `meter_limits.py --make` checks them as the CMake ones.
- **libgame2d:** `tests/game2d/meter.py` passes its five cases (the four orders that must stop, and `shown`).
- **MIC3D_PERF:** the build is gone since #430; meter_limits' mic3d disc and its control cover a frame with
  `mic3d_init` in it. **VDP1:** the native charges a list no time (#387, #428), so the VDP1 figure is checked
  against the interval the machine gives; nothing here works around that.
- **Measured, 05-12-2026** (Windows, the round's chevoz_headless at 9b621fac): perf_meter passes on NTSC
  Release, PAL Release and NTSC Debug (84 checks each); `--control stale` is caught, its memory lines failing for
  WRAM-H and WRAM-L; meter_limits passes with the make discs, its control failing; game2d/meter.py passes. Not
  measured: the console, Linux, macOS, the other three controls after this change (it touches the memory's heap
  start and PAL alone).

- **libyaul-examples on SDK round 9's base: all that build upstream's pinned commit build (05-12-2026, #88).**
  `sdk/tests/examples.py` on Windows against Janus installed from 9b621fac.
  - **At upstream 66b648e** (the commit #88's work measured): built 45, failed 0, disabled by upstream 2
    (fileserver, scu-timers), no read of `held` left unadapted. The 18 that waited on #89 #90 #97-#100 are among
    them, so no example needs the reference build there.
  - **At upstream's `develop`, bc6ced0**, which adds scsp-adpcm and scsp-tone: built 45, failed 2. The reference for
    the two is the same compiler (GCC 14.3) on libyaul's own headers with no Janus, syntax only
    (`-fsyntax-only`, `env.mk`'s include folders): libyaul's make isn't run on code fetched for a test.
  - **scsp-adpcm's fault is its own.** `HWRAM(x)` is an integer and the demo passes it to `adpcm_load_file` and
    `memcpy` as a pointer: the same 5 `-Wint-conversion` errors on libyaul's headers at 6012f79 and at 06cd7d07. A
    patch of 5 casts for the fork is prepared and not sent; with it libyaul's headers accept the file and Janus
    compiles and links the demo. **Then its disc fails in Janus**: `rebrand.py` renames `cd/yaul_p1.adp` ...
    `yaul_p22.adp` to `janus_p*`, 9 characters from `p10` on, and ISO 9660 Level 1 makes `janus_p1.adp` and
    `janus_p10.adp` one name (`satdisc` refuses). A rebrand that renames a program's data files is a gap of ours.
  - **scsp-tone needs an API Janus doesn't have**: `scsp_init`, `scsp_slot_word_set`, `SCSP_SLOT_COUNT` and
    `scsp/slot.h` come with libyaul's 7895ade4, after Janus's base. On libyaul's headers the example compiles at
    06cd7d07 and gives the same missing names at 6012f79.
  - **libyaul has fixed bugs since Janus's base that Janus still has** (read in the source, not measured):
    `fix16_overflow_add` and `_sub` test the sign of the output pointer (97403f46), `fix16_lerp8`'s weights
    (7f7712a4), `fix16_high_mul` cuts the high word to 16 bits (6f49abf9) and `fix16_atan2` returns only multiples
    of 45 degrees through it (a86fc8d7).
  - **macOS: nothing run**, the toolchain isn't built there (#19). The check is Python and CMake; Windows' file
    system ignores case as macOS' default does, and it passed on it. **Linux:** not run in this round.
  - **#88 stays open:** the examples aren't in the repository (upstream has no LICENSE, so the submodule on the fork
    waits on that), and macOS and Linux.

- **Jo Engine's samples as witnesses: its sources unchanged build with our toolchain, and found two faults in the
  native's SCU DSP (05-12-2026, #81).** `sdk/tests/jo_engine.py` (the README says how) on Jo Engine 0887e82e (MIT,
  fetched outside the repository; its checkout unchanged after the runs), our `sh2eb-elf` GCC 14.3, Janus installed
  from 9b621fac, the native of 9b621fac with the US BIOS, Windows.
  - **Its makefile is read, never run**, as on Windows on every system, so the three platforms compile one program.
    **Our discs carry Janus's IP.BIN.** The other option is Jo's own `ip.S` and `Compiler/COMMON/IP.BIN`, which
    hold Sega's boot area and weren't read; the two weren't compared on the console.
  - **All 62 samples build, with no warning.** 61 in the full run; "demo - audio" after: its CD track is a WAV and
    `satdisc track` takes the samples alone (#177), so the check strips the header (a WAV whose size divides by 4
    would have gone in with its header as sound). Programs are within -3.9% and +7.1% of the sizes Jo's tests
    record for its own GCC, but "demo - visual novel", +35.1% (`.text`; `.rodata` and `.bss` alike): not looked into.
  - **Frames against Jo's Mednafen 1.29 recordings: 30 of the 59 samples with references give every frame within
    0.05%** (8bits tga, analog and its mission stick and wheel, audio, background, bullet, debug console,
    filesystem, gamepad, gouraud shading, hardcoded image, line scroll, map, minimal, mode7, mouse, nbg2 font,
    paint, simple water effect, software rendering, sonic, sprite animation, tileset, vcd card, vdp2 map, video,
    visual novel, voxel, demo1). The control, `--control` (another sample's references) on minimal and
    filesystem: no frame found, 7.6% to 99.95% apart.
  - **The 29 that part, as far as they were looked at:**
    - **benchmark: the native's SCU DSP is wrong twice.** Its multiplier takes RX and RY as unsigned
      (`scu.h` declares them `uint32_t`; htmlsaturn's `scu.js:426` multiplies them signed, so the port did it,
      ad9ef00f): the DSP's 1512 results equal the sum of the unsigned products, 204 of them the CPU's. And the DMA
      from data RAM with its count in data RAM (`_dspDma04`) steps `add` longs where the immediate count's
      (`_dspDma02`) steps `add >> 1`, though the SCU manual gives both one rule (pp. 133, 135): with add 2 it writes
      every other long and past the array, over the program's mesh pointers, and the sample dies with an address
      error near frame 695. Control: a copy of the disc whose DSP program has add 1 doesn't crash and its results
      are where they belong. `//?` The manual's pages give the add for the A- and B-bus, not for work RAM.
    - **backup:** Jo arms the SH-2's user break controller on data accesses to 0-0FFFH, and the native takes one
      break, with the PC in the BIOS ROM (0007D618H) and PR after Jo's call through the BIOS's vector at 06000358H,
      the backup library's init (`jo_engine/backup.c`). Mednafen's recording shows none.
      The console decides.
    - **display modes, frames 1980 to 2700:** the native leaves NBG2 off the screen where the recording draws it.
      Its report (`--vdp2-reads`, frame 1967) says why: "t6 of vram-b1 taken by cpu read/write in vram-b0", so NBG2
      has one of the two character reads its colours need. That is the rule #348 measured on the console (with
      NBG3's reads at T3 and T7). The console says what this disc shows.
    - **VDP1 textured sprites:** in "advanced 3D", a still scene, geometry, text and the untextured polygon are the
      recording's and texels of the textured ones differ (8.45%); "3D" (22.8%, no nearer frame from 220 before to
      60 after), render to image and sprite pack look alike. The console decides.
    - **fighters (704x480):** the native shows flat blue in the sky past a column that moves with the camera, where
      the recording has the mountains across (RBG0, rotation parameter B, cells, PLSZ 4400H, RPMD 2). Cause not
      found.
    - **printf and multitap are settings:** the date (the recording's 2000, ours 1996) and a second pad in port 2.
    - **vdp2 plane** differs in dots of the rotated floor (6.9%). The other differing samples weren't looked at.
  - **Sound:** 57 of 59 give the same 11 of 57 blocks of 100 ms apart: they are the BIOS's boot sound, whose first
    second (blocks 18 to 28) decays on the native (-41.8 dB at block 19) where the recording holds (-20.5), with the
    US and European BIOS alike; from block 29 on they agree (median +1.3 dB). Only the first person shooter (77 of
    143 blocks apart) and video (35 of 99) have sound of their own after 10 s: not looked into.
  - **The committed check, run once more:** 62 of 62 build with 0 warnings; the first person shooter, whose music is
    a track, gives the same frames with its WAV header taken off.
  - **Not measured:** Linux, macOS (no toolchain there, #19), the console, Jo's test ROM (`tests/rom`).
  - **#81 stays open:** the console, Linux and macOS.

### libGimbal on the Saturn: threadless, aligned, a disc per range of its suites (#95, 05-12-2026)

- **The fork** (cheviman/libgimbal, branch `saturn`, from upstream f00a037, MIT) gets a platform, `GBL_SATURN`, from
  `__SH2__` and from CMake's `CMAKE_SYSTEM_PROCESSOR` `sh2`. Before it, Janus's GCC landed on the bare SuperH path
  with no platform (`docs/research.md`). Its submodules keep their licences: tinycthread zlib, tiny-regex-c public
  domain, lz4's lib BSD-2.
- **Threads: none.** Janus offers libfiber, cooperative fibers that yield to a named fiber, with no scheduler and no
  mutex; tinycthread's threads need both. libGimbal is built with `TINYCTHREAD_ENABLE_THREADS` off, the threadless
  mode its GameCube and Wii builds use, and thread-local storage empty (as the PSP). A program that wants libGimbal
  from two fibers serializes them itself. libfiber under tinycthread was not chosen: it would be a scheduler that
  Janus doesn't have, written to make libGimbal's mutexes mean something.
- **Atomics: inline.** tinycthread's threadless mode still counts with `__atomic_fetch_add`, which GCC lowers to
  `__atomic_*_2` calls that neither libgcc nor Janus gives on sh2eb-elf (undefined at link). tinycthread is compiled
  with `-matomic-model=soft-imask`: the SH-2 has no atomic instruction but `TAS.B`, and GCC's soft-imask model masks
  interrupts in SR around the operation, inline. Janus giving the `__atomic_*` calls is an issue proposed in #95's
  report. **Since #497** (08-12-2026) Janus gives them and the fork compiles tinycthread with GCC's default model.
- **Unaligned words through `memcpy`:** the SH-2 takes an address error on a longword access off a 4-byte boundary
  (SH7604 hardware manual, table 4.6, p. 71), and libGimbal's murmur hash loaded words from any offset of its key.
  `GBL_STRICT_ALIGNMENT` is 1 on the Saturn (and the Dreamcast, GameCube and Vita, which have the same rule).
- **A disc per range of suites:** GimbalTests is 2.2 MB of suites and 1 MB of library code at -O2, past the 1 MB of
  high work RAM a program lives in (one disc overflowed `ram` by 1,599,396 bytes). The fork's
  `test/CMakeLists.txt` makes a disc per range, `GBL_TEST_FIRST` to `GBL_TEST_LAST` in the scenario's order, each
  about 250 KB of its suites' code; GblRandomTestSuite has a disc of its own, as its duplicate search runs some
  18,600 frames. The ranges' reports one after the other are the scenario's.
- **What the discs need from Janus, given here until Janus has it** (issues proposed in #95's report):
  `tests/libgimbal/clock_gap.c` makes `gettimeofday` and `clock_gettime` fail with `ENOSYS`, as picolibc's `time()`
  and `timespec_get()` call them and Janus defines neither (the times the tests print are meaningless on the
  Saturn); the fork's `gimbal_test_main.c` gives the scenario `argc` 0 and an `argv` holding only `NULL` (C17
  5.1.2.2.1), as Janus calls `main(void)` and the scenario read `argv` from whatever the registers held (an address
  error in `strlen` of 0xFFFFFFE0); and `tests/libgimbal/CMakeLists.txt` gives libGimbal's libraries the program's
  compile (`SATURN_PROGRAM_COMPILE_OPTIONS`, the specs), for which the SDK has no function. **Since #498 and #499**
  (08-12-2026) `clock_gap.c` and the fork's argc and argv are gone: Janus has the clocks and passes argc 0 and
  argv `{ NULL }` itself (#500 gave the compile, `saturn_target_compile`).
- **One suite didn't run on the Saturn until #503:** GblBitViewTestSuite's own INIT skipped it on a big-endian CPU
  ("Unimplemented for big endian!", there since upstream's first GblBitView, f1112b8; no upstream branch changes
  it). See #503's entry below: the fork runs it, and the check now expects no suite skipped whole.
- **The check** (`sdk/tests/libgimbal.py`): the 13 discs against the host's run of the same fork, built by its own
  CMake with the host's compiler and threads off. The control is the range that holds GblHashTestSuite built with
  `LIBGIMBAL_CONTROL=ON` (`GBL_STRICT_ALIGNMENT=0`): only `GblHashTestSuite_murmur_` changes (nm: 0x320 to 0x2dc
  bytes), and the disc stops with the CPU's address error at 0x06008244, inside `GblHashTestSuite::murmur`, after
  the same cases as the check's disc.
- **Measured, 05-12-2026:**
  - **Windows** (MSVC host, Ninja SDK, the round's `chevoz_headless`, BIOS 1.01a (U)): the host passes 1125 cases
    (1123 PASS, 2 SKIP, the date and time's two that need a clock), 52 suites. The 13 discs give 1121 cases, the
    host's in its order and with the same status, every disc's verdict PASS; the 4 cases short are BitView's. The
    control stops where it must. RAM: `docs/research.md`.
  - **Not measured:** Linux and macOS (the host control with GCC or Clang, and the SDK's build there); the console.

### GblBitView on a big-endian CPU: nothing to change but the skip (#503, 07-12-2026)

- **The cause:** the skip was a precaution, not a bug guarded against. GblBitView reads and writes one byte at a
  time: bit `i` of a view is bit `i & 7` of byte `i >> 3` (`GblBitView_at`, and `set`, `reset`, `flip`, the masks
  are bytes); the union's `pWords` and `GBL_BIT_VIEW_BPW` are declared and used by nothing. A byte has no byte
  order, so the CPU's doesn't change which bit an index names. Upstream (gyrovorbis/libgimbal) has had the skip
  since GblBitView's first commit (f1112b8) and none of its branches touches it.
- **The fork** (cd19b7f on `saturn`, over b4c5d87; the library untouched) drops the skip and adds a case,
  `wordBoundary`: a view of 40 bits over a word-aligned buffer whose
  bits 24 to 39 straddle the first 32-bit word's end (bytes 3 and 4, 0xc5 and 0x3a). A view that read 32-bit words
  would find those bits in bytes 3 and 4 on a little-endian CPU and in bytes 0 and 7 on a big-endian one; the
  suite's other four cases already span two bytes, which a word read on a big-endian CPU also gets wrong.
  `sdk/tests/libgimbal.py` expects no suite skipped whole any more (`SUITE_SKIPS` is empty).
- **Controls** (the disc that holds the suite, `GimbalTests_42_45`, and the host, built from the fork):
  - **A read by words** (`GblBitView_at` taking the 32-bit word that holds the bit, through `memcpy`, so no
    address error): the host still passes all 1126 cases, as its words are little-endian; on the native the disc's
    verdict is FAIL, in `GblBitViewTestSuite::fromBuffer`, the suite's first case. nm: only `GblBitView_at` changes,
    664 to 676 bytes. So the suite, run on the SH-2, sees a byte-order dependence the host can't.
  - **The old file put back** (b4c5d87's suite, skip and all): `libgimbal.py` exits 1, "GblBitViewTestSuite
    skipped whole", 1121 cases on the Saturn against the host's 1125.
- **Measured, 07-12-2026, Windows** (MSVC host, Ninja SDK, the round's `chevoz_headless` at 977c661d, BIOS 1.01a
  (U)), `py sdk/tests/libgimbal.py build/sdk --libgimbal <fork> --keep build/i503/full --jobs 5`: PASS host (1126
  cases, 2 SKIP, the clock's), PASS saturn (13 discs, the same 1126 in order, none skipped whole; GblBitView's
  disc `GimbalTests_42_45` ends at frame 2143), PASS control, PASS ram; exit 0, 18 minutes.
- **No other big-endian CPU:** the only big-endian control is the SH-2 on the native emulator; no big-endian host
  (qemu, a PowerPC or s390x machine) was run.
- **Not fixed here, as they are no byte-order matter** (they are wrong on every CPU, and no case tests them):
  `GblBitView_count` sets the bits it should count and returns 0 (so `any`, `all` and `none` too); `set`, `reset`
  and `flip` take the masks the other way round (the first byte gets the bits below the range's start, the last
  byte the bits from its end up, and a range inside one byte the union of the two where it is their intersection:
  `set(view, 0, 4)` on a byte of 0 ORs `0x01 | 0xf0`, 0xf1, so bits 0 and 4 to 7 are on and 1 to 3 off);
  `assign`, which `setString` and `setUint64` call once per bit, defaults its count to 0, which those masks turn
  into the whole byte; and the `flip` default macro calls `GblBitView_filpDefault__`, which doesn't exist. Proposed
  as an issue for the fork.

### sh4zam on the Saturn: the SHZ_SH2 target, its float tests first (#96, 05-12-2026)

- **The fork** (cheviman/sh4zam, branch `saturn`, from upstream, MIT; its test submodules pin libGimbal f00a037,
  the base of #95's fork, and cglm b9b570b, MIT) gets a target, `SHZ_SH2` (9), from `__SH2__`, read before
  `__sh__`, which sh4zam took as the SH-4. Its back end is `SHZ_SH2`: every function sh4zam has for the SH-4's FPU
  falls to its C code on `float`, which on the SH-2 is libgcc's soft float, as the `SHZ_SW` back end does; thread-local
  storage is off, as Janus has no threads. The Saturn's own API, fixed point over gamemath and the DIVU, is the next
  step of #96 and is not written yet.
- **sh4zam's own tests on the float API, first:** they are what the fixed-point functions will be judged by, with
  cglm on `float` as the reference. They are C++23 (`std::print`, concepts) on #95's libGimbal; Janus gives a
  program `-std=c++17` as its first own option, so the fork's Saturn discs add `-std=gnu++23` after it. Two of
  their lines clashed with picolibc: its `<math.h>` defines `isinff` as a macro (the test's variadic `isinff`
  expanded as one), and an unqualified `isinf` was ambiguous with picolibc's `isinf(double)`; the fork undefines
  the macro and writes `std::isinf`.
- **A disc per suite:** the eight suites are 1.8 MB of SH-2 code at -Os without the benchmarks, past the 1 MB of
  high work RAM, so the fork's `test/CMakeLists.txt` makes a disc per suite (`SHZ_TEST_FIRST`/`SHZ_TEST_LAST`, as
  #95's ranges). The benchmarks are off on the Saturn and on the host: they time with the host's clock or the
  SH-4's performance counters, and the Saturn has neither yet.
- **Two suites don't run, each for an SDK gap** (issues proposed in #96's report): the XMTRX suite's disc overflows
  `ram` by 294,736 bytes at -O2 and by 180,112 at -Os (Janus links a program into high work RAM only); the memory
  suite's links, but its `.bss` (266,344 bytes, 240 KB of them the suite's buffers) ends at 06132840H, past high work
  RAM's end at 06100000H, and the disc prints nothing: `janus.x` places `.bss` with no region, so ld doesn't see it
  overflow.
- **The check** (`sdk/tests/sh4zam.py`, reusing `libgimbal.py`'s report reader and disc runner): each disc against
  the host's run of the same suites, built from the same project without the toolchain. The control is the scalar
  suite's disc linked with `tests/sh4zam/control_mulsf3.c`, a `__mulsf3` whose every product is one unit in the
  last place off (nm: 0x64 bytes against libgcc's 0x11c): it must fail, and fails `shz::sqrtf(1.0f) == 1.0f`
  (`shz_scalar_test_suite::sqrtf`) after the same 12 cases as the check's disc. Its first version recursed: GCC
  narrowed `(float)((double)a * (double)b)` back into a float product, that is a call to itself.
- **Measured, 05-12-2026, Windows** (MSVC host from `sdk/tests/sh4zam` without the toolchain, Ninja SDK, the
  round's `chevoz_headless`, BIOS 1.01a (U)): the host passes 429 cases (423 PASS, 6 SKIP). The six discs that run
  (scalar, trig, vector, quat, matrix, complex) give the host's 278 cases for their suites, in its order and with
  the same status, each disc's verdict PASS; the slowest's last line leaves at frame 2861. The XMTRX and memory
  suites' 151 host cases are not compared.
- **Not done in #96 yet:** the fixed-point API over gamemath and
  the DIVU, with what gamemath lacks (a 4x4 matrix) added to gamemath; each fixed-point function against cglm with
  its tolerance; the benchmark against `SHZ_SW`. **Not measured:** Linux and macOS; the console.

### The CD block's SH-1 board is in the tree (#464, 05-12-2026)

- **LysergicWarp's Sega-Saturn-CDB-Emulator, commit 303de90** (30-11-2026), is in `emu/third_party/cdblock`, built
  by the native's CMake as the static library `cdblock` with C++20 (the rest of `emu/` stays C++17), its 146 C++
  tests as `cdblock_board` in ctest. Nothing links it yet: #465 wires it into the machine.
- **A vendored copy, not a submodule**, though the other third-party libraries are submodules: upstream holds, beside
  the board, material about Sega's firmware (per-revision code listings of the firmware in its Python harness,
  firmware tests and example extensions on it, README terms taken from it). A submodule would check that out on the
  implementation side. The copy keeps `include/`, `src/`, `tests/emulator/`, its `CMakeLists.txt`, `LICENSE`,
  `CREDITS.md` and `MAME-NOTICE.txt`; `emu/third_party/cdblock/VENDORED.md` lists what is left out and the one local
  change. Comments in `src/` and the tests also describe the firmware in places: they are the library's, and #466
  takes the firmware's behaviour from `spec/cdblock`, not from them.
- **The one local change**: `tests/emulator/board.cpp`'s helper `exchange` is `link_exchange`. With MSVC 19.50 the
  call `exchange(b, standard)` finds `std::exchange` by argument-dependent lookup (a `std::vector` argument), a
  better match for a non-const `Board`, and the file does not compile (C2679). The library's own sources compile
  unchanged. Offered upstream as LysergicWarp/Sega-Saturn-CDB-Emulator#23; #469 and #470 as its #24 and #25.
- **The SH-1-only check** (`emu/tests/cdblock`): `sh1_only.s`, assembled with `sh2eb-elf-as -isa=sh` at build time,
  runs on the board through the C API. The encodings of MUL.L and DT are general illegal instructions (vector 4,
  each saving its own address) and DT in a delay slot a slot illegal instruction (vector 6, saving the branch's
  branch destination; SH7032/SH7034 Hardware Manual REJ09B0272-0700, 4.5.3-4.5.4, p. 62, vectors Table 4.2,
  p. 54; the encodings SH-2 only in the SH-1/SH-2/SH-DSP Software Manual REJ09B0171-0500O, 6.1.22 p. 170 and
  6.1.39 p. 216), none of them executed (MACL, r1 and T as they were); the
  control, the same image with the three words made NOPs, takes no exception and ends the same. `cdblock_sh1_isa`:
  the assembler refuses `mul.l` and `dt` under `-isa=sh` and takes them under `-isa=sh2`; a known-bad input (an
  SH-1 `mulu`) fails it. Both need the sh2eb-elf binutils, looked for as the SDK's toolchain file does; without them
  they are not registered and configure says so.
- **Gaps against the native's LLE**, each an issue; none is fixed in this copy yet:
  - **DMA transfers take no cycles** (#469). Measured: an auto-request transfer of 1, 16 or 1024 words, memory to
    memory, in cycle-steal and in burst mode, leaves the board's clock at the same 42 cycles at the loop after it;
    the last word has arrived with TE set. The whole count moves inside the write of DMAOR. The native's SH-2 charges
    its DMAC's bus cycles.
  - **DRAM refresh takes no cycles** (#470): RCR, RTCSR, RTCNT and RTCOR are storage behind their password write,
    nothing counts or refreshes (read in `src/sh7034/sh7034.cpp`; the header says so). The native's SH-2 counts its
    refresh (#229).
  - **The drive's timing is a guess** (its README) (#471): to be read against srg320's captures of the CD block.
  - **What its clock leaves unconfirmed** (#472): the multiplier's states, the MPEG card's access time, the wait of
    an IRQ and of a user break on data, and the exception entry's fetch.
  - What it does count since its last commits: each instruction's states from the pipeline, with its fetch and data
    accesses at the bus state controller's waits for the memory each goes to, and an interrupt's and an exception's
    entry.
  - What the SH7032/SH7034 Hardware Manual (REJ09B0272-0700) asks for them, read for #464 (the issues have it):
    a dual address DMA unit is a read and a write bus cycle at WCR1's states, a single address one a bus cycle at
    WCR2's (9.3.4-9.3.5, pp. 201-208), the bus back to the CPU after each unit in cycle-steal mode and not before
    the end in burst mode (pp. 205-206); a CAS-before-RAS refresh is TRp, TRr and TRc, three states plus RCR's RLW
    waits when WCR1's RW1 is set, each time RTCNT matches RTCOR (8.2.6 p. 119, 8.5.6 pp. 158-159, Figure 8.30).
    `//?` How soon an auto-request DMA starts after DE and DME are set: 9.3.4-9.3.5 don't say.
- **Measured, 05-12-2026:**
  - **Windows** (MSVC 19.50, VS 18 2026 x64, a fresh `build/emu-msvc`): the build passes; ctest passes 64 of 64,
    `cdblock_board` (146 tests, 18858 assertions), `cdblock_sh1_only` and `cdblock_sh1_isa` among them (the six
    tests that need generated case files don't register in a fresh build). The library's warnings at /W3: one C4146
    (`instructions.cpp`, a unary minus on an unsigned, as intended); its `fopen` C4996s are silenced as
    `satdisc_iso`'s are.
  - **Linux** (WSL, GCC 13.3, Ninja): ctest passes 64 of 64, the three `cdblock` tests among them, with no warning
    from the library or its tests under `-Wall -Wextra`.
  - **The ten games** (`build/i117_games_ab.py`, the headless of origin/emu-native-core 9b621fac built from a
    `git archive` against this branch's, BIOS 1.00a (U)/1.01 (J)): 45 of 45 frames the same picture, Daytona's race
    and Sonic R included. Nothing links the board, so no frame could change; the A/B says the build didn't either.
  - **Not measured:** macOS (no machine here). The library is C++20 with no platform code but its export macro
    (`__declspec(dllexport)` only for its own DLL build, `visibility("default")` elsewhere, which Apple's Clang takes
    as GCC does); `cdblock_sh1_isa` and `cdblock_sh1_only` need the sh2eb-elf binutils built there.

### The native runs its CD block on the SH-1 board, beside the high-level one (#465, 06-12-2026)

- **The option**: `chevoz_headless --cdblock-firmware <file>` (and `[cdblock] firmware` in `sdk/tests/emulator.ini`,
  which `framecheck.py` passes on to the native) makes the board from a 64 KB SH-1 firmware image; without it, or
  with a file that can't be read or the library refuses, the high-level CD block, the default. The headless says
  which one runs. The board is `emu/src/cd/cd_board.{h,cpp}` (`CdBoard`), the bus's `cdBoard`, made by
  `machine::build()` from `machine::cdblockFirmware` before the disc is mounted.
- **The host side**: the A-bus CS2 accesses go through the high-level block's decode (`_cdRegister`: A5-A2 pick the
  register, a longword two cycles) to the board: HIRQ is the library's flags (a host write clears the bits written
  0, as the high-level block's), HIRQ's mask this side's (the library has none), CR1-CR4 the SH-1's response latches
  on a read and the host's command on a write, sent whole at CR4's write (the library takes the four words at once:
  `//?` the SH-1 can't see CR1-CR3 before it), the data register and the data port at 25818000H the interface chip's
  FIFO (`CDBLOCK_DEVICE_TIMING`). `//?` An empty FIFO gives 0 and a full one drops the word: the A-bus wait is not
  modelled. The interface chip's other host registers are plain storage (`//?`).
- **The interrupt**: SCU external 0 while (flags & mask), raised at the high-level block's moments: a host write to
  HIRQ or its mask, and after a run in which the SH-1 wrote HIRQ (the library's `CDBLOCK_LOG_HOST_FLAGS` log).
- **Time**: the board runs its share of each scheduler segment (`advancePeripherals`, beside `cdTick`) at
  `CD_BOARD_SH1_HZ`, 20 MHz: the clock the library's drive counts its defaults in. `//?` The CD block's crystal was
  not measured. A run ends at an instruction's end, so the overshoot carries to the next segment; a sleeping SH-1
  skips to its next event. `//?` A host access sees the board as of the segment before: it does not catch it up.
- **The A-bus waits: none charged, as for the high-level block** (#475). srg320's captures (a data port word read
  with AWAIT low inside the strobe, a word write held 1.16 us, a register read 15.5 MCLK on the C-bus) are another
  console's under other A-bus settings; the board's waits follow our own capture under Janus's.
- **The drive**: the library's disc drive at its defaults (a JVC ENR-013A's timing, #471), its tracks from
  `CdReader` (frame address = LBA + 150, control/ADR 41H data, 01H audio, the lead-out after the last sector), its
  sectors from the image through the sector provider as it reads them, so the board's state holds no disc. CD-DA:
  the library's audio sink to `ScspEngine::receiveCdda`, as the high-level block's sectors go. A disc mounted before
  the board's first cycle is the one in it at power on; a change later opens the tray, puts the disc in and closes
  it; `ejectDisc` leaves the tray open (`//?` the native has no lid of its own).
- **SMPC**: CDOFF holds the SH-1 (the host reads the held block's FFFF and its writes are lost, as measured for the
  high-level block, #280); CDON and the reset restart it from its reset vector. No `CD_BOOT_FIELDS` wait on the
  board: how long it takes to come up is its firmware's.
- **The save state** (version 27): whether the CD block is the board, then the board's bytes (`cdblock_state_save`)
  and this side's registers. A state of one CD block does not load into the other, and the library refuses a state
  of another firmware (it names the ROM by its CRC-32).
- **The test** (`cd_host_board`): `emu/tests/cdblock/host_board.s`, assembled with `sh2eb-elf-as -isa=sh` at build
  time, is a test firmware with its own protocol (not the CD block's: #466 is written from `spec/cdblock`): it answers
  a command at CR1-CR4 with the words inverted and HIRQ bit 0, and for 06xx sends the drive command 06 over the link
  (SCI0 on COMREQ's strobes), takes the sector whose header the host gave by DMA channel 0 and hands its 1170 words to
  the host through the FIFO with HIRQ bit 2. Through the native's bus: the answer, HIRQ, the SCU interrupt with the
  mask and not without (the control), sector 20 of a test image byte for byte, the state saved mid-read and loaded
  into another bus ending the read the same, another firmware's board and the high-level block refusing it (the
  control), CDOFF's FFFF and lost command, CDON's restart.
- **Measured**: `cd_host_board`'s 24 checks pass on Windows (MSVC) and Linux (GCC, WSL); with the option off the ten
  games' A/B (`build/i117_games_ab.py`, #464's build against this one, 45 frames) is 45 the same picture, 0 differ.
  Not measured: macOS, and a commercial disc on the board (that needs #466's firmware).

### The SCSP's timers take a TIMx write at their next count, as the console does (#289, 06-12-2026)

- **What the console answered** (`sdk/tests/scsp_timers` 0.1.0, US Model 2, SAROO, photo of its screen): the first
  request of timer A after a TIMA write, 16 writes half a sample apart, came 255.28-255.98 samples after it for TIMA
  00H at TACTL 0, 127.25-128.05 for 80H, 15.37-16.06 for F0H, 1.29-1.96 for FEH; at TACTL 3, 120.47-127.44 for F0H
  and 8.32-15.87 for FEH. Its controls: timer A's period gave 609.393 SH-2 cycles a sample (the clocks give 609.390),
  and 00H and 80H stand 128 samples apart. MCIPD bit 10, polled 5,377 times over 1,024 samples, came 1,024 times.
- **So p. 94's "Counting begins immediately" is one count early**: the request comes (255 - TIMx) counts after the
  first count that follows the write, never sooner, and the write doesn't restart the prescaler (TACTL 3's spread
  is a whole 8 samples). The native takes the write as a reload its next count loads, as htmlsaturn and the native
  did before b6de3b72 (`SystemBus::scspWrite`, `scspTick`; STATE_VERSION 27); `emu/tests/scsp/timers.cpp`'s
  `tmr_period_p93` checks the console's window, (255 - TIMx) * 2^t + 1 to (256 - TIMx) * 2^t samples, and fails with
  the count set at the write. A count set at the write that requests on passing FFH would give the same requests;
  nothing a program reads tells them apart.
- **Bit 10 every sample** stays as b6de3b72 made it (the console's 1,024), and the 68000 at sample grain with it.
  The SH-2 still saw the chip once a segment: the disc counted 366 on the native, 1,024 since #515.
- **Sega Rally's countdown** (Championship Plus Netlink Edition, USA; Start three times, C at SELECT GAME, phone video
  with sound): one count, 3, 2, 1, GO!, its beeps 1.115, 1.085 and 1.055 s apart on the console, 1.104, 1.103 and
  1.069 on the native (frames 5422, 5488, 5554, 5618 of that input), 3.255 s and 3.276 s from 3 to GO. The doubled
  count htmlsaturn saw in 07-2026 isn't there on either. The native reaches the race since #281's INTBACK fix; before
  it the pad did nothing in Rally or Daytona.

### janus.x checks the program against high work RAM's end (#501, 07-12-2026)

- **The gap:** ld checks a section against a memory region only when the section names one or takes its address
  from it. `janus.x`'s `.text`, `.rodata` and `.data` take `ram` and were checked (a 2 MB `.rodata` stops with
  "will not fit in region `ram'"); `.bss`, at an explicit address after the TLS template (#220), and the
  cache-through partition's sections, at addresses in that partition, were in no region. sh4zam's memory suite
  linked with `.bss` up to 06132840H (#96) and printed nothing: `__sys_init`'s clear wrote past high work RAM.
- **Now:** an ASSERT on `___end`, the end of the program as loaded (the partition is loaded after `.bss`), stops the
  link past high work RAM's end. High work RAM's address and size, 1 MB at 06000000H, are symbols with their source
  (SCU User's Manual, third version, 1.2 "SCU Mapping", figure 1.3, p. 4): a linker script has no macros, and MEMORY
  can name symbols assigned before it. `ram` runs from `___janus_program_start`, 06004000H, to that end, its LENGTH
  computed rather than written as 000FC000H.
- **Not `.bss` in `ram`:** that was the first version, and ld stopped sh4zam's XMTRX disc (#502) naming `.bss` at
  06105A10H, when the layout it kept, the same with the region and without it (both maps), ends `.bss` at 060FAB10H
  and the program at 060FAD7CH. ld checks a region in each of its sizing passes, and an earlier one is larger than
  the last; an ASSERT is read on the last. Which of ld's passes it was is not measured.
- **The check** (`sdk/tests/bss_overflow.py`): a program with a 512 KB `.bss` array links, its `___end` at 060975ECH;
  the same with 1 MB of `.bss`, and with 1 MB of `__uncached` data, stops with the ASSERT's message. The control
  links the two with `janus.x` as it was before (the ASSERT undone by text replacement, found exactly once), and nm
  shows them past the end: `___bss_end` 06117380H, and `___end` 061175ECH with `.bss` ending at 06017380H.
  `program_specs.py`'s moved script now moves `___janus_program_start`.
- **Measured, 07-12-2026, Windows** (Ninja, Release): `bss_overflow.py` passes on this change alone and with #502 on
  top. With #502 on top, `program_specs.py` passes against an installed SDK, and hello, pong and music's `.bin` are
  byte-identical to 977c661d's; on this change alone neither was run. **Not measured:** Linux and macOS.

### Code and data in low work RAM: a second file and its loader (#502, 07-12-2026)

- **One file, one RAM:** the IP.BIN's loader reads the first read file into high work RAM from 06004000H, so a
  program larger than about 1 MB needs a second file. The build writes what goes to low work RAM (00200000H, 1 MB,
  SCU User's Manual, figure 1.3, p. 4) as `LWRAM.BIN`, which `saturn_add_disc` puts in the disc's root; libjanus's
  loader (`kernel/mm/lwram_image.c`, a constructor of priority 100) finds it with `cdfs_path_find`, reads it with
  `cd_block_sectors_read`, which writes exactly the bytes asked for, zeroes `.lwram.bss` and purges the cache. A
  missing file or one of another size stops on the assert screen. `lwram_malloc`'s heap starts after the sections.
- **Two ways in:** sections `janus.x` places there by name (`.lwram.text.*`, `.lwram.rodata.*`, `.lwram.data.*`,
  `.lwram.bss.*`, with `LOW_WORK_RAM`), and `LOW_WORK_RAM_SECTIONS`, ld's input section patterns: Janus compiles
  with `-ffunction-sections -fdata-sections`, and the names survive LTO (`.text.<name>` in the map), so a library's
  code goes there unchanged. `janus.x` stops a link with sections there and no loader, and one whose stack in low
  work RAM is over them.
- **The patterns go in a copy of janus.x, not an INSERT script:** ld gives an input section to the first pattern
  that names it, in the script's order, so the patterns must come before `.text`'s. An INSERT script after
  `janus.x` (the link spec's -T is always first on ld's line, and a -T gcc is given comes after it) fails with
  "not found for insert": INSERT moves every statement parsed before it, `janus.x`'s too. Before `janus.x` it
  would name the `lwram` region before MEMORY declares it (ld warns of a redeclaration). So `saturn.cmake` writes
  the stage's `janus.x` with the patterns in its empty `.lwram.sections`, the first section, and links with it as
  `LINKER_SCRIPT` links (07-12-2026, each tried on ld 2.44).
- **DEFINED is false of a --defsym:** the stack check first said `DEFINED (___master_stack_end) ? ... : 1`, and a
  stack over the sections linked. A --defsym comes after the script on ld's line and DEFINED is true only of what
  is defined before it; every program defines the four stack symbols (#235), so the check reads them directly.
- **The check** (`sdk/tests/lwram_sections.py`): a disc with a function, read-only data, data and zeroed data
  placed in the source and a function and a table placed by name. nm puts all six in low work RAM below
  `___lwram_end` 0020046CH, `LWRAM.BIN` is 108 bytes, `___lwram_image_end` - 00200000H, and on the native the
  disc's 13 checks pass. The control, the same program with nothing placed, has the six in high work RAM, no
  `LWRAM.BIN`, and fails the 8 checks of where things are and what the loader wrote (the 5 others pass). The
  disc with no loader and the one with its stack over the sections don't link, `janus.x` saying why.
- **sh4zam's XMTRX suite runs** (#96): its disc was 183,120 bytes past high work RAM. With the functions and tables
  whose names hold `xmtrx` in low work RAM (241,740 bytes of code, 21,463 of tables) it linked and stopped at its
  first case, libGimbal's allocator failing: malloc's heap, from the program's end to 06100000H, had 21,124 bytes,
  where the six discs that ran had 217,876 to 316,724. libstdc++'s ryu tables (`std::to_chars` for floats,
  137,623 bytes) go there too, which leaves 138,308; the section is 379,484 bytes, and the master's stack, 640 KB,
  ends at 00260000H above it. How much heap the suite needs, and how deep the stack goes, are not measured.
- **Low work RAM is slower:** its bus is 16 bits wide (#117) and the SCU's DMA doesn't reach it (#110). Whether a
  BIOS call writes there is not known: the cJSON, libGimbal and sh4zam discs ran with a stack over all of it on
  the native, never measured on the console.
- **Measured, 07-12-2026, Windows** (Ninja, Release, the round's `chevoz_headless`, BIOS 1.01a (U)):
  `lwram_sections.py` passes; `sh4zam.py` passes with seven suites (415 cases, the XMTRX disc's 137 as on the host,
  its last line at frame 2700) and the control failing; `lwram.py` and its malloc control, `bss_overflow.py` and
  `program_specs.py` against an installed SDK pass; hello, pong and music's `.bin` are byte-identical to 977c661d's.
  **Not measured:** Linux and macOS; the console; `LOW_WORK_RAM_SECTIONS` from an installed SDK.

### saturn_target_compile: a library's own CMake targets compile as a program's sources (#500, 07-12-2026)

- **The gap:** a library added with `add_subdirectory` (libGimbal, sh4zam, cglm) makes its targets with the
  toolchain alone, without Janus's options, flags, specs, include folders or definitions. `tests/libgimbal` and
  `tests/sh4zam` each wrote the same loop by hand (#95, #96), in three forms: linking `saturn_program` with the plain
  signature (libGimbal's CMake links its libraries with it), with the keyword one (sh4zam's), and, for cglm, which
  installs and exports its target, taking `saturn_program`'s properties, since the export would need
  `saturn_program` in it.
- **Now** `saturn_target_compile(<target>...)` in `saturn.cmake` gives every target the third form, which serves all
  three: `_saturn_program`'s compile for a program with no SPECS (SATURN_PROGRAM_COMPILE_OPTIONS,
  SATURN_PROGRAM_JANUS_FLAGS, `-B` the stage, `janus.specs`, `janus-assert.specs`), `saturn_program`'s include folders
  (its system ones as system) and definitions as PRIVATE properties, and `add_dependencies` on it. A program's log
  threshold is not given: a library's log lines take `<sys/log.h>`'s default. A name that is no target, and an
  INTERFACE library, stop the configure.
- **What changed in the compiles** (`ninja -t compdb` of both projects, configured before and after, the build
  folder and libGimbal's build time taken out): of 306 objects of `tests/libgimbal` 174 have the same command and
  132 the same flags in another order; of 361 of `tests/sh4zam`, 235 the same, 80 another order, and cglm's 46 take
  the stage's `include` with `-isystem` where they had `-I`. The order: the stage's `include/janus` now comes before
  tinycthread's `source`, which libGimbal's objects get from linking tinycthread; the two folders have no file name
  in common, so no `#include` finds another file.
- **Measured, 07-12-2026, Windows** (Ninja, Release, the round's `chevoz_headless`, BIOS 1.01a (U)): `libgimbal.py`
  passes (13 discs, 1121 cases as on the host, the control stopping in GblHashTestSuite, the registry's 55 blocks
  and 15,244 bytes as before); `sh4zam.py` passes (7 discs, 415 cases, the control failing). **Not measured:** Linux
  and macOS.

### libsgl's scroll module whole but slScrAutoDisp; nothing past 11FH; the VDP2's rules in Janus (#521, 07-12-2026)

- **Past 11FH libsgl writes nothing** (Sebas, 06-12-2026). slBMPalette, slColRate, slPriority and slZoomMode take a
  number that names a byte of SGL's copy of the registers, and #380 swept numbers past its last byte (11FH) and
  before its first: SGL writes there, into whatever its own memory holds next. libsgl's copy is its own object and
  what follows it isn't SGL's, so a number outside 000H-11FH is dropped (`scroll.c`, `_sgl_byte_or`); the ones
  inside follow each section's rule. `sgl_registers.py` puts 200H bytes of guard words on each side of the copy on
  the PC (`sgl_internal.h`, `SGL_HOST_GUARD_WORDS`) and checks them after every state; its control removes the bound
  and fails in all four functions.
- **The VDP2's own rules are Janus's, SGL's are libsgl's** (#484): where a field is, how an address becomes a bank,
  a page number, a coefficient's number, KTAOS and KAst, the rotation parameter table's layout and the coefficient
  word's bits go in `libjanus/scu/bus/b/vdp/vdp2/fields.h` (staged as `<vdp2/fields.h>`), each with its page and
  table of ST-058-R2, pure inline functions with no state. `scroll.c` keeps what is SGL's: which bits it ORs past a
  field, which byte a number names, its copy of the two rotation tables and the V-blank that takes them to VRAM.
- **The rotation tables are SGL's copy, taken to VRAM every V-blank-in** (scroll.md, slRparaInitSet): slInitSystem
  starts the copy from the 0xE0 bytes it leaves at 0x25E3FF00 (`system.c`), slRparaInitSet, slScrMatSet and
  slKtableRA/RB change it, and the V-blank-in writes both tables' 60H bytes where RPTA points. Nothing reaches VRAM
  during those calls; slMakeKtable alone writes VRAM during the call.
- **slColOffsetBUse follows #380, not its round 2.** Round 2 has CLOFEN as the argument alone (1, 0 and 2 give 0001,
  0000 and 0002); #380's 153 lines, from CLOFEN and CLOFSL at FFFF, 0000 and 5A5A, OR the argument into both and keep
  every other bit. #380 is chosen: the later sweep, on a named build, from nine starting pairs, forward and reversed,
  and round 2's "When" (18 of 18 during the call) is contradicted by #380's (none of 408) too, as slPlaneNbg0's is.
  `sgl_registers.py` sets round 2 aside (`SET_ASIDE`) with that reason and runs #380's sweep; why round 2 saw CLOFEN
  replaced is the spec side's to find.
- **What stays `//?`**: slScrScale with a scale of -1 (80000000, as spec/ leaves it, #519); slScrMatSet when
  W |x| + H |y| passes 2^31 (the one record case is checked without KAst, dKAst and dKAx: SGL's values there aren't
  the rule's and the 32-bit sum here doesn't give them); slScrMatConv in the cases where libsgl's slInversMatrix
  isn't SGL's (#256: 3 of records/slScrMatSet.txt's 240 checked, 237 counted as not reached); slScrAutoDisp, whose
  rule for the cycle patterns isn't derived (#522, `LEFT`).

### The SH-2s see the SCSP at sample grain: their segments end at every sample (#515, 07-12-2026)

- **What was wrong**: the scheduler's segment runs to the next event (a line, 1,708 cycles at NTSC 320), and the
  chip stepped the segment's 2-3 samples after both SH-2s had run it. A master polling MCIPD and clearing bit 10
  through MCIRE ("one interrupt each sample", ST-077-R2 p. 98, Table 4.38) counted one edge a segment:
  `sdk/tests/scsp_timers` 0.1.0 read 365 over 1,024 samples on the round's base (977c661d; the issue's 366), where
  the console reads 1,024 (#289's run, 06-12-2026). #289 had brought the 68000 to sample grain (`scspRun`).
- **The choice: the segment ends at the chip's next sample too** (`runFrame`, `cyclesToNextSample`, 609.39 SH-2
  cycles a sample at 26.8741 MHz over 44.1 kHz). Both SH-2s run their share between two samples and the chip,
  the 68000, the CD and the SMPC step at the same cuts. The other way, bringing the chip up to an SH-2's cycle when
  it reads or writes it, was not taken: the master runs its segment before the slave, so a chip brought up to the
  master's cycle stands in the slave's future, and its catch-up has to run the 68000 too (they share sound RAM and
  the registers); and the SCSP's requests to the SCU (Sound Request) would still land at segment grain. The cut is
  the LLE one; its cost is below.
- **A second cause the cut exposed: the idle loop's proof spanned the cut.** `stepsBlock` cleared `idle` at each
  segment but kept the loop's snapshot, so the pass that straddled the cut, whose read came before the chip's
  sample, matched the snapshot and proved the loop idle; the CPU then jumped the whole segment without reading
  again. With sample cuts the master missed 8 of 7,371 bit 10 edges, each where an event cut a segment a cycle before
  a sample. The snapshot is dropped at every segment (`idleBackPC = -1`), so only a pass made inside the segment
  proves the loop idle. Before the cut the same latch let a spin on memory another chip changed at the segment's
  end skip one more segment.
- **Measured** (Windows, the native at this commit against r10-base's exe):
  - `scsp_timers` 0.1.0: bit 10 **1,024** over 1,024 samples (base 365, console 1,024), 15,352 polls. First
    request after the TIMA write, samples, native after / base / console: TACTL 0 00H 255.46-255.99 /
    253.68-258.02 / 255.28-255.98; 80H 127.45-128.00 / 126.24-128.90 / 127.25-128.05; F0H 15.46-16.02 /
    14.12-16.80 / 15.37-16.06; FEH 1.46-2.00 / 0.16-2.73 / 1.29-1.96; TACTL 3 F0H 120.47-127.46 / 119.65-125.76 /
    120.47-127.44; FEH 8.49-15.92 / 8.99-16.87 / 8.32-15.87: every case within a sample of the console's. The
    control, timer A's period: 609.389 cycles a sample (base 609.229, the clocks 609.390, the console 609.393).
  - `emu/tests/machine/scsp_sample_grain`: an SH-2 program polling MCIPD counts 7,371 edges in 7,371 samples over
    ten fields; its control, `scspSampleGrain` false (the segments cut at the events only), 2,630 (one a line).
    With the idle snapshot kept across the cut it counts 7,363.
  - The ten games (`build/i117_games_ab.py`, `--jobs 1`, before = r10-base's exe): 31 frames the same, 14 changed,
    every one a coherent picture of its scene at another moment: Daytona USA 1800-3600 (the title and the attract a
    few frames apart) and its race at 9000 (the same stretch, the countdown at 21 for 20), Sega Rally 1800-3600,
    Virtua Cop 1800 and 2700, Virtua Fighter 2 1800-3600, X-Men vs. Street Fighter 2700 and 3600 (other scenes of the
    attract; #322's missing tiles at 3560-3640 are not in either frame). Daytona CCE, Touring Car, Sonic 3D, SF
    Alpha, X-Men and Sonic R are the same at every frame. Per-frame hashes, the cut alone and the idle snapshot alone
    against the base: in every changed game the first frame that moves is the cut's (Rally 1256, a fade one step
    apart; Virtua Cop 865; X-Men vs. SF 1000; VF2 1088; Daytona 1733, the title against black; its race 1733), and
    every changed frame of the A/B comes after it. The idle snapshot alone moves nothing in Rally, Daytona's attract
    or Virtua Cop up to their frames, and moves VF2 at 1744, X-Men vs. SF at 2471-2539 and Daytona's race at
    1889-1891: the latch skipped a segment there before the cut. Which timing is the console's isn't measured.
  - The cost per frame, the process's CPU time (user + kernel; wall time moved up to 70% with the other sessions'
    load), 1,800 frames, four reps with the order rotated, the median of the reps' differences: SF Alpha +0.31 ms
    (+2.7%, slower in 3 of 4), Daytona USA +0.21 ms (+2.6%, 3 of 4), Sega Rally +0.06 ms (+0.5%, 3 of 4), Virtua
    Fighter 2 nothing measurable (1 of 4). The SH-2s run about three times as many segments (a field's 263 lines
    and 735 samples), and an idle loop is proved again in each.
- **`sdk/tests/song.py` read the ticks' phase from the key ons and offs alone, and #515 moved them a sample** (the
  round's joint run, 07-12-2026). song_play failed on this commit, and on the join of it with #520, with track 5's
  pitch change at driver tick 1396 "one sample before its tick" (sample 357,375 from the first tick); base and #520
  alone passed. A probe of timer A's request (the sample a write right after it is stamped with, the same as
  `--scsp-keys`'s) on the same disc: at sample grain that change came **1 sample after** the request, inside its
  tick, and the earliest key on or off 2 samples after; at segment grain 2 and 1. The 68000 never wrote before the
  request: `tick_phase` put the tick at the earliest key on or off, and a key on's line comes three register writes
  after a lone pitch change's would (the driver's slot_key_on: TL, OCT/FNS, DISDL/DIPAN, then the control word). The
  phase is now read from every line the driver writes at a tick, the sets (#203) too, never the ends the chip makes
  on its own (#208); the window stays a tick. song.py passes on this commit, the join, base and #520, every control
  failing as it must (the same twelve as on base).
- **`sdk/tests/sound_replay.py`'s stream window took the 68000 to see the two commands at once** (the joint run,
  07-12-2026). replay_stream_control's never played slot sounded from output 532,432, past the window of 6 frames
  after its key on's frame (526,995-532,140); base and #520 alone passed. A probe of the 68000's reads of the queue's
  HEAD (sound RAM $408, scsp/sound.h) on that disc: at segment grain, as base, it read HEAD 2 then 4, both commands at
  once; at sample grain it read 3 at output 529,268, between the SH-2's two commands, executed the replayed slot's
  PLAY (key on 530,303), made a pass of its loop's services, and read 4 only at 531,397 (530,382 in the driver's
  build). In the control that pass refills a block of the replayed slot's ring, its stale CA saying the slot is in
  the other block, so the never played slot's key on came 2,129 outputs after the replayed one's (1,115 in the
  driver's build, 1,036 on base). The 68000 runs beside the SH-2 on the console and the queue is published entry by
  entry, so reading HEAD between the two is the console's to do too; the window is now 7 frames for the stream, a
  frame for that pass's block (the feed's 4 unchanged). sound_replay passes on this branch, the join, base and #520,
  both controls' replayed slots losing their start as they must.

### The division unit flags every quotient outside signed 32 bits (#519, 07-12-2026)

- **The rule** (SH7604 hardware manual 10.3.3, p. 293): a division overflows when its quotient is outside signed 32
  bits, when the divisor is 0, and when two negative numbers give the maximum quotient with a negative remainder. OVF
  is set and, with OVFIE, the interrupt held. With OVFIE at 0 DVDNTL takes H'7FFFFFFF to the plus side and H'80000000
  to the minus side; DVDNTH, and DVDNTL with OVFIE at 1, hold the operation's result "until overflow generation is
  detected" (table 10.2, p. 294), which the manual doesn't give.
- **The cause**: `Sh2::divide64` flagged the minus side only below -2^32 (`(q >> 32) < -1`), so the quotients from
  -2^31-1 down to -2^32 came back as their low 32 bits with OVF at 0: 2^32 / -1 gave 0, slScrScale's scale of -1
  (`spec/sgl/scroll.md`, #380). Two more gaps came out of the same reading: the manual's two negatives were never
  flagged, and -2^63 / -1 (64/32) and H'80000000 / -1 (32/32) went to the host's division, which traps on them
  (STATUS_INTEGER_OVERFLOW, 0xC0000095): a program that divides them kills the emulator.
- **Now**: all of them set OVF. DVDNTL takes the side's value where table 10.2 states it (OVFIE at 0). Where it doesn't
  (DVDNTH everywhere, DVDNTL with OVFIE at 1) the registers stay what the native gave before, each a `//?` naming the
  console probe; the two traps take the plus side's values the other overflows already used.
- **The console probe**: `sdk/tests/sh2_divu` (15 divisions, OVF and DVDNTL judged against the manual, DVDNTH and
  DVDNT shown; `sdk/README.md` has the steps). On the native after #519: green, 15 of 15, SUM 025B1EED; its control,
  `sh2_divu_control` (the rule before #519), red. On the round's base exe the disc gets rows 04-07 wrong and the
  process dies at row 11, -2^63 / -1.
- **Measured**: `emu/tests/sh2/divu.cpp` (ctest `sh2_divu`, 48 checks) passes; with the old condition put back it
  fails the 17 checks of #519's range and the two negatives, and without the two guards it dies with 0xC0000095.
  `sh2_differential` passes, and ctest is 63 of 63 (of the six case files only sh2-differential.txt copied). The ten
  games' A/B (`build/i117_games_ab.py`, the round's base exe against this one): 45 the same picture, 0 differ. Not
  measured: the result registers on the console (the disc is on #439's list), Linux and macOS (the round's join).

### A level-2 DMA into sound RAM takes the console's time (#520, 07-12-2026)

- **What the console measured** (`spec/sgl/records/pcm_console.txt`, Saturn with SAROO, 06-12-2026): level 2, direct,
  from work RAM-H into sound RAM (D2W 05A7F000H, D2AD 101H, D2MD 7, IMS only bit 9, SR I=5), the master counting adds
  from its cache from the D2EN write to the end interrupt: 45-47 for 1 or 2 bytes, 53-62 for 4, 70-74 for 6, 77-85
  for 8, 134-142 for 16, 455-471 for 64, and 512 adds and L711-L720 rounds of a 6-instruction loop for 1024. The
  native gave 0, 0, 1, 1, 2, 5, 29 and 509 (#329's write a cycle, no start).
- **The cause**: a write into sound RAM waits for the SCSP. It holds the ready signal until its internal processing
  ends (ST-077-R2 3.1, caution (2), p. 18), a sound memory access among 128 memory cycles a sample that the sound
  generator, the DSP, the refresh and the SCSP's DMA come before (3.2, Figure 3.2, pp. 19-20). The manuals give no
  cycles, so the figures are fitted: `SCU_DMA_SOUND_START_CYCLES` 34 and `SCU_DMA_SOUND_WRITE_HUNDREDTHS` 1347
  (`system_bus.cpp`), for this transfer alone, on 1 to 64 bytes only, with the console disc's own code (the spec
  side gave its loop and the order before D2EN; the test puts the loop 4 bytes into a cache line, as it was).
  Every straight line that puts those sizes in the console's ranges on the native has a start of 34 or 35 and a
  write of 13.19 to 13.49 cycles; 34 and 13.47 sit nearest the middles.
- **1024 bytes don't fit at the manual's minimum, a `//?`**: the pair puts them at 6930 cycles from D2EN. The
  console's loop (MOV.L of the flag, TST, BF, ADD, CMP/HS, BF) is 8 states a round at least (SH7604 tables
  2.12-2.16, pp. 33-39), so its 512 adds and L711-L720 are 6200-6272 cycles, and the native, which runs the loop in
  8 there, counts L802: 656-728 cycles (some 11%) long. At 9 states a round the console's count is 6911-6992 and
  the model is inside. Note 2 under the tables (p. 32) adds states for TST using the register just loaded and for a
  data read contending with a fetch, without a number: that extra is the difference, not measured, and the pair is
  not moved for it. The test checks only the side the manual bounds (no fewer than L711) and prints the distance.
- **Left at the best case, `//?`**: the other levels, indirect transfers, other sources (A-bus), the other B-bus
  chips and work RAM-H as destination (#286's 64 bytes to VDP2 VRAM took 31 FRT ticks there, not fitted), the
  SCSP's slots, DSP and 68000 taking memory cycles, the SCSP's memory-cycle phase (the console's spread of a few
  adds), and the SH-2 clock the probe ran at.
- **Measured** (Windows, MSVC, over r10-base 977c661d): `emu/tests/scu/dma_sound_count.cpp` runs the console's count
  on the native (ROM program, no Sega code): 45, 45, 58, 72, 85, 139 and 463 adds from 1 to 64 bytes, both sources,
  three runs each, all in range; 1024 L802; and the two controls as on the console (masked: no interrupt, IST bit 9
  set; D2EN 0: none). With the best case put back it fails every size (0, 0, 1, 2, 3, 6, 30 adds; 1024 under 512). `sdk/tests/pcm_dma_end` (Janus only) copies a
  16384-byte mono 16-bit sound in SGL's pattern (spec/sgl/sound.md), its last piece 2 bytes awaited after D2EN:
  green at frame 1200 on the new native, stopped (blue) on r10-base's. ctest 68 of 68. The ten test games at 900,
  1800, 2700 and 3600 and Daytona's race: 45 of 45 frames the same as r10-base's (whether any of them makes such a
  transfer wasn't counted). Not run: Linux and macOS, and the console with the native's figures.

### A pad keeps its own previous bytes: behind a multitap, per connector (#467, 08-12-2026)

- **The rule** (ST-169-R1 figure 3.14 and table 3.7, pp.67-68; figures 3.19 and 3.20, p.73; table 3.17, p.82): a
  multitap's port status gives its connectors, and each connector's SATURN peripheral ID and data follow in connector
  order, FFH for an empty one. A pad button is 0 when pushed and 1 when released (tables 3.10, 3.11 and 3.13,
  pp.76-79). So a pad's previous bytes are the ones its connector had the INTBACK before; a connector that was empty
  then had no button pushed.
- **The cause**: `smpc_peripheral_process` freed every peripheral behind a multitap and allocated them again from the
  memb pool at each INTBACK, and `_peripheral_update` took the block's old bytes as the previous ones. The pool doesn't
  give a connector its block back: with a SEGA Tap of four pads delivered twice, connector 1 read connector 4's bytes
  (held 0x8000, released 0x0800 for its own Right and B). A pad straight on the port kept its block, but took the
  bytes of whatever was there last, even across frames with nothing on the port: plugged in again, it held what it held
  when pulled out.
- **Now**: each port has one peripheral per connector (six), allocated once by `smpc_peripheral_init` from the same
  pool (fourteen blocks, the sizes it always had); the port's list is rebuilt each INTBACK with the connected ones, in
  connector order. A peripheral that had no bytes of its own the INTBACK before (nothing there, a device the SMPC
  didn't know, a connector past a smaller multitap's last, or a multitap's own entry) gets its two button bytes
  released (FFH) and its other bytes as this INTBACK's: held and released read only the button bytes, and the other
  bytes have no earlier reading. Applied to the port's own peripheral too, by the same rule.
- **Measured**: `sdk/tests/smpc` 0.3.0 (host, MSVC and MinGW gcc), 22 of 22. Three new checks: three frames to a SEGA
  Tap whose four connectors change buttons, lose and get back a pad (`getters_tap_frames_own_previous`); a 6P pad on
  connector 5 after a SEGA Tap (`getters_sixp_connector_past_a_tap`); a pad plugged in again on the port
  (`getters_digital_plugged_again`); and `getters_tap_entry` checks connector 1's held again. Controls, the same test
  with `-DSMPC_DIR` at another parser: bb545e51's fails those four (8 failed checks), connector 1 with connector 4's
  bytes in every frame; this parser without the "none" rule fails the same four, only where a pad had nothing before
  it (6 checks), and passes frame B; this parser without emptying the connectors past a smaller multitap fails only
  connector 5 after the tap (1 check). libjanus builds for the SH-2 with no new warning. Not measured: a multitap on
  the console, Linux and macOS (the round's join).
### The SCU DSP multiplies signed, and its DMA to the bus steps by one rule (#489, #490, 08-12-2026)

- **The multiplier (#489):** RX and RY are 32-bit two's complement. The native declared them `uint32_t`, so -3 x 5
  gave 4FFFFFFF1H in P. Our copy of the SCU manual has no even pages and so no sentence on the multiplier's sign;
  every load into RX is signed (MOV SImm,[d] puts bit 7 in D31-7, p. 117; MVI's Imm is signed 25-bit data, p. 120)
  and the product goes to PH:PL, 48 bits, PH extended from PL by sign (Figure 4.1, p. 75; MOV [s],P, p. 107). Jo
  Engine's benchmark checks the DSP's dot products against the CPU's signed ones. `//?` The console (#439).
- **AD2 cuts its sum to 48 bits before Z** (p. 97: the result is [ACH][ACL] + [PH][PL], Z "1 when operation result
  is 0"). AC and P hold values sign-extended past bit 47 (MOV [s],A, MOV [s],P, the signed product) or cut at bit
  47 (the other ALU results); -15 cut and 15 gave 1000000000000H and Z 0.
- **The DMA from data RAM to the bus (#490): one rule for both counts.** The immediate count's page (p. 133) and the
  count from data RAM's (p. 135) give one text: the A-bus 32 bits a write, add 0 and 1; the B-bus 16 bits a write,
  splitting the 32bit value into two halves written at 16X intervals (0-64). The add field's bits are the SCU's DMA
  write add value (Table 3.3, p. 43: 001B 2 bytes up to 111B 128), whose restrictions per area "apply also to the
  DMA instruction of DSP" (the bulletin, item 18: work RAM-H 010B; A-bus areas 1-3 010B, area 4 000B and 010B;
  VDP1, VDP2, SCSP all). The native stepped WA0 by add / 2 long words with the immediate count (add 1 by one) and by
  add with the count from data RAM, so Jo's benchmark (add 2 into work RAM-H, count from data RAM) wrote every other
  long word past its array and took an address error near frame 695. Now:
  - **B-bus:** each long word is two 16-bit writes, the high half first, each 2 x add bytes after the last; WA0
    moves by add. The native wrote one 32-bit word there, its halves 2 bytes apart whatever the add.
  - **Work RAM-H and the A-bus**, a 32-bit write: 010B (add 2) moves one long word, the value p. 43 and item 18 give
    work RAM-H. `//?` The values they don't allow there keep the immediate form's step (add 1 one long word, add 2n
    n); the SCU's own DMA (`system_bus.cpp`) moves one long word for any of them. The console decides.
  - **Not changed:** the DMA from the bus to data RAM (both counts already one rule, htmlsaturn's); a proposed
    issue checks it against the bulletin's items 16 and 27.
- **htmlsaturn's case file** (`scu_dsp_dma`, #63) has the old step for the count from data RAM at add 2: its four
  cases (DMA04 and DMA08, A-bus and work RAM-H) are left out by name, and the test fails if the list goes stale.
- **Measured** (Windows, MSVC, Release, over r11-base bb545e51): `emu/tests/scu/mul_sign.cpp` 9 of 9, its controls
  (RX/RY `uint32_t` again: 5 fail; AD2 uncut: 1 fails); `emu/tests/scu/dma_step.cpp` 16 of 16 (four forms x work
  RAM-H at 010B and the B-bus at add 1, 2, 4), its control (the count from data RAM stepping by add with 32-bit
  writes again: 8 fail). ctest 72 of 72; a clean build has no C4099 (#450). Jo's "demo - benchmark" (sdk-r9-join's
  disc, Jo 0887e82e), 1800 frames, US BIOS: r11-base's native stops on an address error at PC 06015C28; with both
  fixes "copy errors 0 0 0  dsp errors 0"; with the multiplier unsigned again "dsp errors 1308"; with the old step
  again the address error. The ten test games at 900, 1800, 2700 and 3600 and Daytona's race against r11-base's
  native: 42 of 45 frames the same; Sonic R's 1800, 2700 and 3600 differ, its title's 3D "SONIC R" logo now drawn
  (before: "SONIC" missing and the R torn). The multiplier alone explains them: with RX/RY unsigned again the 1800
  frame is r11-base's byte for byte, with the old DMA step or the uncut AD2 put back it is the new one. Its attract
  demo at 6000 (#483's frame) shows another scene; #483's columns are on both. Not run: Linux and macOS, the console.

### The recompiler out of the Saturn is pseudo-automatic, on its own runtime (Recompilation, 07-12-2026)

- **What it is for** (Sebas, 07-12-2026, after reading ctrnative, `research.md`): a "pseudo-automatic recompiler"
  for fast ports. The tool translates a game and ports what it can alone; what it can't is done per game by
  measurement, and how much per-game work a port took (its lines, its time) is the measure of "fast".
- **The port doesn't run on chevoz's machine.** It replaces 17-11-2026's "only the SH-2 is translated and the rest
  of the machine is `emu/`'s core" and #55 (closed, not planned). The port has a native runtime of its own (#528):
  native memory, both SH-2s, the hardware the game still touches answered by the runtime, a fallback interpreter
  for the code the map misses. What isn't native yet is counted, never hidden.
- **chevoz is a reference, not a part.** Whoever ports a game chooses what it is measured against: chevoz through
  its MCP (#11), the console (a SAROO disc and a capture), or none (played). The recompiler's own MCP (#529)
  runs the port and serves the counters and the A/B; the porting skill (#530) is the method an agent follows
  with it. Every report names its reference: the project's rule that the hardware is the source of truth holds
  through the reference, and a port compared only with its own earlier frames keeps its bugs (ctrnative's
  regression suite is that).
- **What follows for the issues:**
  - **#56:** the translator emits C of its own, not chevoz's handlers around `step()` (26-11-2026's entry). #53
    set that road aside as a second model of the SH-2; it stays checked because chevoz's interpreter is still the
    reference of every translator test (the 6,770 oracle cases, every opcode, the sequences), as a separate
    program, never linked into the port. Literal pools are still read at run time (Sonic 3D, #54).
  - **#59:** SGL recognized by signature and replaced natively is the main road of the automatic part, no longer
    the optional layer of improvements: each replaced function is hardware access the game's code no longer makes,
    with no per-game code. Its clean-room question (whether a signature may enter the repo) now blocks it.
  - **#57:** the user's discs are translated on the user's machine, in the background, cached by the disc's hash,
    as ctrnative does.
  - **#54:** the code map is what makes a port automatic; its probe also counts the waits each CPU spins on, which
    the runtime has to answer by event.
- **Open** (`//?` in #528, #56 and #57): how the two SH-2s are scheduled without a cycle count and the handshakes
  still hold (htmlsaturn's first lesson: lower CMOK → write → wait for CMOK); sound (the 68000 driver translated,
  or the SCSP and its 68000 emulated); the BIOS calls answered without running the BIOS; which compiler the user's
  machine needs; and `recomp/`'s license, GPL v2 or later today because sh2c's blocks call chevoz's handlers: once
  #56 emits its own C nothing of chevoz is in the port, and the license is Sebas's call.
- **Into the Saturn (#61, #62) doesn't change:** a game recompiled to the Saturn is checked in chevoz, which is the
  machine it targets.
- **A program's CD files keep their names and bytes through `rebrand.py`, and so do the literals that name them**
  (08-12-2026, #495). The cause: "yaul" has 4 characters and "janus" 5, so libyaul-examples' scsp-adpcm
  `cd/yaul_p10.adp` became `janus_p10.adp`, 9 characters, and ISO 9660 level 1 (ECMA-119, 10.1: 8.3) cut it to
  `JANUS_P1.ADP`, which `janus_p1.adp` already is. The files a program's disc holds are its data, not libyaul's
  name: the files in a `cd/` folder beside a `Makefile` (where libyaul's `build.post.iso-cue.mk` takes them) are
  copied as they are, only the folders above them renamed, and a string literal that names one of them (also with a
  folder or a `;1` before or after it, and a printf pattern such as `"YAUL_P%i.ADP"`) keeps "yaul". A `cd/` with no
  `Makefile` beside it (libyaul's `kernel/fs/cd`) is renamed as before. Measured: rebrand.py on libyaul 6012f79
  gives byte for byte the tree it gave before; on libyaul-examples only scsp-adpcm's 22 `.adp` names and its 3
  literals change. `sdk/tests/rebrand_cd.py` passes its 9 checks, and its control (bb545e51's rebrand.py) fails 6.
  The disc examples.py builds for scsp-adpcm at upstream's develop holds `YAUL_P1.ADP;1` to `YAUL_P22.ADP;1`.
- **libyaul's 19 commits after 6012f79 (to 06cd7d07), each applied, rewritten or noted** (08-12-2026, #496). Each
  rebranded with `rebrand.py` and diffed against the commit before it (`sdk/janus/README.md`'s method).
  - **Applied:** the four gamemath fixes, `fix16_overflow_add` and `_sub` testing the sum's sign and not the
    pointer's (97403f46), `fix16_lerp8`'s weight (7f7712a4), `fix16_high_mul`'s high word in 32 bits (6f49abf9),
    `fix16_atan2` past multiples of 45 degrees (a86fc8d7); the CD block's Seek Disc stop and pause (b3e3c0a2),
    Get Session Info's session number (b0f8a892) and Get Hardware Info's word and declaration (8039f827); `make-iso`
    (971dca00) and `build.pre.mk` (06cd7d07). **Rewritten as Janus's own:** the public SCSP API (7895ade4,
    `scsp_init`, `scsp/map.h`, `scsp/slot.h`, the control functions), with upstream's names so a program written for
    it builds. **Already in Janus:** 3a36565d, 8c0ee85d, 2c55a68a, 8d1e5401, fc6f14be, 45304dcb, 0e0e4e8e, and
    ff7978e9's cdefs part. **Noted, not taken:** ff7978e9's `peripheral.h` semicolons and 7fe2c740's
    `smpc_peripheral.c` (Janus rewrote both in #36; the unconnected port's byte is already consumed), and
    7895ade4's comment in `smc.h`.
  - **`scsp_init()` stops the 68000 with SNDOFF and no wait after it.** Upstream spins 500,000 times after the
    command, a time nobody measured. ST-169-R1 p. 26 gives SNDOFF at least 30 us and its longest as "XXX", and
    `smpc_smc_sndoff_call()` returns once SF reads 0, the command's end. `//?` whether the 68000 can still write
    after that; `scsp_sound_init()` writes sound memory right after the same call and plays on the console (#106).
  - **The SCSP API's bits are the native's, its offsets the manual's.** ST-077-R2's figures (p. 24 the map, p. 25 a
    slot's words, p. 28-29 the common control register) name every register and offset, but our copy's text loses
    their bit columns, as `sdk/sound/slot.h` found: a field's bits are those upstream gives and the native reads
    (`scsp.cpp`, `system_bus.cpp`), each macro naming its page. The structures' offsets are checked by
    `static_assert`.
  - **The CD block's commands are in no manual of our set:** upstream's three fixes agree with what the native's
    Seek Disc (0 stops, 0xFFFFFF pauses, bit 23 a FAD) and Get Session Info (the session in CR1's low byte) read,
    each marked `//?`.
  - **Measured:** `sdk/tests/fix16_upstream_fixes.py` on the native (r11-base's `chevoz_headless`, BIOS 1.01a U):
    78 of 78; its control (bb545e51's sdk) fails 57 (add 5, sub 4, lerp8 31, high_mul 5, atan2 12), as a Python
    model of libyaul's four functions predicted. `scsp_timers` and the four `scsp_envelope` discs are byte-equal
    to bb545e51's (their local interrupt register macros now come from `scsp/map.h`). `fix16_mat33_cxx.py` passes:
    janus.h with the new headers gives no warning under C++20 and C++17 with `-Wsystem-headers`. libjanus builds
    with no warning in the changed files.
  - **libyaul-examples** (`sdk/tests/examples.py`, Windows, Janus installed from this tree): at upstream's develop
    bc6ced0 with the fork's scsp-adpcm patch (5 casts) all 47 build, 2 disabled by upstream; without the patch
    scsp-adpcm fails on its own 5 `-Wint-conversion` errors (the same as libyaul's headers give, 05-12-2026) and
    scsp-tone builds. At 66b648e (#88's commit) 45 build, 2 disabled by upstream (fileserver, scu-timers), as on
    round 9's base.
    scsp-adpcm's own `SCSP_SCIEB` ... `SCSP_MCIRE` (register accessors) redefine `scsp/map.h`'s offsets, a warning
    it gives on libyaul 06cd7d07 too.
  - **Not measured:** Linux, macOS, the console; scsp-tone and scsp-adpcm's sound (they build; nobody listened).

### main gets argc 0 and argv {NULL} (#499, 08-12-2026)

- **The rule** (C17 5.1.2.2.1): with no command line, a hosted `main(int argc, char *argv[])` gets argc 0 and
  argv[0] a null pointer, and argv's strings and array are the program's to modify. Janus's start declared
  `int main(void)` and called it so: a `main(int, char *[])` took whatever r4 and r5 held.
- **Measured before the change** (bb545e51's `init.c` put back, the link's `-Werror` dropped in a scratch copy): argc
  0x060E6BD4, argv NULL, on the native. libGimbal's scenario read a string at 0xFFFFFFE0 from such an argv (#95).
- **Now**: `__sys_init` declares `extern int main();`, with no prototype, which both of C's forms are compatible with
  (C17 6.7.6.3p15), and calls it through a pointer with argc 0 and a writable `{ NULL }`. A prototyped
  `main(int, char *[])` declaration gave every `main(void)` program `-Wlto-type-mismatch`; the unprototyped one
  gives none (checked on the blend, files and hello samples).
- **The check** (`sdk/tests/main_args.py`): three discs with `-Werror` at compile and link, `main(int, char **)`,
  `main(void)`, and the control, which calls the same `main` with r4 and r5 as the old start left them. 6 checks pass;
  `--control old-call` fails 4 of 5 (argc 101608404, argv 0), as it must. libGimbal's fork drops its own argc and
  argv (b643496, branch `r11-libc-saturn`) and its 13 discs pass as before. Not measured: Linux and macOS (the
  round's join), the console.

### C11's atomics are libjanus's calls, under a TAS.B lock with interrupts masked (#497, 08-12-2026)

- **Chosen: Janus gives the `__atomic_*_N` and `__sync_*_N` calls** (`libc/atomic/atomic.c`), and GCC's default
  atomic model for sh2eb-elf, none, stays. Not chosen: a default `-matomic-model`. `soft-imask` masks the CPU's own
  interrupts and nothing more, so it is no atomic between the master and the slave, and even with it the 8-byte and
  generic sizes and `__atomic_is_lock_free` stay calls; `soft-gusa` and `soft-tcb` need a kernel's cooperation that
  Janus doesn't have, `hard-llcs` an SH-4A instruction.
- **Why it holds** (SH7604 hardware manual): `TAS.B` doesn't release the bus between its read and its write (7.10,
  p. 202), so it is the one instruction both SH-2s can't interleave; its read is always cache-through and its write
  updates a matching cache line (8.4.4, p. 221); the cache has no snooping (8.5.3, p. 227), so the lock byte is
  reached through its cache-through alias (address | 20000000H, table 7.3, p. 134). Each call raises SR's mask to 15
  (2.1.2, p. 16; the NMI, level 16, can't be masked, 4.4.1, p. 72), takes the lock, does the operation and gives
  both back. `atomic_flag` is `TAS.B` on its own byte (`__GCC_ATOMIC_TEST_AND_SET_TRUEVAL` is 128, the bit `TAS.B`
  sets) and needs no lock. Data both CPUs share must be read and written through the cache-through partition, as
  always; the calls don't purge caches.
- **The check** (`sdk/tests/atomics.py`): 97 cases, every operation at 1, 2, 4 and 8 bytes, a 12-byte struct,
  `atomic_flag`, `__sync` and `is_lock_free` against C11's values; 200,000 adds against an FRT interrupt every 50
  ticks (`irq 200000 27303 227303`) and 200,000 a CPU against the slave (`cpus 200000 200000 400000`, the slave at 17
  of its adds when the master started): 104 checks pass. The control, an `__atomic_fetch_add_4` that is a plain read,
  add and write, ends both races short (202,116 of 203,607 and 252,140 of 400,000) with both races run. 45 atomic
  and sync symbols are in the program. libGimbal's fork drops its `-matomic-model=soft-imask` (ab010cb, branch
  `r11-libc-saturn` on `saturn`'s cd19b7f): `sdk/tests/libgimbal.py` passes as before, 13 discs and 1126 cases as the
  host's, the control and the ram discs, and GimbalTests_0_6 calls Janus's `___atomic_fetch_add_2`. Not measured:
  Linux and macOS, the console.

### picolibc's clocks: the RTC for the date, the FRT for CLOCK_MONOTONIC (#498, 08-12-2026)

- **CLOCK_REALTIME, `time()`, `gettimeofday`, `timespec_get(TIME_UTC)`**: the SMPC's RTC, the console's only
  calendar clock (ST-169-R1, 2.5), a second at a time, taken as UTC (it has no time zone). With the pads' collection
  running it is the newest INTBACK's OREG1-7 (p. 39), read through the cache-through partition, so the slave reads it
  too (`__smpc_rtc_latest_get`). With none running, `time()` sends an INTBACK for the status alone (IREG0 01H, IREG1
  00H, p. 42) and polls SF for it. Two readings of when it may go out: the INTBACK window (p. 17, figure 2.5: 300 us
  after V-BLANK-IN to V-BLANK-OUT), whose reason is the peripheral collection's start at V-BLANK-OUT, or the rule
  for every command (not within 300 us of V-BLANK-IN, figure 2.7). The window is chosen: it is legal under both, and
  costs a wait of up to a frame, whose answer is then given again for 16 ms (under a field) by CLOCK_MONOTONIC.
  OREG0's STE at 0 (p. 39) or an SF that doesn't clear in 3 ms is `EIO`. The SMPC's interrupt request the INTBACK
  leaves in IST is withdrawn, so a collection started later never takes it for one of its own.
- **The display off**: TVSTAT's VBLANK then reads 1 all the time (ST-058-R2, p. 21; the console, #249), so no
  V-BLANK-IN is seen and `time()` gives `EAGAIN`: at once when Janus's shadow of TVMD has DISP 0, after 6 ms of
  blanking (the longest, PAL's 89 lines) when the display was set and not yet synced. Whether the SMPC still sees a
  V-BLANK-IN with DISP 0 is not known (`//?`).
- **CLOCK_MONOTONIC**: the FRT of the CPU that asks (TCR's CKS, 11.2.6, p. 302), with cpu_perf's count of its wraps,
  which `cpu_perf_init` starts if it isn't running (it takes the FRT's overflow interrupt); each read adds its ticks at
  the clock in force, so a resolution change changes the rate from then on and it never goes back. It starts at 0 on
  each CPU. `clock_getres` gives 1 s and one FRT tick (298 ns at phi/8 in NTSC 320). The external clock (CKS 3) and
  any other clock id are `EINVAL`.
- **The check** (`sdk/tests/clocks.py`), against chevoz's RTC (1996-01-01 12:00:00 UTC at power on, 1001/60 ms a
  frame): two discs, one asking the SMPC and one with the pads' collection (whose first `time()` waits for its first
  INTBACK), 14 checks each, all pass: the display off gives `EAGAIN` in 28 us and, unsynced, in 6,020 us; the first
  `time()` is 820497611, the RTC of its line's frame; `gmtime` is 1996-01-01 12:00:11 Monday; the monotonic time
  between two RTC seconds 5 apart is 4.981111 s (asking) and 4.997835 s (pads), within the 50 ms the two ends' frames
  allow; no read of 14,947 and 47,543 went back. The control (no clocks, `ENOSYS`) fails 13 of 14. libGimbal's
  13 discs (their `clock_gap.c` gone, and with it `ENOSYS`) pass as before: they never turn the display on, so their
  clocks give `EAGAIN` and the cases that need one skip, as on the host. `sdk/tests/sh4zam.py`, whose discs took
  `clock_gap.c` too, passes as before: 7 discs, 415 cases as the host's, its control failing.
- **The emulator's RTC runs 0.19 % slow against its CPU**: chevoz adds 16.683 ms a frame, but its frame is 263 lines
  of 1708 cycles, 16.715 ms at the 26.8741 MHz of NTSC 320. Over 30 of its RTC's seconds CLOCK_MONOTONIC counted
  30.0538 s (+53.8 ms, +0.18 %). The FRT side is the hardware's; the emulator's RTC is an issue (proposed in #498's
  report). Not measured: Linux and macOS, the console (the RTC against the FRT, the status INTBACK's time).
### Zeroed data in low work RAM by name: a .bss pattern goes to .lwram.bss, in no file (#532, 08-12-2026)

- **The gap:** `LOW_WORK_RAM_SECTIONS`' patterns all went in `.lwram.sections`, which is loaded: a `.bss` section
  there is its zeros in `LWRAM.BIN`, read from the disc. sh4zam's memory suite (#96) needed its buffers out of high
  work RAM, and as data they would have been 211 KB of zeros on the disc.
- **Sorted by name, not by type:** ld's patterns can't select an input section by its type (NOBITS), and `.data` and
  `.bss` have the same flags (SHF_ALLOC | SHF_WRITE), so `INPUT_SECTION_FLAGS` can't tell them apart either.
  `saturn.cmake` sorts each pattern by the text before its first wildcard: one that starts with a name GCC and
  `janus.x` give zeroed sections (`.bss`, `.sbss`, `.lwram.bss`, `.gnu.linkonce.b.`, `.gnu.linkonce.sb.`, `COMMON`)
  names only those, and goes in `.lwram.bss`; one whose text could still become one of them (`*foo*`, `.b*`) would
  name both, and stops the configure; the rest are loaded.
- **`.lwram` and `.lwram.bss` move to the script's start**, after `.lwram.sections`: the `.bss` patterns must take
  their sections before `.bss`'s do (the first pattern in the script's order wins), and the region places its
  sections in the script's order, so `.lwram`, loaded, still comes first in the address too and `LWRAM.BIN` has no
  hole. The addresses of a program without patterns are the same: hello, pong, music and sgl_cubes_light's `.bin` are
  byte-identical to bb545e51's. The loader zeroes `.lwram.bss` whole, so it needs no change (nor crt0).
- **The check** (`sdk/tests/lwram_sections.py`): the disc places a 16 KB array by name with `.bss.*lwram_sections_by_name*`.
  nm puts it in `.lwram.bss` at 0020046CH, past `___lwram_image_end` 0020006CH, and `LWRAM.BIN` stays 108 bytes, as
  in #502; on the native the disc's 15 checks pass, the array zero after `user_early_init`'s pattern. The `as_data`
  control links the same patterns all in the loaded part, as #502 placed them: the array at 00200024H and
  `LWRAM.BIN` 16,492 bytes, 16,384 more. The control with nothing placed fails the 10 checks of where things are and
  what the loader wrote. A pattern `*lwram_sections_by_name*` stops the configure, naming it.
- **sh4zam's memory suite links:** its `.bss` ran 93,132 bytes past high work RAM (`___end` 06116BCCH). Its buffers
  are the function-local statics of its memcpy templates, and `.bss._ZZ*memcpy_verify*`, `.bss._ZZ*memcpy_bench*`
  and `.bss._ZZ*memcpy_offset_bench*` put 211,456 bytes of them in `.lwram.bss` (0021D300H to 00250D00H): `___end`
  060E31ACH, `LWRAM.BIN` 119,536 bytes, the loaded patterns' alone. Not the alignment sweeps' 4,608 bytes, which a
  wider `.bss._ZZ*memcpy*` took too: `memcpy_alignment_sweep_full`'s 33,792 copies over them took 1,667 frames from low
  work RAM and 1,224 from high work RAM, the suite ending at frame 4,769 against 4,144 (the native; the console's
  speeds are not measured, #117). The suite's 14 cases then pass as on the host (12 PASS, 2 SKIP), and `sh4zam.py`'s
  FRAMES goes from 4200, which cut the last case, to 5500.
- **Measured, 08-12-2026, Windows** (Ninja, Release, r11-base's `chevoz_headless`, BIOS 1.01a (U)):
  `lwram_sections.py` passes; `sh4zam.py` passes with eight suites, 429 cases as on the host, the memory disc's 14
  among them (its last line at frame 4246), and the control failing; hello, pong, music and sgl_cubes_light's `.bin`
  are byte-identical to bb545e51's. **Not measured:** Linux and macOS; the console.

### An SGL program stops at SGL's system area (#533, 08-12-2026)

- **The gap:** `janus.x` stops a program past high work RAM's end (#501), and a program with `LIBRARIES sgl` has
  SGL's system area below it, 060FB800H to 060FFC00H (`spec/sgl/system.md`, "The memory map": `TransList` at its
  start, the master's stack below its end): its `.bss` could run into it and link.
- **sgl.x, an added script:** `sgl-main.specs` puts libsgl's `sgl.x` after the end files, a file ld reads as a
  script that adds to the one `-T` gives, so the program keeps `janus.x` (or its own, or a `LOW_WORK_RAM_SECTIONS`
  copy) and gets an ASSERT on `___end` against `___janus_sgl_system_start`, 060FB800H, the spec's value. Not a copy of
  `janus.x` with another limit: two scripts to keep alike. Staged and installed as the specs are (libsgl's SPECS list),
  and a link dependency of every SGL program.
- **The check** (`sdk/tests/bss_overflow.py`): an SGL program with a 16-byte array says where such a program ends, and
  three are sized from it. Ending 8 KB into the system area, the link stops with `sgl.x`'s message and not
  `janus.x`'s; 8 KB below it (`___end` 060F980CH), it links. Without libsgl, the same end (060FD80CH) links. The
  control links the first with `sgl-main.specs`' end files as they were, without `sgl.x`: `___end` 060FD80CH, in the
  system area.
- **Measured, 08-12-2026, Windows** (Ninja, Release): `bss_overflow.py` passes, #501's cases too; sgl_cubes_light's
  `.bin` is byte-identical to bb545e51's, its map showing `sgl.x` loaded and its ASSERT met. **Not measured:** Linux
  and macOS.

### LOW_WORK_RAM_SECTIONS from an installed SDK (#534, 08-12-2026)

- **The check** (`sdk/tests/program_specs.py`): `lwsec`, linked against Janus installed in a copy of the toolchain,
  with a `.text` and a `.bss` pattern; nm puts its function in low work RAM's loaded part and its zeroed array in
  `.lwram.bss`, and `LWRAM.BIN` beside its `.bin` is the loaded part's size. `lwctl`, the same program without the
  patterns, has both in high work RAM and no `LWRAM.BIN`.
- **Measured, 08-12-2026, Windows**, against Janus installed with `cmake --install build/sdk` into a copy of the
  toolchain: `program_specs.py` passes, `lwsec`'s function at 00200000H and its array at 00200028H, `LWRAM.BIN` 40
  bytes; `lwctl`'s at 06004A2CH and 0600CFF0H. **Not measured:** Linux and macOS.

### slScrAutoDisp by #522's rule; the VDP2's access limits in Janus (#531, 08-12-2026)

- **The VDP2's limits are Janus's, SGL's choice within them libsgl's** (#484). How many pattern-name and character
  reads a screen needs by its reduction and colors (ST-058-R2 Tables 3.2 and 3.3, p.33-34), which timings a
  character read may take after its pattern-name read (Table 3.4, p.34, and its four timings in high resolution),
  the access codes (Table 3.5, p.40) and the packing of a cycle-pattern register go in
  `libjanus/scu/bus/b/vdp/vdp2/access.h` (staged as `<vdp2/access.h>`), pure inline functions; `vram.h`'s codes
  moved there. `scroll.c` keeps what scroll.md gives as SGL's: the banks' order, earliest-free placement with
  backtracking, VRAM-B's extra timing, the codes a timing keeps, where F goes and which registers take the rows.
- **Measured** (PC, `py sdk/tests/sgl_registers.py --cc gcc`, MinGW's gcc, 08-12-2026): both records, every line from
  the base state in its resolution, forward and reversed: 6707 states with no difference (round 2's 19, the slScrAutoDisp
  record 427 + 427, the banks record 2917 + 2917); the whole run 25570 states in 69 runs, #270's 5928 of 5928. The nine
  broken copies of the rule, each read from scroll.md, miss as many lines as scroll.md gives: 249, 8, 94, 239, 2010,
  1594, 250, 632 and 38.
- **What stays `//?`**: the time a read takes (scroll.md doesn't model it: the placement is the search alone) and
  HRESO 4 to 7, which take the 8 timings of the normal modes.

### The corner put first with all four outside, for the turned sprites and the polygons (#526, 08-12-2026)

- **The VDP1's rule is Janus's, SGL's choice libsgl's** (#484). Where a four-corner command's corners are, whether a
  point is inside a rectangle and how a command starts at another corner and draws the same (the corners change
  places and Dir turns over: ST-013-R3 7.6, p.124, "the inversions cancel each other out") go in
  `libjanus/scu/bus/b/vdp/vdp1/corners.h` (staged as `<vdp1/corners.h>`). `list.c` keeps sprite.md's two rules for
  which corner goes first with all four outside: the sprites' (A by its signs, then the least x' + y' of B, C and D)
  and the polygons' (the least x' + y' of all four, A included); `sprite.c` turns slDispSpriteHV's corners for its
  zoom point before either rule, through the same Janus function.
- **Measured** (PC, `py sdk/tests/sgl_list.py --cc gcc`, 08-12-2026): records/list_corners_turned.txt's 3072 calls,
  3071 commands with 15 words each and one return of 0, and records/list_corners_quads.txt's 3072 quads, CMDCTRL and
  the corners, with no difference; every other record as before. The turned calls' corners are computed by the
  script from sprite.md's sine and corners (not read from libsgl), and each quad is put where a unit is a dot (z 160,
  the unit matrix), so its command gets the line's corners. `--controls`: 93 controls
  fail as they must; the seven new ones (the turned rule's v', tie and zoom turn; the quads' v', tie, A compared and
  the polygons' rule against the sprites') each fail in their record, and the four whose text moved to corners.h
  break a copy of Janus's headers (`--janus-vdp`).
- **Native** (`py sdk/tests/sgl_list.py <build/sdk-r11>`, r11-base's chevoz_headless, 08-12-2026): the same counts, 0
  differences in both records and in every other file; late.c (#510) counts its V-blank-ins with slIntFunction now
  (#547) and passes, its two controls failing as before.

### A turned sprite is four corner dots, each sum rounded once (#573, 08-12-2026)

- **liblayer2d turns a sprite about its zoom point** (`sprite_turn.h`, `sprite_turn.c`): the four corners of a
  w x h character, scaled, mirrored by a negative scale and turned by an angle with Janus's `fix16_sincos`, added as
  a distorted sprite through `draw_list_sprite_add` (`DRAW_LIST_FORM_DISTORTED`); `draw_list.c` is not touched.
- **The corners are the VDP1's corner dots, not the character's outer edges.** A scaled sprite from a zoom point
  covers Figure 6.2's drawing area (ST-013-R3 6.1, p. 75), edges included, so the character at its own size is the
  area with the display width w - 1: the zoom dot is the character's dot 0, (w - 1) / 2 (the fraction dropped,
  "rounded off") or w - 1, and the corners A to D are the corner dots' offsets from it. At angle 0 and scales 1 the
  four corners are that area exactly; a scale multiplies the corner dots' distances (scale 2 draws 2w - 1 dots
  across). The other description, the outer edges scaled (2w dots at scale 2, SGL's B at A plus the whole size),
  was set aside: its corner dots inside a turned rectangle need a second rounding the manual doesn't give.
- **Each corner's two products are taken whole and their sum rounded once**, to the nearest dot with a half up
  (floor(sum / 2^32 + 1/2)): the rounding closest to the true rotation. #573's text named the control "the products
  rounded together", which is this rule itself, so the control is the other one: each product rounded on its own
  (what libsgl's slDispSpriteHV does, floored, #401).
- **libsgl keeps its own turn** (`libsgl/README.md`): SGL's sine (32768 a turn), each product floored alone, B at
  A plus the scaled size and the center at half of it change its corners against ours, so it can't call this.
- **Measured** (`py sdk/tests/sprite_turn/sprite_turn.py build/sdk --controls`, Windows, s484-base's
  chevoz_headless, 1200 frames, 08-12-2026): the grid's 18432 entries (every 256th angle, the nine zoom points, four
  scale pairs, 24 x 13 and 8 x 8) are the header's rule in every corner, and every corner is within half a dot (plus
  the table's 2^-17) of the true rotation by math.sin; the six drawn sprites' command tables hold their corners and
  the frame has each corner dot in the sprite's colour and no sprite dot outside its corners' box. Controls: the
  disc rounding each product on its own differs in 10316 entries (the number the script predicts for that rule),
  13664 of its corners are more than half a dot from the true rotation, and two of its sprites move in the frame;
  the disc drawing each sprite a dot right fails all six tables and frames with its grid passing; the other rule
  against the real dump differs in 10316. nm: the rounding control has its own `_control_corners` and no
  `sprite_turn_corners_sincos`, the other two have the library's. `sgl_names.py` keeps liblayer2d free of SGL's
  names. **Not measured:** Linux and macOS (the join's), the console, the function's cycles (libsgl doesn't call
  it, so nothing of libsgl's moves).

### slIntFunction from Janus's last V-blank-in callback (#547, 08-12-2026)

- **The call is Janus's, its order SGL's** (#484). Janus's V-blank-in handler calls the program's callback before
  its VDP2 commit; system.md puts SGL's function after the transfer of the registers, so Janus gets a second callback
  at the handler's end (`vdp.h`, `vdp_sync_vblank_in_after_set`), and libsgl calls the function from it at interrupt
  mask 0, then writes 0080 to the SCU's IST, as system.md gives it.
- **The replay's functions last what the record measured**, not LOOPS turns: a turn of Sega's compiled loop isn't one
  of ours. `sgl_system.py` reads each step's first call from its start mark to its end mark (121115, 58557, 64611,
  68647 and 1044 master cycles) and intf.c waits that long on the FRT.
- **Measured** (`py sdk/tests/sgl_system.py <build/sdk-r11> --intf-only`, r11-base's chevoz_headless, 08-12-2026):
  all six runs print the record's lines: the counts (6 or 12 in 6 slSynch, 0 after NULL) and where the program stops,
  after quick in intf_f1, intf_f1_6800 and intf_f2_6800, to the end in the other three. The stop is the chips' answer
  to libsgl doing what SGL does: with `--control intf_ist` (no IST write) those three go on to the end, their mid
  function called twice a frame. `--control intf_once` (the function called once less) fails in all six,
  `--control intf_null` (still called after NULL) in the three that reach NULL.
- **intf.c's lines go to VDP2 VRAM, not the SCI**: sent over the SCI between steps they took V-blank-ins, SynchCount
  went below 0 with the third argument at 2 and the next step's slSynch returned at once (11 and 10 calls in place of
  12; 5 in place of 6 in quick with 1), where the record's program printed without changing its counts. The dump at
  frame 1200 holds them, a run that stops included.
- **What stays `//?`**: whether SGL writes the IST with no function set, and whether its mask goes back before or
  after that write; what a function that ends past the V-blank-out does is the chips' answer to these writes.

### Janus's variable sync asks for the change before the render callback, and ends only once it has come (#527, 08-12-2026)

- **The bisect.** game2d's `features.py` text check with A down failed from 0deaa7d8 to 977c661d. Each side built
  from its own exported tree (MSVC Release), the same discs (bb545e51's) and script: 53936a8e passes (20 parts),
  5c3f248e (#428, the console's VDP1 times) fails, 271 dots from (0, 150) to (317, 214), as the round's base exe.
- **What the frame was.** Not a list the frame cut: the program had stopped. A frame is 449,204 cycles. With A down
  `text_edges.c`'s loop takes 687,323 cycles of the CPU, so its PTMR write came 117,010 cycles before the change, and
  its 255 tables (the draw end at 03F8H) need more than that at #428's figures (glyphs, normal sprites with a
  lookup table, ~500 cycles each; before #428 they took 15 cycles and 1 a dot). The change came with the drawing at
  COPR 03A8H, cut it (no
  draw end, CEF 0, 4.6 p. 52-53), and Janus's variable mode, which asks for the change only after CEF, waited for
  it for ever: no PTMR write after cycle 396,082,626, and every later frame showed the cut one.
- **Why there was a change to come.** Janus asked for it a field before: its VBLANK-IN handler writes FCM and FCT
  after the render callback (libgame2d's VDP2 commit), 1,840 to 1,954 cycles after VBLANK-IN, and the native changes
  the buffers one line after VBLANK-IN (`VDP1_CHANGE_LINE`, 1,708 cycles, #387). The native took each write at the
  next field's change, and Janus's VBLANK-OUT ended the sync as if it had come: every list was drawn with a change
  already asked for under it. A list short enough to end before it showed nothing; #428 made this one long enough.
- **Decided, in the SDK, not the emulator.** The VDP1 manual says FCM and FCT are taken "at the time of a field
  change" and asks for them "immediately after the V-blank OUT interrupt" (ST-013-R3 4.2, p. 38): where in the V
  blank the change falls, and so which change a write inside it reaches, it doesn't say, and the console hasn't
  been measured (#437's `//?`). SGL does its VDP1 change in the V-blank-out (`spec/sgl/system.md`). The native's
  line stays (no console figure moves it), and #428's times are the console's. Janus changes, so that it holds
  whichever change the console takes:
  - `_vdp1_mode_variable_vblank_in` writes the change first and calls the render callback after it: the write now
    lands 970 to 1,710 cycles before the native's change line, which takes it in this blank. The SMPC's INTBACK
    keeps its place in the handler.
  - `_vdp1_mode_variable_vblank_out` ends the sync only once CEF reads 0: the change clears it ("CEF is reset to 0
    when the frame buffers are changed", 4.6, p. 52), and the change is asked for only with CEF at 1. A change
    still to come keeps the sync, and VBE, for the next VBLANK-OUT, as #437's late change does: the next list can
    never start under a change asked for the one before.
  - The fixed mode writes its change after the callback too and has no such guard; its forced stop cuts lists on
    purpose. Left as it is, an issue proposed.
- **Measured (08-12-2026, Windows, the round's base chevoz_headless, bb545e51's SDK with the change):**
  - `features.py build/sdk/tests/game2d`: passed, text A down 20 parts as at 53936a8e; every control fails with its
    line. Controls of the two halves, each alone on the same exe: neither (bb545e51) fails text with 271 dots; the
    callback order alone passes text and music (1.00 fields a frame); the CEF guard alone passes text and fails
    music (11 green frames, expected 5.75 to 10.75): with the write after the native's change, each list waits a
    field for it, two fields a frame. Both: text and music pass, one field a frame with A up (trigger to trigger
    449,115 to 449,285 cycles), two with A down (the CPU's loop alone is more than a field).
  - `limits.py`, `meter.py`, `cost.py`, `pong.py` and its control, `primitives.py` and its six controls, all passed
    as before; `vdp1_callback.py --set all` passed (20 callbacks for 20 lists in every mode, the long set's Down and
    release read); `blend_sample.py` passed and `--control-clamp` failed as before (3434 and 3096 dots);
    `intback_drop.py` passed.
  - `perf_meter.py` fails one figure: the shown step's frame 86, wait 342,888 by the meter, 344,803 by the
    emulator, tolerance 1,896, 19 over. Not the sync's doing, as far as measured: in every frame of every step,
    base and fix alike, the meter's wait is 1,650 to 1,720 cycles short of the emulator's (84-87% of the
    tolerance), and the tolerance follows the run's read of the count (49 cycles on bb545e51, 47 here: 80 less).
    Frame 86 is the frame whose split moves with the figures the meter draws: its `perf_meter_update` took 895
    cycles less with the fix (the text of frame 85's times), the rest of the frame moved against the DMA, sprite
    end and 0x66 interrupts, and 215 cycles the emulator counts as wait the meter counts as work (45 on bb545e51).
    Each half of the change alone passes (frame 86's wait -1,724 and -1,706, tolerance 1,936), and bb545e51
    passes (-1,700, tolerance 1,976). The tolerance isn't touched (it was set before any result); an issue is
    proposed.
  - Not run: Linux and macOS, the console. The emulator didn't change, so no ten-game A/B.

### Our libraries first; libsgl is SGL's face over them (#484, 08-12-2026)

- **What a program does through libsgl exists first in libraries of ours, with our names** (Sebas, 06-12-2026: "yo
  quiero que sea nuestro 100% y después compatibilidad para mejorar el porteo"). libsgl is then a compatibility
  layer: SGL's names, calling ours. A project begun on SGL builds and runs unchanged, and the code it ends up
  calling is ours.
- **Dependencies go one way.** libsgl depends on our libraries, and they depend on libjanus. No library of ours
  includes an SGL header, uses an SGL name, or does something because SGL does it.
- **Each quirk lives where its reason is.** A hardware fact goes in Janus. "SGL does it this way" goes in libsgl
  only, and only as a choice: the arguments, options, tables and memory libsgl hands to ours (its table layout, work
  area, rounding, which corner goes first, #386), never as code that does the work. The rounds before
  this one already moved the VDP2's fields and access limits (`vdp2/fields.h`, `vdp2/access.h`, #521, #531), the
  VDP1's corners (`vdp1/corners.h`, #526) and the projection (`math3d_view_point_project`, #507) into Janus.
- **Nothing twice: libsgl is an interface, not a second library** (Sebas, 08-12-2026, after the round: "sino no es
  equivalente con interfaz, es hacer cualquier cosa"). Where an SGL function gives exactly what one of ours gives,
  libsgl calls ours. Where the result differs, ours gains what it lacks: an option, a lower-level call, or memory or a
  table the caller gives, each stated by its arithmetic or by the hardware and never by SGL, and libsgl calls it with
  SGL's choices. libsgl does no work of its own ("tiene que ser la nuestra que lo haga, y que con una interfaz lo
  lea"), with one kind of exception: where SGL's result differs because SGL is wrong (imprecise, past a field,
  against the manual, a count read past its capacity), ours stays right and libsgl keeps SGL's exception on top of
  the call, marked `SGL exception:` and counted ("si está mal libsgl, en la interfaz agregá esa excepción para que
  no rompa libsgl, y lo nuestro estaría correcto"). A choice a program of ours could want is an option of ours; an
  error of SGL's is an exception in libsgl; when it isn't clear, Sebas decides (CLAUDE.md, "OUR LIBRARIES REPLACE
  SEGA'S"). This replaces the round's first rule ("libsgl keeps its own, with a comment saying why"): what the
  round #569-#574 left on libsgl's own code is #576 (a 16-bit sine and tangent, math.c and perspective.c), #577
  (sprite_turn's rounding, extent and centre, slDispSpriteHV), #578 (libtask in the caller's memory, event.c), #579
  (draw_list in the caller's work area, list.c), #580 (mic3d's light and depth rules, slLight and slSetDepthLimit) and
  #581 (register-level VDP2 writes, the scroll functions), and #484 stays open until they land.
- **Each layer has its judge.** Our libraries are tested against the hardware and the manuals (or, for arithmetic,
  the exact value and its stated rounding). libsgl is tested against `spec/`: sgl_list, sgl_system, sgl_events,
  sgl_registers, sgl_math and the verdicts of #16.
- **The audit** (#484's step 1, a table in the issue, at f5fae9e7): of `interface.json`'s 197 functions libsgl
  implements 116. Two facts decide most rows. Janus's `fix16_mat43_t` holds the same transform as SGL's `MATRIX`
  transposed (a column times M against a row times M), and every product on both sides is one 64-bit sum floored by
  2^16 (`_sgl_dot3`, `fix16_vec3_inline_dot`'s `mac.l`): so a stack of `fix16_mat43_t` can give SGL's matrices bit
  for bit with the layout turned at the edges, while SGL's sine stays SGL's (math.md's 32768 steps, #256). And SGL's
  copy of the VDP2 registers 000H-11EH is the same 288 bytes, in the same order, as Janus's shadow
  (`vdp2_ioregs_t`): one image can serve both faces. What is missing in ours went into six issues: the matrix
  stack (#569), a frame's task list (#570), the single register image (#571), draw_list's windows (#572), a turned
  sprite (#573), mic3d's flat light and depth cue (#574); libsgl is rewritten over each as it lands.
- **The build enforces the direction.** `sdk/cmake/sgl_names_check.cmake` runs after each library is archived
  (`libjanus.cmake`), every one but libsgl: it fails the build if the archive defines or calls (nm, either symbol
  spelling) one of SGL's functions or variables, or a source of the library includes one of SGL's headers.
  The names are `libsgl/sgl_names.txt`, which `gen_interface.py` writes from `interface.json` (and checks with
  `--check`, so `sgl_interface.py` keeps it current); the build reads that file, not the spec, so it needs no
  Python. A type, a constant or a macro leaves no symbol and isn't checked: what counts is what the library does
  once compiled. Only the CMake build has it, not janus's own make build (`make -C sdk/janus`, #25).
- **Measured** (`py sdk/tests/sgl_names.py <build>`, 08-12-2026): Windows (cmake 4.2.3 with
  Ninja, the sh2eb-elf toolchain in ~/.local/x-tools), every library the build archives passes (libbcl, libcodec, libfiber,
  libgame2d, libjanus, liblayer2d, libmenu, libmeter, libmic3d, libtga), and its five controls fail naming their
  cause: libsgl itself (slInitSystem), an archive that only calls slSynch, one that only defines SynchConst, a
  clean archive with a source that includes `<sgl/sgl.h>`, and a names file with no names. In the build itself, a
  call to slSynch added to liblayer2d's `fade.c` failed the build at liblayer2d.a naming it, and the build passed
  again once it was taken out. Linux (WSL, cmake 3.28.3, the same toolchain built for Linux, the sources
  from the Windows tree) gives the same lines. **Not measured:** macOS.

### A frame's task list is libtask, a library of its own over memb (#570, 08-12-2026)

- **What:** `sdk/janus/libtask` (`LIBRARIES task`, `task_list.h`): tasks run in the list's order by
  `task_list_run`, each a function given its own task, with `memory_size` bytes of its own; added at the end or
  after a task; closed from outside or inside a run, also by itself; and a pool of work blocks of one size a task
  takes and gives back, closing a task giving back its blocks. What SGL's events and work memory let a program do
  (event.md), with our names. The header states every order and count: the run's rule (it goes on with what follows
  the running task when its function returns), and which entry or block a take returns (memb's mark).
- **A library of its own, not libjanus's kernel.** The kernel's lists are what Janus itself runs:
  `callback_list` is vdp_sync's slots, filled at the first empty one and run by slot (no order of adds, no insert
  after, no close while it runs), and changing it changes its caller; nothing in libjanus would run a task list.
  The task list is a program's tool it opts into, as libfiber is. It needs only public kernel pieces: both pools are
  `memb_t`s set over the program's memory as the `MEMB` macro sets one (static, no malloc), so memb's take order is
  the header's, stated once. `libfiber` is coroutines with their own stacks, another thing.
- **The run keeps where it goes on in the list** (`run_next`), updated by an add at the end (when nothing was left),
  an add after the running task and a close of that next task. So a closed entry is never read again by the run,
  and a task that closes itself and adds another, which takes the closed entry back, still runs right.
- **libsgl keeps its own `event.c`** and says why in its README: SGL's EVENT and WORK layouts, the RemainEvent and
  RemainWork stacks' order and the counts' indexing are its interface (event.md, #331); libtask's are not SGL's.
- **Measured** (`py sdk/tests/task_list.py <build>`, Windows, the round's native `s484-base`, BIOS 1.01a U): the
  disc over libtask.a and the one over a copy of `task_list.c` built into the program each give the 91 lines
  task_list.h's rules give (written from the header, not from a run): adds at the end and after a task, closes from
  outside (first, middle, last) and from inside (itself, the next one before its turn, one that already ran), the
  last task adding or closing itself and adding, an add after a task that already ran, both pools taken until NULL
  and refilled, a close giving back eight blocks the last taken first, a block given back to the wrong task refused.
  The control, the copy with the run's step taken from the running task's own link, stops the run at a task that
  closed itself (`run inside1: A`), and its program differs from the copy's. `py sdk/tests/sgl_names.py <build>`
  passes with libtask in it. **Not measured:** the cycles of each call (task_list.h says so); Linux and macOS (the
  join's).

### A list over the caller's memory in libtask, and SGL's events over it (#578, #484, 08-12-2026)

- **What:** `task_list.h` gains a second kind of list, described by a `task_list_memory_t`: the entries and blocks
  are the caller's arrays; each entry's links (next, prev, function, first block) and a block's chain link are at
  offsets the caller states, and the list writes nothing else in them; the heads and the running entry are the
  caller's pointers; each pool is a free stack of the caller's (`task_stack_t`: slots, a 16-bit count and its
  capacity), the last given back the first taken, in place of memb's mark. Its run keeps nothing of its own: it
  goes on from the running entry's next link as it is when the function returns, and an unlink doesn't write the
  entry's own links, so a running entry that unlinks itself is followed by what its next still holds. Options:
  `TASK_LIST_FUNC_NO_ARGUMENT` (the function finds its entry at the running place) and
  `TASK_LIST_LINK_WRITES_ALONE` (each write to a neighbour's link reached through an entry's link is one mov.l
  followed by `TASK_LIST_LINK_GUARD` nops, so on the SH-2's late address error it is the last write that reaches
  memory: SH7604 section 4.3.2, #162, #233). An add is the entry's take and then its link, and the link is a call
  of its own (`task_list_memory_link`, `_link_after`) for an entry the caller already holds. The default list
  (task_t, memb, the run's kept `run_next`) is the same code as #570's, untouched.
- **The stack is bounded, one rule** (09-12-2026, Sebas): a take refuses (NULL, the count left) an empty stack and a
  count above its capacity; a give refuses (false, nothing written) a count at or above it; the chain give stops at
  the first block refused and returns it, NULL when the whole chain went back. No slot from the capacity on is ever
  read or written. The take's two refusals are one compare: the count less one, in 16 bits, at or above the
  capacity. **Dead:** the first version read the count as a slot index by a rule its descriptor named
  (`TASK_STACK_INDEX_SIGNED_16`, `_UNSIGNED_16`, `_LOW_8`), and the next one a signed 16-bit index up to 32767:
  both put SGL's out-of-capacity readings into libtask under another name. Ours is right; SGL's errors are
  exceptions in libsgl.
- **Why a second kind and not options on task_list_t.** The first draft put every option on task_list_t, read at
  run time: event.c's calls then cost 2 to 3.3 times SGL's own code on the native (slSetEvent 135 cycles against
  41, slCloseEvent 110 against 48). The list over the caller's memory is inline functions over a description the
  caller declares `const`: GCC folds its offsets and options into each call, and the default list keeps its code.
- **libsgl's `event.c` is SGL's structures handed to it**: EVENT's and WORK's offsets, EventTop, EventLast and
  EventNow as heads and running place, RemainEvent and RemainWork with their counts as the stacks and MaxEvents and
  MaxWorks as their capacities, and which call each function is: slCloseEvent is the unlink, the entry's give and
  its works' chain given back, in that order. On top of libtask's refusals, five `SGL exception:`s, each an SGL
  error (a count read past an array, which SGL never checks), marked at the spot and counted per part in
  `libsgl/README.md`: a take past MaxEvents at the signed count less one (3 parts of `records/event_open.txt`), an
  event given back at the count's low byte (3 parts, 22 push lines), slCloseEvent's works from where libtask's
  chain stops at the unsigned count (2 parts, 8 push lines; the loop is SGL's error kept, Sebas 09-12-2026), a work
  taken at the signed count less one (1 part), a work given back at the signed count (2 parts, 8 push lines): 11 of
  the 22 parts and 38 of the 48 push lines. `SGL_EXCEPTION(condition)` wraps each condition so the open control
  can make all of them false and still call libtask.
- **s9's plain control writes the two links side by side.** Without `TASK_LIST_LINK_WRITES_ALONE`, GCC put a
  `tst` and a `bt` between slCloseEvent's two neighbour writes once the capacity's code was around them, and a late
  address error lets one instruction out, not three: the control passed s9's check. Its copy of `event.c` now also
  writes both links, when the entry has both neighbours, as two plain stores after both tests (objdump:
  `mov.l r2,@(4,r1)` then `mov.l r1,@(8,r2)`, as the plain build had on 0a5ea58c).
- **Measured** (Windows, the round's native `s484-base`, BIOS 1.01a U): `py sdk/tests/task_list.py <build>`: the
  91 lines of the default discs as before, their control failing as before; task_list_over gives the 46 lines
  task_list.h's rules give for the new kind (written from the header: the start, takes and gives, links at
  offsets that aren't the start, the run's adds and unlinks from inside, an empty run, blocks and their chain,
  each refusal of the take, the give and the chain give at and around the capacity, functions with and without
  their entry), and its control (a copy of task_list.h whose stack is taken as a queue) fails at the first take,
  its program differing. `py sdk/tests/sgl_events.py <build>`: every scenario, s9's sound RAM and the open
  record's 22 parts and 48 push lines with 0 differences, as before; the open control (no SGL exception) differs
  in the 11 parts and 38 push lines above (62 places), s9's plain control lets the second write out.
  `py sdk/tests/sgl_names.py`: libtask has no SGL name. Cycles per call (FRT at /8 around 512 calls, least of
  five rounds; a probe outside the repo linking cd610b07's event.c or the new one, old, new, new, old):
  slSetEvent 40.31 old, 42.53 new; slExecuteEvent per event 24.56, 25.70;
  slCloseEvent 48.39, 53.37; slGetWork 19.98, 22.01; slReturnWork 9.71, 13.84; slGetEvent 15.42, 21.75;
  slReturnEvent 9.37, 11.67. The capacity's compare and the exception's test on a refusal are the cost (old
  event.c checked nothing); with the take's two compares (the build before) slGetWork was 24.07, slGetEvent
  19.62 and slReturnEvent 13.65: what moves between those two builds without touching the call is the
  layout's. On 0a5ea58c, with no capacity, every call was within 2.1 cycles of the old. **Not measured:** the
  console; Linux and macOS (the join's).

### draw_list's windows and its refusing mode (#572, 08-12-2026)

- **A frame's list can hold more than one window** (`draw_list_window_open`): each window is a user clipping
  coordinate set and a local coordinate set (ST-013-R3 §7.2, p. 112; §7.3, p. 116), then its tables, sorted by depth
  among themselves alone, and the windows are drawn in the order they were opened. The preamble's user clip and
  local coordinates are the first window's. A window opened while the one before it has no table writes its two
  tables over that one's: the drawing is the same, as a set command only changes what is drawn after it (p. 113,
  p. 117), and the list keeps two tables. Each window has a far limit: a table of a larger depth isn't added and the
  call returns false, in either mode, as a cull and not an error.
- **The window's clip is checked against the commands' fields and the manual's conditions**: X 0..1023 and Y 0..511
  (CMDXA/CMDXC's upper 6 bits and CMDYA/CMDYC's upper 7 are 0, p. 112), upper-left not past lower-right, inside
  the system clip ("Operation cannot be guaranteed" otherwise, p. 113). The local coordinates are -1024..1023, the
  code extension of a vertex (p. 116, §6.7 p. 105). The clip is in frame buffer coordinates: the local coordinates
  are not added to it (p. 117), and it clips only tables whose CMDPMOD has Clip set (p. 84, p. 113).
- **The program chooses what a full list or a coordinate out of range does** (`draw_list_mode_set`):
  `DRAW_LIST_MODE_STOP`, the default and draw_list's only behaviour before, stops on the assert that names it, with
  the same message as before (layer2d_overflow and game2d's limits.py look for it); `DRAW_LIST_MODE_REFUSE` adds
  nothing and returns false, and `draw_list_refused_get` counts them. Every other assert (a prohibited draw mode, a
  misaligned address, draw_list_begin not called) stops the program in both modes: those are a program's errors,
  not a frame that has too much in it. `draw_list_sprite_add` and `draw_list_shape_add` now return bool, so every
  caller compiles unchanged.
- **libsgl keeps its own list** (`list.c` unchanged): windows and returning 0 were two of the reasons it couldn't
  call draw_list, and they are gone; the rest stay (SGL's work area and the words it leaves unwritten, a SPRITE's
  words as given, models read at slSynch, slZdspLevel's shift), `libsgl/README.md`.
- **The control** is the test's program over a copy of `draw_list.c` that CMake writes at configure time with the
  second window's user clip write turned into a local coordinate write (configure fails if that line isn't found),
  so the library carries no test hook.
- **What an add costs** (game2d's `cost.py` on the native, 08-12-2026, against 83546f08's build): drawRectangle
  410 to 423 cycles (+13), drawLine +16, drawSprite +15, drawCircle of radius 111 59862 to 61597 (+2.9%, one add a
  span), drawText of 10 characters +147; the calls that don't add move by -33 to +1 with the layout. The +13 is the
  far limit's compare and one more register saved. The first version cost +86 an add, a call per vertex for the
  check: every vertex of an add is now one OR and one branch (a coordinate minus -1024 is below 2048 only in range),
  with the assert or the refusal out of line.
- **Measured** (Windows, the native, 08-12-2026): `draw_list_windows.py` passes (32 tables, the six result words,
  every dot of the frame), and its control fails on table 6 and on 2560 dots, the four regions the first window's
  clip changes (its `draw_list_window_open` is 0x2C0 bytes against 0x2C8: the rule reached the binary). layer2d with
  its seven controls, draw_list_heap with its control, primitives with its six, features and limits pass as on
  83546f08. **Not measured:** Linux and macOS (the round's join).

### gamemath's matrix stack; libsgl's matrix functions over it (#569, 08-12-2026)

- **gamemath has a stack of `fix16_mat43_t` and transforms that change a matrix in place**
  (`gamemath/fix16/fix16_mat43_stack.h`): `fix16_mat43_stack_init`, `_push`, `_identity_push`, `_pop`, `_top`,
  and `fix16_mat43_inplace_mul`, `_translate`, `_scale`, `_x_sincos_rotate`, `_y_sincos_rotate`,
  `_z_sincos_rotate` (a turn by a given sine and cosine). Each transform goes before the matrix (m becomes m x T).
  What gamemath already had is called, not redone: the product and the move are `fix16_mat43_mul` and
  `fix16_mat43_pos3_mul` into a copy, the unit matrix and its parts `fix16_mat43_identity`,
  `fix16_mat33_identity`, `fix16_vec3_zero`, the transpose `fix16_mat33_inplace_transpose`, a point and a vector
  `fix16_mat43_pos3_mul` and `fix16_mat43_vec3_mul`. The stack's storage and depth are its owner's.
- **The rounding the header states:** every element is one sum of the exact 64-bit products floored by 2^16, its low
  32 bits kept: mac.l's 64-bit sum (SH7604 Hardware Manual, Table 2.13 p.36) with SR's S bit clear, which Table 2.1
  (p.17) leaves undefined after a reset and both starts clear (janus-crt0.sx and libsgl's start.sx write F0H). Two
  overflows are named and neither saturates: the 64-bit sum past 2^63 (three products of -32768.0 by -32768.0)
  wraps and its bits 16 to 47 are still the exact sum's; a floored sum or a translation past fix16 wraps modulo
  2^32. A rotation's negated sine is negated as a word (-32768.0 stays itself).
- **libsgl's 20 matrix functions call it** (slPushMatrix, slPushUnitMatrix, slPopMatrix, slGetMatrix,
  slLoadMatrix, slUnitMatrix, slUnitAngle, slUnitTranslate, slMultiMatrix, slTranslate, slScale, slRotXSC,
  slRotYSC, slRotZSC, slRotX, slRotY, slRotZ, slTransposeMatrix's rotation, slCalcPoint, slCalcVector), the layout
  turned where a matrix crosses SGL's face: SGL's `MATRIX` m[i][j] (i < 3) is `rotation.row[j]`'s component i, row
  3 the translation. polygon.c and scroll.c (slScrMatSet, slScrMatConv) read and write the current matrix with
  slGetMatrix and slLoadMatrix. SGL's own, marked in `math.c`: the sine (#256), the depth and start level (#255),
  slTransposeMatrix's cleared translation, slRotAX, slInversMatrix, slLookAt, slCalcPoint's returned address.
- **On the PC** the libsgl checks built with `--cc` compile gamemath's `fix16_mat43_stack.c` over
  `sdk/tests/gamemath_host/` (gamemath's types, mac.l's and dmuls.l's arithmetic and the eleven functions math.c
  and the stack call, in C): gamemath's headers are the SH-2's inline assembly and DIVU. The SH-2's own code is what
  the native runs measure.
- **Measured** (Windows, the native emulator of `build/s484-base`, 08-12-2026): `py sdk/tests/fix16_mat43_stack.py
  <build>` 507 cases of six transforms exact against Python's integers (edges up to +-32768.0, the four named
  overflows, 48 random over 32 bits and 16 small a transform) and the stack's sequence of eight calls as expected;
  its control, each sum rounded to the nearest step, misses 66 to 76 cases a transform and none of the five whole-step
  ones. `sgl_math.py`: the same 23 of math.md's 30 and the same differences word for word before and after;
  `sgl_math_records.py`: slInversMatrix 492 of 646 (6904 of 7752 words), slLookAt 46 of 83 (856 of 996 words), as
  before. A slRotY + slTranslate + slCalcPoint loop (`sgl_math`'s cost, 256 loops a pass, FRT at phi/8): 579.2
  cycles a loop before, 499.2 after (-80, -13.8%), with the same matrix and point at the end of a pass.
  The same loop timed four times interleaved (before, after, before, after, from the same discs) gives the same
  ticks each time: the emulator is deterministic there. With `--cc gcc` on the PC, `sgl_math_records.py`,
  `sgl_registers.py` and `--controls` (#270: 5928 states), `sgl_list.py` and `--controls` print the same lines
  before and after, and `sgl_list.py` on the native is the same. `sgl_cubes.py` passes before and after; its
  VDP1 VRAM hashes change only in the words at 0x2A4 to 0x2A9, the addresses of SortList and Zbuffer that libsgl
  writes there, which moved when the stack's data changed size. `sgl_system.py`: its m224 VDP1 VRAM hash changes
  in the same address words; its one failure before, #551's `intf_f1_6400` mid case, passes after, a change of
  layout and timing and not a fix: #551 stays open.

### SGL's copy of the VDP2 registers is Janus's shadow; libsgl sends it itself (#571, 08-12-2026)

- **One image.** SGL's copy of registers 000H-11EH and Janus's `vdp2_ioregs_t` are the same 288 bytes in the same
  order (#484's audit), so libsgl keeps no copy of its own: `_sgl_vdp2_reg` is a word of Janus's shadow
  (`vdp2_regs_shadow`, `vdp2/map.h`, an alias of the VDP2 state, whose first member the shadow is). VDP2_EXTEN and
  VDP2_RAMCTL (#257) are symbols at the shadow's address plus EXTEN's and RAMCTL's offsets, checked against
  `offsetof` at compile time. The V-blank-in after slSynch no longer copies anything: no second image, no memcpy.
- **libsgl sends the shadow from its V-blank-in callback, not through `vdp2_sync`.** Measured on the native
  (s484-base's chevoz_headless, 08-12-2026, the hand-over discs built at 83546f08 and after): until now libsgl
  copied its image into the shadow and called `vdp2_sync()` from Janus's V-blank-in callback, and nothing reached
  VDP2 after slInitSystem: v_exten's, v_ramctl's and the scroll run's dumps held the base state (EXTEN 0000, RAMCTL
  1327, TVMD 8100), and no VDP2 register was written in any frame. Janus's `_vblank_in_handler` reads its sync flags
  before the callback and writes them back after it, so a request made inside the callback is lost (an issue is
  proposed). And `vdp2_sync` also keeps the shadow's interlace mode for Janus's VDP1 frame, which then writes FBCR at
  each V-blank-out of TV_704x480, a write SGL's frame doesn't have (system.md: FBCR 0000 alone). So `system.c`'s
  callback writes the 144 words itself, 000H to 11EH in order, as system.md's transfer gives them.
- **Which scroll functions call Janus's setters** was decided by swapping each candidate into a copy of `scroll.c`
  and replaying all of spec/'s 25570 states (`sdk/tests/sgl_janus_candidates.py`, 18 candidates and a control). Same
  states, so they call Janus: slScrPosNbg0-3 (`vdp2_scrn_scroll_x_set`/`_y_set`), slScrScaleNbg0-1
  (`vdp2_scrn_reduction_x_set`/`_y_set`), slScrTransparent (`vdp2_scrn_display_get`/`_set`), slOverRA/RB
  (`vdp2_scrn_rotation_sop_set`), slOverPatRA/RB (`vdp2_scrn_rotation_over_pattern_set`). Missing states, so they
  stay SGL's: slColOffsetA/B (Janus keeps 9 bits of each colour, -1 gives 01FF where the record has FFFF: 29 and 26
  differences), slColOffsetOn (0x80 and 0x100 lost: 9), slColOffsetAUse/BUse (the screens' bits alone: 90 and 84 of
  #380's 153 states), slRparaMode (bit 1 kept, 0006 where the record has 0004: 15), slColRAMMode (RAMCTL written to
  the VDP2 during the call: 19). The control, NBG3's setter in slScrPosNbg2, misses 56. Every other function stays
  SGL's with its reason in `libsgl/README.md` (ORs into a field's byte, slPage's address bits, numbers past 11FH
  dropped, the rotation tables' own copy, slMakeKtable, slScrAutoDisp's choice of cycle patterns).
- **Janus gets the screen-over pattern name**: `vdp2_scrn_rotation_over_pattern_set(VDP2_SCRN_RBG0_PA or _PB, pnd)`,
  OVPNRA at 1800B8H and OVPNRB at 1800BAH, the whole word (ST-058-R2 4.10, p. 115-116, and the register map);
  `sdk/tests/vdp2` checks each register written whole from a register file of 5A5A, nothing else, and the assert
  on any other screen; its control (the two registers crossed and no assert) fails 5 of 85.
- **slTVOff and slTVOn** (#250): slTVOff clears DISP in the shadow and writes TVMD during the call, as system.md
  measured; Janus's `vdp2_tvmd_display_clear` clears BDCLMD too (0000 where system.md gives 0100) and writes nothing
  during the call, so it stays SGL's. slTVOn is Janus's `vdp2_tvmd_display_set`.
- **The PC harness** (`sgl_registers.py`) builds the Janus setters scroll.c may call with it, the shadow between its
  guard words (`sdk/tests/sgl_registers/host/vdp-internal.h`). Janus writes some registers as one 32-bit member
  (sc0, zm0, bkta...), which the PC stores low half first: `_sgl_host_word` maps each Saturn word to the PC's, filled
  from `vdp2/map.h`'s 32-bit members by `offsetof`. The build takes `-mno-ms-bitfields` (vdp2_ioregs_t's unnamed
  16-bit field is padded otherwise on Windows) and a static assert keeps the shadow at 288 bytes. A Janus setter that
  writes VDP2 during the call, as `vdp2_cram_mode_set` does, is a difference (no function of scroll.md does).
- **Measured** (08-12-2026, Windows; the native is s484-base's chevoz_headless with BIOS 1.01a (U)):
  `py sdk/tests/sgl_handover.py <reference>` (new) gives all seven runs: the block of 144 words in 6 of 6 frames of
  v_f1, 3 of 6 of v_f2, each run's registers at its end as system.md's dumps, and #250's nine slTVOff/slTVOn steps.
  Its three controls fail: `lost` (the old hand-over through `vdp2_sync`) every run, `quiet` (slTVOff writing
  nothing during the call) the tv run, `clear` (Janus's `vdp2_tvmd_display_clear`) the scroll run's TVMD and the tv
  run; the tree at 83546f08 (`--sdk`) fails as `lost` does. The block starts 124 to 159 master cycles after the
  V-blank-in (system.md's SGL: 152) and slTVOff's TVMD lands 124 to 136 after (SGL's: 163 to 171): //? neither
  is SGL's cycle, and nothing hangs on it. **The V-blank-in handler**, from the interrupt to its mask put back:
  before, 897 to 1464 cycles (the memcpy and the lost request in the frames after slSynch); after, 2060 to 2090 in
  frames with the block and 895 to 897 without. The 1170 or so more are the 144 writes that didn't happen before,
  at the native's B-bus timing (//? not measured on the console). On the PC (gcc 16.2, MinGW-w64):
  `sgl_registers.py --cc gcc` prints the same lines as at 83546f08, every state of every function and #270's 5928;
  `--controls` the same 53 controls failing as they must (a word past the shadow keeps its place in the word map,
  so the copy that writes past 11FH still lands in the guard); `sgl_list.py --cc gcc` 26 ok as before, and its
  controls 94 ok, the same as before. On the native, `sgl_list.py` passes and
  `sgl_system.py` fails only intf_f1_6400, which is #551's.
  **Not measured:** Linux and macOS (the join's), the console.

### libsgl writes the VDP2 only through Janus's register-level calls (#581, 08-12-2026)

- **Janus gains calls that a register's rule can go through whole**, where its setters take a screen or a format and
  write one field: `vdp2_regs_bits_set` (the bits under a mask, in the shadow), `vdp2_regs_byte_bits_set` and
  `vdp2_regs_byte_set` (one byte of a register, an even offset the word's high byte: the SH-2 is big-endian, SH7604
  Hardware Manual 2.2.2, p. 18), `vdp2_regs_word_set` and `_get`, and `vdp2_regs_write_now` (the shadow's word sent
  to the VDP2 during the call), all in `vdp2/map.h` with the register offsets of ST-058-R2 16.1. The VDP2's registers
  are write-only (16.1, p. 296-314), so a change under a mask is made in the shadow and never read back.
- **The rotation parameter tables, the coefficient table and the back colour** are three calls that take the
  address from their caller: `vdp2_scrn_rotation_tables_set` keeps a pointer to two 60H-byte tables in the caller's
  memory and `vdp2_scrn_rotation_tables_sync` copies them at each V-blank-in, table B 80H after A;
  `vdp2_scrn_coeff_table_write` writes longwords to VRAM; `vdp2_scrn_back_color_address_set` writes the colour and
  BKTAU and BKTAL as the whole address in words, BKCLMD (bit 15) cleared (ST-058-R2 7.2, p. 176: 25E3FFFEH gives
  12F1 FFFF). Each longword goes as two word writes, the high word first, because the CPU's longword to VDP2 VRAM
  is the same two words on the B-bus (ST-058-R2 1.2, p. 3) //? and whether the VDP2 sees a difference isn't measured.
- **The tables' address is the caller's, not RPTA's.** ST-058-R2 6.3 (p. 158-159) has the VDP2 read table A at RPTA
  with RPTA6 clear and table B with it set; SGL, given 0x25E10080, copies table A to 0x25E10080 (scroll.md), where the
  VDP2 reads B. A call that took the place from RPTA would change what SGL's programs see, so libsgl passes SGL's
  address and Janus copies to it as given.
- **Not a new rule in Janus:** these calls write what they're told, so every rule stays libsgl's and the setters with
  their own rule (`vdp2_scrn_*`) are unchanged. They were written for libsgl but carry our names and nothing of
  SGL's (`sgl_names.py` passes).
- **Measured** (PC, 08-12-2026): `sgl_registers.py --cc gcc` (MinGW-w64 gcc 16) prints the same lines on cd610b07
  and with this change, every function's states 0 differences and #270's 5928; `--controls` the same lines, its 52
  controls failing as they must; `sgl_janus_candidates.py` the same lines, its control included; `sgl_names.py`
  passes with its five controls; `vdp2_test` (MSVC) 101 checks ok, the
  16 new ones against the manual's offsets (MSVC pads `vdp2_ioregs_t` to 296 bytes, so the test doesn't use
  `offsetof`); `regs_controls.py`'s six controls (the bits outside the mask written, the bytes swapped, the register
  after the one named, the low word first, table B at 60H, BKTAU cut to its bank) each fail only their checks.
  On the native (s484-base's chevoz_headless): `sgl_handover.py` passes, the six runs and #250's nine slTVOff and
  slTVOn steps; its controls fail, `lost` in 43 places, `quiet` in 5 (tv steps 1, 4, 5, 7, 8), `clear` in 33.
  Printed, not judged: slTVOff's TVMD lands 145 to 152 master cycles after the V-blank-in (124 to 136 with #571's
  direct write: the two calls cost about 20; SGL's 163 to 171); the block starts 126 to 152 after (#571: 124 to
  159); the V-blank-in handler takes 2062 to 2101 cycles with the block and 901 to 904 without (#571: 2060 to 2090
  and 895 to 897; the rotation tables' sync call is in every frame). //? None of these is the console's.
  **Not measured:** Linux and macOS (the join's), the console, and the scroll functions' cost in cycles against the
  direct writes they replace (only slTVOff's is above).
- **Step 1 of #581.** libsgl still computes the values it hands these calls (the plane split, slPage's bits, the
  rotation coefficients, slScrAutoDisp's cycle patterns, the ORs past the field). Under #484's rule, each of these
  becomes an option of Janus's or a marked `SGL exception:` step in libsgl, by group, in issues of its own.

### libmic3d lights a face flat and cues depth (#574, 08-12-2026)

- **Two render flags with our names, beside the light by vertex.** `RENDER_FLAGS_FLAT_LIGHTING` gives each
  untextured face with an RGB code one colour from the lights on and the face's normal (`mesh_t.polygon_normals`, in
  the mesh's axes); `RENDER_FLAGS_DEPTH_CUE` gives each face a Gouraud table by its depth (`render_depth_cue_set`:
  the tables' address, how many, near and far). The arithmetic is written in `mic3d.h` and the code is `shade.c`.
  Either flag turns RENDER_FLAGS_LIGHTING's tables off for the mesh: a face has one CMDGRDA.
- **The flat colour is the colour the VDP1 would draw from the vertex light's entry**, not a new rule: the light
  turned into the mesh's axes (W = L R, as the vertex light's), the entry e_c of a vertex whose normal is the
  face's, and out_c = clamp(color_c + e_c - 16, 0, 31) (ST-013-R3, Gouraud Shading Processing, p.64, Table 5.3).
  So a flat face and one lit by vertex with four equal normals are the same colour, and the flat one costs no table
  and no Gouraud pass. Only an untextured face with an RGB code takes it: the VDP1 calculates colour only on an RGB
  code (§6.4, p.93) and a textured face's CMDCOLR isn't its colour. //? A textured face lit flat would need a table of
  four equal entries; not done until a program asks.
- **The depth is the face's sort list**, the one `render_mesh_xform` already worked out for it (a cut face's quads
  each their own), so the cue costs no second depth. near and far go through the same key the sort lists use, worked
  out again for each mesh, and the levels are spread evenly between: step = count 2^16 / span by the CPU's divider,
  level = (key - k0) step / 2^16 floored and kept from 0 to count - 1. CMDGRDA is the address over 8 (§6.8, p.106).
  The table goes out unturned whichever corner the face starts at (one with four equal entries shades evenly).
- **libsgl keeps slLight and slSetDepthLimit** (#508's polygon.md): SGL's UseLight is one light's index, (10000H -
  d) / 1000H, in every colour mode, where ours sums up to three lights' reach times colour on RGB codes only; its
  depth level is the key less near shifted right, where ours spreads the levels between near and far. The results
  differ, so libsgl can't call these (libsgl/README.md). Replaced by #580 (below): both rules are libmic3d's
  options now, and libsgl calls them.
- **Measured** (native, s484-base's chevoz_headless, 08-12-2026): `py sdk/tests/mic3d/face_shade.py <build>`, a disc
  of 27 one-quad meshes (15 lit flat by five light sets and four rotations, 9 depth cued from 50 to 600 units, 3
  both) and a floor quad cut by the near plane, every CMDCOLR, CMDPMOD and CMDGRDA as the script works them out in
  integer arithmetic from the header's rule (the view distance is exactly 160: the sine table's entries 128 and 384
  are both 46340). `--control`: a shade.c whose normal isn't turned into the mesh's axes fails in 9 colours, one whose
  level isn't kept in 0..count - 1 fails in 6 CMDGRDA (five faces and the floor's 0x1FFD); nm shows each control's
  copy linked in place of the library's.
- **Frame times with the flags off** (native, master FRT ticks of the timed frame, A B B A against 83546f08, every
  run of a build the same figure): mic3d_f0-2 2429, 2480, 2481 -> 2476, 2534, 2538; light0-4 3745, 3756, 3736, 2498,
  2482 -> 3789, 3805, 3790, 2560, 2538; near0, 2 and 4 4536, 4765, 2947 -> 4602, 4826, 3009 (+1.2% to +2.5%, 44 to
  66 ticks); mic3d_dual's means 18026.1 -> 18129.9 us master alone, 15768.1 -> 15868.8 split, slave 4279.0 ->
  4279.4 (+0.6%). mic3d_perf: interval A 336900 ticks before and after. Not put on an instruction: two other
  builds moved it both ways (`__shade_face` before `__sort_insert`, wrong as the next point says, gave f1 +76 but
  light0 +24 and dual's master +4 us; render_t's new members moved to its end gave f0 +37, light0 +45, near0
  +92), so some of it is where the code lands (#111's layouts moved the same discs 1-2%) and some is per face
  (dual's 0.6%; `shaded` and the depth kept across the face's calls are a guess, not shown); the native has no
  profile by function to part them (proposed).
- **`__shade_face` goes after the light processor.** Before `__sort_insert` it isn't the same: the processor
  without light gives every Gouraud face's slot to `__gst_slot_calculate`, so the depth cue's CMDGRDA came out
  relative to gst_set's base (0x2000 -> 0x17FC with gst_set at 7BFE0H, face_shade's 12 cued faces failing).
- **The checks** (`sdk/README.md`'s mic3d list on the native, 58 runs with their controls): all pass on 83546f08 and
  with this change, and face_shade's two with it.

### gamemath's fast unit vector: a table's guess and two Newton steps, an option beside the exact one (#588, 08-12-2026)

- **The option** (`fix16_vec3.h`, `fix16_vec2.h`): `fix16_vec3_normalize_table_newton2`,
  `fix16_vec3_normalized_table_newton2` and their `fix16_vec2` pair, named for what they do. The exact functions
  stay what a program gets unless it asks (Sebas, 08-12-2026: not a rule that rough but fast wins, a flexibility
  for a program that needs the cycles back). No `_start` / `_end` pair: there is no DIVU division to overlap.
- **The shape of Quake III's fast inverse square root, not its trick.** The trick reads a float's exponent; the
  SH-2 has no floats, and #136's scale already is the exponent: the scaled vector's squared length S is in
  [2^24, 3 * 2^26). A table of 88 guesses of 2^42 / sqrt(S) indexed by S >> 21 (8 to 95), each the guess whose
  relative error is the same at both ends of its range (`gen_vec_newton.py` writes it from that rule, in integers),
  then two Newton steps on 1 / sqrt, three `dmuls.l` each: no square root loop and no DIVU. The components are the
  exact one's, the scaled ones times the reciprocal, rounded. The guess is off by up to 2.94% (index 8), the first
  step leaves 0.13%, the second 2.6e-6.
- **88 entries (352 bytes) and two steps.** The reciprocal's largest error at the ends of every entry's range, in
  `gen_vec_newton.py`'s arithmetic, on a unit component: 0.17 steps, under the rounding's half; 44 entries
  (S >> 22) 2.2 steps; 176 entries (704 bytes) 0.011 steps at the same cycles, twice the memory; three steps 0.011
  from 22 entries, a step's cycles more. One step needs 1408 entries (5.6 KB, past the SH-2's 4 KB cache) for 0.37
  steps and 2816 for 0.09; 88 entries and one step leave 86 steps.
- **Its error is stated in the headers and the test reads it from them:** each component within 0.79 steps of the
  exact unit vector (0.77 for a 2-vector): half a step of rounding, 0.17 of the guess and the steps, 0.11 (0.09) of
  the scale's cut to 21 bits, 0.01 of the other cuts; the unit vector's length within 1.04 steps of 1.0 (0.88).
- **Measured** (`py sdk/tests/fix16_vec_newton.py build/ref`, Windows, s484-base's chevoz_headless, 1500 frames,
  09-12-2026), against the exact unit vector worked out with Python's integers, over both ends of every entry
  (88 for a 3-vector, 56 for a 2-vector, each within 191 units of S of its end, 9.1e-5 of a range), a sweep of 256
  across fix16's range and the named ends: the largest component error 0.53 steps and length error 0.70 (3-vector),
  0.52 and 0.62 (2-vector); the exact functions on the same vectors 0.53 and 0.69, 0.51 and 0.60. Every unit vector
  is `fix16_vec-internal.h`'s arithmetic exactly, and normalize and normalized agree. Controls, the same code on the
  same disc: one Newton step fewer 86 steps, each index reading its neighbour's entry 12 steps; nm finds
  `_control_vec3`, `_control_vec2`, `_control_reciprocal` and `_neighbour_table` beside the option's functions.
- **The cycles of one unit vector**, the exact against the option, interleaved (xnnx nxxn, each first in half the
  pairs), the call taken out, the option faster in all 16 pairs: 3-vector 290 against 555 for vectors already in
  [16.0, 32.0), 350 against 615 over every scale of fix16; 2-vector 180 against 434, 265 against 517. The Newton
  loop unrolled (`#pragma GCC unroll`: GCC's -O2 had kept it a loop) took 10 cycles off, the same unit vectors.
  What is left of the option's cost is mostly the scale both share (`_vec3_scale` calls libgcc's `__ashrsi3`
  three times and saves seven registers).
- **Unchanged:** `fix16_vec3.py`, `fix16_vec2.py` and `fix16_sqrt.py` print the same before and after (23, 25 and 25
  lines, fix16_sqrt's 306.1 cycles a root included); `fix16_vec3_cxx.py` and `fix16_mat33_cxx.py` pass with the new
  prototypes. **Not measured:** Linux and macOS (the join's), the console.

### libmic3d's one light's level and levels by a shift; slLight and slSetDepthLimit over them (#580, 08-12-2026)

- **Two rules more, each an option stated by its arithmetic, the defaults as they were.** Flat lighting takes
  `light_flat_rule_set(LIGHT_FLAT_RULE_ONE_LEVEL, id)`: light id alone, d = W_id . n, the level (10000H - d) / 1000H
  from the face's front and (10000H + d) / 1000H from its back, floored and kept in 0..31, each channel moved by it
  less 16 and bit 15 set. The level is a Gouraud entry (ST-013-R3, p.64, Table 5.3): 16 leaves the colour, a
  normal against the light seen from the front brightens by 15, so a program can light a face by one light's angle
  alone, from both sides. The depth cue takes `render_depth_cue_shift_set(gst_base, near, range_log2,
  levels_log2)`: 2^levels_log2 levels over 2^range_log2 keys from k0, so level = (key - k0) / 2^(range_log2 -
  levels_log2) floored, kept below 2^levels_log2, plus the first table's CMDGRDA: levels of a fixed depth in sort
  lists, where the even spread fits a count between two distances. `LIGHT_FLAT_RULE_SUM` and
  `render_depth_cue_set` stay the defaults, and `render_depth_cue_set` puts the even spread back.
- **The side seen is the screen's**: a face's back is the side the back face test culls, worked out in render.c
  before `_pipeline_polygon_orient`, whose swaps mirror the corners (one swap turns the winding over), and for a cut
  face from what is left of it (`_clip_backface_cull_test`, the same plane). Only with the one light's rule on
  (`sided`, once a mesh): no other mesh pays the test.
- **The arithmetic is functions of their inputs alone, `mic3d/shade_rules.h`** (`light_level_one`,
  `light_level_color`, `light_level_one_color`, `render_depth_shift_grda`), static inline in a public header that
  needs only gamemath's fix16 vectors: shade.c calls them, and so does libsgl's `polygon.c`, on the SH-2 and on
  the PC (`sgl_list.py --cc`, with `-I libmic3d`; libsgl's build takes libmic3d's folder after libjanus's,
  `libjanus.cmake`). `light_level_one_color` turns the light into the mesh's axes itself (gamemath's
  `fix16_mat33_vec3_mul`, row k of the turn times the light), so its caller passes the light as it was given.
  With range_log2 below levels_log2 the same arithmetic is (key - near) times 2^(levels_log2 - range_log2); a
  64-bit shift past 63 places, and a left one past 31, is held where every bit is already out; near is 64 bits, so
  a near past every key gives level 0 with no clamp.
- **libsgl passes SGL's values and computes nothing** (the s484b rule): slLight keeps SGL's light as given and
  slSetDepthLimit(near, depth, step) its three values as given. Each UseLight face calls `light_level_one_color`
  with the model's matrix rows (SGL's MATRIX rows are a fix16_mat33_t's: row k times the light is its component k
  in the model's axes, the same 64-bit sums floored as `_sgl_dot3`), the light, the face's normal, its Single_Plane
  test's side and its colour; each UseDepth face calls `render_depth_shift_grda` with near, depth as range_log2,
  step as levels_log2 and slSetDepthTbl's table number (0). No difference is an SGL exception: both rules give
  every record polygon.md has. Two things change in libsgl, neither seen
  by a record: **bit 15 is set** on a lit face whatever the colour's was, as polygon.md's verdict on #508's 960
  quads says (the code kept the colour's bit; every record's colour has it set); and **with depth below step** the
  level is the rule's left shift where the code gave every key the top: the same at every depth polygon.md measured
  (z from 86, near 0: (0, 4, 5), (0, 1, 5), (0, 1, 8), (0, 2, 8), (0, 4, 10)), different for a key less than
  2^depth past near, which isn't measured (//? in polygon.c).
- **Measured** (08-12-2026, Windows): `sgl_list.py --cc gcc` gives what it gave before the change, every file with 0
  differences, and its 93 controls fail as they must, the three on `shade_rules.h` (the light's side, the channel
  moved by the level, the shift) in list_models; `sgl_names.py`: libmic3d has no SGL name.
  On the native (09-12-2026, s484-base's chevoz_headless): sdk/README.md's 60 mic3d checks and mic3d_perf pass
  before (cd610b07) and after; `face_shade.py` passes all 40 faces and the floor's quad, and its four controls fail
  in 9, 6, 3 and 2 places (unturned, unclamped, unsided, unkept); `sgl_list.py <build>` gives before's output line
  for line, list_models, list_depth and list_limits included, 0 differences; `sgl_cubes.py` and `sgl_names.py`
  (its five controls) pass.
- **mic3d's frame ticks** (FRT, the "time per frame" the checks print; A B B A, each side's two runs equal tick
  for tick): 46 figures, 40 up and 6 down, from -0.8% (cmdt3 2600 -> 2580) to +4.0% (a subdivide frame 13311 ->
  13840); f0 2476 -> 2482, f1 2534 -> 2565, light0 3789 -> 3826, light1 3805 -> 3786, near0 4602 -> 4639, turn0
  2969 -> 3036, cmdt0 2728 -> 2805. None of these discs takes the new rules, and the default path's code adds a
  test once a mesh, one once a face (`sided`, false) and one once a lit face; the prologue of `__shade_face`
  saves the same registers. What moved is the layout: `__shade_face` grew from 1FCH to 474H bytes (the one
  light's path inlined), so every function after it moved, and render_t's fields after the depth cue's moved 12
  bytes. //? The share of each isn't measured: no control separates them (the one light's path out of line would
  be one).
- **sgl_cubes' hashes moved** (light, depth, texture and their controls): the controls, which take neither rule,
  moved as the discs did, so it is the program, not the rules; each disc still differs from its control (34 and
  35 bytes for light, before and after). //? Why the whole picture moves (the program's size, its start frame)
  isn't measured.
- **Not measured:** Linux and macOS (the join's); the console.

### sprite_turn's corners walked by their sides are an option; SGL's size and sine are exceptions in slDispSpriteHV (#577, 08-12-2026)

- **The arithmetic is `liblayer2d/sprite_turn_fine.h`**, a level under `sprite_turn.h`: the corners to 1/65536 of a
  dot (fix16_t's unit) in 64 bits, the position a fix16_t, the sine and cosine given. It includes only `<stdint.h>`
  (and its .c only `vdp1/corners.h`, itself stdint-only), so it builds on the PC as it is, which `sgl_list.py`'s PC
  run needs: `sprite_turn.h` includes gamemath's and the VDP1's headers, which don't. `sprite_turn_corners_sincos`
  calls it with the position in whole dots and rounds its corners to dots.
- **One option, the corners' rule, 0 the default** (`sprite_turn_t` and `sprite_turn_fine_t` gain `rule`):
  `SPRITE_TURN_CORNERS_EXACT`, each corner from the zoom point, its two whole products summed and rounded once to
  the nearest dot (#573's, what a program gets unless it asks); or `SPRITE_TURN_CORNERS_SIDES_16_16`, A worked out
  and B, C and D walked from it by the turned sides (B = A + one side, D = A + the other, C = B + it), every product
  taken to 16.16 on its own and the dot rounded down: six products for eight, and the corners an exact
  parallelogram. Sebas's word (08-12-2026, through the round's coordinator): it is a choice, the flexibility to
  spend fewer cycles, not an SGL error; its name says what it does. It couldn't be an exception over the default
  either: the floors are inside the sums.
- **SGL's extent and middle zoom point are errors** (Sebas, 08-12-2026: ours is right, SGL's errors are
  exceptions in libsgl, counted): SGL puts B at A plus the whole scaled size, w, where ST-013-R3 Figure 6.2 (p. 75)
  has the last dot at w - 1, and a middle zoom point at half of it, where the VDP1 draws the dot (w - 1) / 2. They
  are not options of sprite_turn. slDispSpriteHV keeps them as one `SGL exception:` over the call: it passes the
  texture one dot wider and taller (`SGL_HV_EXCEPTION_DOTS`), for which our rule gives SGL's far corner, (w + 1) - 1,
  and its middle, w / 2, exact for sides that are multiples of 8 as textures are. Taken out, `sgl_list.py`'s records
  differ in 24695 values (list_corners_turned 14529 words, list_turns 6735 words and the SHA-256, list_sprites 2652
  words, list_sines 767 sizes, list_z 12 returns).
- **SGL's turn sine is an exception too**: slDispSpriteHV's sine (#361) is our truncated sine's quarter table
  (math.c's `_sgl_sine_quarter_get`, gamemath's `fix16_sincos_trunc_step(angle, 1, ...)` after #576) with 2 or 1
  added, the second quarter's step mirrored one early and a NOT in the second half: it differs from ours in 31930 of
  its 32768 steps, the cosine too (mpmath against `sine_table.inc`). sprite.c marks it `SGL exception:`, and
  sgl_list's controls take each piece out.
- **Not #577's**: the zoom code read from dir (an invalid one taken as the center), CMDCTRL and the coordinate
  limits stay in sprite.c as they were; they are #587's (liblayer2d: a sprite's command words, dots and limits),
  after round s484b.
- **Why a lower level and not only the option in `sprite_turn_t`**: SGL's position has a fraction, and its limits
  are compared with the corners before their dot (sprite.md: the fraction of a turned corner decides one record's
  return), and a scaled side can pass 32 bits. Our whole-dot call can't give either. The products are 32 x 32
  (dmuls.l) when the offsets fit 32 bits, 64 x 32 when they don't.
- **The default is unchanged**: its dot is floor(fine / 2^16 + 1/2) with fine = P + floor(sum / 2^16), which is
  floor((P + sum) / 2^32 + 1/2), the rounding of #573, because the half is a whole number of fine units. The one
  assert that moved: a scaled offset of 32768 dots or more is no longer stopped by itself, only a corner outside
  int16_t is (the fine level takes sides up to 2^29 dots).
- **libsgl's slDispSpriteHV calls `sprite_turn_fine_corners`** with SPRITE_TURN_CORNERS_SIDES_16_16 and the
  exception's size, checks its limits on the fine corners as before and takes each dot with `sprite_turn_fine_dot`.
  sprite.c keeps its two exceptions and, until #587, SGL's zoom code, its limits, CMDCTRL and the corner put first;
  the corner arithmetic and `_sgl_hv_product` are gone. It includes the header by its path in Janus's tree, as libgame2d
  includes liblayer2d's, and `saturn.cmake` links liblayer2d after libsgl for a program that takes sgl.
- **Measured** (Windows, 09-12-2026, s484-base's chevoz_headless, 1200 frames):
  `py sdk/tests/sprite_turn/sprite_turn.py build/sdk --controls`: ok. The default disc as before (18432 entries,
  every corner the header's rule and within half a dot of the true rotation; tables and frame), and
  sprite_turn_sides, built with SPRITE_TURN_CORNERS_SIDES_16_16: 18432 entries of that rule worked out in Python
  (`corners_rule`), every corner within a dot of the true rotation, its six sprites' tables and frame;
  `corners_rule` with the default equals `corners_header` in all 18432 entries. Controls: the old three as before
  (apart 10316 entries, moved fails its tables and frame, corners_apart against the real dump 10316), and
  sprite_turn_sides' dump against the default rule fails in exactly the 18151 entries the script predicts. nm: LTO
  puts `sprite_turn_fine_corners` inside `sprite_turn_corners_sincos`, which every disc but apart has. On the PC,
  gcc's build of `sprite_turn_fine.c` gives Python's rule in all 18432 entries for each rule.
  `py sdk/tests/sgl_list.py --cc gcc`: 0 differences in every record, as at cd610b07 (list_turns' 1280 commands, its
  80 fraction cases among them, and the 65535 angles' SHA-256; list_sines' 3039 cases; list_corners_turned's 3071
  commands). `py sdk/tests/sgl_list.py build/sdk` (native, 6 min 32 s): ok, 0 differences in every record (list_turns'
  1280 commands, list_sines' 3039 cases, list_corners_turned's 3071 commands, list_sprites' 1602 commands, list_z's 128 cases;
  the SHA-256 left out, as always).
  `py sdk/tests/sgl_list.py --cc gcc --controls`: ok, 94 lines and no FAIL (93 at cd610b07: its "each product
  rounded on its own" control is now two, sprite.c passing SPRITE_TURN_CORNERS_EXACT, which fails in list_sprites,
  list_turns and list_corners_turned, and SGL_HV_EXCEPTION_DOTS 0, which fails in those and in list_z and
  list_sines); SGL's sine's controls (the mirror one step early, the NOT, the + 2) fail as before.
  `py sdk/tests/sgl_names.py build/sdk`: PASS, liblayer2d has no SGL name.
  **Not measured:** Linux and macOS (the join's); the console; the cycles of slDispSpriteHV before and after (it now
  calls through a function and checks which multiply each call takes; its products were all 64 x 32 before, and are
  32 x 32 now when they fit).

### draw_list in the program's memory; libsgl's list over it (#579, 08-12-2026)

- **`draw_list_work` is a second way into liblayer2d's list, not a change of `draw_list`'s** (`draw_list_work.h`): the
  program gives the memory and the choices, `draw_list_work_t`: the entries (each command's table in one, of the size
  it gives, at least 36 bytes for the table, the key word 16 and the link word 17), the bytes of each of two halves
  that alternate at each close, the SCU's indirect table (its array and length), how many of a table's words are sent,
  the window slots, the end's words, and the DMA level. `draw_list` and its defaults are unchanged (`draw_list.c`
  isn't touched): its tables are made from its own description in Janus's heap and go through `vdp1_sync_cmdt_put`,
  which is what a program that doesn't care about the memory wants. Two modules rather than options in `draw_list_t`
  because the two share nothing but the VDP1's tables: where a command lives, who writes its words, how it is sorted
  and how it reaches VRAM are each different.
- **Only the words the program gives are written.** A command is the entry's words as the program left them:
  `draw_list_work` writes only the key and the link, past the table. Each transfer is `sent_words` words (15 for SGL:
  the VDP1 reads 1EH bytes of a 20H table, ST-013-R3, Command Table, p. 24, so the 16th word keeps what VDP1 VRAM
  held, as SGL's does, sprite.md). The head tables and the end are `draw_list_words_t`: sixteen words and a mask, and
  only the masked words are written to VRAM.
- **The near limit is a shift of a distance the program keeps** (`draw_list_work_near_set`): a pointer, read at each
  take, so libsgl's slPerspective needs no call (polygon.md: SGL's near plane is the screen distance shifted by
  slZdspLevel). A window's far limit is near plus whole units, as #572's.
- **Order**: the k-th command taken is the half's k-th entry from its last; a model's faces, drawn at the close, come
  after the sprites taken before the model was called (`draw_list_work_place`), from either end
  (`DRAW_LIST_WORK_FROM_FIRST` for slPutPolygon, `FROM_LAST` for slDispPolygon). Each window's order is sorted by a
  two-pass radix on the 16-bit key, from the greatest down, equal keys in call order; nothing moves in memory, the
  SCU's table gives the order. A take after a command drawn from the last end returns NULL: the taken ones are then no
  longer the last entries in a row (the API says so; libsgl never does it, its faces are drawn at the close).
- **The SCU and VDP1 VRAM are reached only through `draw_list_work_bus.h`**, so the module builds on the PC, where
  `sdk/tests/draw_list_work` and `sdk/tests/sgl_list` give their own bus. The Saturn's is an indirect DMA at level 1
  (BUS_B, 2-byte stride, the table's address kept), as libsgl measured on the native (#509).
- **More options of the same kind**, each named for what it does, its default ours: a later window refused
  (`DRAW_LIST_WORK_WINDOW_LATER_REFUSES`; the default replaces it), the records of what is drawn at the close in a
  reserve the program gives (`draw_list_work_reserve`: no heap, walked in call order, a draw function of the program's
  called for each; past it the call is refused and counted, as the command and point limits,
  `draw_list_work_refused_get`), the corner a command of four corners starts at
  (`DRAW_LIST_WORK_CORNERS_FIRST_INSIDE`, its first corner inside the window; with none inside, or by default, as
  given: no rule of the hardware's makes another the better start), and a command over the screen at each frame's
  start (`DRAW_LIST_WORK_CLEAR_EACH_FRAME`, the program's words, its corners from the first window's local coordinates
  and the screen's size, skipped in the modes the program lists).
- **libsgl passes SGL's choices and computes nothing** (#484's rule): SpriteBuf's halves of 36-byte entries, SortList
  as the SCU's table, MaxPolygons as the command limit and MaxVertices as the point limit, slZdspLevel's 1 to 7 as the
  shifts taken, 15 words sent, the system clip and local coordinates as the head tables with system.md's words, END's
  words, slWindow's refusal once a second window is set, 512 model records (the most a frame of sgl_list.py's records
  needs is 459; until now they grew on Janus's heap and no frame was refused for its count of models), the first
  corner inside, and with a negative frame count the clearing command skipped in TV_704x480 (whether the hardware
  needs the skip is #589's console probe). The one SGL error kept on top of the calls is marked `SGL exception:`: with
  all four corners outside, SGL starts at a corner of its own rules (4068 of list_corners_out.txt's 8191 calls, 2090
  of list_corners_turned.txt's 3071 commands, 2124 of list_corners_quads.txt's 3072 quads); ours leaves the command as
  given. SortList written past its size, an error of SGL's, isn't reproduced (as before). Not checked by
  draw_list_work, as SGL doesn't: entries past the half (SpriteBuf's size is the program's choice; past it, the
  entries are written outside it, as SGL's are). //?
- **Measured** (Windows, 08-12-2026): `py sdk/tests/draw_list_work.py --cc gcc`, 7 runs (options, limits, corners, as
  given, clear, clear skipped, records) with 0 differences, and `--controls`, 39 controls each failing with an object
  of its own; `py sdk/tests/sgl_list.py --cc gcc`, the same ok lines as cd610b07's, 0 differences, and `--controls`,
  94 controls failing as they must (93 on cd610b07; the new one, the first corner inside); on the native (`py
  sdk/tests/sgl_list.py build/sdk`, s484-base's chevoz_headless), 24 results with 0 differences and its 5 controls
  failing, `--wrong` passing; sgl_names, sgl_events, sgl_cubes, draw_list_windows, draw_list_heap, layer2d,
  primitives, features and limits pass with their controls. sgl_system's intf_f1_6400 (mid's 12 calls in 6 slSynch
  where the record has 6) and sgl_math's #256 seven fail the same on cd610b07.
- **What it costs** (`sgl_list_cost.py` on the native, cd610b07's list.c against this one, before, before, after,
  after, each the same both times; the emulator's cycles, //? not the console's): slSetSprite 204 -> 232,
  slDispSprite4P 703 -> 707, slDispSpriteHV 274 -> 314, slPutPolygon of a cube 419 -> 565 (its record reserved), the
  close of 32 sprites and a cube 22582 -> 23550, of 256 sprites and a cube 82446 -> 87566, the send 910 -> 2206. A
  first version divided the work area's sizes at every entry reached, and its close of 256 took 257206 (the SH-2 has
  no divide instruction): they are read once a frame now. The send's 1296 more cycles, once a frame, are proposed as
  their own issue.
- **Not measured:** Linux and macOS (the round's join); the console.

### gamemath's sine, cosine and tangent of a 16-bit angle; libsgl's sine and slPerspective over them with SGL's exceptions (#576, 08-12-2026)

- **The rule** (`gamemath/fix16/fix16_trig_trunc.h`): for the angle a, 65536 a turn, the true sine, cosine and
  tangent of 2 pi a / 65536 times 65536, truncated toward zero, as a fix16: `fix16_sin_trunc`, `fix16_cos_trunc`,
  `fix16_sincos_trunc`, `fix16_tan_trunc`. The tangent gives `FIX16_TAN_TRUNC_POLE` (7FFFFFFFH) at a quarter and
  three quarters, where the true one has no value. Truncation is odd, so the quarter wave's mirrors are exact and
  the tables hold a quarter (32 KB the sine's, 64 KB the tangent's, each in its own object file), written by
  `gen_trig_trunc.py` from the rule in integers scaled by 2^256, with a margin check of 2^-128. gamemath's older
  `fix16_sin`/`_cos`/`_sincos`/`_tan` (1024 steps) are unchanged and are the test's control.
- **The choices, options of ours** (libsgl passes the option and its raw value, computes nothing):
  `fix16_sincos_trunc_step(angle, step_shift, ...)` takes a turn of fewer steps, the angle's low bits cleared (SGL's
  sine: 32768 steps, step_shift 1); `fix16_angle_table_nearest_get` reads a caller's table at the nearest step;
  `math3d_view_distance_tan_calc(width, tan_half)` is (width / 2 << 32) / |t| rounded down, 7FFFFFFFH when t is 0
  or past it; `math3d_view_distance_fov_calc(width, fov, step_shift)` takes the field of view at its nearest step
  and that step's half's `fix16_tan_trunc` (slPerspective: step_shift 3, j = (a + 4) >> 3, the half 4j).
- **SGL's errors, kept over the call** (Sebas, 08-12-2026: ours stays right; where SGL's values are wrong libsgl
  keeps them on top of the call, marked `SGL exception:` and counted). Against the rule, SGL's sine differs at 2 of
  its 32768 steps (3/8 and 7/8 of the turn, B503 in size where truncation gives B504), its cosine at 3891 (those
  two a quarter before, and 3889 of the last eighth's 4096 steps, larger by 1 to 9), slPerspective's T(j) at 5622 of
  8193, from j = 2052 to 8191 (every T(j) up to 45 degrees is the rule's). They are not a rule: none of three
  candidate rules for the tangent above 45 degrees fits more than 306 of its 2047 values. `gen_sine.py` and
  `gen_tan.py` find them by comparing spec/'s values (math.md's sine, `records/slPerspective.txt`) with gamemath's
  tables, write them with their counts into `sine_table.inc` (two lists and the last eighth's additions, 2 KB) and
  `tan_table.inc` (SGL's T(j) from 2052 to 8191, 0 where gamemath's is SGL's, 24 KB), and check that gamemath's
  values with the exceptions rebuild math.md's and the record's SHA-256. `py sdk/tests/sgl_trig_count.py` gives the
  counts, `--list` every entry. libsgl's own quarter table (16 KB) and tangent table (32 KB) are gone.
- **Left for later:** an entry taking the sine and cosine from the caller for every gamemath function that takes an
  angle (the rotations of fix16_mat33 and fix16_mat43, the quaternions): #590.
- **Measured** (Windows, the native emulator of `build/s484-base`, 08-12-2026): `py sdk/tests/fix16_trig_trunc.py
  <build>`: all 65536 angles exact for sin, cos, sincos, sincos1 (step 2), tan, the table at the nearest step of 8,
  256 and a turn, the distance from a tangent and from a field of view (320 dots), each hash block against the exact
  values worked out in Python; each control misses (the 1024-step functions, every angle for the step, the step
  below, the distance rounded to the nearest, the field of view's step below: 16 of 16 blocks, 8 for the table of a
  turn) and 2 of the 15 named distances. A call with its loop and hash: `fix16_sincos_trunc` 113.5 cycles against
  `fix16_sincos`'s 64.8, `fix16_tan_trunc` 67.6 against `fix16_tan`'s 76.7. `sgl_math.py`: the same 23 of math.md's
  30 and the same differences word for word before and after; its slRotY + slTranslate + slCalcPoint loop 499.3
  cycles before, 479.2 after (-20.1, -4.0%), timed interleaved before, after, after, before with the same ticks
  each time. `sgl_list.py` gives the same 58 lines on the native and the same 34 on the PC (`--cc gcc`) before and
  after; its PC controls all fail as they must, the same 115 lines but for the renamed third perspective control
  (SGL's exceptions above 45 degrees), the three in list_z, whose 120 degrees (j = 2731) is an exception. On the PC
  `sgl_registers.py` (89 lines, the #270 5928 states) and its controls (54 lines, all failing as they must) and
  `sgl_math_records.py` (3 lines, its exit 1 of before: slInversMatrix 492 of 646, slLookAt 46 of 83) are byte for
  byte the same before and after. Linux and macOS: not measured here, the join's.
  `sgl_names.py` passes (no SGL name in any library, its five controls fail).

## Hardware on the bench

- US Saturn **Model 2** (MK-80000A).
- **SAROO**, firmware 0.9 (bought 11-2026). Before updating its firmware, write down which games
  work: each SAROO firmware is known to break games.

## Dead hypotheses

- **The SCSP timers' count set at the TIMx write, as ST-077-R2 p. 94 reads** (06-12-2026, #289). b6de3b72 made it
  so, and `scsp_timers` on the console put every first request one count later: 255.28-255.98 samples for TIMA 00H
  at TACTL 0, where the count from the write gives 254-255. The write is taken by the timer's next count.

- **render_t's members from #111 and #417 moved to its end, to put the hot ones back within MOV.L's short reach**
  (05-12-2026, #111). The display block (display_t, clip_x/clip_y, fov_angle, ortho_scale, near_level, far_level,
  sort_count) sits between the settings and the rendering block, so mesh, cmdts and the rest moved past the 60
  bytes MOV.L @(disp,Rn) reaches (SH7604 manual: a 4-bit displacement times 4). Layout B put the display block and
  last_cmdt_count after the sorting block; layout C the display block alone. On the native (the round's
  chevoz_headless, 9b621fac), 38 of tests/mic3d's discs, ABBA and BAAB, master FRT ticks of the timed frame from
  frame_time.h's record: every run of a build gave the same figure, and the VDP1 VRAM hash was the same for A and B
  on every disc. B: mean -0.18%, median -0.43%, faster on 23 of 34, slower on 11; the cmdt discs 0.9% to 1.9%
  slower, light3 and light4 0.6% and 0.9%. C: mean -0.19%, the cmdt discs as slow, so last_cmdt_count's place isn't
  their cause. Neither is faster everywhere, so the layout stays as #111 left it. mic3d_pool0 and pool2 differ in
  the frame and VDP2 only by their assert screen's registers and addresses (the same assertion). Not measured on a
  console.

- **`mic3d_dual`'s split master at #244 as the native's uniform shortfall, or as the master's loss to the slave's
  fetches** (29-11-2026, #323, #328). With #323's charges the native's split master still gains 299 us at #244
  where the console's gains 1,174. A diagnostic build charging every instruction fetched from the cache 20% more
  (the native is about 19% short of the console on cached work, #116, #227) gives 0d9b6e9 1.22 and b1a4cea 1.20,
  not the console's 1.21 and 1.14; its control, the charge at 0, gives the plain build's figures. Adding to each
  slave fetch's bus time the 1.04 cycles the console's master loses past the model (bus_timing's
  M_HWRAM_RL_S_NOPS_CT, 14.26 against 13.40) moves the split master 0.1 us. Neither diagnostic was committed.

- **The Windows toolchain's off_t fix in crosstool-ng's own host flags** (18-11-2026, #68).
  GCC's lto-plugin is built with a 32-bit off_t on Windows and binutils with a 64-bit one, so the
  plugin claims nothing; rebuilding only the plugin with `-D_FILE_OFFSET_BITS=64` fixes it, and hello's
  A.BIN comes out identical to Linux's. Passing `-D_FILE_OFFSET_BITS=64` and `-static` to all the host
  code instead (`CT_EXTRA_CFLAGS_FOR_HOST`, `CT_EXTRA_LDFLAGS_FOR_HOST`) fixed single objects but not
  archive members: A.BIN 73924 bytes instead of 70796, 27 LTO partitions instead of 210, libyaul.a's
  members linked as regular code. Which of the two flags does it was not isolated.
- **libmic3d's x off by 0.59 on htmlsaturn as an emulation fault of the SH-2** (21-11-2026, #109).
  In #109's first runs every screen x libmic3d left in VDP1 VRAM was about 0.59 of the float
  projection's and every y was right. A fault in the emulated DIVU or MAC would have hit both, since x
  and y share the division and the dot product. The ratio is 1 / |forward| instead: `camera_lookat`
  normalizes `position - target` with `fix16_vec3_normalize`, whose squared length overflows fix16
  (32767) from a length of 181 on; with the camera 223.6 from its target the forward row came out
  about 1.7 long, which scales x and leaves y. With the target 111.8 away on the same line, every
  vertex fell within one pixel. The hardware would compute the same. `scene.h` kept that short target
  until #136 fixed `fix16_vec3_normalize` (28-11-2026); its camera looks at the origin again.
- **Two project builds from the same `sdk/` at once stopping each other** (26-11-2026, #204). On
  25-11 a test's own project build stopped with `ninja: build stopped: subcommand failed` while
  another heavy build ran, and passed alone; memory and files the builds share were the guesses. On
  Windows (32 threads, 64 GB), four builds of the tls test's project at once, eight rounds, and then
  lwram's, region's and tls's at once beside the SDK built from nothing in WSL again and again (10
  times), each with ninja's default jobs: 0 of 56 stopped, and Windows never had less than 10 GB of
  physical memory or 52 GB of commit free. No configure or build of a project writes outside its own
  binary folder (`saturn.cmake`, `libjanus.cmake`): the SDK sources, the host tools and the toolchain
  are only read. The build that stopped on 25-11 at 19:27 compiled the main tree's `sdk/`, which held
  #39's lwram sources before they were committed (lwram.py stops earlier without its project; they
  were committed at 20:03 in a worktree and reached the main tree at 20:18), while two sessions
  worked on #39 at once. //? A tree another session edits during the build is the guess left, not
  measured. The tests print the failed step now (`sdk/tests/buildlog.py`), so the next stop says
  which.
  27-11-2026: lwram's and tls's builds at once, four rounds, beside four other sessions' builds: 0 of
  8 stopped (8 to 12 GB of physical memory free). The project-build stops logged since 26-11 all
  printed their step and none is this one: `satasset: unknown format 'song'` and, for cjson.py on
  27-11, `satdisc: subdirectories are not supported yet` (host tools in `build/tools-msvc` older
  than the tree), and link errors of work in progress. Host tools older than the tree are dead for
  25-11 too: the strings format the text tests need came at 17:25, but at 19:24 `i39base` built
  those steps with the same `build/tools-msvc`, and lwram's control built at 19:30. One mechanism is
  shown, not tied to 25-11: a host tool rewritten in place during a project build (as another
  session's rebuild of `build/tools-msvc` does) stops it at a `satdisc` or `satasset` step with
  "the process cannot access the file because it is being used by another process", two of two
  times, on a copy of the tools. A runner that keeps only the end of a test's output cut cjson.py's
  failed step off, so `buildlog` puts the steps last and names them in its last line.
- **The native's SCI or SMPC losing characters after a program calls SGL's SMPC functions** (29-11-2026,
  #252). On the native, the spec side's probe printed `ret1=` then `F` and seven zero bytes after
  `slCheckIntBackSet`, `slRequestCommand`, `slSetPortDir2`, `slSetPortSelect1` or `slSetPortSelect2`. The
  SCI sent what the CPU wrote: `--sci-out` has each of the eight bytes 29,440 cycles after the one before,
  as every character at 9600 bit/s (#149), and each TDR write leaves as one character (SH7604 manual
  13.3.2 step 3, p. 359). The SMPC is out of it too: against the same binary with the call turned off by
  one data byte, the 2,800 SMPC accesses `--events` holds from frame 690 to 760 (IREG0-2, COMREG, SF,
  OREG0-31) are the same in order, address and value. The bytes are the probe's: the result came back in
  R0 as H'FFFFFFFF where the probe's compiler (gcc, the result declared C23 `bool`) takes R0 as 0 or 1,
  so it indexed its 16-character hex table with the whole shifted value: `F` is entry 15 and the seven
  others are bytes past the table's end, zeros on the native. Read through a pointer that returns all of
  R0, the same calls print `FFFFFFFF`, and the probe, with its hex printer kept from assuming the range,
  prints the same. //? The console's text for those discs (#252 names them) says whether the console's R0
  is H'FFFFFFFF too; it does not change who dropped the characters.
- **#424 as a race in libcodec's stream (the CD window, `stream.c`) or in the feed's handshake (`scsp_feed.c`)**
  (03-12-2026). It was the SMPC handler changing MACL under the QOA decoder (above, in force): with the handler entered
  through Janus's entry and nothing changed in the stream or the feed, music_sample.py passes with #423's input every
  field, and with the handler straight in the BIOS's table it fails.

- **The native's timing as the cause of Ryu's missing tiles in X-Men vs. Street Fighter's attract** (03-12-2026,
  #322). The tiles go missing through a race in the game that the console has too. Measured on the switchable
  merge-8 build (`m8-275diag`, INTBACK status at 265 us broken, 225 us whole, the issue's sweep), with write and
  read watchpoints and the master's MACL at the exceptions:
  - The game builds frame N's sprite list by copying frame N-1's sorted list (WRAM-H 0603B000, 8 bytes an entry:
    x, y, pattern, attributes) into 0603D000. The copy's first source entry is R7 = `MULS.W R14,R7` (at 06023210)
    then `STS MACL,R7` (06023212); with R7 = 0 it starts at 0603B140.
  - At frame 3517 the SCU Timer 0 interrupt (level 12, vector 43H) is accepted at 06023212 in the broken run and
    at 06023210 in the whole one, one instruction apart. MACL is 0 when it enters and 8 when the main code gets
    back to 06023212: the Timer 0 handler uses the multiplier and its path doesn't save MACL (#227, #424). So
    R7 = 8 and the copy starts one entry late. Ryu's first entry (pattern 7EH at x 6, his left edge) is dropped,
    and every frame after copies the shorter list, so the loss lasts the scene (frames 3517 to 3640). Up to frame
    3516 the two runs' WRAM-H is the same but stack residue.
  - The SH-2 accepts an interrupt after MULS.W: table 4.10 (SH7604 manual 4.6, p. 75) holds interrupts back only
    after a delayed branch or an LDC, STC, LDS or STS. The console takes the same exception at that boundary.
  - So the picture depends only on whether Timer 0 is accepted at that boundary, which the INTBACK sweep moved in
    and out of. With the INTBACK fix above, which brings the game back to its attract on this base, frames 3560 to
    3640 are whole. They are whole in all 19 runs of two sweeps made with the same rule as a diagnostic switch
    (its frames 3540-3640 equal the fix's byte for byte): INTBACK status at 75 to 450 us (10) and the peripheral
    batch's latency at 500 to 12,000 cycles (9). There the status time no longer moves the game at all (byte for
    byte; 20,000 us does). //? Whether the console falls in the window in that scene is not measured: a console capture
    of the attract would show it, and a missing left edge on the console would be this same race.


- **The VDP2's write buffer is 4 words and the CPU's window at a line's end 258 cycles** (03-12-2026, #228; before,
  2 and 265). The native passed bus_timing's display-on cases and still made lone writes wait far longer than the
  console: on the console's own disc (compress 0.2.0's trace build, `53bc4326`, A.BIN 88,248 B; run of 29-11-2026)
  Huffman into VDP2 VRAM cost 331.72 cycles a byte on A.BIN against 250.4, 479.45 on PCM8 against 328.5, 282.54 on
  MTEX against 217.7, with A.BIN's high work RAM figure at 197.45. **The cause is the buffer's depth**, which
  29-11 left a `//?`: bus_timing can't tell it (it passes at every depth from 2 to 16: the blankings set its long
  runs). Fitted on MTEX and PCM8 (a disc of the two, window 265, depths 2, 3, 4, 5, 6, 8, 16): Huffman MTEX 282.5, 248.2,
  221.4, 198.1, 181.8, 160.8, 127.5 (console 217.7); PCM8 479.6, 388.1, 329.2, 304.4, 304.4, 304.4, 304.4 (328.5).
  Only 4 puts both within 2%. ST-058-R2 p. 36 says only that some writes don't wait ("two word write access").
  - **Checked on files the fit didn't use**, the console's disc, console | before | now: A.BIN huffman 250.4 |
    331.72 | 245.89; rle 25.9 | 29.60 | 27.18; lz77 137.1 | 136.78 | 135.30; prs 150.3 | 148.76 | 148.65; lz4 196.1 |
    189.87 | 195.54; lzsa2 203.6 | 203.87 | 203.61; copy 6.0 | 6.33 | 6.41. MTEX huffman 217.7 | 282.54 | 221.45,
    rle 53.4 | 55.15 | 54.23; PCM8 huffman 328.5 | 479.45 | 330.04, rle 50.3 | 55.74 | 51.28.
  - **The window**: with 4 words bus_timing's four pass from 255 to 272 cycles (250 fails all four), and the tree's
    trace disc's memcpy into VDP2 VRAM gives 29.56 at 255, 28.46 at 258, 27.75 at 259-261, 25.82 at 270, 24.74 at
    272 (console 28.16): 258.
  - **That memcpy figure is the beam's, not a rate** (dead as a thing to fit a model on): its two runs last under a
    field each. Moving the beam the VDP2 sees against the program by 0 to 260 lines in steps of 20 (a temporary
    knob), the console's disc gives -3.76 to 38.84 and the tree's -3.78 to 40.92, about 2.2 a line near the native's
    phase. At the native's phase: the console's disc 31.96 before (+13.5%; 29.53 on the 29-11 native, the same disc)
    and 32.71 now (+16.1%), the tree's disc 27.76 before and 28.48 now (+1.1%). So #228's "within 5%" holds on the
    tree's disc and not on the console's; a start two lines earlier would give it there. The huffman figures are
    runs of many fields.
  - **Measured** (Windows, MSVC): bus_timing.py passes (BIOS 1.00a (U)): ON_RL 237.54 (console 238.75), ON_WL -8.33
    (-8.07), B1_RL 105.98 (105.87), B1_WL 5.61 (5.62); B0 with every timing the CPU's 40.97 and 5.60, the
    display-off figures, which is the manual's and not measured on a console. The control, a build whose VDP2 VRAM
    access charges the display-off figure, fails ON_RL (40.94), ON_WL (5.60) and B1_RL (40.97). compress.py
    --trace (0.2.3) now checks MTEX's and PCM8's rle and huffman against the console within 5%: 1.59%, 1.73%,
    1.99%, 0.49% (BIOS 1.01a (U)); the control, emu-r5-join (8e1ebd45), fails PCM8 rle (10.81%), PCM8 huffman
    (46.00%) and MTEX huffman (29.78%). ctest 55/55; state_corrupt's too-long buffer is now one past the depth.
    Not run on Linux or macOS here.
  - //? Open on the console: the cycle-pattern-all-CPU rows (bus_timing's `VDP2 cpu`), and a copy into VDP2 VRAM
    with the display on over many fields, which would pin the window without the beam's phase.

- **Every 0x63 Janus sends asks for one sector** (03-12-2026, #392's second change; the first, 41863cef, was
  `cd_block_sectors_read()`). `cd_block_transfer_data()` and `cd_block_transfer_data_dmac()` worked out the command's
  count from the caller's length, so a caller asking for more than 2,048 bytes got one Get Then Delete Sector Data for
  them all. No caller in the tree does (`cd_block_sectors_read()`, `cd_block_sector_read()` and `codec/stream.c` pass a
  sector or less), but both are public. Now each takes the length one sector a command, with the same offset for each
  (every command deletes the sector it took, so the next one moves into its place). Why one: a SAROO answers a command
  of several sectors with the first and loads the next from an interrupt while the SH-2 reads, and End Data Transfer
  deletes all those asked for, read or not (`docs/research.md`). //? That race is still not measured on the board: #34's
  console run read A.BIN's 44 sectors with the old code and got the right bytes, but how many sectors each of its
  commands asked for there isn't known (the old code took every sector ready).
  - **Measured on the native** (`build/control-8e1ebd45`, `sdk/tests/cd_load.py` 0.2.0, the `sectors` disc's
    `--events` `ev cmd` lines after its marks): 252 0x63 commands, every one of 1 sector; the two transfer calls of 4
    sectors sent 8, and both gave SECT.BIN's first 8,192 bytes (the DMAC's into a buffer cleared first, read
    cache-through). The control, the same disc on the SDK before this change (a25d33d8, `--control --disc sectors`):
    246 commands, the transfer calls one 0x63 of 4 each, the rest of 1. All seven `cd_load` discs pass.
  - **The times don't move**: `cd_block_sectors_read()`'s three reads 671.5, 299.9 and 677.5 ms before and after. #34's
    reads (`compress.py`, medians of 7 reps, read ms, before -> after): A.BIN (106,780 bytes today) copy 360.7 -> 360.7,
    PCM8 275.2 -> 275.2, the corpus copy 815.6 -> 816.3 (+0.09%, inside the files' spreads), LZSA2 261.0 -> 260.6.
  - Not measured: the SAROO with this code, left to a console session (#439); Linux and macOS.
- **#325's queued write buffer and separate refresh are SDRAM's; any other write keeps the buffer to its end**
  (03-12-2026, #228, r6's join). On the join (499f1f38) `sdk/tests/compress.py`'s control failed: a memcpy into VDP2
  VRAM, display off, 6.08 cycles a longword against the console's 6.22 (29-11-2026). The same disc on five builds:
  8e1ebd45 6.23, #228's refit alone (6920e45f) 6.23, the join without #325 (e86dde4d) 6.23, #325 alone (1aef1723)
  6.07, the join 6.08. The cause is #325's rule applied to every area; it was measured on high work RAM.
  - **What each choice gave**, outside SDRAM, with a temporary switch on the join:
    | the buffer is held until | memcpy into VDP2 VRAM | `bus_timing` |
    | --- | --- | --- |
    | the write starts (#325) | 6.08, fails | passes |
    | halfway through it | 6.16, fails by 0.02% | passes |
    | it ends, with #325's holds and refresh | 6.25 | fails VDP2 VRAM WB and WW, colour RAM WW, sound RAM WLS (1.9-3.9%) |
    | it ends, holds and refresh as before #325 | 6.22 | passes |
  - **The rule** (`BusWaits::sdram`, `Sh2::_busWaitAdd`): SDRAM's write leaves the buffer as the bus starts it, takes
    the refresh by itself and has its holds without the refresh's share (#325). Any other write leaves it as it ends,
    with the hold fitted that way before #325 (VDP2 VRAM bytes and words 5.37, colour RAM 5.31, sound RAM 19.01 and
    19.02), the refresh inside it as inside the reads' figures. No new constant and no new save state field.
  - **Measured** (Windows, MSVC, BIOS 1.01a (U)): compress.py: ctl 6.12 / 12.20 / 6.22 against 6.16 / 12.16 / 6.22;
    the control, the join, fails VDP2 VRAM (6.08). bus_timing.py passes (the three known dual cases, #230).
    cache_timing.py passes; the control, 8e1ebd45, fails CACHED_S1 and S2 (9.90%, 11.66%). compress.py --trace passes:
    PCM8 rle 51.08 (console 50.30), PCM8 huffman 323.54 (328.50), MTEX rle 54.24 (53.40), MTEX huffman 211.41
    (217.70, 2.89%). ctest 58/58. Not run on Linux or macOS here.
  - **#228's refit holds on the join** without this change too (--trace there: within 3.01%), so the 4-word buffer and
    the 258-cycle window stay. Its memcpy into VDP2 VRAM with the display on stays the beam's: console 28.16; the
    tree's disc 25.48 on the join and 28.11 now, the console's own disc (53bc4326) 29.35 and 32.29.
  - `//?` Why SDRAM differs is not in the SH7604 manual (7.11.2 says one level and no more); what is known is that its
    write's last two cycles are the SDRAM's own (Trwl and Tap, figure 7.18). Outside SDRAM only the VDP2 VRAM memcpy
    tells when the buffer is free; stores with one or two NOPs between them (as `cache_timing`'s on high work RAM) into
    VDP2 VRAM, VDP1 VRAM, low work RAM and sound RAM have no console figure.
  - **The ten games** (frames 900, 1800, 2700 and 3600, the join 499f1f38 against the join with this rule): 28
    pictures the same, 12 differ, each upscaled and looked at. Daytona USA (1800, 2700, 3600): the cars elsewhere and
    "PRESS START BUTTON" in another phase of its blink. Sega Touring Car (1800, 2700, 3600): only the "YES" of the
    clock question in another phase of its blink. Virtua Fighter 2: the intro further along at 1800, and 2700 is
    pixel for pixel frame 2703 of the join without #325 (e86dde4d), the arm over the whole screen. X-Men: Children of
    the Atom (2700, 3600) and X-Men vs. Street Fighter (2700, 3600): the attract at another point; the squares on
    Cyclops at 3600 are on both builds. Apart from VF2's 2700 the frames were not matched frame by frame.
- **The SDK's rounds 5 and 6 of 03-12-2026, joined and verified once for each platform** (#25, #29, #79, #80, #269,
  #321, #362, #392, #417, #425, #430, #433, #434, #437, #438). Round 5's four branches (libsgl's cells and 704's
  sound: #362, #269; crash symbols, the meter and the external SCU vectors: #25, #29, #425; libyaul's examples: #79,
  #80; the high-resolution sample: #417) and round 6's three (one sector per 0x63: #392; the gdbstub's stacks and
  Ninja Multi-Config: #321, #433; the IST names, the VDP1 callback, MIC3D_PERF and `held`: #434, #437, #430, #438)
  were joined over the emulator's round 6, each one's measurements in its own commits. c053481f (the SDK's two rounds
  over r6-join 635a264a) ran whole on both platforms; what failed was fixed and run again, and the emulator's final
  round 6 (cce4f0e9) was merged in last.
  - **Round 5 alone found the emulator's round 6 wrong, not the SDK.** Over r6-join 242f5ff6, mic3d's near and
    orthographic cases, subdivide.py and modes.py failed on both platforms where round 4 passed them. The same discs
    passed on 8e1ebd45's emulator (every NTSC mode; the A/B's PAL modes ran on a US BIOS and don't count), so the
    cause was r6's: #387's guessed VDP1 draw costs (fixed by #428, 65670194, no time charged until the console
    measures it). compress.py's VDP2 control (6.07 against the console's 6.22 cycles a longword) was #325's write
    buffer on VDP2 writes, refitted by 48edaf58 (#228).
  - **What the joint run found in the SDK, fixed before this merge:** #425's refusal called `__assert_func` in every
    build, so an NDEBUG program linked `assert.o` and log.py's noassert check failed (5d8b23d3: its own stop entry,
    the refusal kept in every build); scu_mac's IST control had no control flag and counted as a failure (acd980fc,
    `--ist-control`); #433's `lib/<config>` took away the line relink.py's unlinked and libraries controls remove, so
    they controlled nothing (d956aba4).
  - **Windows** (MSVC emulator and tools, Ninja SDK, BIOS 1.01a (U)), c053481f: 337 steps, 316 ok, 16 as expected,
    5 failed: scu_mac's IST control and relink's two controls (fixed above), compress.py's VDP2 control (#228), and
    cc_ratio's control, which now passes where #316's row A made it fail (the emulator's round 6 fixed #316). After
    the fixes (002f22fd) scu_mac's five commands and relink's eight give their expected result (13 ok, 7 as
    expected). After cce4f0e9's merge (ec6e180b) the emulator's ctest and the tests that time the buses, the CPUs, the
    CD and the sound ran again: the ctest (63 of 63) and
    the 62 tests all pass, compress.py's VDP2 control among them, and the 581 programs are c053481f's.
  - **Linux** (WSL, GCC, from a copy of c053481f): 276 steps, 266 ok, 7 as expected, 3 failed: scu_mac's IST control
    and compress.py's VDP2 control (both above), and assets_cc0.py, as the copy has no repository. The **581 programs
    are Windows's, byte for byte**.
  - **Not measured:** macOS; the console (#439 lists each run: #392's one sector on the SAROO, #417's on-screen
    load, #425's external interrupt, #29's meter); Linux after 002f22fd and ec6e180b; the ten games, which the
    emulator's round 6 ran on its own merge; the make build.
- **The SDK's round 7 of 03/04-12-2026, joined and verified once for each platform** (#26, #319, #352, #388, #442,
  #443, #444, #445). Seven branches over sdk-r6-join (ec6e180b): dbgio's text once on 640 and 704 dots and its
  opaque background (#444, #445), the lost INTBACK answer issued again at the next VBLANK-IN (#443), the RAM
  cartridge's heap on the native (#388), sgl_system.py's `--control whole` (#319), log.py's screen and C++ use (#26),
  the same libraries between two clean builds (#442), and the console probe of CMDSRCA's low bits (#352), each one's
  measurements in its own commits. bc31df67 is the tree that ran; no join fix was needed.
  - **Windows** (MSVC emulator and tools, Ninja SDK, BIOS 1.01a (U)): 346 steps, 324 ok, 22 as expected (the
    controls, sgl_math #256, hires #294, satdisc's skip). dbgio_wide's and dbgio_background's controls were first
    counted as failures by the run's own rule (they exit 0 once their control has failed, printing `ok   control`);
    the rule was fixed and the two ran again. The ten games and Daytona's race against the shared emulator at
    cce4f0e9: 41 of 41 frames the same, as the round changes no emulator code.
  - **Linux** (WSL, GCC, from a copy of bc31df67): 284 steps, 272 ok, 9 as expected, 3 counted as failed: the same
    two dbgio controls (the rule, above; both print `ok   control`) and assets_cc0.py, as the copy has no repository.
    The **592 programs are Windows's, byte for byte**.
  - **Not measured:** macOS; the console (#352's vdp1_srca disc, #443's and #388's on real hardware, #26 through the
    cable); #319 stays open on #412's review; the make build.
- **CDRES reads 0 at power on, as the native had it; OREG11's reserved bit 1 reads 1** (04-12-2026, #420; console run
  of sdk/tests/cdres, cold power-on with SAROO, folder `420a-cdres a6e4592`). ST-169-R1's Table 1.1 (p.2) gives the CD
  block as on at power on; the console's first INTBACK a program can issue, after the boot ROM, reads OREG11 02H:
  CDRES 0. Table 1.1's "on" is the block running, not the CDRES bit the status reports. The control on the same run:
  CDOFF gives CDRES 0, CDON 1 (OREG11 42H), each echoed (09H, 08H). OREG0 80H, OREG9 04H and OREG10 3FH are the
  native's too; OREG8 reads 01H with SAROO in the slot (the native, with no cartridge, 00H; cart.h's `//?`).
  - `smpc_commands` checks the whole byte, 02H. Controls, each alone and each failing that check: CDRES at 1 at power
    on (42H), bit 1 at 0 (00H). 108 checks, 0 failed (Windows, MSVC Release).
  - `//?` Not told apart: SAROO's firmware runs on the console before the disc and may send CDOFF or CDON itself;
    a disc booted from the drive would give the boot ROM's own state.
- **The console round 1 of 04-12-2026, joined and verified once for each platform** (#249, #413, #420, #422). Four
  branches over d3d71f50: the display-off frame's black measured on the console (#249, a comment), the interrupt
  hold disc `sh2_irq_hold` (#413), the CDRES disc and OREG11 at power on (#420, comments in the native), and CCR's
  way select landing with the longwords fetched after the write (#422, sh2.cpp 0.2.16, state version 19). a45ad17c
  is the tree that ran; no join fix was needed. The control is a7ac8da9's emulator (d3d71f50 changes docs only).
  - **Windows** (MSVC emulator and tools, Ninja SDK, BIOS 1.01a (U)): ctest 63 of 63; 594 programs built.
    cdres.py, sh2_irq_hold's disc, ccr_way.py (8 cases, cached and through, as the console), sh2_cache.py,
    cache_timing.py and bus_timing.py pass; sh2_irq_hold's control fails on both rows, sh2_cache's, cache_timing's
    and bus_timing's controls catch (they exit 0 once caught; the run's own rule counted them as failures). On the
    control emulator ccr_way fails 4 of 16 (NEXT_4N2 through, NOP1_4N, NOP1_4N2 and NOP2_4N cached), and only
    sh2_cache's unjudged next-instruction probe moves; every other output is the control's line for line. The ten
    games and Daytona's race against the control: 40 of 41 frames the same; Daytona 3600 (the Ranking pass) is
    another moment of the attract, with #365's garbage-textured cars in both frames and no fault of its own.
  - **Linux** (WSL, GCC, from a copy of a45ad17c): ctest 52 of 52 (no generated case files); the **594 programs
    are Windows's, byte for byte**; the same tests give the same results, controls included.
  - **Not measured:** macOS; the console (each branch carries its own console runs); the SDK README's whole list.
- **The console decides #282: a non-textured colour is never transparent, and an RGB word is transparent with SPD 0
  when its bits 15 and 14 are both 0** (04-12-2026, #282). The disc `sdk/tests/vdp1_transp` (1f777895, SAROO folder
  `282a-transp 1f77789`) fills every case's dots with 0123H in manual mode, draws one list and reads the frame buffer
  back after CEF and two fields. The console's photo:
  - polygons in colour mode 000 with CMDCOLR 8000H, FC00H and 0000H, SPD 0 and 1: written as they are, as the native
    already did (the 02-12 reading above stands);
  - MSB on with colour 0000H, SPD 0 and 1, over 0123H: 8123H, as the native already did; the control (801FH) 8123H;
  - an RGB sprite of 0000H, 0001H, 1234H, 7FFEH, 4210H, 8000H, FC00H, 801FH: with SPD 0, 0123H 0123H 0123H 7FFEH
    4210H 8000H FC00H 801FH; with SPD 1, every word as it is. Not "0000H only" (p.147) and not "every word without
    the MSB" (Yabause, and the native until now): 7FFEH and 4210H, which have bit 14, are drawn.
  - the controls on the same screen: 801FH drawn as it is, a case nothing draws still 0123H, RGB 0000H left with
    SPD 0 and written with SPD 1.
  - **Chosen: bits 15-14 both 0.** The words left all have them 0 and the words drawn all have one of them. Not
    measured: a word with bit 13 and not bit 14 (2000H-3FFFH), which would tell bits 15-14 from bits 15-13; its `//?`
    is in `Vdp1::_getpixel` (#460).
  - Also on the photo: the first EDSR read after the PTMR write was 0000H (CEF already cleared), and CEF came 248
    FRT ticks (/8) later; the native's first read had CEF still 1 and CEF at once, the drawing time #428 measures.
- **An inverted sprite line meets its end codes in the character's order** (02-12-2026, #283; killed 04-12-2026).
  Read from Figure 6.10's picture text (p.87), "Drawing with horizontal inversion (right to left)" with the
  character's dots laid out F to 0, as the line drawn from its right end. #283's disc on the console: every inverted
  case keeps the character's dots 3, 4 and 6-F of 1 2 V 3 4 V 5...E, so the codes are met from the line's left end,
  the character's right end first. Don't propose it again from the figure.
- **The console round 2 of 04-12-2026, joined and verified once for each platform** (#169, #282, #283, #284, #342,
  #419, #421, #426, #427). Nine branches over 87a514e7: the colour calculation ratio as the table (#169, vdp2.cpp),
  the A bank losing pattern name reads of a pair (#342), the VDP1 vertex disc (#419), an RGB word's transparency
  (#282), inverted lines' end codes (#283), the IST bit cleared by the acknowledge (#284), CKCHG and MSHON's leftovers
  (#421), the peripherals-only INTBACK's latency (#426) and #427's console note. The control is 87a514e7's emulator
  (con-r1-join's build of a45ad17c, docs apart). Two join fixes, after the first Windows run (a13c9ad4):
  - `scu_mac` read IST's bit inside external 00's handler, where #284 now leaves it 0, as the console does: its three
    discs failed on the joint native and passed on the control. #284's 9edc458a reads it with the A-Bus masked; the
    three pass on both emulators, and the two runs without their flag still fail.
  - `cc_ratio_swapped` breaks p. 33's two-bank rule on purpose; since #342 the native drops the A bank's reads as the
    console did with it, NBG3's page marker included, so it fails with no page seen (the README said it passed).
  - **Windows** (MSVC, Ninja SDK, BIOS 1.01a (U), tree a13c9ad4, scu_mac's steps again on 88a997fc): ctest 63 of 63;
    601 programs. 188 steps pass; every control fails or catches by its own line. `hires` fails 704's blend only, as
    since #417 (#294, fixed in emu-r8, not in this round), and its two controls catch. The round's unit tests on the
    control core each fail on their ticket's cases (vdp1_commands 2, smpc_commands 9, scu_interrupts 2,
    vdp2_cycles 2, vdp2_sprite_layer 4). The ten games and Daytona's race against the control: 38 of 41 frames the
    same; X-Men vs. Street Fighter's 900, 2700 and 3600 are the control's frames 895, 2695 and 3595 to the pixel: the
    game runs 5 frames later from boot, no frame draws differently.
  - **Linux** (WSL, GCC, from a copy of 88a997fc): ctest 52 of 52 (no generated case files); the **601 programs
    are Windows's, byte for byte**; the round's five console discs' last frames are Windows's; the same tests give
    the same results, controls included, and `cc_ratio_swapped` fails as on Windows.
  - **Not measured:** macOS; the console (each branch carries its own console runs); which of the round's SMPC
    changes (#421, #426) moves X-Men vs. Street Fighter by 5 frames.
- **The console round 3 of 04/05-12-2026, joined and verified once for each platform** (#280, #281, #285). Three
  branches over b94c603c: SMPC CDOFF and CDON holding and releasing the CD block (#280), the INTBACK with the status
  as the console runs it (#281) and Gouraud shading stepped as the console draws it (#285). The control is b94c603c's
  emulator (con-r2-join's build of 88a997fc, whose emu/ and tools/ are b94c603c's). The merges met only the state
  version (25 now), the test list and #285's constant against #282's; the merged emulator diff was read for merge
  mistakes (none). One join fix, after the first Windows run (c7b2c979):
  - `game2d/cost.py`'s control, 4,000 turns of DT and BF, took 17232 cycles for 15998 expected: #281 sends Janus's
    continue batch at V-BLANK-OUT + 300 us, so its interrupt fell inside every pass, the same point after endFrame.
    #281's build gave 17232, #280's and the control 16048. ad71a4c1 (#281) times each pass with SR masked; 16048 on
    the joint and on the control.
  - **Windows** (MSVC, Ninja SDK, BIOS 1.01a (U), tree c7b2c979, cost's disc and steps again on 147dc0f1): ctest 63
    of 63; 603 programs, round 2's 601 the same but game2d_cost's (the fix) and the round's two discs new. 236
    steps pass or fail by their own line; `hires` fails 704's blend only (#294) and its two controls catch. The
    round's unit tests on the control core fail their ticket's cases (vdp1_commands 7 of 97, smpc_commands 11 of
    119). The ten games and Daytona's race against the control: 35 of 41 frames the same. The six others come from
    #281 (con-281's own A/B against 474229ea gives the same six) and are its pad batch moving the games' input by a
    frame or more: Daytona's 3600 is the control's 3597, Street Fighter Alpha's 3600 the control's 3602, X-Men's
    2700 the control's 2698 and 2699 and its 3600 the control's 3596, each pixel for pixel (`build/con-r3/
    shift_check.py`); Touring Car's 900 is a black screen of another length; Daytona's race diverges from frame
    1758, its scripted presses landing elsewhere.
  - **Linux** (WSL, GCC, from a copy of 147dc0f1): ctest 52 of 52; the **603 programs are Windows's, byte for
    byte**; the six console discs' last frames are Windows's; the same tests give the same results, and
    `cc_ratio_swapped` fails as on Windows (#342).
  - **Not measured:** macOS; the console (each branch carries its own console runs); Daytona's race frame 9000
    against a shifted control frame (its race starts at another time).
- **The emulator's round 8 of 04/05-12-2026, joined and verified once for each platform** (#11, #294, #332, #441).
  Four branches over emu-native-core d3d71f50: the machine powering on again in one process (#332), the sprite as
  an image the VDP2 composes (#294), the debugging core and its MCP face (#11), and the frame composed on a thread
  apart (#441), each one's measurements in its own commits. 08d23961 is the tree that ran last: the round with the
  console rounds 1-3 under it.
  - **The console rounds 1-3 came into emu-native-core during the round** (2ef32d96), over the same chips as #294
    and #441, so the round was merged over them and run again whole (08d23961). Seven code conflicts: STATE_VERSION
    is 26 for #294's images, after #285's 25; `vdpPowerOn` lets the composer finish the frame in hand (#441), then
    keeps the VDP1's displayed bank (#421); #294's sprite takes its ratio from #169's 32nds; the rest were the files'
    header notes. The run's rules gained the console rounds' two controls that must fail (`sh2_irq_hold_control`,
    `cc_ratio_swapped` since #342).
  - **At 08d23961:** Windows 351 steps, 328 ok, 23 as expected, 0 failed; the ten games and Daytona's race against
    2ef32d96's headless (the console rounds without round 8): 41 of 41 frames the same picture, all 41 read by eye.
    Linux 285 steps, 274 ok, 10 as expected, 1 failed (assets_cc0.py, as below); the **603 programs are Windows's,
    byte for byte**. The emulator's ctest 67 of 67 on Windows.
  - **What the join found, fixed before this merge:** #441's thread raised the frame count before it published the
    frame, and `app_core_thread` failed 6 of 6 over #294 (5b72bbac); `power_on_first.py` and `power_on_again.py`
    gave Windows a relative path with '/', which CreateProcess does not start (3d001433); and `debug_observe` (#11)
    failed on Linux only: its two power-ons' states differed in 94 bytes of the SCSP's `cddaBuf`, which nothing
    zeroed, as nothing zeroed the output ring. scsp.js's typed arrays started at zero; the port lost it, and the
    state saved the heap's leftovers in their unwritten entries (f28dcfa2: both zeroed; 3 of 3 runs then pass, the
    two states the same byte for byte).
  - **Windows** (MSVC emulator and tools, Ninja SDK, BIOS 1.01a (U)), f28dcfa2, before the console rounds: 349 steps, 328 ok, 21 as expected
    (the controls, sgl_math #256, satdisc's skip), 0 failed. hires.py passes, where round 7 expected #294's failure.
    The ten games and Daytona's race against a7ac8da9's headless: 41 of 41 frames the same picture.
  - **Linux** (WSL, GCC, from a copy of f28dcfa2): 285 steps, 274 ok, 10 as expected, 1 failed: assets_cc0.py, as
    the copy has no repository. #332's Daytona then Sonic passes. The **592 programs are Windows's, byte for byte**.
  - Before f28dcfa2, at 6a156317: Windows 325 ok, 21 as expected, 3 failed (#332's two scripts, above); Linux failed
    `debug_observe` (the SCSP's buffers above) and assets_cc0.py. A first Windows run that a restart cut short (processes that
    could not start, 0xC0000142, and ar's "Permission denied" on a locked file) is not counted.
  - **The A/B does not see #294's six boot frames** (336-341 with the US BIOS, 344-349 with the Japanese): it takes
    a frame every 900. They were read in #441's join (above); not checked on the console.
  - **Not measured:** macOS (not built); the console; the make build. #332 and #441 stay open for macOS, #11 for its
    second part.
- **The SDK's round 9 of 05/06-12-2026, joined and verified once for each platform** (#17, #18, #25, #29, #50, #81,
  #88, #95, #96, #111, #319, #364, #386, #403, #412, #417). Five implementation branches (audio, crash, witness,
  libs, libsgl) and three spec branches Sebas reviewed (verdicts, 704, list) over emu-native-core 824e545b, which
  holds #461, #462 and #468. The round changes no `emu/` file, so the games A/B was not run; the control emulator is
  sdk-r9-base's (9b621fac). 9eddae5a is the tree that ran last.
  - **What the join found, fixed before this merge:**
    - spec-r9-list's spec brought two names, Single_Plane and Dual_Plane, which libsgl's generated headers didn't
      have (`gen_interface.py --check`, `sgl_interface.py`), and a record, `list_corners_out.txt`, which nothing
      replayed. spec/ had no rule for it, and libsgl's best candidate missed 2232 of 6144 calls. The spec side
      measured 2048 more calls and found the rule (70edc4dc, 8191 of 8191, the 2047 held out included; one random
      call dropped by Sebas's decision, as its bytes met a counter-like place of Sega's files by chance). libsgl
      follows it (5f329eea), and its three controls fail on the native.
    - sgl_list's PC run didn't link on Linux: list.c writes &Zbuffer into the table words since #319, and the PC
      work area didn't define it (9eddae5a). Windows has no host gcc, so only Linux showed it.
    - sh4zam's host control needs C++23 `<print>`, which WSL's g++ 13.3 lacks. sh4zam.py now looks for a host
      compiler that has it, and fails in one line when none does (bb60bf3d).
  - **Windows** (MSVC emulator and tools, Ninja SDK, BIOS 1.01a (U)): at 928cf618, 356 steps: 326 ok, 24 as
    expected, 6 failed. Five of them were from the list above. The sixth was `sh2_write_error_control`, which fails as it
    must; its rule reached the run list after the run started. The libsgl and sh4zam steps ran again at 6e53f5d0 and
    5f329eea: 13 ok, 5 as expected, 0 failed. The emulator's ctest 68 of 68; 605 programs.
  - **Linux** (WSL, GCC, from copies of 928cf618, 6e53f5d0, 5f329eea and 9eddae5a): at 928cf618, 295 steps: 276 ok,
    11 as expected, 8 failed. Five were from the list above. The other three: CACHED_S2, assets_cc0.py (the copy has
    no repository, as in round 8) and sh4zam (g++ 13). At 9eddae5a the four sgl_list runs pass, `--cc gcc --controls`
    included. The emulator's ctest 57 of 57. The **605 programs are Windows's, byte for byte**, at every tree.
  - **Left failing, each with its issue:**
    - `cache_timing.py`'s CACHED_S2, on both platforms: 1.648 cycles from 1081 and 2143 ticks, against the console's
      1.676, 1.63% where 1% and two ticks are allowed. Round 8 gave 1.652 (1081, 2144), which passed. The join's disc
      on sdk-r9-base's emulator gives the same 2143, so the round's larger Janus moved the code, not the emulator:
      #404's layout sensitivity, now in S2. The margin isn't widened.
    - sh4zam on Linux passed afterwards, at 11022042 with g++ 14.2 in WSL (06-12-2026), as on Windows: host 429
      cases (6 SKIP), the six discs 278 cases, the control failing. Its first rerun failed in CMake's configure
      because the kept build folder was g++ 13's: a changed compiler makes CMake drop the cache and configure again
      without the `-D` values. A fresh folder passed.
  - **Not measured:** macOS (not built); the console (sound_ca for #403, sh2_write_error for #364, the Jo Engine
    discs and the spec side's X399 go to #439); crash.py's and meter_limits.py's `--make` builds (#25, #29), which
    need a POSIX make by hand; Mednafen for #68 was not run in the join. It was run afterwards, on 06-12-2026: hello's disc boots on Mednafen 1.29.0 with BIOS 1.01a (U). From frame 700, its picture has the native's two colours in 5 bits, and the text covers the same 0.692% of it. A BIOS frame used as the control fails the same count.
- **The console round 4 of 06/07-12-2026, joined and checked once for each platform** (#288, #289, #291, #428). Four
  branches over emu-native-core 681f3d46: AIACK read as the console reads it (#288), the SCSP's timers taking a TIMx
  write at their next count (#289), the SCSP's write-only bits read as the console reads them (#291) and the VDP1's
  drawing time per table and per line from the console (#428), each one's console runs and measurements in its own
  commits. #286 waits for its last console photo and joins later. The merges met #288's AIACK comment and test against
  #284's IST ones (both kept, #288's test is case 11) and the state version: 28 for #289, 29 for #428, over 681f3d46's
  27 (#465). The tree is 6bd535f1. A shorter join than rounds 1-3's: no round script ran on the joint and on a control.
  - **Windows** (MSVC 19.50, Ninja SDK): the emulator builds and ctest passes 72 of 72; the tools and the whole SDK
    build. The ten games and Daytona's race against 681f3d46's headless (`build/con-r4`): 41 of 45 frames the same.
    Three of the four are #428's own A/B's three (con-428 against 53936a8e gave the same three): Daytona's 3600 is the
    control's 3603 pixel for pixel; X-Men's 2700 shows the "PRESS 1 OR 2 START BUTTON" blink, the nearest control
    frames 2699 and 2700 without it (835 pixels); Daytona's race at 9000 has the lap clock at 0'34"20 against 0'34"10, the car's texture
    whole, the nearest control frame 9006 at 1011 pixels. The fourth, Virtua Fighter 2's 1800, is #289's: #289's
    build alone gives the joint's frame pixel for pixel, and the control's 1799 differs from it in one band of five
    lines (y 79-84) across Akira's headband, 257 pixels.
  - **Linux** (WSL, GCC 13.3, Ninja, from a `git archive` of 6bd535f1): the emulator builds and ctest passes 61 of 61.
  - **Not measured:** macOS; the SDK on Linux and the programs' hashes against Windows; the round's scripts and discs
    on the joint and on a control (each branch ran its own); the console (each branch carries its own runs).
- **libsgl builds each command in its SpriteBuf entry, in two halves, and sends a list only from a slSynch that waits**
  (07-12-2026, #509, #510, from #386's sprite.md and system.md). A frame's commands are 36-byte entries of SpriteBuf:
  32 bytes of table, then the sort key and the order's link in the 4 bytes SGL doesn't write (list_limits.txt's byte
  counts are 180 + N x 36 - 4). The frame after the n-th slSynch builds in half n mod 2; slPutPolygon's faces take the
  half's entries from its start in drawn order, the sprites and slDispPolygon's faces from its last entry down; a word
  the command doesn't write keeps what the entry held, and the 16th is 0. The sort links entry numbers (int16) and
  moves nothing. Since the entries' words must stay as SGL left them, the models a frame draws at slSynch are kept in
  a record of libsgl's own on Janus's heap (doubling from 16, abort() where it can't grow, //?). The drawing calls no
  longer wait for the frame before to go out (`libsgl.h`): the other half is free, and slSynch waits for the transfer
  before it writes SortList again. slSynch closes, sorts and moves to the other half every frame, and only the one
  that waits for a V-blank sends its list (system.md, "A slSynch that returns at once"); //? that a V-blank-out between
  a slSynch that returned at once and the next one sends nothing is the spec's sentence, which its run backs only as
  far as its reads went, and that the halves move at a slSynch that returns at once is the sentence's reading. Not in
  Janus (#484): the entry layout, the halves and the send rule are SGL's own; the transfer is Janus's scu_dma.
  Measured (PC, MinGW gcc): `sgl_list.py` 14 runs, 0 differences, the halves read from SpriteBuf filled with a
  pattern as sprite.md's probe did (list_sprites' `[halves]` cases), and its controls: no halves, sprites from the
  start, words cleared, a 16th word of 1 each fail. Native (r10-base's chevoz_headless, BIOS 1.01a (U)): the same
  14 programs with 0 differences, and `sgl_list/late.c`, the spec's run made again (SynchConst 2, one slSetSprite a
  frame, frames 10 and 25 late until SynchCount is -3): their slSynch and the next returned at once leaving -1 and 1,
  table 3 kept frame 9's list through both and through the V-blank-out before frame 12's slSynch, which waited one
  V-blank-in and showed frame 12's. Its controls fail: sending the list where slSynch returns at once shows frame 11's
  (000B) before frame 12's slSynch, and copying it at once shows frame 10's (000A) after its own.
- **sgl_list.py replays each record line as the records' program ran it** (07-12-2026, #511). A line's call goes in 4
  frames and two empty ones, SpriteBuf cleared at each file's start, so the words a command doesn't write are compared
  with what the earlier lines left (#386 item 12): the 1596 words left out before are compared now. Two things the
  records don't say were read from their values, //? until spec/ marks them: programs that started again at
  list_sprites.txt's lines 252 and 381 and list_models.txt's 641 (a word the line before wrote in both halves reads
  0000 there), and list_depth.txt's [poly 76] to [poly 93], which ran between list_models.txt's [poly 75] and
  [poly 94] (their sprites left the 4000 0210 that slDispPolygon's faces keep from [poly 96] on). Each file runs with
  the texture table its own head gives (item 13); list_z, list_sines and list_corners_out give none and take list_sort's,
  list_turns' and list_sort's, for the reasons TEXTURES_FROM says. slDispPolygon without its second argument and a hex
  color without 0x can't be read (items 10, 11). dir 0012, 0022 and 0032 are made from list_corners.txt's 102 dir-0002
  calls by sprite.md's rule, which the script reads from sprite.md's own sentence (item 16: #386's 128 calls aren't in
  a record). Measured (PC): 5295 cases, 183,678 words of 14,611 commands, 0 differences, 92 things left out (was
  1688), and `--controls` 69 of 69, each failing for its own reason (items 10, 11, 13 and 16 in the records and
  sprite.md, the program start moved a line, and each rule broken in the code). Native: the same counts, 0
  differences in the 14 programs.
- **#509-#511 joined with #506-#508** (07-12-2026, r10-sgl-poly into r10-sgl-list). Both sides' rules kept: the
  entries, halves and 4-frame replay, and slPerspective, slZdspLevel's levels, near and far by the key and a face's
  options. polygon.md's textured quad reads its texture table entry from the table its run gave slInitSystem
  (list_models' own since #511), not list_sort's: the rule is the entry's words, whichever table. Measured (PC,
  MinGW-w64 gcc): 5362 cases, 183,826 words of 14,655 commands, 25,581 colors, 44,587 values, 7,323 ENDs, 0
  differences, 72 things left out (the 20 slPerspective scenarios are replayed now), and `--controls` 81 of 81.
  Native (r10-base's chevoz_headless, BIOS 1.01a (U)): 0 differences in the 14 programs, late.c ok and its two
  controls failing; `sgl_cubes.py`: each option differs from its control (35, 58 and 66 bytes of VDP1 VRAM), the
  light and depth controls equal; `sgl_interface.py` ok (without --srl). Not measured: Linux, macOS, the console.
- **A table's 16th word is never written** (07-12-2026, #509, #511). sprite.md as spec-r10-a corrects it (#505,
  #513): SGL doesn't write the 16th word of any command or window table, which keeps what VDP1 VRAM held; the 0000
  #386 item 14 read was VRAM's. libsgl wrote 0 there since #509: now each transfer is the table's first 15 words
  (30 bytes), and an entry's 16th is left as it was. The records still compare it as 0, what their VRAM held, and
  no record can tell a 0 written from one kept: list_sprites' run has one case more, `[the 16th word]`, which puts a
  mark in VRAM's 16th words of tables 3 to 10 before its frames (scaled sprites, and a second window's two tables)
  and puts VRAM's 0 back after them. Its control, the 16th written 0 as before, fails only there; #509's control
  "the 16th word 0" (written 1) goes with the rule it checked. Measured (PC,
  MinGW-w64 gcc): 5363 cases, 183,840 words of 14,669 commands, 7,327 ENDs, 0 differences. Native (r10-base's
  chevoz_headless, BIOS 1.01a (U)), measured with #505's commit: 0 differences in the 14 programs, so the BIOS
  leaves 0 in the 16th words the records' tables use. //? The SCU's indirect DMA with a count of 30 bytes, not a
  multiple of 4, is measured on the native only.
- **A negative frame count: the clearing command in table 3, the list from table 4** (07-12-2026, #505; system.md
  as spec-r10-a gives it). The //? of #319's entry (fm1 writes table 4 too) is answered: with -1 or -2, in
  TV_320x224, 320x240 and 320x256, every frame writes SGL's command in table 3 (CMDCTRL 0501, CMDLINK 0000, CMDPMOD
  0040, CMDCOLR 0000, CMDSRCA FFE0, CMDSIZE 0101, the zoom point at minus the local coordinates and the size table
  0's CMDXC and CMDYC) and puts its list from table 4 on, END after it; TV_704x480 with -1 has none. libsgl does
  that in `_sgl_list_upload`, from `_sgl_system.frames` and `.tv` (the tv modes moved from system.c to
  sgl_internal.h for it), and gives the command in every other mode with a negative count (//?, not measured). The
  five words system.md leaves out, CMDXC to CMDGRDA, the VDP1 doesn't read for this command (ST-013-R3 7.5, 6.3):
  SGL's bytes there are its own section's, so libsgl writes 0, as for END's link. `sgl_list/negative.c` makes
  system.md's run again (VRAM's first 0x400 bytes filled with 5A5A before slInitSystem, 16 frames of 0 to 5
  slSetSprite, slWindow at the head of the ninth) in TV_320x224 with -1 and -2, 320x240 and 320x256 with -1,
  704x480 with -1, and 320x224 with 1, whose answer is known; `sgl_list.py` reads the rule from system.md and
  compares tables 3 to END after each frame: the command's 10 words and its 16th, each command's CMDCTRL, CMDCOLR and
  16th, and END. Measured: PC (MinGW-w64 gcc) and native (r10-base's chevoz_headless, BIOS 1.01a (U)), each of the
  six 0 differences (55 tables and 277 words with the command, 39 and 101 without); its controls fail, on the
  native as discs from copies of list.c (no command: END in table 3; the size not less 1: 0140 for 013F; the 16th
  written 0: 0000 for 5A5A) and on the PC in `--controls` (no command, the size, and a command in TV_704x480 too).
  Not measured: the console, Linux, macOS.
- **Round 10 of 07-12-2026, joined and checked once for each platform** (#500-#523 that need no console). Eleven
  branches over 977c661d: the link (#500 #501 #502), libgimbal's fork (#503), libsgl's system, polygons, lists and
  scroll (#504 #506 #507 #508 #509 #510 #511 #514 #521), the emulator's SCSP at sample grain (#515), its DMA timing
  (#520) and the DIVU's flag (#519), and the spec side's #505, #513, #522 and #523. The joint run was on tree 5dde6b54;
  three tests changed after it (below), and the final tree is 196760dc.
  - **Windows** (MSVC 19.50, Ninja SDK): the emulator's ctest passes 75 of 75. 366 steps: 330 pass, 26 are controls
    and known failures, and 10 failed. Four of the 10 were the run's PATH, not the SDK: sgl_list and sgl_registers
    on the host's MinGW gcc, each with and without its controls, need `D:/msys64/mingw64/bin` on PATH for its DLLs,
    and the run's PATH lacked it. Rerun with it, all four pass (#270: 5928 states of the 5928). subdir_project
    failed in ar ("could not create temporary file ... Permission denied") while the run was building, and
    passed alone. The ten games, run before the joint run on 9922a75e (every emulator branch in, sgl-list touches
    no emu/ file), against 977c661d's headless: 31 of 45 frames the same and 14 differ. 44 of the 45 PNGs are
    byte-equal to r10-emu-scsp's own A/B, whose report explains its differences: #515's segment cut moves the
    moment. The 45th, Daytona's 3600, differs from scsp's alone too: the same attract scene a moment apart, #520's
    DMA timing on top of #515.
  - **Linux** (WSL, GCC 13.3, Ninja): the emulator's ctest passes 64 of 64; the 609 programs hash the same as on
    Windows. 302 steps: 284 pass, 12 are controls and known failures, and 6 failed.
  - **The failures on both platforms:** game2d's features (the text with A down) fails on 977c661d too, from an
    emulator change between 0deaa7d8 and 977c661d: #527, not this round's. bus_timing's dual S_NOPS_CT_M_HWRAM_RL is
    #347's program-dependent error. assets_cc0 fails on Linux as before this round. Three tests were fixed after
    the run and rerun alone, on both platforms, on the final tree: fix16_mat33_cxx (its rows control met #502's
    stack ASSERT before ld named the constructor; it is a disc now), song.py and sound_replay.py (#515's
    sample-grain SCSP: be9a20f7 and 960346cc, each backed by a probe; the emulator was right). The three pass on
    both platforms. They change tests only: no SDK or emulator file.
  - **Not measured:** macOS; the console (#512 #516 #517 #518 #524 wait for it).
- **Round 11 of 08-12-2026, joined and checked once for each platform** (20 issues that need no console, chosen for
  what they close). Seven branches over bb545e51: picolibc's main, atomics and clocks (#497 #498 #499, with
  libGimbal's fork at b643496), low work RAM and sgl.x (#532 #533 #534), libyaul's fix16 fixes and CD names (#495
  #496, toward #88), the SMPC's multitap (#467), libsgl's slScrAutoDisp, corners and slIntFunction (#531 #526 #547),
  game2d's VDP1 sync (#527), and the emulator's SCU DSP (#450 #489 #490). The joint run was on tree 99689666
  (48c393e3). One fix came after it (below), and the spec side's verdicts branch (#508 #509 #514) waits for Sebas's
  review, outside this tree.
  - **Windows** (MSVC, Ninja SDK): the emulator's ctest passes. 379 steps: 344 pass, 26 are controls and known
    failures, and 9 failed. The ten games, r11-base's headless against the join's: 42 of 45 PNGs are byte-equal.
    The three that differ are Sonic R's 1800, 2700 and 3600, whose title logo is drawn now: #489's signed
    multiplier, as r11-emu-dsp's own A/B gave them.
  - **Linux** (WSL, GCC 13.3, Ninja): the emulator's ctest passes; the 609 programs hash the same as on Windows (0
    differing). 315 steps: 293 pass, 12 are controls and known failures, and 10 failed.
  - **The failures, all explained or open with their issue:**
    - **smpc_test's host build** (both platforms): #498's RTC getter in smpc_peripheral.c includes cpu/cache.h, which
      the test's host/ didn't stand in for. Fixed in 4dcb4155 (CPU_CACHE_THROUGH 0 on the PC); it builds and passes
      with MSVC /WX and gcc -Werror, and fails without the stub.
    - **atomics `--control plain` and clocks `--control none`** (both): the run's judge was wrong, not the tests.
      These controls exit 0 when they fail as they must ("both sums came out short", "13 of 14 checks failed"),
      and the run's rule asked for a non-zero exit.
    - **slIntFunction's intf_f1_6400** (both), with the extra part it adds to sgl_system's whole run and to its
      `twice`, `empty` and `word` controls (5 and 2 parts for 4 and 1): six slSynch calls in the mid step see
      SynchCount move 7 where records/intf.txt gives 6. It is #527's VBLANK-OUT guard (05e27f63's sync ending only
      once CEF reads 0): the join's discs differ the same on r11-base's emulator. Rebuilt in the join's tree with
      both halves of 05e27f63 reverted, and with the CEF guard alone reverted, all six runs match. #547 ran before
      game2d's branch joined. In #527's own halves the order alone passed game2d's features; the guard is there so
      that Janus holds whichever change a write inside the V blank reaches, which the console hasn't measured
      (ST-013-R3 4.2 p.38). Open as #551.
    - **bus_timing's dual S_NOPS_CT_M_HWRAM_RL** (both): #347's program-dependent error, 16.63 against 18.21 as in
      round 10. The known M_HWRAM_RL_S_NOPS_CT (#230, not compared) reads 12.79 where round 10 read 13.00. r11-base's
      emulator and the join's give the same 12.79 on the join's discs, so the move is the SDK side's program and not
      the DSP change. Not bisected further.
    - **assets_cc0** fails on Linux as before this round.
  - **Not measured:** macOS; the console (#489's last item; #498's status INTBACK and RTC against the FRT).
- **Round s484 of 08/09-12-2026, joined and checked once for each platform** (#569-#574: the first of our libraries
  that #484's rule puts under libsgl). Six branches over 83546f08: gamemath's matrix stack under libsgl's 20 matrix
  functions (#569), libtask's frame task list (#570), SGL's copy of the VDP2 registers over Janus's shadow (#571),
  draw_list's windows and refusing mode (#572), liblayer2d's turned sprite (#573) and libmic3d's flat light and depth
  cueing (#574). The first joint run was on tree 5a118502 (d6297a78, the first five branches). #574, emu-native-core
  up to 43b4cbc0 (console round 4's SCU DMA disc, #286, and #484's rules in CLAUDE.md) and the fix below came after
  it, and a second run on tree ee19822b (2a014ef0) repeated what they change: libmic3d's and the model's programs,
  viewer, hires, meter_limits, sgl_events, sgl_names, draw_list_windows, the examples and the two controls whose
  judge was wrong. Windows ran the SDK's tests on s484-base's emulator (the round's branches don't change emu/);
  Linux built the join's. Windows's update restarted the machine at 02:48 on 09-12, halfway through the second run:
  the steps it cut were run again, from the results kept.
  - **Windows** (MSVC, Ninja SDK): the first run's 388 steps: 349 pass, 30 are controls and known failures, and 9
    failed (695 min). The second run, over 618 programs: 91 steps, 86 pass, 5 are controls and known failures, none
    failed (107 min after the restart).
  - **Linux** (WSL, GCC 13.3, Ninja): the first run's 328 steps: 302 pass, 16 are controls and known failures, and
    10 failed; one of the 614 programs hashed differently from Windows (below). The second run: 86 steps, 82 pass, 4
    are controls and known failures, none failed, and the 618 programs hash the same as on Windows (0 differing).
  - **The failures, all explained or open with their issue:**
    - **draw_list_windows' control** (the one program of 614 whose hash differed): the test copies draw_list.c into
      the build tree, which libjanus.cmake's `-fmacro-prefix-map` (#103) doesn't take off, so its asserts kept the
      build tree's absolute path (A.BIN 90588 bytes under D:/vs-cheviman/..., 90556 under /home/...). Fixed in
      2a014ef0, the copy's own map: 90492 bytes on Windows, and the second run's 618 programs hash the same.
    - **slIntFunction's intf_f1_6400** (both), with sgl_system's whole run, its `twice`, `empty` and `word` controls
      and `--intf-only`: the mid run's six slSynch calls see SynchCount move 12 where round 11 gave 7 and
      records/intf.txt gives 6. A 2x2 over the SDK (r11-join 63888e98, s484's d6297a78) and the emulator (r11-join's
      build, s484-base's), each run twice, the second pass in reverse order, gave 7 for r11's SDK and 12 for s484's on
      both emulators: the SDK moved it. It is #571: since then SGL's copy reaches the VDP2, and `_sgl_vdp2_send`
      writes its 144 words with the CPU in the V-blank-in callback, before slIntFunction's function runs. The
      handler takes 2068 to 2109 cycles with the block and 893 to 897 without (sgl_handover.py), so mid's 64611
      cycles end past the V-blank-out, 66612 cycles after the V-blank-in. SGL's own 144 writes end 155 to 176 cycles
      after the interrupt (system.md, slIntFunction): a DMA. Open on #551; the transfer by a DMA goes with the
      frame's move to our libraries (#582).
    - **atomics `--control plain` and clocks `--control none`** (both): the run's rule was backwards, as in round
      11. These controls exit 0 once they have failed as they must, and say so in a "control:" line; they exit 1
      when the control itself is wrong. The rule now asks for that line, and the second run gives both known.
    - **examples.py's develop checkout** (both): the run pointed at a worktree since removed. Pointed at upstream's
      develop bc6ced0 with the fork's scsp-adpcm-pointers fd01b1d (#495, #496, #88), as console round 5's run, it
      passes on Linux (the second run) and on Windows.
    - **bus_timing's dual S_NOPS_CT_M_HWRAM_RL** (both): #347's program-dependent error, 16.63 against 18.21 as in
      rounds 10 and 11. The known M_HWRAM_RL_S_NOPS_CT (#230, not compared) reads 12.79, as in round 11.
    - **assets_cc0** fails on Linux as before this round; it is out of the Linux run's list now.
  - **Not measured:** macOS; the console.
