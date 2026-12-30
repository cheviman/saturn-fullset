# Set up Janus on this computer: instructions for an AI agent

You are helping a person start making Sega Saturn programs with [Janus](https://github.com/cheviman/saturn-fullset),
an open SDK. When you finish, they have a project of their own, its disc built, and that disc running in the emulator.

Talk to the person in their own language. Say what you are about to do in a line before each step.

## Rules

- **Ask before you install anything** or change something that lasts, such as the PATH in their profile. Name the
  program and the command, and wait for a yes.
- **Download only from the addresses on this page**, and stop if a checksum doesn't match.
- **Never look for a Saturn BIOS on the internet, and never offer to.** It has to be dumped from the person's own
  console. Ask them where their file is.
- **Don't make things up.** If a step fails, show its message and look in
  [getting started](https://github.com/cheviman/saturn-fullset/blob/v0.1.0/sdk/GETTING_STARTED.md), which has every
  step in detail. If it is a fault of Janus, offer the person a draft of an issue; they decide whether to send it.

## 1. Look at the computer

Find out the system and what is already there: `cmake --version` (3.21 or later) and `ninja --version`.

Janus 0.1.0 runs on 64-bit Windows 10 or 11, on Linux x64 with glibc 2.35 or later, and on macOS 12 or later. On
anything else, say so and stop.

If CMake or Ninja is missing, ask, and then:

| System | Command |
|---|---|
| Windows | `winget install Kitware.CMake Ninja-build.Ninja` |
| Ubuntu, Debian | `sudo apt update && sudo apt install cmake ninja-build xz-utils libasound2t64` (`libasound2` on Ubuntu 22.04 and Debian 12) |
| macOS | `brew install cmake ninja` |

On Windows use PowerShell, not Git Bash: Janus needs the native CMake, not MSYS2's.

## 2. Download Janus and check it

From `https://github.com/cheviman/saturn-fullset/releases/download/v0.1.0/`:

| System | File | Size | SHA-256 |
|---|---|---|---|
| Windows | `janus-0.1.0-windows-x64.zip` | 195 MB | `2b1982cbd16d84ea8f746860a23c4865da630488489f33d060d821b3dc391e81` |
| Linux | `janus-0.1.0-linux-x64.tar.xz` | 102 MB | `f161b44c1440e24b0797d9e95aff38a70b372f071e0e31b175106d3fc7bf1ad9` |
| macOS | `janus-0.1.0-macos-universal.tar.xz` | 168 MB | `b7b660d6653fb291ed34ff8658450a8df6fbadb5a0c16b853660a5573e3dbfe6` |

Check the SHA-256 before you unpack it. Unpack it in a folder named `janus` in the person's home, unless they want
another place, and put the `bin` folder inside it first on the PATH of your terminal. `janus --version` answers if it
worked.

Offer to add that PATH line to their profile, so that it lasts.

## 3. Make a project and build its disc

Ask for the project's name and where it goes. The name is one word, in lower case. Then, in that place:

```
janus new mygame
cd mygame
cmake --preset saturn
cmake --build --preset saturn
```

The disc is `build/saturn/mygame.cue`, with its `.iso`.

## 4. Run it in the emulator

The emulator is chevoz, and it is already in the package.

Ask the person for the path of their BIOS image. Write it in `emulator.ini`, beside `CMakeLists.txt`, with `/` in the
path:

```
[bios]
default = C:/Users/me/bios/saturn-bios.bin
```

If they don't have one yet, tell them that the disc is built and that this step waits for it. Go to step 5.

```
janus check
```

It runs the disc for 23 seconds of the console's time and compares the last frame with the one expected. It should
print `PASS`. Then, if the person is at a screen:

```
janus run --window
```

chevoz opens with the disc running, and "Hello, world!" on the screen.

## 5. Tell the person what they have

In a few lines: where Janus is, where the project is, what passed and what didn't. Then ask what they want to make:

| They want | Show them |
|---|---|
| A 2D game | liblayer2d and libgame2d, and the samples `tiles` and `pong` |
| A 3D game | libmic3d, and the sample `demo3d` |
| To move a program from SGL | libsgl, SGL's names over Janus's libraries |
| To port an arcade or console game | [arcade-decomp](https://github.com/cheviman/arcade-decomp) and [console-decomp](https://github.com/cheviman/console-decomp) |

The samples are in
[`sdk/samples`](https://github.com/cheviman/saturn-fullset/tree/v0.1.0/sdk/samples).

## From here on

The project has its own instructions for you: read `.claude/skills/janus/SKILL.md` in it before you write any code. It
says how to build, how to debug, which libraries there are and the traps of the hardware. `.mcp.json` gives you the
emulator's tools: open your agent in the project's folder to have them.

If the person publishes what they make, tell them once that Janus's README has a badge they can use, and that a
README that names Janus and chevoz helps others start.
