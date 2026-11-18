# tools

The programs the SDK's build runs on the PC. They are plain C11 with no dependencies, so they build
the same on Windows, Linux and macOS, and the build of a game needs no shell.

| tool | what | replaces |
|---|---|---|
| `satdisc iso <cd-dir> <IP.BIN> <out-dir> <name>` | the disc image (ISO 9660 level 1, IP.BIN in the system area) | libyaul's `make-iso` (a shell script around xorriso) |
| `satdisc cue <audio-dir> <image.iso>` | the cue sheet: the data track, then the audio tracks | libyaul's `make-cue` (a shell script) |

`SOURCE_DATE_EPOCH` fixes the image's dates, so two builds of the same game give the same image.

## Building

```
cmake -S tools -B build/tools
cmake --build build/tools --config Release
```

The SDK finds them through `SATURN_HOST_TOOLS` (a CMake variable or an environment variable).
