Janus build scripts
===

The crosstool-ng configurations that build Janus's `sh2eb-elf` toolchain (GCC 14.3.0, binutils 2.44,
gdb 16.3) and its `m68k-elf` toolchain for the sound CPU (GCC 14.3.0, binutils 2.44).

They are [libyaul-build-scripts](https://github.com/yaul-org/libyaul-build-scripts) at commit
10cc8fb by Israel Jacquez, renamed for Janus (`docs/decisions.md`): the changes to the
configurations are the bug report URL (`CT_TOOLCHAIN_BUGURL`), which the tools print with `--help`, and,
in the `sh2eb-elf` ones, picolibc as the C library with libstdc++ against it (#48, `../README.md`).
`crosstool-ng` is a submodule of this repository at its release 1.29.0 (d7a90ff1), ahead of the commit
libyaul-build-scripts pins (70c2b00): picolibc 1.8.10 and later need it (#48, `docs/decisions.md`).

The two `native-macos.config` files also set `CT_EXTRA_CFLAGS_FOR_HOST` to
`-Wno-error=incompatible-function-pointer-types` (#19). Xcode 16.4's clang, on GitHub's `macos-15` runner, stopped
gettext 0.21's `libtextstyle/lib/obstack.c:351` with that error. The error is a function pointer assigned a
`noreturn` function (run 50529061442, 19-12-2026). Clang 16 made that warning an error by default; Xcode 14's clang
on the Intel Mac only warns, so the flag changes nothing there.

They also set `-Dfdopen=fdopen` (#19). The zlib copies inside binutils 2.44 and GCC 14.3.0 define `fdopen` as `NULL`
when `TARGET_OS_MAC` is defined (`zlib/zutil.h`), unless `fdopen` is already a macro. Xcode 16.4's macOS SDK defines
`TARGET_OS_MAC` and declares `fdopen` in `_stdio.h`, so binutils' `zutil.c` stopped with "expected ')'" (run
50532061546, 19-12-2026). A macro that names itself expands to the same word, so it leaves every `fdopen` as it is.
It also skips zlib's `NULL` version. Later zlib releases drop the `TARGET_OS_MAC` test.

How it is built on Linux and on Windows, with what was measured: [`../README.md`](../README.md).

## List of configurations

### SH-2

| Platform        | Configuration file                         | Build type | Working? |
|-----------------|--------------------------------------------|------------|----------|
| Linux           | `sh2eb-elf/native-linux.config`            | Native     | Yes      |
| Windows (MinGW) | `sh2eb-elf/host-x86_64-w64-mingw32.config` | Canadian   | Yes      |
| Windows (WSL2)  | `sh2eb-elf/host-x86_64-w64-mingw32.config` | Canadian   | Yes      |

### M68k

Added for Janus (#104): the `sh2eb-elf` configurations with the 68000 as the target, no multilib, C
only and no gdb (`docs/decisions.md` says why, and why the prefix is `m68k-elf`, not `m68keb-elf`).

| Platform        | Configuration file                         | Build type | Working? |
|-----------------|--------------------------------------------|------------|----------|
| Linux           | `m68k-elf/native-linux.config`             | Native     | Yes      |
| Windows (WSL2)  | `m68k-elf/host-x86_64-w64-mingw32.config`  | Canadian   | Yes      |

## Building

### Build requirements

<details>
  <summary>Debian based and WSL2 Ubuntu</summary>

```
apt install \
  texinfo \
  help2man \
  curl \
  lzip \
  meson \
  ninja-build \
  gawk \
  libtool-bin \
  ncurses-dev \
  flex \
  bison
```

</details>

<details>
  <summary>FreeBSD</summary>

```
pkg install \
  autotools \
  gsed \
  texinfo \
  help2man \
  gawk \
  lzma \
  wget \
  bison \
  coreutils \
  gmake \
  unix2dos \
  patch \
  gcc \
  lzip
```

</details>

### Build `crosstool-ng`

<details>
  <summary>Linux</summary>

```
git submodule update --init sdk/toolchain/janus-build-scripts/crosstool-ng

cd sdk/toolchain/janus-build-scripts/crosstool-ng
./bootstrap
./configure --enable-local
make
```

</details>

<details>
  <summary>Windows (WSL2)</summary>

```
git submodule update --init sdk/toolchain/janus-build-scripts/crosstool-ng

cd sdk/toolchain/janus-build-scripts/crosstool-ng
./bootstrap
./configure --enable-local
make
sudo bash -c "echo 0 > /proc/sys/fs/binfmt_misc/status"
```

</details>

<details>
  <summary>FreeBSD</summary>

```
git submodule update --init sdk/toolchain/janus-build-scripts/crosstool-ng

cd sdk/toolchain/janus-build-scripts/crosstool-ng
./bootstrap

MAKE=/usr/local/bin/gmake \
INSTALL=/usr/local/bin/ginstall \
SED=/usr/local/bin/gsed \
PATCH=/usr/local/bin/gpatch \
./configure --enable-local

gmake
```

</details>

### Build the `sh2eb-elf-` or `m68k-elf-` tool-chain

```
cd ..
cp configs/sh2eb-elf/<file>.config .config
crosstool-ng/ct-ng build
```

The same with `configs/m68k-elf/<file>.config` for the 68000.
