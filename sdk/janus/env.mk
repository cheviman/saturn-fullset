MAIN_TARGET= janus

ifneq (1,$(words [$(shell pwd)]))
  $(error Current directory ($(shell pwd)) contains spaces)
endif

ifeq ($(strip $(JANUS_INSTALL_ROOT)),)
  $(error Undefined JANUS_INSTALL_ROOT (install root directory))
endif
ifneq (1,$(words [$(strip $(JANUS_INSTALL_ROOT))]))
	$(error JANUS_INSTALL_ROOT (install root directory) contains spaces)
endif
ifneq ($(shell test -e "$(JANUS_INSTALL_ROOT)"; printf "$${?}"),0)
  $(error Path JANUS_INSTALL_ROOT (install root directory) does not exist)
endif
ifneq ($(shell test -d "$(JANUS_INSTALL_ROOT)" && printf "$${?}"),0)
  $(error Path JANUS_INSTALL_ROOT (install root directory) is not a directory)
endif

ifeq ($(strip $(JANUS_ARCH_SH_PREFIX)),)
  $(error Undefined JANUS_ARCH_SH_PREFIX (tool-chain prefix))
endif
ifneq (1,$(words [$(strip $(JANUS_ARCH_SH_PREFIX))]))
  $(error JANUS_ARCH_SH_PREFIX (tool-chain prefix) contains spaces)
endif

ifneq (1,$(words [$(strip $(JANUS_PROG_SH_PREFIX))]))
  $(error JANUS_PROG_SH_PREFIX (tool-chain program prefix) contains spaces)
endif

ifeq ($(strip $(JANUS_BUILD_ROOT)),)
  $(error Undefined JANUS_BUILD_ROOT (build root directory))
endif
ifneq (1,$(words [$(strip $(JANUS_BUILD_ROOT))]))
  $(error JANUS_BUILD_ROOT (build root directory) contains spaces)
endif
ifneq ($(shell test -e "$(JANUS_BUILD_ROOT)"; printf "$${?}"),0)
  $(error Path JANUS_BUILD_ROOT (build root directory) does not exist)
endif
ifneq ($(shell test -d "$(JANUS_BUILD_ROOT)"; printf "$${?}"),0)
  $(error Path JANUS_BUILD_ROOT (build root directory) is not a directory)
endif

ifeq ($(strip $(JANUS_BUILD)),)
  $(error Undefined JANUS_BUILD (build directory))
endif
ifneq (1,$(words [$(strip $(JANUS_BUILD))]))
  $(error JANUS_BUILD (build directory) contains spaces)
endif

ifneq (1,$(words [$(strip $(JANUS_OPTION_MALLOC_IMPL))]))
  $(error JANUS_OPTION_MALLOC_IMPL (malloc implementation) contains spaces)
endif
ifneq ($(JANUS_OPTION_MALLOC_IMPL),$(filter $(JANUS_OPTION_MALLOC_IMPL),tlsf))
  $(error Invalid value for JANUS_OPTION_MALLOC_IMPL (malloc implementation))
endif

ifeq ($(OS),Windows_NT)
EXE_EXT:= .exe
endif

# Installation location; by default, this is the same path that contains the
# tool-chain, but it can be set to another path instead.
JANUS_PREFIX?= $(JANUS_INSTALL_ROOT)
ifeq ($(strip $(JANUS_PREFIX)),)
JANUS_PREFIX:= $(JANUS_INSTALL_ROOT)
endif

JANUS_PROG_SH_PREFIX?= $(JANUS_ARCH_SH_PREFIX)
ifeq ($(strip $(JANUS_PROG_SH_PREFIX)),)
JANUS_PROG_SH_PREFIX:= $(JANUS_ARCH_SH_PREFIX)
endif

SH_AS:=      $(JANUS_INSTALL_ROOT)/bin/$(JANUS_PROG_SH_PREFIX)-as$(EXE_EXT)
SH_AR:=      $(JANUS_INSTALL_ROOT)/bin/$(JANUS_PROG_SH_PREFIX)-gcc-ar$(EXE_EXT)
SH_CC:=      $(JANUS_INSTALL_ROOT)/bin/$(JANUS_PROG_SH_PREFIX)-gcc$(EXE_EXT)
SH_CXX:=     $(JANUS_INSTALL_ROOT)/bin/$(JANUS_PROG_SH_PREFIX)-g++$(EXE_EXT)
SH_LD:=      $(JANUS_INSTALL_ROOT)/bin/$(JANUS_PROG_SH_PREFIX)-gcc$(EXE_EXT)
SH_NM:=      $(JANUS_INSTALL_ROOT)/bin/$(JANUS_PROG_SH_PREFIX)-gcc-nm$(EXE_EXT)
SH_OBJCOPY:= $(JANUS_INSTALL_ROOT)/bin/$(JANUS_PROG_SH_PREFIX)-objcopy$(EXE_EXT)
SH_OBJDUMP:= $(JANUS_INSTALL_ROOT)/bin/$(JANUS_PROG_SH_PREFIX)-objdump$(EXE_EXT)

# No -ffreestanding and -D_DEFAULT_SOURCE: the C library is picolibc's, and janus_flags.cmake says why (#48).
SH_CFLAGS_shared:= \
	-D_DEFAULT_SOURCE \
	-flto \
	-ffat-lto-objects \
	-ffunction-sections \
	-fdata-sections \
	-Wall \
	-Wduplicated-branches \
	-Wduplicated-cond \
	-Wextra \
	-Winit-self \
	-Wmissing-include-dirs \
	-Wno-format \
	-Wnull-dereference \
	-Wshadow \
	-Wunused \
	-fdelete-null-pointer-checks \
	-fmerge-all-constants \
	-fstrict-aliasing \
	-pedantic \
	-s

ifeq ($(strip $(JANUS_OPTION_MALLOC_IMPL)),tlsf)
SH_CFLAGS_shared += \
	-DMALLOC_IMPL_TLSF
endif

SH_CFLAGS:= \
	-std=c11 \
	-Wbad-function-cast \
	-Wfatal-errors \
	$(SH_CFLAGS_shared)

SH_CXXFLAGS_shared:= \
	$(SH_CFLAGS_shared)

# -Wfatal-errors was removed for C++ as it prevented the compiler from giving
#  more (better) diagnostics
SH_CXXFLAGS:= \
	-std=c++17 \
	-fno-exceptions \
	-fno-rtti \
	-fno-unwind-tables \
	-fno-asynchronous-unwind-tables \
	-fno-threadsafe-statics \
	-fno-use-cxa-atexit \
	$(SH_CXXFLAGS_shared)

SH_CFLAGS_shared_release:= -O2 -g -fomit-frame-pointer -fno-unwind-tables -fno-asynchronous-unwind-tables
SH_CFLAGS_shared_debug:= -Og -g -DDEBUG

# The threshold of libjanus's own log lines (#26, kernel/sys/log.h), LIBJANUS_LOG_LEVEL's defaults in libjanus.cmake
SH_CFLAGS_shared_release+= -DJANUS_LOG_LEVEL=LOG_LEVEL_WARN
SH_CFLAGS_shared_debug+= -DJANUS_LOG_LEVEL=LOG_LEVEL_DEBUG

ifeq ($(strip $(DEBUG_RELEASE)),1)
  SH_CFLAGS_shared_release+= -DDEBUG
else
  # picolibc's assert.h asserts unless NDEBUG (#48)
  SH_CFLAGS_shared_release+= -DNDEBUG
endif

SH_CFLAGS_release:= $(SH_CFLAGS_shared_release) $(SH_CFLAGS)
SH_CXXFLAGS_release:= $(SH_CFLAGS_shared_release) $(SH_CXXFLAGS)

SH_CFLAGS_debug:= $(SH_CFLAGS_shared_debug) $(SH_CFLAGS)
SH_CXXFLAGS_debug:= $(SH_CFLAGS_shared_debug) $(SH_CXXFLAGS)

# These include directories are strictly from libjanus, and are meant to be
# shared amongst the other libraries
SHARED_INCLUDE_DIRS:= \
	$(abspath .) \
	../lib$(MAIN_TARGET)/ \
	../lib$(MAIN_TARGET)/bup \
  ../lib$(MAIN_TARGET)/ip \
	../lib$(MAIN_TARGET)/libc/libc \
	../lib$(MAIN_TARGET)/kernel \
	../lib$(MAIN_TARGET)/kernel/dbgio \
	../lib$(MAIN_TARGET)/kernel/input \
	../lib$(MAIN_TARGET)/kernel/watch \
	../lib$(MAIN_TARGET)/gamemath \
	../lib$(MAIN_TARGET)/scu \
	../lib$(MAIN_TARGET)/scu/bus/a/cs0/arp \
	../lib$(MAIN_TARGET)/scu/bus/a/cs0/dram-cart \
	../lib$(MAIN_TARGET)/scu/bus/a/cs0/flash \
	../lib$(MAIN_TARGET)/scu/bus/a/cs0/usb-cart \
	../lib$(MAIN_TARGET)/scu/bus/a/cs2/cd-block \
	../lib$(MAIN_TARGET)/scu/bus/a/cs2/saroo \
	../lib$(MAIN_TARGET)/scu/bus/b/scsp \
	../lib$(MAIN_TARGET)/scu/bus/b/vdp \
	../lib$(MAIN_TARGET)/scu/bus/cpu \
	../lib$(MAIN_TARGET)/scu/bus/cpu/smpc

# $1 -> Build type (release, debug)
# $2 -> $<
define macro-sh-generate-cdb-rule
generate-cdb::
	$(ECHO)printf -- "C\n" >&2
	$(ECHO)printf -- "/usr/bin/gcc$(EXE_EXT)\n" >&2
	$(ECHO)printf -- "$(abspath $(2))\n" >&2
	$(ECHO)printf -- "-D__INTELLISENSE__ $(SH_CFLAGS_$1) $(foreach dir,$(SHARED_INCLUDE_DIRS),-I$(abspath $(dir))) --include="$(THIS_ROOT)/lib$(MAIN_TARGET)/intellisense.h" -c $(abspath $(2))\n" >&2
endef

# $1 -> Build type (release, debug)
# $2 -> $<
define macro-sh-c++-generate-cdb-rule
generate-cdb::
	$(ECHO)printf -- "C++\n" >&2
	$(ECHO)printf -- "/usr/bin/g++$(EXE_EXT)\n" >&2
	$(ECHO)printf -- "$(abspath $(2))\n" >&2
	$(ECHO)printf -- "-D__INTELLISENSE__ $(SH_CXXFLAGS_$1) $(foreach dir,$(SHARED_INCLUDE_DIRS),-I$(abspath $(dir))) --include="$(THIS_ROOT)/lib$(MAIN_TARGET)/intellisense.h" -c $(abspath $(2))\n" >&2
endef

# $1 -> Build type (release, debug)
define macro-sh-build-object
	@printf -- "$(V_BEGIN_YELLOW)$(shell v="$@"; printf -- "$${v#$(JANUS_BUILD_ROOT)/}")$(V_END)\n"
	$(ECHO)mkdir -p $(@D)
	$(ECHO)$(SH_CC) -MT $(@) -MF $(JANUS_BUILD_ROOT)/$(SUB_BUILD)/$1/$*.d -MD $(SH_CFLAGS_$1) \
		$(foreach dir,$(SHARED_INCLUDE_DIRS),-I$(abspath $(dir))) \
		-c -o $@ $(abspath $(<))
endef

# $1 -> Build type (release, debug)
define macro-sh-build-c++-object
	@printf -- "$(V_BEGIN_YELLOW)$(shell v="$@"; printf -- "$${v#$(JANUS_BUILD_ROOT)/}")$(V_END)\n"
	$(ECHO)mkdir -p $(@D)
	$(ECHO)$(SH_CXX) -MT $(@) -MF $(JANUS_BUILD_ROOT)/$(SUB_BUILD)/$1/$*.d -MD $(SH_CXXFLAGS_$1) \
		$(foreach dir,$(SHARED_INCLUDE_DIRS),-I$(abspath $(dir))) \
		-o $@ -c $(abspath $(<))
endef

# No arguments
define macro-sh-build-library
	@printf -- "$(V_BEGIN_YELLOW)$(shell v="$@"; printf -- "$${v#$(JANUS_BUILD_ROOT)/}")$(V_END)\n"
	$(ECHO)$(SH_AR) rcs $@ $^
endef

# $1 ->
# $2 ->
# $3 ->
# $4 ->
# $5 ->
define macro-generate-install-file-rule
$(JANUS_PREFIX)/$3/$2: $1
	@printf -- "$(V_BEGIN_BLUE)$2$(V_END)\n"
	@mkdir -p $$(@D)
	$(ECHO)$(INSTALL) -m $5 $$< $$@

install-$4: $4 $(JANUS_PREFIX)/$3/$2
endef

# $1 ->
# $2 ->
# $3 ->
# $4 ->
define macro-sh-generate-install-header-rule
$(JANUS_PREFIX)/$(JANUS_ARCH_SH_PREFIX)/include/$3/$2: $1/$2
	$(ECHO)[ -z "$(SILENT)" ] && set -x; \
	mkdir -p "$$(@D)"; \
	path=$$$$(cd "$$(@D)"; pwd); \
	printf -- "$(V_BEGIN_BLUE)$$$${path#$$(JANUS_PREFIX)/$(JANUS_ARCH_SH_PREFIX)/}/$$(@F)$(V_END)\n";
	$(ECHO)$(INSTALL) -m 444 $$< $$@

install-$4: $4 $(JANUS_PREFIX)/$(JANUS_ARCH_SH_PREFIX)/include/$3/$2
endef

# $1 ->
# $2 ->
#
# $3 ->
define macro-sh-generate-install-lib-rule
$(JANUS_PREFIX)/$(JANUS_ARCH_SH_PREFIX)/lib/$2: $1
	@printf -- "$(V_BEGIN_BLUE)lib/$2$(V_END)\n"
	$(ECHO)mkdir -p "$$(@D)"
	$(ECHO)$(INSTALL) -m 444 $$< $$@

install-$3: $3 $(JANUS_PREFIX)/$(JANUS_ARCH_SH_PREFIX)/lib/$2
endef

M68K_AS:=      $(JANUS_INSTALL_ROOT)/bin/$(JANUS_ARCH_M68K_PREFIX)-as$(EXE_EXT)
M68K_AR:=      $(JANUS_INSTALL_ROOT)/bin/$(JANUS_ARCH_M68K_PREFIX)-ar$(EXE_EXT)
M68K_CC:=      $(JANUS_INSTALL_ROOT)/bin/$(JANUS_ARCH_M68K_PREFIX)-gcc$(EXE_EXT)
M68K_CXX:=     $(JANUS_INSTALL_ROOT)/bin/$(JANUS_ARCH_M68K_PREFIX)-g++$(EXE_EXT)
M68K_LD:=      $(JANUS_INSTALL_ROOT)/bin/$(JANUS_ARCH_M68K_PREFIX)-gcc$(EXE_EXT)
M68K_NM:=      $(JANUS_INSTALL_ROOT)/bin/$(JANUS_ARCH_M68K_PREFIX)-nm$(EXE_EXT)
M68K_OBJCOPY:= $(JANUS_INSTALL_ROOT)/bin/$(JANUS_ARCH_M68K_PREFIX)-objcopy$(EXE_EXT)
M68K_OBJDUMP:= $(JANUS_INSTALL_ROOT)/bin/$(JANUS_ARCH_M68K_PREFIX)-objdump$(EXE_EXT)

FIND:= find$(EXE_EXT)
INSTALL:= install$(EXE_EXT)
SED:= sed$(EXE_EXT)
STRIP?= strip$(EXE_EXT)

V_BEGIN_BLACK= [1;30m
V_BEGIN_RED= [1;31m
V_BEGIN_GREEN= [1;32m
V_BEGIN_YELLOW= [1;33m
V_BEGIN_BLUE= [1;34m
V_BEGIN_MAGENTA= [1;35m
V_BEGIN_CYAN= [1;36m
V_BEGIN_WHITE= [1;37m
V_END= [m

ifeq ($(strip $(SILENT)),)
  ECHO=
else
  ECHO=@
endif
export ECHO

ifneq ($(strip $(NOCOLOR)),)
  V_BEGIN_BLACK=
  V_BEGIN_RED=
  V_BEGIN_GREEN=
  V_BEGIN_YELLOW=
  V_BEGIN_BLUE=
  V_BEGIN_MAGENTA=
  V_BEGIN_CYAN=
  V_BEGIN_WHITE=
  V_END=
endif
