# The toolchain

The SDK compiles for the Saturn with **GCC for `sh2eb-elf`** (SH-2, big endian), with **picolibc** as
its C library and libstdc++ built against it (#48), from GNU's sources with **libyaul's own crosstool-ng
configuration**, not a configuration of ours: nothing twice. It is in
[`janus-build-scripts`](janus-build-scripts/README.md): libyaul-build-scripts at commit 10cc8fb
(22-02-2026), renamed for Janus, whose changes to the configurations are the bug report URL the tools
print (https://github.com/cheviman/saturn-fullset/issues), the C library below and the SH-1's multilib
([The SH-1](#the-sh-1-the--m1-multilib), #463). crosstool-ng is a submodule at
`janus-build-scripts/crosstool-ng`, pinned to its release 1.29.0 (d7a90ff1), not to the commit
libyaul-build-scripts pins (70c2b00): picolibc 1.8.10 and later need it (#48). With the
configurations unchanged, the SDK's 245 program binaries (81 discs' A.BIN and IP.BIN, and every `.bin`)
came out identical byte for byte with either, `sh2eb-elf` and `m68k-elf` (24-11-2026, Linux).

| piece | version | from |
|---|---|---|
| GCC (C, C++) | 14.3.0 | `configs/sh2eb-elf/*.config` |
| binutils | 2.44 | same |
| gdb | 16.3 | same |
| libc | picolibc 1.8.12 (libc, libm), libstdc++ and libsupc++ against it | same |

**The C library** (#48) is picolibc, crosstool-ng's `CT_LIBC_PICOLIBC`, with the symbols `ct-ng olddefconfig` gives
it copied into the configurations as text, and three changes of ours. `-Denable-malloc=false`
(`CT_LIBC_PICOLIBC_EXTRA_CONFIG_ARRAY`): the allocator is Janus's TLSF, so picolibc's own, over `sbrk`, is left out
rather than linked beside it. `-Dfast-bufio=true` (the same variable, #917): picolibc's `fread` and `fwrite` of a
buffered file (`fwrite` not of a line-buffered one) then copy whole runs from and to the buffer and hand the rest of
a request to `read` and `write` whole when it is the buffer's size or more (512 bytes, `BUFSIZ`); without it, its
default, they take every byte through `getc` and the stream's `put`, and a big `fread` of a disc file reached
Janus's `read` 512 bytes at a time: 1,385 Plays and 36.9 s for a 2.8 MB file on the native, 9.2 s and one Play with
it (#911, `docs/decisions.md`). The option changes `fread.c` and `fwrite.c` alone. And `--enable-cxx-flags` goes
from `CT_CC_GCC_EXTRA_CONFIG_ARRAY`: it came without its value, which mattered to nothing while libstdc++ wasn't
built, and libstdc++'s configure stops on it ("--enable-cxx-flags needs compiler flags as arguments"). The rest is
picolibc's default: tinystdio (no malloc in `printf`), `double` the default `printf` format, and `errno` and the
rest of its state thread-local, which on the SH is at GBR, so a program sets GBR on each CPU before its first call.
The multilib `-m2 -mb` takes is the default folder (`.`). libstdc++ is the hosted one: its headers refuse
`-ffreestanding` ("This header is not available in freestanding mode."). Until Janus links it, the SDK builds as
before with it: its 245 program binaries came out the same byte for byte with and without picolibc in the toolchain
(24-11-2026, Linux), and the same on Windows with the Windows-hosted one. It took 874 s to build on Linux and 1631 s
for Windows (32 threads), and the Windows one is 236 MB.

**Why not the newest GCC:** the configuration is the one libyaul builds and tests with. The SH
backend is still in GCC 16 and in master (checked 17-11-2026), but it still uses the old `reload`
(`-mlra` is off by default in `sh.opt`), and GCC 15's notes say `reload` goes away and takes with it
the targets that don't use LRA. A newer GCC comes in when it is measured, not before.

Building the toolchain needs a POSIX shell: crosstool-ng and GCC's `configure` are shell scripts.
That's the toolchain's own build, not the SDK's. Building a game needs no shell. Prebuilt
toolchains for the three platforms come in the SDK's package (#19, #657, `tools/package/README.md`).

## The SH-1: the `-m1` multilib

The CD block's firmware of ours runs on an SH-1 (SH7034, `docs/decisions.md`), so the toolchain compiles
for it too (#463): `sh2eb-elf-gcc -m1` generates SH-1 code and links the libraries built for it, in `m1/`.
`-m2`, the default, keeps the default folder (`.`). Two changes to the two `sh2eb-elf` configurations
(native Linux and Windows-hosted; there is no 32-bit-hosted one, see below):

- `CT_CC_GCC_MULTILIB_LIST="m1,m2"`, which crosstool-ng passes as GCC's `--with-multilib-list`. Empty, GCC
  builds for the target's own CPU only, `m2`. `m2` is named too: GCC's `config/sh/t-sh`
  (`MULTILIB_MATCHES`) gives each CPU that has no library of its own the one of a CPU listed before it,
  so with `m1` alone `-m2` would take the SH-1's.
- Four patches of ours to GCC, in
  [`janus-build-scripts/patches/gcc/14.3.0`](janus-build-scripts/patches/gcc/14.3.0), applied after
  crosstool-ng's own (`CT_GCC_PATCH_ORDER="bundled,local"`, `CT_LOCAL_PATCH_DIR="${CT_TOP_DIR}/patches"`:
  the `patches` folder is copied beside `.config`). Without the first two the build stops in the `m1`
  libgcc with `Error: opcode not valid for this cpu variant`, on SH-2 instructions that GCC's sources write
  by hand. Both change something only where `__sh1__` is defined, which is `-m1` alone:
  - `0001`: libgcc assembles the SH-4's block move (`_movmem_i4`, with `dt` and delayed branches) for every
    multilib. GCC calls those routines for the SH-4 alone; the patch leaves them out of the SH-1's.
    `-m2`'s object of that file is the same bytes with the patch and without it. GCC's master has no such
    guard (read 05-12-2026).
  - `0002`: `crtbegin.o` and `crtend.o` call from `.init` and `.fini` through an `asm` of
    `config/sh/sh.h` (`CRT_CALL_STATIC_FUNCTION`) that uses `braf`. For the SH-1 the patch adds the
    offset to the literal's own address and leaves with `jmp`. Checked by linking those objects and
    computing where each of the three calls lands and where it returns.
  - `0003`, for macOS alone (#19): crosstool-ng adds `-framework CoreFoundation` to the build's `LDFLAGS`
    on a Mac, and GCC's `libtool-ldflags` gave `-framework` an `-Xcompiler` but not the name after it, so
    libtool dropped the name and the LTO plugin's link stopped on `ld: framework not found
    ../libiberty/pic/libiberty.a`. The name now takes its own `-Xcompiler`. Where `LDFLAGS` has no
    `-framework`, Linux and the Windows build, the script's output is the same.
  - `0004` (#19): `config/sh/t-sh` compiles `unwind-dw2.c` a second time, into `unwind-dw2-Os-4-200.o`, with a
    rule that doesn't wait for `libgcc_tm.h`, the header libgcc generates (every object libgcc's own
    `Makefile.in` lists does). Under `make -j` it can be compiled first: on the Intel Mac it was, `fatal
    error: libgcc_tm.h: No such file or directory`. The rule now names the header; the object is the same.

The check, on any of the platforms:

```
py sdk/toolchain/sh1/check.py --toolchain <the toolchain's folder>
```

(`python3` outside Windows; without `--toolchain`, SATURN_TOOLCHAIN or `~/.local/x-tools/sh2eb-elf`.) It
builds [`sh1/sample.c`](sh1/sample.c), freestanding, with multiplications, divisions and counted loops,
with `-m1 -O2`, as an object and linked with libgcc; turns each disassembly back into assembler source,
literal pools as data; requires that source to assemble back to the same bytes with `--isa=any`, and to
assemble with `--isa=sh`. The control is the same program with `-m2`, which the assembler must refuse on
the SH-2's `mul.l` and `dt`.

What it costs (05-12-2026, 32 threads, other builds running beside them): the toolchain built in 1071 s on
Linux and 1997 s for Windows, and `m1/` adds 28 MB (libgcc, picolibc's libc, libm and `crt0.o`, libsupc++
and libstdc++, all of them for the SH-1). The default multilib is what it was: the SDK built with the
toolchain before the change and with the one after it, copied to one path, gave the same 2466 `.bin` files
byte for byte, 603 of them discs' programs (`A.BIN`), on Linux and on Windows.

**No 32-bit tools** (06-12-2026, Sebas's rule): libyaul-build-scripts also had `host-i686-pc-linux-gnu.config`,
a toolchain that runs on a 32-bit Linux, with its helper `target-i686-pc-linux-gnu.config`. Janus drops
both: every tool of the SDK is built and run 64-bit, so there is no `-m1` build to make or check there.

## gdb on Windows: ncurses's local patch

The Windows-hosted `sh2eb-elf-gdb` died at startup with 0xC0000374 (heap corruption) unless `TERM` named one of
ncurses's compiled-in terminals (#711): VS Code on Windows starts it with no `TERM`. The fault is ncurses 6.1's,
neither readline's nor gdb's. crosstool-ng builds the host's ncurses for mingw with `--enable-term-driver`, no
terminal database and the fallbacks `linux,xterm,xterm-color,xterm-256color,vt100`; readline asks `tgetent` for
`dumb` when `TERM` is unset, and on a terminal neither driver takes, ncurses frees the terminal's control block twice
(the tinfo driver's `del_curterm`, then `_nc_setupterm`). Measured on 13-12-2026 with ncurses 6.1 alone, built with
those options and a program that calls only `tgetent` (or only `setupterm`): 0xC0000374 with `TERM` unset, `dumb`,
`ansi`, `cygwin` and a name that doesn't exist; exit 0 with `xterm` and `#win32con`. With the patch, every one of them
exits 0, `tgetent` answers -1 where it found nothing, and the heap validates (`_heapchk`, `HeapValidate`) after it.

Upstream removed the second free in its patch 20180217 ("remove incorrect free() from 20170617 changes"); crosstool-ng's
6.1 stops at 20180129. The configuration for Windows takes the same two lines out with a local patch,
[`janus-build-scripts/patches/ncurses/6.1`](janus-build-scripts/patches/ncurses/6.1), applied after crosstool-ng's
(`CT_NCURSES_PATCH_ORDER="bundled,local"`, as GCC's). Only the Windows configuration changes: the lines are inside
`USE_TERM_DRIVER`, which the Linux and macOS hosts don't build, and ncurses is linked into gdb alone.

## Linux (and WSL on Windows)

1. The packages crosstool-ng asks for (Ubuntu 24.04):

   ```
   sudo apt install autoconf automake bison flex gawk gperf help2man libtool-bin lzip meson \
       ncurses-dev pkg-config python3-dev texinfo unzip xz-utils mingw-w64
   ```

   `pkg-config` is how binutils' configure finds the zstd crosstool-ng builds for it (`--with-zstd`); a clean
   Ubuntu 22.04 doesn't have it, and binutils stops on "pkgconfig/libzstd.pc is not found" (13-12-2026).

   `mingw-w64` is only for the Windows-hosted toolchain below.

2. crosstool-ng, from the submodule:

   ```
   git submodule update --init sdk/toolchain/janus-build-scripts/crosstool-ng
   cd sdk/toolchain/janus-build-scripts/crosstool-ng
   ./bootstrap && ./configure --enable-local && make
   ```

3. The toolchain, built outside the repository (crosstool-ng works in the current folder):

   ```
   mkdir -p build/toolchain/linux && cd build/toolchain/linux
   cp ../../../sdk/toolchain/janus-build-scripts/configs/sh2eb-elf/native-linux.config .config
   cp -r ../../../sdk/toolchain/janus-build-scripts/patches .
   ../../../sdk/toolchain/janus-build-scripts/crosstool-ng/ct-ng build
   ```

   It installs into `~/.local/x-tools/sh2eb-elf` (the configuration's `CT_PREFIX_DIR`), which is
   where `sdk/cmake/sh2eb-elf.cmake` looks by default. With `CT_PREFIX=<folder>` in the environment it
   installs into `<folder>/sh2eb-elf` instead, beside the one in use. The source tarballs stay in `~/src`.

   `sh2eb-elf-gdb` is linked against the system's glibc like the toolchain's other programs: libyaul's
   configuration linked it statically (`CT_GDB_CROSS_STATIC`), which put the building machine's glibc
   (LGPL-2.1-or-later) inside it, and the SDK's package would have had to ship glibc's source with it (#659).
   Decided by Sebas on 13-12-2026. Every program here asks for the glibc of the machine that built it or a later
   one: built on Ubuntu 24.04, 2.38 (measured with `objdump -T`). The release's Linux toolchain is built on Ubuntu
   22.04 (glibc 2.35, #723), with the same packages, so it runs on 22.04 and later and Debian 12 and later
   (`tools/package/README.md`); `build.py` says when the machine it runs on is newer than that.

4. `nosys.specs`, from the repository's root (below):

   ```
   cmake -P sdk/toolchain/nosys/install.cmake
   ```

## `nosys.specs`: what a program outside Janus asks for

SaturnRingLib links with `-specs=nosys.specs` when its GCC is 14 (`saturnringlib/shared.mk`), newlib's
stubs, and picolibc has no such file: gcc stops with "cannot read spec file 'nosys.specs'". And picolibc
leaves `_exit` to the system: its `abort` and `raise` call it, Janus gives it, and a program that doesn't
link Janus has none (#247). The files are for the default multilib: the SH-1's has no copy of its own (an
`-m1` link with the specs would take the `-m2` library). [`nosys/`](nosys/) carries both: `nosys.specs`, which adds
`libnosys-saturn.a` to the link's group with libc and libgcc, as newlib's adds `-lnosys`, and that
library, whose one member is `_exit` (`nosys/_exit.c`): the interrupt mask to 15 and a loop, as Janus's
`_exit` does, so only NMI is taken after it (the SH7604 manual's facts are in the file).
`docs/decisions.md` says why this way and why only `_exit`.

`install.cmake` is CMake alone (no shell), so it runs as is on the three platforms, against the
toolchain of the platform it runs on (SATURN_TOOLCHAIN, or where the configurations install it). It
builds the library, installs it and the specs into `<toolchain>/sh2eb-elf/lib`, beside picolibc's
`picolibc.specs`, and checks that a program reaching `_exit` only through `abort`, linked the way
SaturnRingLib links (`-m2 -nostartfiles`, its entry, `-specs=nosys.specs`), links, and that the same
link without the specs fails on `__exit` (the control). Janus's programs don't use either file: their
binaries are the same with them installed (`docs/decisions.md`). [`../tests/nosys.py`](../tests/nosys.py)
runs such a program on the native emulator too: `py sdk/tests/nosys.py <a build of the sdk>`.

## Windows

All measured on 18-11-2026 in WSL Ubuntu 24.04, crosstool-ng from the submodule, GCC 14.3.0,
binutils 2.44, gdb 16.3, mingw-w64 GCC 13.

1. It is a Canadian build: built on Linux (WSL), runs on Windows, compiles for the SH-2. The Linux
   toolchain from the section above goes first on the PATH: it was there when this was measured, and
   whether crosstool-ng needs it is still not confirmed.

   ```
   export PATH="$HOME/.local/x-tools/sh2eb-elf/bin:$PATH"
   ```

2. mingw-w64's posix threads variant, without sudo: Ubuntu's `x86_64-w64-mingw32-g++` is the win32
   variant, which has no std::mutex or std::condition_variable; gdb 16 doesn't compile with it. A
   folder of links named without the -posix suffix goes first on the PATH:

   ```
   mkdir -p ~/mingw-posix-shim
   for f in /usr/bin/x86_64-w64-mingw32-*-posix; do ln -sf "$f" ~/mingw-posix-shim/"$(basename "$f" -posix)"; done
   export PATH="$HOME/mingw-posix-shim:$PATH"
   ```

   `x86_64-w64-mingw32-g++ -v` then says "Thread model: posix".

3. The build: the same as Linux with `configs/sh2eb-elf/host-x86_64-w64-mingw32.config` copied to
   `.config` in its own folder (for example build/toolchain/windows), then `ct-ng build`. About 20
   minutes. It installs into `~/.local/x-tools/HOST-x86_64-w64-mingw32/sh2eb-elf`.

   ```
   mkdir -p build/toolchain/windows && cd build/toolchain/windows
   cp ../../../sdk/toolchain/janus-build-scripts/configs/sh2eb-elf/host-x86_64-w64-mingw32.config .config
   cp -r ../../../sdk/toolchain/janus-build-scripts/patches .
   ../../../sdk/toolchain/janus-build-scripts/crosstool-ng/ct-ng build
   ```

   Windows programs must not run inside WSL during this build (`janus-build-scripts/README.md` turns
   WSL's `binfmt_misc` off for the whole system, with `sudo`). Without root and for the build alone
   (#463), the same build in a mount namespace of its own, where the sockets WSL runs them through are
   hidden (the Windows toolchain of 05-12-2026 was built so):

   ```
   unshare --mount --map-current-user --keep-caps sh -c 'mount -t tmpfs none /run/WSL && exec ../../../sdk/toolchain/janus-build-scripts/crosstool-ng/ct-ng build'
   ```

4. The LTO plugin, rebuilt with a 64-bit off_t. binutils is configured with _FILE_OFFSET_BITS=64
   and GCC's lto-plugin is not; on Windows `long` is 32 bits, so the two read the struct they share
   (ld_plugin_input_file: its offset and filesize are off_t) differently, and the plugin claims
   nothing: gcc-ar/gcc-nm say "plugin needed to handle lto object", and ld links an LTO object into
   an empty program with exit 0. (On Linux off_t is always 64 bits, which is why it never shows
   there.) The commands, from the build folder:

   ```
   B=.build/HOST-x86_64-w64-mingw32/sh2eb-elf
   export PATH="$PWD/$B/buildtools/bin:$PATH"
   make -C $B/build/build-cc-gcc-final/lto-plugin clean
   make -C $B/build/build-cc-gcc-final/lto-plugin CFLAGS="-O2 -g -pipe -I$PWD/$B/buildtools/complibs-host/include -D_FILE_OFFSET_BITS=64"
   T=~/.local/x-tools/HOST-x86_64-w64-mingw32/sh2eb-elf
   for d in libexec/gcc/sh2eb-elf/14.3.0 lib/bfd-plugins; do cp $B/build/build-cc-gcc-final/lto-plugin/.libs/liblto_plugin.dll $T/$d/; x86_64-w64-mingw32-strip $T/$d/liblto_plugin.dll; done
   ```

5. libwinpthread-1.dll beside the programs that import it: with the posix variant, the tools link
   it dynamically. Copy /usr/x86_64-w64-mingw32/lib/libwinpthread-1.dll into `bin`,
   `sh2eb-elf/bin` and `libexec/gcc/sh2eb-elf/14.3.0` of the toolchain (the folders whose .exe
   import it; `x86_64-w64-mingw32-objdump -p <exe> | grep "DLL Name"` lists them). Without it, on
   a clean PATH, ar.exe doesn't start and CMake's compiler check fails.

   ```
   T=~/.local/x-tools/HOST-x86_64-w64-mingw32/sh2eb-elf
   for d in bin sh2eb-elf/bin libexec/gcc/sh2eb-elf/14.3.0; do cp /usr/x86_64-w64-mingw32/lib/libwinpthread-1.dll $T/$d/; done
   ```

6. Copy the toolchain to Windows, to `%USERPROFILE%\.local\x-tools\sh2eb-elf`, where
   sdk/cmake/sh2eb-elf.cmake looks by default (or point SATURN_TOOLCHAIN at it). About 175 MB without
   picolibc, 236 MB with it. Copy it from inside WSL, following the links: the toolchain has three Linux
   symbolic links (`bin/sh2eb-elf-cc.exe`, `lib/bfd-plugins/liblto_plugin.dll` and a licence), which a
   copy through `\\wsl.localhost` can't read ("Input/output error", 24-11-2026).

   ```
   cp -rL ~/.local/x-tools/HOST-x86_64-w64-mingw32/sh2eb-elf /mnt/c/Users/<you>/.local/x-tools/sh2eb-elf
   ```

7. `nosys.specs`, on Windows, against the copied toolchain, from the repository's root (the native
   CMake; the section above says what it installs):

   ```
   cmake -P sdk/toolchain/nosys/install.cmake
   ```

   It builds with the Windows-hosted gcc: crosstool-ng's WSL can't run it (binfmt_misc is off for the
   build), and the step is the same command on the three platforms. The library came out the same
   bytes from the Windows and the Linux toolchain (28-11-2026, #247).

8. The check it passed: hello built on Windows with only CMake and Ninja
   (`cmake -S sdk -B build/sdk -G Ninja --toolchain cmake/sh2eb-elf.cmake -DSATURN_HOST_TOOLS=build/tools`)
   gives an A.BIN and IP.BIN identical byte for byte to Linux's, and passes sdk/tests/frame.mjs.

Tried and discarded: putting the flags in crosstool-ng's own host flags instead of step 4 and 5
(CT_EXTRA_CFLAGS_FOR_HOST="-D_FILE_OFFSET_BITS=64", CT_EXTRA_LDFLAGS_FOR_HOST="-static") fixes LTO
for single objects but not for archive members: hello's A.BIN came out 73924 bytes instead of
70796, with 27 LTO partitions instead of 210 and libyaul.a's members linked as regular code. Which
of the two flags does it is not isolated. And -static didn't reach binutils (ar.exe and ld.exe
still imported libwinpthread-1.dll). It is in `docs/decisions.md`'s dead hypotheses.

## The 68000's toolchain: `m68k-elf`

The SCSP's 68EC000 runs the sound driver from sound RAM, and it is compiled with **GCC for `m68k-elf`**:
the same GCC 14.3.0 and binutils 2.44, from `janus-build-scripts/configs/m68k-elf`. Those are the
`sh2eb-elf` configurations with four changes: the 68000 as the CPU (`CT_ARCH_CPU="68000"`, GCC's
`--with-cpu`), no multilib, C only, no gdb. `docs/decisions.md` says why, and why the prefix is `m68k-elf`
and not the `m68keb-elf` libyaul's `janus.env.in` had.

| piece | version | from |
|---|---|---|
| GCC (C freestanding) | 14.3.0 | `configs/m68k-elf/*.config` |
| binutils | 2.44 | same |
| libc | none | same |

It is built as `sh2eb-elf` is, with its configuration in place of the SH-2's, in a folder of its own:

```
mkdir -p build/toolchain/m68k-linux && cd build/toolchain/m68k-linux
cp ../../../sdk/toolchain/janus-build-scripts/configs/m68k-elf/native-linux.config .config
../../../sdk/toolchain/janus-build-scripts/crosstool-ng/ct-ng build
```

It installs into `~/.local/x-tools/m68k-elf`, which is where `sdk/cmake/saturn_m68k.cmake` looks by default
(or SATURN_M68K_TOOLCHAIN). For Windows, the steps of the section above with `m68k-elf` for `sh2eb-elf`:
the Linux `m68k-elf` first on the PATH, mingw-w64's posix variant, `host-x86_64-w64-mingw32.config`, then
the LTO plugin and `libwinpthread-1.dll`:

```
B=.build/HOST-x86_64-w64-mingw32/m68k-elf
export PATH="$PWD/$B/buildtools/bin:$PATH"
make -C $B/build/build-cc-gcc-final/lto-plugin clean
make -C $B/build/build-cc-gcc-final/lto-plugin CFLAGS="-O2 -g -pipe -I$PWD/$B/buildtools/complibs-host/include -D_FILE_OFFSET_BITS=64"
T=~/.local/x-tools/HOST-x86_64-w64-mingw32/m68k-elf
for d in libexec/gcc/m68k-elf/14.3.0 lib/bfd-plugins; do cp $B/build/build-cc-gcc-final/lto-plugin/.libs/liblto_plugin.dll $T/$d/; x86_64-w64-mingw32-strip $T/$d/liblto_plugin.dll; done
for d in bin m68k-elf/bin libexec/gcc/m68k-elf/14.3.0; do cp /usr/x86_64-w64-mingw32/lib/libwinpthread-1.dll $T/$d/; done
```

Measured on 21-11-2026 as the `sh2eb-elf` one was (WSL Ubuntu 24.04, mingw-w64 GCC 13, posix variant):
the Linux toolchain took 8 minutes and the Windows one 20, on 32 threads. The folders whose programs import
`libwinpthread-1.dll` are the same three as `sh2eb-elf`'s (`x86_64-w64-mingw32-objdump -p` over every .exe
and .dll of the toolchain). The Windows toolchain is about 108 MB.

Then the toolchain goes to `%USERPROFILE%\.local\x-tools\m68k-elf`.

**Don't regenerate these configurations with `ct-ng olddefconfig` or `menuconfig`.** The crosstool-ng the
submodule pins (1.29.0) doesn't have GCC 14.3.0 among its versions (it has 14.4.0): the configurations carry
it as text (libyaul-build-scripts wrote them with crosstool-ng 1.27.0.68_b286f6b), and `ct-ng build` uses
them as they are, which is how `sh2eb-elf` 14.3.0 was built. Run through `olddefconfig`, they come back as
GCC 14.4.0 (tried, 24-11-2026; with the 1.27.0 pinned before, GCC 14.2.0 and binutils 2.43.1, 21-11-2026).
A change to them is made in the text, as the four above were; `olddefconfig` on a copy is how to see which
symbols a change brings, to copy over by hand.

The check it passed (21-11-2026): on Windows with only CMake and Ninja, `sdk/tests/m68k_counter.py` builds
the 68000 test program with it and the program runs in htmlsaturn (sdk/README.md). An LTO object of it
is read by `m68k-elf-gcc-nm` (`T start`), and by `m68k-elf-nm` only as "plugin needed to handle lto object":
the same as `sh2eb-elf-nm` on Windows, which doesn't load lib/bfd-plugins either; gcc-nm and gcc-ar are what
CMake uses.

## macOS

`janus-build-scripts/configs/<target>/native-macos.config` (#19): the `native-linux.config` of each target with what
macOS can't do left out, and sh2eb-elf's gdb configured `--without-lzma` (below). macOS has no static C library,
so a program can't be linked statically there: `CT_WANTS_STATIC_LINK` and `CT_WANTS_STATIC_LINK_CXX` are not set
(and crosstool-ng's own `CT_CONFIGURE_has_static_link`, which its configure writes about the machine). The `-m1` multilib and the local
patches are the same as on the other two. m68k-elf's macOS configuration takes GCC's local patches too
(`CT_PATCH_USE_LOCAL`, `CT_GCC_PATCH_ORDER="bundled,local"`), which its Linux and Windows ones don't: without `0003`
its LTO plugin fails to link on a Mac as sh2eb-elf's did (15-12-2026). The other three patch only SH files.

The SDK's macOS package is one universal folder (decided 09-12-2026 on #19): the toolchain is built on an arm64 Mac
and on an x86_64 one, and [`tools/package/lipo_merge.py`](../../tools/package/lipo_merge.py) makes one folder of the
two, each pair of Mach-O programs joined with `lipo`, every other file the same bytes on both or it says which.

crosstool-ng refuses a file system that does not tell upper from lower case, which is macOS's default
(libyaul-build-scripts#8, where a user fell back to Docker): the build and the toolchain go on a case-sensitive APFS
volume, which a disk image gives without touching the system's. `build.py` makes it: when the work folder is not
case-sensitive it creates a sparse image beside it (`<work>/macos-<target>-cs.sparseimage`), builds and installs
there, copies the toolchain out to the prefix with `ditto` (refusing names that differ only in case) and detaches it.
It also puts Homebrew's GNU tools first on the PATH, from their `gnubin` folders, and binutils last, as
crosstool-ng's own CI does, so that Apple's `ar` and `ranlib` still build the host's programs. Where Homebrew
is not installed and MacPorts is (macOS 12 and older, which Homebrew no longer supports: the Intel Mac on
Monterey), it does the same with MacPorts' `/opt/local/libexec/gnubin`, `/opt/local/bin` and binutils'
`/opt/local/<triplet>/bin`; MacPorts' include and library folders go only to crosstool-ng's own build, so that
no program of the toolchain links a library of `/opt/local`. With Homebrew:

```
brew install autoconf automake bash binutils bison coreutils findutils flex gawk gettext gnu-sed gnu-tar grep \
  help2man libtool lzip m4 make meson ncurses ninja texinfo wget xz zstd
python3 sdk/toolchain/build.py --target sh2eb-elf --host macos
```

With MacPorts, after Apple's Command Line Tools (`xcode-select --install`, and `xcode-select -p` naming
`/Library/Developer/CommandLineTools`: a full Xcode selected but broken stops `clang` itself):

```
sudo port install autoconf automake bash binutils bison coreutils findutils flex gawk gettext gmake gnutar \
  grep gsed help2man libtool lzip m4 meson ncurses ninja texinfo wget xz zstd cmake python314
python3.14 sdk/toolchain/build.py --target sh2eb-elf --host macos
```

**Run on the Intel Mac** (15-12-2026: macOS 12.7.6, x86_64, 4 cores, 8 GB, Apple clang 14.0.0, MacPorts):
`build.py` built sh2eb-elf in 4428 s, after GCC's patches `0003` and `0004` and gdb's `--without-lzma`
(`CT_GDB_CROSS_EXTRA_CONFIG_ARRAY` in `native-macos.config`: Apple's clang searches `/usr/local`, and an old Homebrew's
xz there gave `sh2eb-elf-gdb` a `liblzma.5.dylib` other Macs don't have; gdb uses LZMA only for a Linux binary's
compressed debug section). `build.py` now ends by checking that every Mach-O of the toolchain links macOS's own
libraries alone. `sh1/check.py` passes. m68k-elf built in 2449 s once its configuration took GCC's local patches
(above), its Mach-O check clean too. The SDK built with both Mac toolchains (9fefdbb5) gives the same bytes as the
Windows toolchains' build of the same commit in all 677 discs' `A.BIN`. `//?` Not run yet: the arm64 half (CI's
runner, after #661) and the universal folder of both. What is solved for macOS goes to libyaul-build-scripts as a
PR (#19).

## build.py: the same steps on every machine

[`build.py`](build.py) runs one of the builds above with this commit's configuration as it is (the package checks
that the toolchain's own copy of its configuration is this commit's file, `tools/package/README.md`):

```
python3 sdk/toolchain/build.py --target sh2eb-elf|m68k-elf --host linux|windows|macos [--prefix <folder>]
```

The toolchain goes to `<prefix>/<target>` (`~/.local/x-tools` by default, where `sdk/cmake/sh2eb-elf.cmake` looks),
the work to `build/toolchain/<host>/<target>` (or `--work`), and each stage says how long it took. For sh2eb-elf on
Linux and macOS it installs `nosys.specs` last (`nosys/install.cmake`); the Windows toolchain's is installed by
the package on Windows, where its `.exe` runs. CI's two workflows build with it: `.github/workflows/sdk.yml` (the
SDK's checks) and `.github/workflows/package.yml` (the packages). For `--host windows` it also does steps 2, 4, 5 and the link copies of step 6 of the Windows section (the mingw-w64
posix shim, the LTO plugin with a 64-bit off_t, `libwinpthread-1.dll`, the links as files), and step 3's mount
namespace when it runs in WSL. `--tarballs <folder>` keeps the upstream tarballs there (through HOME, since the
configuration names `${HOME}/src`), and `--offline` builds in a network namespace of its own, from those tarballs
alone (#659). `--crosstool-ng <folder>` is for a tree checked out on Windows and built in WSL: `core.autocrlf` gives
the submodule CRLF line ends, and its `bootstrap` stops on `bash\r`. `git -c core.autocrlf=false archive` of the
submodule, unpacked in WSL, has LF (a plain `git archive` converts as the checkout does).
