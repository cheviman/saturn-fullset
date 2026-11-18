TARGET:= make-cue

include ../../env.mk

.PHONY: all clean distclean install

all clean distclean:

install: $(TARGET)
	@printf -- "$(V_BEGIN_BLUE)$(TARGET)$(V_END)\n"
	$(ECHO)mkdir -p $(JANUS_PREFIX)/bin
	$(ECHO)$(INSTALL) -m 755 $< $(JANUS_PREFIX)/bin/
