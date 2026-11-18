# Janus

The SDK, on top of libyaul. Its codename is Janus; why, in
[`../docs/decisions.md`](../docs/decisions.md). For now it is the base everything else stands on: libyaul built with
CMake, the disc build, and the first sample checked in an emulator. The middle layer, the SGL face
and the high-level API come on top of this (the SDK milestone's issues).

| folder | what |
|---|---|
| `libyaul/` | libyaul, a submodule pinned to one commit: the base, not redone |
| `toolchain/` | how the sh2eb-elf GCC is built, with libyaul's own crosstool-ng configuration |
| `cmake/` | the toolchain file, libyaul's build in CMake, and `saturn_add_disc` |
| `samples/` | the samples, each one with the `expected.json` its frame is checked against |
| `tests/` | the checks: `frame.mjs` boots a disc in htmlsaturn's headless and checks its frame |

## From nothing to a disc

1. The toolchain: [`toolchain/README.md`](toolchain/README.md).
2. The submodules: `git submodule update --init sdk/libyaul`.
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

`saturn_add_disc` does what libyaul's make files do: it compiles with libyaul's flags and specs,
links with its crt0 and linker script, makes the IP.BIN from libyaul's `ip.sx`, and writes the
`.iso` and `.cue`. Its other arguments (`IP_VERSION`, `IP_AREAS`, `FILES`...) are in
[`cmake/saturn.cmake`](cmake/saturn.cmake).

## The IP.BIN

libyaul's `ip.sx` pulls in the binaries the BIOS checks byte for byte when it boots a disc: the
security code and the area codes. They come from libyaul as they are: this repository never copies
them, and the implementation side of the clean room ([`../docs/cleanroom.md`](../docs/cleanroom.md))
never opens them.
