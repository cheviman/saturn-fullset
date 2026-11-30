GAME2D:= game2d

GAME2D_CFLAGS_shared:= -I$(JANUS_INSTALL_ROOT)/$(JANUS_ARCH_SH_PREFIX)/include/game2d

GAME2D_CFLAGS:= $(GAME2D_CFLAGS_shared)
GAME2D_CXXFLAGS:= $(GAME2D_CFLAGS_shared)

# libgame2d stands on liblayer2d, so it goes first.
GAME2D_LDFLAGS:= -lgame2d -llayer2d
