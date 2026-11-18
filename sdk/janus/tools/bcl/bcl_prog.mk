include ../../env.mk

PROGRAM:= $(TARGET)$(EXE_EXT)

SUB_BUILD:=$(JANUS_BUILD)/tools/bcl/$(TARGET)

CFLAGS:= -O2 \
	-s \
	-Wall \
	-Wextra \
	-Wuninitialized \
	-Winit-self \
	-Wuninitialized \
	-Wshadow \
	-Wno-unused \
	-Wno-parentheses \
	-Wno-sign-compare

LDFLAGS?= -lm

INCLUDES:=

OBJS:= $(addprefix $(JANUS_BUILD_ROOT)/$(SUB_BUILD)/,$(SRCS:.c=.o))
DEPS:= $(addprefix $(JANUS_BUILD_ROOT)/$(SUB_BUILD)/,$(SRCS:.c=.d))

.PHONY: all clean distclean install

all: $(JANUS_BUILD_ROOT)/$(SUB_BUILD)/$(PROGRAM)

$(JANUS_BUILD_ROOT)/$(SUB_BUILD)/$(PROGRAM): $(JANUS_BUILD_ROOT)/$(SUB_BUILD) $(OBJS)
	@printf -- "$(V_BEGIN_YELLOW)$(shell v="$@"; printf -- "$${v#$(JANUS_BUILD_ROOT)/}")$(V_END)\n"
	$(ECHO)$(CC) -o $@ $(OBJS) $(LDFLAGS)
	$(ECHO)$(STRIP) -s $@

$(JANUS_BUILD_ROOT)/$(SUB_BUILD):
	$(ECHO)mkdir -p $@

$(JANUS_BUILD_ROOT)/$(SUB_BUILD)/%.o: %.c
	@printf -- "$(V_BEGIN_YELLOW)$(shell v="$@"; printf -- "$${v#$(JANUS_BUILD_ROOT)/}")$(V_END)\n"
	$(ECHO)mkdir -p $(@D)
	$(ECHO)$(CC) -Wp,-MMD,$(JANUS_BUILD_ROOT)/$(SUB_BUILD)/$*.d $(CFLAGS) \
		$(foreach DIR,$(INCLUDES),-I$(DIR)) \
		-c -o $@ $<
	$(ECHO)$(SED) -i -e '1s/^\(.*\)$$/$(subst /,\/,$(dir $@))\1/' $(JANUS_BUILD_ROOT)/$(SUB_BUILD)/$*.d

clean:
	$(ECHO)$(RM) $(OBJS) $(DEPS) $(JANUS_BUILD_ROOT)/$(SUB_BUILD)/$(PROGRAM)

distclean: clean

install: $(JANUS_BUILD_ROOT)/$(SUB_BUILD)/$(PROGRAM)
	@printf -- "$(V_BEGIN_BLUE)$(SUB_BUILD)/$(PROGRAM)$(V_END)\n"
	$(ECHO)mkdir -p $(JANUS_PREFIX)/bin
	$(ECHO)$(INSTALL) -m 755 $< $(JANUS_PREFIX)/bin/

-include $(DEPS)
