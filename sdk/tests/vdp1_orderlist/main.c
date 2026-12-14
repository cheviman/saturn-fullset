/**
 *    Name:         main.c
 *    Description:  The VDP1 order list test (#726, #727, #759): allocates two order lists through
 *                  vdp1_cmdt_orderlist_alloc, with a guard after each block, ends one with
 *                  vdp1_cmdt_orderlist_vram_patch and the other with vdp1_cmdt_orderlist_end, sends both to VDP1
 *                  VRAM through vdp1_sync_cmdt_orderlist_put, the SCU's indirect DMA as vdp_sync starts it, and
 *                  prints what it finds through stdout (the master's SCI), which vdp1_orderlist.py checks.
 *    Version:      0.2.0
 *    Created:      13-12-2026
 *    Modified:     14-12-2026 (0.2.0: the lists through vdp1_sync_cmdt_orderlist_put; the control of its old asserts,
 *                  #759)
 *    Author:       Sebastian Toyos
 *
 *    The program judges nothing against a value of its own: it prints where each block is, its size, the
 *    alignment it was asked for and whether its guard survived; which of the last entry's three words carry
 *    bit 31; how many command tables reached VRAM; and whether the entry past the last ran. What each must be
 *    is vdp1_orderlist.py's, from Sega's list of SCU specification changes (item 25).
 *
 *    The entry past each list's last is a trap: it copies a marker table to a table of its own and ends the
 *    SCU's table itself. A list whose end bit the SCU does not see runs it, and the marker shows it in VRAM;
 *    without the trap the SCU would read whatever follows the list.
 */

#include <janus.h>

#include <assert.h>
#include <malloc.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

//ok, 13-12-2026
/* The command tables each list sends, and its entries with the trap */
#define LIST_TABLES		4
#define LIST_ENTRIES		(LIST_TABLES + 1)

/* Where each list's tables go in VDP1 VRAM: the first list's from table 0, where the VDP1 starts its fetch
 * (ST-013-R3, p. 19), so its first table is an end command; the second's far from it. The traps' marker tables
 * are past both */
#define LIST_A_TABLE		0
#define LIST_B_TABLE		64
#define TRAP_A_TABLE		128
#define TRAP_B_TABLE		129

/* The table's end code, bit 15 of CMDCTRL (ST-013-R3, Table 5.6): the first list's table 0 */
#define CMDT_END_CODE		0x8000
/* The words of a table, 32 bytes (ST-013-R3, Figure 5.5) */
#define CMDT_WORDS		16
/* The value of word k of list l's table t, so that a table found in another's place reads wrong */
#define TABLE_WORD(l, t, k)	((uint16_t)(0x1000 + ((l) << 10) + ((t) << 5) + (k)))
#define MARKER_WORD(k)		((uint16_t)(0x7A00 + (k)))

/* The bytes after each block the guard takes, and its pattern: more than the four entries an allocation of one
 * entry would write past its end (#726), so the old code's writes stay in it */
#define GUARD_BYTES		64
#define GUARD_BYTE(k)		((uint8_t)(0xA5 ^ (k)))

/* Fields a transfer may take before it counts as stuck */
#define STUCK_FIELDS		60

/* The words of an SCU indirect table entry (the bulletin, item 25): byte number, write address, read address */
#define ENTRY_WORDS		3
#define ENTRY_END_BIT		0x80000000UL

#define LAST_LINE		"vdp1_orderlist: done"

/* memalign, as the order list's allocation calls it: the library's is weak (libc/stdlib/memalign.c), so this one
 * takes its calls. It asks the user heap for GUARD_BYTES more, fills them with the guard's pattern and remembers
 * the block, so the program can read whether anything wrote past the size asked */
extern void *__user_memalign(size_t align, size_t n);

static uint8_t *_last_block;
static size_t _last_size;
static size_t _last_align;

void *
memalign(size_t align, size_t n)
{
	uint8_t * const p = __user_memalign(align, n + GUARD_BYTES);

	if (p != NULL) {
		for (uint32_t k = 0; k < GUARD_BYTES; k++) {
			p[n + k] = GUARD_BYTE(k);
		}
	}

	_last_block = p;
	_last_size = n;
	_last_align = align;

	return p;
}

#ifdef VDP1_ORDERLIST_CONTROL_ALLOC
/* The control (vdp1_orderlist.py --control alloc): vdp1_cmdt_orderlist_alloc as it was before #726, asking for one
 * entry whatever the count */
static vdp1_cmdt_orderlist_t *
_orderlist_alloc(uint16_t count)
{
	const uint32_t size = count * sizeof(vdp1_cmdt_t);

	uint32_t aligned_boundary;
	aligned_boundary = uint32_log2(size);

	if ((aligned_boundary & (aligned_boundary - 1)) != 0x00000000) {
		aligned_boundary++;
	}

	vdp1_cmdt_orderlist_t * const cmdt_orderlist = memalign(1 << aligned_boundary, sizeof(vdp1_cmdt_orderlist_t));

	vdp1_cmdt_orderlist_init(cmdt_orderlist, count);

	return cmdt_orderlist;
}
#else
#define _orderlist_alloc(count)	vdp1_cmdt_orderlist_alloc(count)
#endif /* VDP1_ORDERLIST_CONTROL_ALLOC */

#ifdef VDP1_ORDERLIST_CONTROL_PATCH
/* The control (vdp1_orderlist.py --control patch): vdp1_cmdt_orderlist_vram_patch as it was before #727, its end
 * bit in the last entry's byte number */
static void
_orderlist_vram_patch(vdp1_cmdt_orderlist_t *cmdt_orderlist, const vdp1_cmdt_t *cmdt_base, uint16_t count)
{
	scu_dma_xfer_t * const xfer_table = (scu_dma_xfer_t *)cmdt_orderlist;

	for (uint32_t i = 0; i < count; i++) {
		xfer_table[i].dst = (uintptr_t)cmdt_base + (i * sizeof(vdp1_cmdt_t));
	}

	xfer_table[count - 1].len |= SCU_DMA_INDIRECT_TABLE_END;
}
#else
#define _orderlist_vram_patch(l, b, n)	vdp1_cmdt_orderlist_vram_patch(l, b, n)
#endif /* VDP1_ORDERLIST_CONTROL_PATCH */

#ifdef VDP1_ORDERLIST_CONTROL_ASSERT
/* The control (vdp1_orderlist.py --control assert): _vdp1_dma_transfer's asserts as they were before #759, on the
 * handle vdp1_sync_cmdt_orderlist_put gives it. That function and its handle are vdp_sync.c's own (static), so the
 * handle is made here as vdp_sync makes it, an indirect one from scu_dma_config_buffer with the table's address
 * written after; the asserts are __assert_func's calls, which assert.h makes them, since a program is built with
 * NDEBUG (janus-assert.specs). DxR and DxC are 0 in indirect mode, so the first one stops the program there */
static void
_old_transfer_asserts(const vdp1_cmdt_orderlist_t *list)
{
	const scu_dma_level_cfg_t cfg = {
		.mode          = SCU_DMA_MODE_INDIRECT,
		.xfer.indirect = (void *)0xFFFFFFFF,
		.space         = SCU_DMA_SPACE_BUS_B,
		.stride        = SCU_DMA_STRIDE_2_BYTES,
		.update        = SCU_DMA_UPDATE_NONE
	};
	scu_dma_handle_t handle = { 0 };

	scu_dma_config_buffer(&handle, &cfg);
	handle.dnw = CPU_CACHE_THROUGH | (uintptr_t)list;

	if ((handle.dnr & ~CPU_ADDRESS_PARTITION_MASK) == 0x00000000) {
		__assert_func(__FILE__, __LINE__, __func__, "(dma_handle->dnr & ~CPU_ADDRESS_PARTITION_MASK) != 0x00000000");
	}
	if ((handle.dnw & ~CPU_ADDRESS_PARTITION_MASK) == 0x00000000) {
		__assert_func(__FILE__, __LINE__, __func__, "(dma_handle->dnw & ~CPU_ADDRESS_PARTITION_MASK) != 0x00000000");
	}
	if (handle.dnc == 0) {
		__assert_func(__FILE__, __LINE__, __func__, "dma_handle->dnc != 0");
	}
}
#else
#define _old_transfer_asserts(list)	((void)(list))
#endif /* VDP1_ORDERLIST_CONTROL_ASSERT */

static vdp1_cmdt_t _cmdts[2][LIST_TABLES];
static vdp1_cmdt_t _marker;
/* Set by vdp_sync's put callback, from the end of the list's DMA */
static volatile bool _put_done;

static void
_table_fill(vdp1_cmdt_t *cmdt, uint32_t list, uint32_t table)
{
	uint16_t * const words = (uint16_t *)cmdt;

	for (uint32_t k = 0; k < CMDT_WORDS; k++) {
		words[k] = TABLE_WORD(list, table, k);
	}
}

static void
_vram_table_clear(uint32_t table)
{
	for (uint32_t k = 0; k < CMDT_WORDS; k++) {
		*(volatile uint16_t *)VDP1_CMD_TABLE(table, k) = 0;
	}
}

static bool
_vram_table_is(uint32_t table, const vdp1_cmdt_t *cmdt)
{
	const uint16_t * const words = (const uint16_t *)cmdt;

	for (uint32_t k = 0; k < CMDT_WORDS; k++) {
		if (*(volatile uint16_t *)VDP1_CMD_TABLE(table, k) != words[k]) {
			return false;
		}
	}

	return true;
}

/* Allocates a list of LIST_ENTRIES and prints its block: address, size and alignment asked, and the guard */
static vdp1_cmdt_orderlist_t *
_list_alloc(const char *name)
{
	_last_block = NULL;

	vdp1_cmdt_orderlist_t * const list = _orderlist_alloc(LIST_ENTRIES);

	if ((list == NULL) || ((uint8_t *)list != _last_block)) {
		printf("alloc %s %u unrecorded\n", name, (unsigned int)LIST_ENTRIES);
		return list;
	}

	uint32_t bad = 0;

	while ((bad < GUARD_BYTES) && (_last_block[_last_size + bad] == GUARD_BYTE(bad))) {
		bad++;
	}

	if (bad == GUARD_BYTES) {
		printf("alloc %s %u 0x%08lx size %lu align %lu guard ok\n", name, (unsigned int)LIST_ENTRIES,
		    (unsigned long)(uintptr_t)list, (unsigned long)_last_size, (unsigned long)_last_align);
	} else {
		printf("alloc %s %u 0x%08lx size %lu align %lu guard bad %lu\n", name, (unsigned int)LIST_ENTRIES,
		    (unsigned long)(uintptr_t)list, (unsigned long)_last_size, (unsigned long)_last_align,
		    (unsigned long)bad);
	}

	return list;
}

/* Sets the entries' sources to list l's tables, and the trap after them */
static void
_list_sources_set(vdp1_cmdt_orderlist_t *list, uint32_t l, uint32_t trap_table)
{
	for (uint32_t t = 0; t < LIST_TABLES; t++) {
		list[t].cmdt = &_cmdts[l][t];
	}

	scu_dma_xfer_t * const trap = &((scu_dma_xfer_t *)list)[LIST_TABLES];

	trap->len = sizeof(vdp1_cmdt_t);
	trap->dst = VDP1_CMD_TABLE(trap_table, 0);
	trap->src = (uintptr_t)&_marker | SCU_DMA_INDIRECT_TABLE_END;
}

static void
_put_end(void *work __unused)
{
	_put_done = true;
}

/* Sends the list through vdp1_sync_cmdt_orderlist_put, the path a program takes, and waits for vdp_sync's put
 * callback, which the end of its DMA calls (#759: its _vdp1_dma_transfer asserted that DxR and DxC were not 0, which
 * an indirect handle never has, so every order list stopped there). Returns false if the callback doesn't come
 * within STUCK_FIELDS fields; vdp1_sync_put_wait would wait for ever */
static bool
_list_send(const vdp1_cmdt_orderlist_t *list)
{
	_put_done = false;

	_old_transfer_asserts(list);
	vdp1_sync_cmdt_orderlist_put(list);

	for (uint32_t field = 0; (field < STUCK_FIELDS) && !_put_done; field++) {
		vdp2_tvmd_vblank_in_next_wait(1);
	}

	if (!_put_done) {
		return false;
	}

	vdp1_sync_put_wait();

	return true;
}

/* Prints which of the last entry's words carry bit 31, then how many of the list's tables reached VRAM and
 * whether the trap ran */
static void
_list_report(const char *name, const vdp1_cmdt_orderlist_t *list, uint32_t l, uint32_t first_table,
    uint32_t trap_table, bool sent)
{
	const uint32_t * const last = (const uint32_t *)&list[LIST_TABLES - 1];

	printf("end %s len %u dst %u src %u\n", name, (unsigned int)((last[0] & ENTRY_END_BIT) != 0),
	    (unsigned int)((last[1] & ENTRY_END_BIT) != 0), (unsigned int)((last[2] & ENTRY_END_BIT) != 0));

	uint32_t copied = 0;

	for (uint32_t t = 0; t < LIST_TABLES; t++) {
		copied += _vram_table_is(first_table + t, &_cmdts[l][t]) ? 1 : 0;
	}

	printf("vram %s sent %u copied %lu of %u trap %u\n", name, (unsigned int)sent, (unsigned long)copied,
	    (unsigned int)LIST_TABLES, _vram_table_is(trap_table, &_marker) ? 1U : 0U);
}

int
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	vdp1_sync_put_set(_put_end, NULL);

	for (uint32_t l = 0; l < 2; l++) {
		for (uint32_t t = 0; t < LIST_TABLES; t++) {
			_table_fill(&_cmdts[l][t], l, t);
		}
	}

	/* The first list's first table is where the VDP1 starts: an end command, so it draws nothing */
	_cmdts[0][0].cmd_ctrl = CMDT_END_CODE;

	uint16_t * const marker = (uint16_t *)&_marker;

	for (uint32_t k = 0; k < CMDT_WORDS; k++) {
		marker[k] = MARKER_WORD(k);
	}

	for (uint32_t t = 0; t < LIST_TABLES; t++) {
		_vram_table_clear(LIST_A_TABLE + t);
		_vram_table_clear(LIST_B_TABLE + t);
	}

	_vram_table_clear(TRAP_A_TABLE);
	_vram_table_clear(TRAP_B_TABLE);

	/* The first list ends through vram_patch, which also points its entries at their tables */
	vdp1_cmdt_orderlist_t * const list_a = _list_alloc("vram_patch");
	_list_sources_set(list_a, 0, TRAP_A_TABLE);
	_orderlist_vram_patch(list_a, (const vdp1_cmdt_t *)VDP1_CMD_TABLE(LIST_A_TABLE, 0), LIST_TABLES);

	/* The second through vdp1_cmdt_orderlist_end, its destinations set here */
	vdp1_cmdt_orderlist_t * const list_b = _list_alloc("orderlist_end");
	_list_sources_set(list_b, 1, TRAP_B_TABLE);

	for (uint32_t t = 0; t < LIST_TABLES; t++) {
		((scu_dma_xfer_t *)list_b)[t].dst = VDP1_CMD_TABLE(LIST_B_TABLE + t, 0);
	}

	vdp1_cmdt_orderlist_end(&list_b[LIST_TABLES - 1]);

	const bool sent_a = _list_send(list_a);
	_list_report("vram_patch", list_a, 0, LIST_A_TABLE, TRAP_A_TABLE, sent_a);

	const bool sent_b = _list_send(list_b);
	_list_report("orderlist_end", list_b, 1, LIST_B_TABLE, TRAP_B_TABLE, sent_b);

	printf(LAST_LINE "\n");

	while (true) {
	}

	return 0;
}
