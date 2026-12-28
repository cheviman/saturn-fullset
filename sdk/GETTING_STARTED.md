# Getting started

From nothing to a disc of your own running in the emulator and on a Saturn with a SAROO. Everything after the first
disc is in the [guides](README.md).

## What you need

- A 64-bit PC: Windows 10 or 11, a Linux with glibc 2.35 or later (Ubuntu 22.04 and later, Debian 12 and later), or
  macOS 12 or later.
- CMake 3.21 or later and Ninja, only with the 0.1.0 package: later ones have both inside.
- A Saturn BIOS image dumped from your own console. Janus doesn't come with one; the emulator needs it to start a
  disc.
- For the console: a Saturn with a SAROO and its SD card.

## 1. What to install first

With a package after 0.1.0, nothing on Windows and macOS: CMake and Ninja are in its `bin` folder, beside the compilers.
On Ubuntu or Debian, `xz` to unpack it and ALSA's library, which `chevoz`, the emulator's window (step 4), needs to
start; a desktop already has both:

```
sudo apt update
sudo apt install xz-utils libasound2t64
```

On Ubuntu 22.04 and Debian 12 the library's name is `libasound2`. In WSL, `sudo apt install libpulse0` as well for
sound: without it the window runs with no sound.

The package's CMake is the one a terminal finds once its `bin` is on the PATH (step 2). If other projects of yours need
another version, put that line only in the terminals where you work with Janus.

On Windows it has to be the native CMake. Git Bash finds devkitPro's or MSYS2's own before it, and Janus refuses that one by its
name: put the `bin` folder first on the PATH there too, or work from PowerShell.

### With the 0.1.0 package: CMake and Ninja

Windows (PowerShell):

```
winget install Kitware.CMake Ninja-build.Ninja
```

Ubuntu or Debian:

```
sudo apt update
sudo apt install cmake ninja-build
```

`apt update` first: on a system just installed, apt's package lists can be missing ones (on a new WSL Ubuntu 24.04,
`ninja-build` had no installation candidate before it).

macOS, with [Homebrew](https://brew.sh) (its installer asks to install Apple's command line tools as well):

```
brew install cmake ninja
```

On macOS 12, where Homebrew's installer no longer installs, [MacPorts](https://www.macports.org) has both (its
installer for 12 needs Apple's command line tools first, `xcode-select --install`):

```
sudo port install cmake ninja
```

Open a new terminal afterwards, so it finds them. MacPorts's installer puts its folder on the PATH of the account that
ran it, and only that one: on another account of the same Mac, `cmake --version` answers `command not found`. There,
add it once, and read it into the terminal that is open (a window left open doesn't read it by itself):

```
echo 'export PATH="/opt/local/bin:/opt/local/sbin:$PATH"' >> ~/.zprofile
source ~/.zprofile
```

## 2. Janus

Download the package for your platform from the release: `janus-0.1.0-windows-x64.zip`,
`janus-0.1.0-linux-x64.tar.xz` or `janus-0.1.0-macos-universal.tar.xz`. It is one folder with everything in it: the
compilers for the Saturn's SH-2 and 68000, Janus's libraries, the `janus` tool, CMake and Ninja, and the emulator in two programs: the
one it checks discs with, which has no window, and `chevoz`, which shows the disc running in a window.
Unpack it and put its `bin` folder on the PATH.

Windows (PowerShell):

```
mkdir $HOME\janus
tar -xf janus-0.1.0-windows-x64.zip -C $HOME\janus
$env:PATH = "$HOME\janus\janus-0.1.0-windows-x64\bin;$env:PATH"
```

Linux:

```
mkdir -p ~/janus
tar -xJf janus-0.1.0-linux-x64.tar.xz -C ~/janus
export PATH="$HOME/janus/janus-0.1.0-linux-x64/bin:$PATH"
```

macOS (Terminal), one folder for both Apple silicon and Intel Macs:

```
mkdir -p ~/janus
tar -xJf ~/Downloads/janus-0.1.0-macos-universal.tar.xz -C ~/janus
xattr -dr com.apple.quarantine ~/janus/janus-0.1.0-macos-universal
export PATH="$HOME/janus/janus-0.1.0-macos-universal/bin:$PATH"
```

The `xattr` line is for macOS's mark on files a browser downloads: the package's programs aren't signed by an Apple
developer account, and while the mark is on them macOS stops each one the first time it runs, saying it can't check
the developer. The line takes the mark off the unpacked folder once; a package downloaded with `curl` has no mark.

The PATH line lasts as long as the terminal: add it to your profile to keep it (`~/.bashrc` on Linux, `~/.zprofile`
on macOS). `janus --version` answers if it worked.

If the antivirus blocks one of the tools, on Windows (Defender did it to a build of `janus.exe` of ours, by a likeness it
calls `Bearfoos.A!ml`, #1036): the programs aren't signed. Check first that the package is the release's: its SHA-256
(`Get-FileHash <package>`, in PowerShell) must be the one the release's page gives for it. If it is, tell us in an issue,
with the name the antivirus gives and the package's. If it isn't, delete it. Don't turn the antivirus off for it.

## 3. A project and its disc

```
janus new mygame
cd mygame
cmake --preset saturn
cmake --build --preset saturn
```

The disc is `build/saturn/mygame.cue` with its `mygame.iso`. The program is `main.c`, which writes "Hello, world!"
on the screen; `cmake --build --preset saturn` builds it again after every change.

To start from a sprite instead, `--2d` (in packages after 0.1.0) makes the same project with a 2D game's first frame:

```
janus new mygame --2d
```

![janus new --2d's first frame: a mechanical moth on a night sky](docs/img/new-2d.png)

The pad moves the moth. Its picture is `player.png`, four frames of 32x24 dots and 16 colours side by side: draw over
it, build again, and it is in the game. `main.c` is some 70 lines on [libgame2d](janus/libgame2d/game2d.h): it loads
the sprite, reads the pad, draws and ends the frame. Steps 4 and 5 are the same for both.

## 4. In the emulator

Say where your BIOS is, once per project, in a file `emulator.ini` beside `CMakeLists.txt`:

```
[bios]
default = C:/Users/me/bios/saturn-bios.bin
```

(a path relative to the file works too). Then:

```
janus run --window
janus check
```

`janus run --window` opens the disc in chevoz's window, running as on the console, with the keyboard or a gamepad as
the pad, until you close it. It draws with the graphics card: Direct3D 12 or Vulkan on Windows, Vulkan on Linux, Metal
on macOS.

`janus check` runs the disc in the emulator for 1380 frames (23 seconds of the console's time) and compares the
last frame with the one the project expects, `check/expected.png`: it prints `PASS`, or `FAIL` with the frame it got
in `build/check/frame.png` and the differences in `build/check/diff.png`. When you change what the program draws,
look at that frame and `janus check --accept` makes it the expected one. A project of your own with no expected frame
yet runs too, writes the frame and says "no expected frame yet": look at it and `--accept`. `janus run` runs the disc and leaves its
last frame in `build/run/frame.png`, with no window, where a script or a machine with no screen can look at it;
`janus run --gdb 2345` waits for a debugger
([the guide](README.md#installing-and-a-project-of-your-own)).

What the program prints with `printf` goes out through the console's serial port, and `--sci-out` of the headless emulator
writes it to a file. An emulator that has no serial port, Mednafen for one, loses the text and the program goes on.

## 5. On the console, with a SAROO

Copy `build/saturn/mygame.cue` and `build/saturn/mygame.iso` into a folder of their own inside the `ISO` folder of
the SAROO's SD card, for instance `ISO/mygame/`. Give the folder a name whose first characters no other folder there
shares: we have seen SAROO start the first of several folders with the same beginning, whichever one was chosen. Put
the card back, turn the console on and choose the folder in SAROO's menu.

![The project's folder chosen in SAROO's menu](docs/img/saroo-menu.jpg)

![The template's disc on a Model 2 Saturn: "Hello, world!" on blue](docs/img/saroo-hello.jpg)

The template's disc on a Model 2 Saturn through a SAROO, 18-12-2026. The frame is the one `janus check` compares;
the photo was taken through the console's composite output and an RCA-to-HDMI converter, which washes the yellow text
towards white and lightens the dark blue (#658).

## 6. A newer Janus

In packages after 0.1.0, `janus` brings the next ones itself:

```
janus update --check
janus update
```

`--check` says whether there is a newer release and shows what changed in it. `janus update` downloads its package, checks it
against the release's SHA-256, unpacks it beside the one you have and makes it the current one: the libraries, the
compilers, the emulator, the tools and the agent skill together. The first time it names a folder, `janus-current/bin`,
beside the packages: put that one on the PATH in place of the package's own `bin`, and no later update changes the
PATH again. The version you had stays where it was: an update cut at any point leaves it working, and running
`janus update` again finishes.

| command | what |
|---|---|
| `janus rollback` | back to the version before; again, forward |
| `janus versions` | the ones installed, and which is the current one |
| `janus use 0.2.0` | that one, of the installed ones |
| `janus update --version 0.2.0` | that release, newer or older |
| `janus update --from <package>` | from a package already downloaded, on a machine with no network: `janus-release.json`, from the same release, beside it, or its sum with `--sha256` |

To take a version out, delete its folder.

A project stays on the version it was made with, which `janus-version.txt` names (keep it in git): its build,
`janus run` and `janus check` use that one whatever the current one is. To move it:

```
cd mygame
janus migrate --dry-run
janus migrate
cmake --fresh --preset saturn
cmake --build --preset saturn
```

`janus migrate` reads what changed between the two versions, writes the names that only changed name, and lists the rest
with the lines of your program that use it. `janus pin 0.2.0` goes back to a version without touching the sources, and
`janus pin` alone sets up a project just cloned for this computer.

## Where to go next

- [A project of your own](README.md#installing-and-a-project-of-your-own): debugging with gdb, VS Code, more
  libraries (`janus add`), assets and the IP.BIN.
- [A 2D game's logic on the PC](host/README.md), with no emulator, to iterate on it fast.
- [The manual](docs/MANUAL.md): every library with its guide, its samples and its tests, debugging and porting.
- [A release disc](docs/guides/release.md): `janus release` builds the disc, checks it, runs it and leaves the folder to
  give to someone.

## How this page was checked

Each command above was run on 13-12-2026 from the packages, not from this repository, in a session with only the
system's folders, CMake and Ninja on the PATH:

| platform | package | steps 2 to 4 |
| --- | --- | --- |
| Windows 11 Pro (PowerShell 5.1, CMake 4.2.3, Ninja 1.11.1) | windows-x64, built from fdc3c0eb | unpack 66 s, configure 4 s, build 6 s, `janus check` PASS 19 s, `janus run` 17 s |
| Ubuntu 24.04 in WSL (CMake 3.28.3, Ninja 1.11.1) | linux-x64, built on Ubuntu 22.04 from 4a37e6fa | unpack 14 s, configure 1 s, build 5 s, `janus check` PASS 26 s, `janus run` 22 s |
| macOS 12.7.6 on an Intel Mac mini, i5-4308U (zsh, CMake 3.31.12 and Ninja 1.13.2 from MacPorts) | macos-universal, built on that Mac from 21792a9e | unpack 10 s, configure 10 s, build 8 s, `janus check` PASS 12 s, `janus run` 12 s |

`janus run --window` came after those runs (#739): on Windows, from a package built the same day from a work tree,
it opened chevoz's window on Direct3D 12 with the project's frame, and chevoz gave the headless's frame hashes for
1200 frames with the ODE. On Ubuntu 22.04 in WSL, built as the linux-x64 package builds it, chevoz asks for nothing
above GLIBC_2.34 and gave the same hashes; its window was not opened there by a person.

On macOS (16-12-2026, #740) the steps were followed as written, with a home folder of their own (the package in
its `Downloads`), the `xattr` line included. `janus run --window` opened chevoz's window on Metal with "Hello, world!".
That package's compilers are x86_64 only, built on that Mac: the arm64 half of the universal folder is #19's, so an
Apple silicon Mac has not run this page.

### From the package to a sprite (#20)

Steps 2 to 4 with `janus new mygame --2d`, one after the other in one session, with CI's packages of 309924ce
(run 50986302665), on 22-12-2026 (Windows and WSL on a Ryzen 9 5900XT shared with other work, macOS on an Intel Mac
mini, i5-4308U). The PATH was the package's `bin/` and the system's folders, and the CMake and
Ninja that ran were the package's. `janus check`'s PASS is the sprite on the screen.

| platform | unpack | `janus new --2d` | configure | build | `janus check` PASS | in all |
| --- | --- | --- | --- | --- | --- | --- |
| Windows 11 Pro (PowerShell 5.1) | 9 s | 0.6 s | 8 s | 8 s | 11 s | 36 s |
| Ubuntu in WSL | 13 s | 0.01 s | 0.4 s | 4 s | 12 s | 29 s |
| macOS 12.7.6 on Intel | 19 s | under 1 s | 13 s | 12 s | 19 s | 63 s |

On Windows the page said `Expand-Archive`, which took 118 s on a zip of this size (21-12-2026). `tar`, which Windows
10 and 11 have, took 2.4, 4.1, 8.3 and 12.9 s on the same zip and leaves the same files. The download is not in these
times: it is the connection's. The clean machines below, with 0.1.0's packages, took about ten minutes in step 1 to
install CMake and Ninja.

### From a clean machine (#740)

From step 1, on a system with nothing installed but what the page says, the package copied in as its download and a
BIOS beside it, each step timed by the shell's clock:

| date, machine | system | package | step 1 | steps 2 to 4 |
| --- | --- | --- | --- | --- |
| 17-12-2026, Ryzen 9 5900XT, 64 GB, Windows 11 Pro 26300 | Ubuntu 24.04.5 just installed in WSL (`wsl --install Ubuntu-24.04 --name janus-clean`), a user of its own, the distribution's PATH alone (CMake 3.28.3, Ninja 1.11.1 from step 1) | linux-x64, built on Ubuntu 22.04 from da3bd122 (101,833,452 bytes, sha256 `e142e5130e042f210aeb7017c1c313745aea2060120d3091032490786ca0b90e`) | `apt update` 62 s; the install 522 s (43 packages, 78 MB); `libasound2t64` 99 s | unpack 25 s, `janus --version` answers, configure 4 s, build 6 s, `janus check` PASS 40 s, `janus run` 55 s; `janus run --window`: chevoz's window on Vulkan with "Hello, world!" |
| 18-12-2026, the same PC | Windows Sandbox: Windows 11 Enterprise 26100, 4 GB, a fresh user, PowerShell 5.1, the package and the BIOS in a mapped folder | windows-x64: b39f36f6's package with the zip dates of ff5218d9 (#886) (193,121,683 bytes, sha256 `93026f3d695cf56973e63838a7e307c2cb6ab5ab73ea64a03e4b3cb194ffb065`) | no winget in the Sandbox: CMake 4.2.3's `.msi` downloaded 405 s and installed 160 s, Ninja 1.13.2's zip 5 s | unpack 92 s, `janus --version` answers, configure 2 s, build 4 s, `janus check` PASS 10 s, `janus run` 9 s; `janus run --window`: see below |

What the page lacked there and says now: `apt update` before the install (without it `ninja-build` had no
installation candidate), and ALSA's library for the window (without it chevoz stopped at once, `SDL_Init: Failed
loading libasound.so.2`; with it, the window ran and said it had no audio device, and with `libpulse0` too it no
longer said so; the sound itself was not listened to).

On Windows the Sandbox found two things the earlier rows had missed:
- The first package's build failed. The zip held the commit's UTC time as local time, so west of UTC its files came
  out in the future and CMake re-ran until ninja gave up. The row is from the package that fixed it (#886).
- chevoz's window opened black and closed. The Sandbox's GPU is the host's RTX 3090, paravirtualized, and it lost
  the Direct3D 12 device before the first frame (DXGI_ERROR_DEVICE_HUNG). chevoz then crashed inside SDL instead of
  saying so (#887), and janus called the crash "did not start" (#888).
- The same chevoz on Direct3D 12's software adapter (WARP) booted the disc in the Sandbox. On the host it ran on
  both the RTX 3090 and WARP.
- Why the Sandbox's adapter loses the device is not known.

Not run for this page: macOS from a clean machine, step 1 included (CMake and Ninja were already installed on that
Mac), and step 5 (no console at hand): the SAROO step and its photo are #474's to do.
