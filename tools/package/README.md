# The SDK's package

## What it holds

One archive per platform: `janus-<version>-windows-x64.zip`, `janus-<version>-linux-x64.tar.xz`,
`janus-<version>-macos-universal.tar.xz` (macOS: one universal binary, x86_64 and arm64, decided 09-12-2026 on #19).
One folder inside, which is a toolchain folder with Janus installed in it (the layout `sdk/CMakeLists.txt`'s install
uses: Janus's toolchain file finds the GCC beside it, so nothing has to be set).

- `bin/`: the sh2eb-elf toolchain's programs (GCC 14.3.0, binutils 2.44, gdb 16.3), the host tools (`janus`,
  `satdisc`, `satasset`, `satdsp`, `satscsp`, `satsym`, `satpack`, `satvideo`), `chevoz_headless`, the emulator janus check runs (#658),
  and `chevoz`, the emulator with a window, which `janus run --window` opens a disc in (#739; Sebas's choice for 0.1,
  13-12-2026)
- `bin/cmake` and `bin/ninja`, with `share/cmake-<x.y>/`: CMake and Ninja (#20), the binaries their projects release, so
  a project builds on a machine with neither. [`build_tools.py`](build_tools.py) has their versions and the SHA-256 of
  each download; ctest, cpack, the GUI and the manual are left out
- `sh2eb-elf/`: picolibc, libstdc++ and Janus's libraries and headers, plus `nosys.specs`
- `share/janus/`: the CMake files (`find_package(Janus)`, `saturn_add_disc`), janus new's template, the IP.BIN files,
  the sound driver's sources, the VS Code extension, and `licenses/`
- `m68k-elf/`: the 68000's toolchain (GCC 14.3.0, binutils 2.44), where `saturn_add_m68k_program` looks in an
  installed Janus
- `MANIFEST.json`: every file with its component, size and SHA-256; each component with its version, license, the
  commit it was built from and the files of its source in the release
- `LICENSES.md`: the same components as a table, with where each source is

What a user brings is a BIOS of their own for janus check; getting started (#474) says how.

## Making one

```
py tools/package/package.py --toolchain <sh2eb-elf> --m68k-toolchain <m68k-elf> --toolchain-sources <tarballs>
```

(`python3` outside Windows).

- checks the licence files of the third-party code the emulator's programs link (#873), before anything else: it
  configures `emu/` (or, for a `--headless` or `--window` given, configures again the build folder the program is in)
  with CMake's file API query in place, and [`emu_licenses.py`](emu_licenses.py) reads which source files
  `chevoz_headless` and `chevoz` compile, theirs and their dependencies'. For a source under a `third_party/<name>/`
  folder, the licence files (package.py's `LICENSE_NAMES`, as git tracks them, submodules included) of that folder
  and of every folder down to the source apply to it. A dependency a third party vendors under `deps/<name>/`
  (libchdr's lzma, miniz and zstd) is a third party of its own and needs a licence file in its folder (#877); one a
  submodule's copy lacks is kept in `emu/third_party/licenses/` at the path the code has below `third_party/`
  ([its README](https://github.com/cheviman/saturn-chevoz/blob/main/third_party/licenses/README.md)). One of them
  missing from this tree stops the package, naming it; so does linked code with no licence file at all, the submodule `emu` (saturn-chevoz, #656) or one of
  its own not checked out (`git submodule update --init --recursive emu`), and, after the
  licences are gathered, one of those files missing from `share/janus/licenses`;
- copies the two toolchains (leaving out crosstool-ng's build.log.bz2);
- builds `tools/` with the platform's compiler and installs it (on Windows MSVC's runtime linked statically, /MT,
  since a clean Windows has no Visual C++ Redistributable; on macOS both architectures from macOS 12, the Intel Mac's
  Monterey; on Linux libstdc++ and libgcc linked into the programs);
- builds Janus with `-DSATURN_BUILD_SAMPLES=OFF -DSATURN_BUILD_TESTS=OFF` and installs it;
- runs `sdk/toolchain/nosys/install.cmake` against the package's copy, on the package's own platform;
- builds `emu/`'s `chevoz_headless` and `chevoz` with `CHEVOZ_WINDOW=ON`, SDL3 and Dear ImGui built into it from
  their submodules (`--headless` and `--window` take ones already built; on Linux SDL3 needs its X11, Wayland, audio
  and input headers, the list in `.github/workflows/package.yml`, and loads those libraries when chevoz starts);
- downloads CMake's and Ninja's releases into `<work>/build-tools` ([`fetch.cmake`](fetch.cmake), each checked by its
  SHA-256; one already there with that hash is not downloaded again) and puts what a build needs in the package, with
  their licences in `share/licenses/cmake` and `share/licenses/ninja` (OpenSSL's too on Linux, which that `cmake` holds);
- gathers the license files;
- writes `MANIFEST.json` and `LICENSES.md`;
- writes the archive with its entries sorted and every date the commit's.

The toolchains must have been built from this commit's configuration. crosstool-ng keeps the .config it built with in
`share/<target>-ct-ng.config.bz2`, and package.py compares it symbol by symbol with
`sdk/toolchain/janus-build-scripts/configs/<target>/<platform's file>`, leaving out the `CT_CONFIGURE_has_*` symbols,
which crosstool-ng's configure writes about the machine it runs on. A toolchain that differs stops it;
`--allow-stale-toolchain` makes the package anyway and its manifest says `"recipe_matches": false`, which the
release's check refuses. `<tarballs>` is crosstool-ng's tarball folder (`~/src`): the manifest names each package's
exact tarball with its SHA-256, and a missing one stops the package.

### Which Linux it runs on (#723)

A Linux program asks for the glibc of the machine that built it, or a later one. The release's Linux package is built
on Ubuntu 22.04 (Sebas, 13-12-2026): glibc 2.35, and the libstdc++ of GCC 12's runtime, GLIBCXX_3.4.30. It runs on
Ubuntu 22.04 and later, Debian 12 and later, and any x86-64 distribution with glibc 2.35 and libstdc++ 3.4.30 or
later (Fedora 36 and later, for instance); not on Ubuntu 20.04 or Debian 11 (glibc 2.31). Measured on the package
built on 22.04 (13-12-2026): the highest any program asks for is GLIBC_2.34, and only `sh2eb-elf-gdb` asks for
GLIBCXX_3.4.30, so on RHEL 9 and its rebuilds (glibc 2.34, GCC 11's libstdc++) all but gdb would run: not tried.
[`glibc_ceiling.py`](glibc_ceiling.py) lists the highest version each 64-bit program asks for, and package.py stops
a Linux package with one over 2.35 or 3.4.30 (built on a newer machine); `--allow-newer-glibc` makes it anyway, with
`"glibc": {"within": false}` in its manifest, which the release's check refuses.

## Its check

```
py tools/package/clean_check.py <archive> --bios-dir <folder> [--control] [--tree-build <sdk build>]
```

It unpacks the archive, checks every file against MANIFEST.json, and runs `sdk/tests/janus_check.py` (janus new, the
build, janus check with the packaged headless, the control of a changed line, `--accept`) in a session that has a home
folder of its own, no SATURN_ or JANUS_ variable, and a PATH with only the package's `bin/` and the
system's folders; the build's CMakeCache.txt must name the package's CMake and Ninja, since a Linux system folder can
have its own. The emulator.ini it writes names the BIOS only. Then it runs that disc in the packaged `chevoz` with no window
(`--frame-hashes`, the same core) and in the headless, 1200 frames each, and every frame's hash must be the same: the
window's program starts on the clean session and runs the headless's machine (the window itself is seen only by
opening it). Then it builds the SDK 0.1's two demos, `sdk/samples/ember_tide` (#664) and `sdk/samples/demo3d` (#666),
from the package alone, as a programmer outside the repository would: each sample's folder copied out of the checkout
beside the presets files `janus new` writes, configured and built in the same clean session. `--tree-build <folder>`
names a configured build of this tree's `sdk/` (CI gives package.py's own, whose samples are off): the samples are
turned on there, the demos' discs built, and each A.BIN from the package must be that build's byte for byte. A.BIN is
the same on every host; the .iso is not, by its ISO 9660 dates. Without `--tree-build` the hashes are printed, not
compared. `--control` checks the check: one byte of a file changed fails the manifest's check, the package without
`bin/chevoz_headless` fails janus check, without `bin/ninja` fails the build, and without `bin/chevoz` fails the
window's run. `--no-bios` (CI's) stops
before janus check.

This is not a clean machine, since the system's own folders are this machine's and no other version of the operating
system is tried; CI's runners are the clean machines.

## What janus update reads (#43)

```
py tools/package/release_info.py <folder with a release's packages> [--tag v<version>]
```

writes `janus-release.json` (the version, the commit, each package's name, size and SHA-256) and copies
CHANGELOG.md beside it; the release job runs it before it makes the release's page. It stops when the packages are of
different versions or commits, when the tag isn't their version, and when CHANGELOG.md has no heading for it. package.py stops
on a file whose name `janus update` would refuse.

```
py tools/package/update_check.py <archive>
```

tries `janus update` on a whole package: it makes the next release out of the package's own files, in a folder, updates to
it, builds a project from both versions, migrates it and goes back; the project's A.BIN must be the same each time. Its control
is the next release's package with one byte changed, which must be refused. `ci.py package` runs it on each platform.

## The sources (#659)

```
py tools/package/sources.py --out <folder> --manifest <MANIFEST.json>... --tarballs <folder>...
py tools/package/check_sources.py <folder> <package>... --control
```

sources.py writes the tree's archive at the packages' commit (`saturn-fullset-<12 hex>.tar.xz`, with the submodules
the build reads: sdk/libyaul, emu (the emulator, saturn-chevoz) and its own emu/third_party/libchdr,
emu/third_party/SDL and emu/third_party/imgui, which chevoz is linked with, pinned by emu's commit, and crosstool-ng),
copies each upstream tarball the manifests
name and checks its SHA-256, and writes SHA256SUMS. check_sources.py fails a package whose copyleft components (the
toolchains' GNU packages, the headless's and chevoz's GPL v2 or later, and glibc if Linux's gdb were linked statically) lack a
source file or have one whose hash is not the package's, a package made from a tree with uncommitted changes, and one
with `"recipe_matches": false`. `--control` runs it again with one component's sources taken out of the manifest, and
with one source file missing: both must fail.

The toolchain is rebuilt from those files alone, with no network, on Linux: unpack the tree's archive, put the
tarballs in one folder, and run its `sdk/toolchain/build.py --target sh2eb-elf --host linux --prefix <folder>
--tarballs <that folder> --offline` ([`sdk/toolchain/README.md`](../../sdk/toolchain/README.md); `--offline` needs
util-linux 2.38 or later for `unshare --map-current-user`, Ubuntu 24.04's, not 22.04's 2.37). The SDK's programs
it builds are byte for byte the package toolchain's; the discs are too when both builds set `SOURCE_DATE_EPOCH`
(satdisc dates the image with it, otherwise with the time of the build, #336).

## CI

`.github/workflows/package.yml`, by hand (Run workflow) or on a tag `v*`.

- the toolchain jobs build with `sdk/toolchain/build.py` (Linux on Ubuntu 22.04, then the Windows one from it on
  24.04; macOS on an arm64 and an x86_64 runner, joined by `lipo_merge.py`), cached by their recipe;
- the package jobs run `ci.py package`, which calls package.py, clean_check.py `--no-bios` (a runner has no BIOS) and update_check.py
  with `--tree-build` naming package.py's Janus build, so the demos are compared with the tree's;
  Linux's on Ubuntu 22.04, the oldest system the package is for;
- the sources job runs `ci.py sources`, which calls sources.py and check_sources.py `--control`.

The release that attaches them is #668.

## Tests

```
py tools/package/tests/lipo_merge_test.py
py tools/package/tests/macos_floor_test.py
py tools/package/tests/sources_test.py
py tools/package/tests/emu_licenses_test.py <emu build>
```

lipo_merge_test checks what lipo_merge.py decides for each file with a fake lipo, so it runs where there is no Mac.
macos_floor_test checks the minimum macOS macos_floor.py reads from made-up Mach-O files, thin and universal, so it
runs where there is no Mac too. On a Mac, `python3 tools/package/macos_floor.py <folder> --list --control` reads a
real tree: CI's package of run 50563765626 has 92 toolchain files at 15.0, which `otool -l` reads the same.
sources_test runs sources.py on the tree as checked out, with a made-up manifest, and its two controls.
emu_licenses_test takes a build of `emu/` with `CHEVOZ_WINDOW=ON` and its two programs built: the build's list holds
SDL3's, Dear ImGui's and libchdr's own licence files (emu/CMakeLists.txt builds the three in), one for each of
libchdr's `deps/` folders the build compiles (lzma's own, miniz's and zstd's from `emu/third_party/licenses`), and not
those of code in the same submodules no target compiles (ImGui's examples, SDL's tests); package.py over the two
programs gets past the licences and stops at the missing toolchain; its controls take
`emu/third_party/SDL/LICENSE.txt` and then `emu/third_party/licenses/libchdr/deps/zstd-1.5.7/LICENSE` away for one run
each (renamed with `.away-873`, put back after) and package.py must refuse, naming it. Without a build it checks the
`deps/` rule on a made-up tree (without zstd's kept file, libchdr's licence doesn't stand in for it), and that
package.py's gathering puts zstd's licence in `share/janus/licenses` and, with `emu/third_party/licenses` left out of
`LICENSE_ROOTS` (the control), doesn't. With a build, the gathering must also hold every licence file of the build's
list: package.py asks for them only after the gathering, a step its runs here never reach, so a folder
`LICENSE_ROOTS` lacks shows only there (`emu/third_party/saturn-fullset`, chevoz's copies of this tree, #922).
