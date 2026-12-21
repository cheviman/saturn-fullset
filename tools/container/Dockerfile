# Name:         Dockerfile
# Description:  The build container (#30): the SDK's Linux package on Ubuntu 24.04 with what getting started asks a
#               user to install beside it, CMake and Ninja. A project in it builds as it does outside.
# Version:      0.1.0
# Created:      21-12-2026
# Modified:     21-12-2026
# Author:       Sebastian Toyos
#
# The context is a folder with one Linux package in it (tools/container/README.md):
#
#   docker build -t janus -f tools/container/Dockerfile <folder with janus-<version>-linux-x64.tar.xz>

# Unpacked in a stage of its own: renaming the folder in the image itself would keep both copies in its layers.
FROM ubuntu:24.04 AS package
ADD janus-*-linux-x64.tar.xz /unpacked/
RUN mv /unpacked/janus-*-linux-x64 /janus

FROM ubuntu:24.04
# libstdc++6 and libncursesw6 are sh2eb-elf-gdb's; git and the certificates are for a project's own repository.
RUN apt-get update \
	&& apt-get install -y --no-install-recommends ca-certificates cmake git libncursesw6 libstdc++6 ninja-build \
	&& rm -rf /var/lib/apt/lists/*
COPY --from=package /janus /opt/janus
# A program of the package whose library the image lacks stops the build here, not a user's. ldd says "not a dynamic
# executable" of the scripts, which is no error.
RUN found=$(find /opt/janus -type f -perm -u+x -exec ldd {} + 2>/dev/null | grep "not found" | sort -u); \
	if [ -n "$found" ]; then echo "$found"; exit 1; fi

# What a CMakeUserPresets.json says on a user's machine: any project configures here with cmake -S . -B <build>.
ENV PATH=/opt/janus/bin:$PATH \
	CMAKE_TOOLCHAIN_FILE=/opt/janus/share/janus/cmake/sh2eb-elf.cmake \
	CMAKE_GENERATOR=Ninja \
	CMAKE_BUILD_TYPE=Release
WORKDIR /work
CMD ["bash"]
