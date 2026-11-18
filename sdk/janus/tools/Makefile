PROJECTS:= \
	bcl \
	bin2c \
	bin2o \
	make-cue \
	make-iso \
	make-ip \
	satconv

include ../env.mk

.PHONY: all clean distclean install

all clean distclean install:
	$(ECHO)mkdir -p $(JANUS_BUILD_ROOT)/$(JANUS_BUILD)
	$(ECHO)for tool in $(PROJECTS); do \
		printf -- "$(V_BEGIN_CYAN)tools $${tool}$(V_END) $(V_BEGIN_GREEN)$@$(V_END)\n"; \
		($(MAKE) -C $${tool} $@) || exit $${?}; \
	done
