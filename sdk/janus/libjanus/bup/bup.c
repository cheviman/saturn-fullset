#include <bup.h>

#define BUP_LIBRARY_ADDRESS 0x6000358UL
#define BUP_VECTOR_ADDRESS  0x6000354UL

/* What the BIOS's init writes for each device, in its own layout (#35). Measured on the native emulator with
 * the BIOS 1.01a (sdk/tests/save, 29-11-2026): with the table filled with 0xA5 beforehand, the call wrote
 * exactly 12 bytes, 00 01 00 01 / 00 02 00 01 / 00 00 00 00, with the internal memory and a 4 Mbit cartridge
 * connected and nothing on the serial port, and left the rest of the table as it was. Read as one 16-bit
 * number per device, the device's own number plus one, 0 when nothing is there, then its 16-bit partition
 * count. bup_config_t is wider (a 32-bit enum and a 16-bit count, 8 bytes), so the table cannot be handed to
 * the BIOS as it is: the old code did, and subtracted one from words the BIOS never wrote as such (the
 * internal memory read as device 0x10000, the cartridge read the serial port's entry and came out not
 * connected).
 * With the slot empty (--cart none) the cartridge's entry was 00 00 00 01: number 0, and a partition count of
 * 1 that stands for no device. */
typedef struct bup_bios_config {
    uint16_t id;
    uint16_t partition_count;
} __packed bup_bios_config_t;

#define BUP_BIOS_CONFIGS    3

typedef void (*bup_init_t)(void *, void *, bup_bios_config_t *configs);

bup_stub_t *__bup_stub = NULL;

void
bup_init(bup_t *bup, bup_devices_t *devices)
{
    bup_bios_config_t configs[BUP_BIOS_CONFIGS];

    smpc_smc_resdisa_call();

    ((bup_init_t)MEMORY_READ(32, BUP_LIBRARY_ADDRESS))(bup->lib, bup->workarea,
        configs);

    /* The BIOS numbers the devices from 1 and gives 0 for none; bup_device_t numbers them from 0 and gives
     * -1 for none, so one is subtracted from the BIOS's number. */
    for (uint32_t i = 0; i < BUP_BIOS_CONFIGS; i++) {
        devices->configs[i].device = (configs[i].id == 0)
            ? (bup_device_t)-1
            : (bup_device_t)(configs[i].id - 1);
        devices->configs[i].partition_count = configs[i].partition_count;
    }

    __bup_stub = (bup_stub_t *)MEMORY_READ(32, BUP_VECTOR_ADDRESS);

    smpc_smc_resenab_call();
}
