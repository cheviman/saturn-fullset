#include <bup.h>
#include <cpu/map.h>

#include <cpu-internal.h>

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

/* SMR's CKS1 and CKS0, n: the SCI's clock is the CPU's over 4 x 4^n (SH7604 hardware manual, table 13.5, p. 349) */
#define SMR_CKS_MASK        0x03
/* The CPU's cycles in one bit, asynchronous, with n and BRR's N at 0: 256 x 2^(2n-1) x (N + 1) (13.2.8, p. 349). A
 * clocked synchronous bit is an eighth of it, and the wait only longer than it needs */
#define SCI_BIT_CYCLES      128
/* A pass of the wait's loop is at least two cycles, as in cpu_sci.c */
#define SCI_PASS_CYCLES     2

/* Weak: only a program that sends something links cpu_sci_tx.c */
extern void __cpu_sci_tx_flush(void) __weak;

typedef void (*bup_init_t)(void *, void *, bup_bios_config_t *configs);

bup_stub_t *__bup_stub = NULL;

/* The calling CPU's SCI as the program had it (#967): the BIOS's init looks for its serial device through it and leaves
 * it set its way. Measured on the native with the BIOS 1.01a (sdk/tests/game2d/save_game.py): 16 characters of its own
 * went out, and none of the program's printf after them. The manual's order (13.3.2, figure 13.4): TE and RE off, the
 * mode and the rate, one bit time, then SCR's enables. */
static void
_sci_restore(uint8_t smr, uint8_t brr, uint8_t scr)
{
    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    cpu_ioregs->scr = 0x00;
    cpu_ioregs->smr = smr;
    cpu_ioregs->brr = brr;

    const uint32_t bit_cycles = (SCI_BIT_CYCLES << (2 * (smr & SMR_CKS_MASK))) * ((uint32_t)brr + 1);

    for (volatile uint32_t i = 0; i < (bit_cycles / SCI_PASS_CYCLES); i++) {
    }

    cpu_ioregs->scr = scr;
}

void
bup_init(bup_t *bup, bup_devices_t *devices)
{
    bup_bios_config_t configs[BUP_BIOS_CONFIGS];

    /* What the program sent before goes out whole first: the BIOS would cut it */
    if (__cpu_sci_tx_flush != NULL) {
        __cpu_sci_tx_flush();
    }

    volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

    const uint8_t smr = cpu_ioregs->smr;
    const uint8_t brr = cpu_ioregs->brr;
    const uint8_t scr = cpu_ioregs->scr;

    smpc_smc_resdisa_call();

    ((bup_init_t)MEMORY_READ(32, BUP_LIBRARY_ADDRESS))(bup->lib, bup->workarea,
        configs);

    _sci_restore(smr, brr, scr);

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
