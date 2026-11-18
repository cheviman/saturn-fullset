# Janus

The SDK. Its codename is Janus; why, in [`../docs/decisions.md`](../docs/decisions.md). For now it
is the base everything else stands on: libjanus (libyaul renamed) built with CMake, the disc build,
and the first sample checked in an emulator. The middle layer, the SGL face and the high-level API
come on top of this (the SDK milestone's issues).

| folder | what |
|---|---|
| `janus/` | the library: libyaul renamed by `rebrand.py`, the base, not redone ([`janus/README.md`](janus/README.md)) |
| `libyaul/` | libyaul, a submodule pinned to one commit, kept for the IP.BIN's codes and as the tests' reference |
| `toolchain/` | how the sh2eb-elf GCC is built, with `janus-build-scripts` (libyaul-build-scripts renamed) |
| `cmake/` | the toolchain file, libjanus's build in CMake, and `saturn_add_disc` |
| `samples/` | the samples, each one with the `expected.json` its frame is checked against |
| `tests/` | the checks: `frame.mjs` boots a disc in htmlsaturn's headless and checks its frame |

## From nothing to a disc

1. The toolchain: [`toolchain/README.md`](toolchain/README.md).
2. The submodule with the IP.BIN's codes: `git submodule update --init sdk/libyaul`.
3. The host tools and the SDK, the same commands on every platform, no shell:

   ```
   cmake -S tools -B build/tools
   cmake --build build/tools --config Release
   cmake -S sdk -B build/sdk -G Ninja --toolchain cmake/sh2eb-elf.cmake -DSATURN_HOST_TOOLS=build/tools
   cmake --build build/sdk
   ```

   The disc is `build/sdk/samples/hello/hello.cue`.

4. The check, with [htmlsaturn](https://github.com/cheviman/htmlsaturn) and its BIOS:

   ```
   node sdk/tests/frame.mjs <path to htmlsaturn> build/sdk/samples/hello/hello.cue sdk/samples/hello/expected.json
   ```

## A program of your own

```cmake
saturn_add_disc(mygame
	SOURCES main.c
	IP_TITLE "MY GAME"
)
```

A program includes `<janus.h>`. `saturn_add_disc` does what libjanus's make files do: it compiles
with libjanus's flags and specs, links with its crt0 and linker script, makes the IP.BIN from its
`ip.sx`, and writes the `.iso` and `.cue`. Its other arguments (`IP_VERSION`, `IP_AREAS`,
`FILES`...) are in [`cmake/saturn.cmake`](cmake/saturn.cmake).

## The IP.BIN

libjanus's `ip.sx` pulls in the binaries the BIOS checks byte for byte when it boots a disc: the
security code and the area codes. They come from the libyaul submodule as they are
(`LIBYAUL_IP_DIR`): this repository never copies them, and the implementation side of the clean
room ([`../docs/cleanroom.md`](../docs/cleanroom.md)) never opens them.

## Credits

Janus starts from [libyaul](https://github.com/yaul-org/libyaul), by Israel Jacquez and its
contributors, under the MIT license, and its toolchain from
[libyaul-build-scripts](https://github.com/yaul-org/libyaul-build-scripts).
