# The build container

An image with the whole SDK (#30): Ubuntu 24.04, CMake, Ninja, git and the SDK's Linux package in `/opt/janus`, which
holds the toolchains, Janus, the host tools and the emulators. A project builds in it as it does outside: the discs
are the same, byte for byte. It builds and it doesn't play: `janus run` needs a BIOS and a screen.

## Making the image

It isn't published: it is made from a release's Linux package. Put `janus-<version>-linux-x64.tar.xz`
([releases](https://github.com/cheviman/saturn-fullset/releases)) alone in a folder, and from a checkout of this
repository:

```
docker build -t janus -f tools/container/Dockerfile <that folder>
```

The build stops if a program of the package asks for a library the image doesn't have.

## Building a project in it

From the project's folder, on Linux or macOS:

```
docker run --rm --user "$(id -u):$(id -g)" -v "$PWD:/work" janus sh -c "cmake -S . -B build/container && cmake --build build/container"
```

In PowerShell:

```
docker run --rm -v "${PWD}:/work" janus sh -c "cmake -S . -B build/container && cmake --build build/container"
```

- The image's environment names its Janus (`CMAKE_TOOLCHAIN_FILE`), Ninja and Release, so a project needs no preset.
  `cmake --preset saturn` is for the machine that ran `janus new`: `CMakeUserPresets.json` holds that machine's paths.
  A project made by `janus new` in the container has the container's, and there the preset works.
- Give the container a build folder of its own: CMake refuses one configured under another path.
- `--user` leaves the files yours on Linux; without it they are root's.
- The `.iso` carries the time of the build. For two builds of one source to give the same one, set the same
  `SOURCE_DATE_EPOCH` in both (`-e SOURCE_DATE_EPOCH=...`, #336).

As a dev container (VS Code, GitHub Codespaces), the project's `.devcontainer/devcontainer.json` is:

```json
{ "image": "janus" }
```

## Its check

The package's workflow (`.github/workflows/package.yml`, by hand or on a tag) builds every sample of `sdk/samples` from
the package on each platform's own runner, then makes the image and builds them in it, with no network and the checkout
read-only, and compares every file of every disc, the `.iso` and the `.cue`. The same by hand:

```
python3 tools/container/samples.py native <package> --out build/native --hashes native.txt
python3 tools/container/samples.py container janus --out build/container --hashes container.txt
python3 tools/container/samples.py compare container.txt native.txt
```

A sample that called a program the image lacks would fail there: that is how two of libyaul's examples failed in
libyaul's own image ([libyaul-examples#8](https://github.com/yaul-org/libyaul-examples/issues/8)).
