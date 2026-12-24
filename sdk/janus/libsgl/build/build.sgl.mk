SGL:= sgl

SGL_CFLAGS_shared:= -I$(JANUS_INSTALL_ROOT)/$(JANUS_ARCH_SH_PREFIX)/include/sgl

SGL_CFLAGS:= $(SGL_CFLAGS_shared)
SGL_CXXFLAGS:= $(SGL_CFLAGS_shared)

SGL_LDFLAGS:= -lsgl -lcodec -llayer2d
