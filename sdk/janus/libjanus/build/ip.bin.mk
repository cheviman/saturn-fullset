# The product ID is optional (#167): JANUS, no game's, as saturn_add_disc's default.
IP_PRODUCT_ID?= JANUS

ifeq ($(strip $(IP_VERSION)),)
  $(error Undefined IP_VERSION)
endif

ifeq ($(strip $(IP_RELEASE_DATE)),)
  $(error Undefined IP_RELEASE_DATE)
endif

ifeq ($(strip $(IP_AREAS)),)
  $(error Undefined IP_AREAS)
endif

ifeq ($(strip $(IP_PERIPHERALS)),)
  $(error Undefined IP_PERIPHERALS)
endif

ifeq ($(strip $(IP_TITLE)),)
  $(error Undefined IP_TITLE)
endif

ifeq ($(strip $(IP_MASTER_STACK_ADDR)),)
  $(error Undefined IP_MASTER_STACK_ADDR)
endif

ifeq ($(strip $(IP_SLAVE_STACK_ADDR)),)
  $(error Undefined IP_SLAVE_STACK_ADDR)
endif

ifeq ($(strip $(IP_1ST_READ_ADDR)),)
  $(error Undefined IP_1ST_READ_ADDR)
endif

ifeq ($(strip $(IP_1ST_READ_SIZE)),)
  $(error Undefined IP_1ST_READ_SIZE)
endif

# Each stack's size below its top, and so its end, which the stack guard watches (cpu_ubc.c, #194): the sizes
# saturn_add_disc gives a disc that names none, and its rule, tops and sizes multiples of the guard's 0x100 bytes
# (cpu/ubc.h's CPU_UBC_STACK_GUARD_SIZE), the block the user break controller's mask can name (sdk/cmake/saturn.cmake).
# Without the ends nothing linked (#25: the make build's first program, 05-12-2026).
IP_MASTER_STACK_SIZE?= 0x2200
IP_SLAVE_STACK_SIZE?= 0x1000
IP_STACK_GUARD_SIZE:= 0x100

$(foreach VALUE,IP_MASTER_STACK_ADDR IP_SLAVE_STACK_ADDR IP_MASTER_STACK_SIZE IP_SLAVE_STACK_SIZE, \
	$(if $(filter 0,$(shell echo $$(( ($($(VALUE))) % $(IP_STACK_GUARD_SIZE) )))),, \
		$(error $(VALUE) is $($(VALUE)), not a multiple of $(IP_STACK_GUARD_SIZE) (the stack guard's size, #194))))

SH_DEFSYMS+= \
	-Wl,--defsym=___master_stack=$(IP_MASTER_STACK_ADDR) \
	-Wl,--defsym=___slave_stack=$(IP_SLAVE_STACK_ADDR) \
	-Wl,--defsym=___master_stack_end=$(IP_MASTER_STACK_ADDR)-$(IP_MASTER_STACK_SIZE) \
	-Wl,--defsym=___slave_stack_end=$(IP_SLAVE_STACK_ADDR)-$(IP_SLAVE_STACK_SIZE)
