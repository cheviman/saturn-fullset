NET:= net

# -I and not -idirafter: <arpa/inet.h> is picolibc's too, which has the byte orders alone.
NET_CFLAGS_shared:= -I$(JANUS_INSTALL_ROOT)/$(JANUS_ARCH_SH_PREFIX)/include/net

NET_CFLAGS:= $(NET_CFLAGS_shared)
NET_CXXFLAGS:= $(NET_CFLAGS_shared)

NET_LDFLAGS:= -lnet
