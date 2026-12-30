/**
 *    Name:         old_scu_dma_stale.c
 *    Description:  The control of dma_stale (#851): Janus's scu_dma.c with its level handlers as they were at
 *                  da3bd122, which take every end request as the end of the level's transfer, DSTA unread.
 *                  __scu_dma_init is the one that sets the handlers, so it is the one renamed here and given back
 *                  with the old handlers. The file is linked instead of the archive's, whose every function it
 *                  defines.
 *    Version:      0.1.1
 *    Created:      17-12-2026
 *    Modified:     30-12-2026 (0.1.1: built with the asserts, as the library is, #1149)
 *    Author:       Sebastian Toyos
 */

/* The library's build keeps its asserts, and its other files call what scu_dma.c defines only with them
 * (__scu_dma_refused, #1149): without it here the archive's scu_dma.c would be linked too */
#undef NDEBUG

/* The declarations under the old names come first, so the rename below leaves them */
#include <scu/dma.h>
#include <scu-internal.h>

/* The fixed handlers stay in the file, unset */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#define __scu_dma_init _scu_dma_init_fixed
#include "libjanus/scu/scu_dma.c"
#undef __scu_dma_init
#pragma GCC diagnostic pop

static void _old_level0_handler(void);
static void _old_level1_handler(void);
static void _old_level2_handler(void);

/* da3bd122's, but for the three handlers' names */
void
__scu_dma_init(void)
{
	scu_dma_stop();

	scu_ic_ihr_set(SCU_IC_INTERRUPT_LEVEL_0_DMA_END, _old_level0_handler);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_LEVEL_1_DMA_END, _old_level1_handler);
	scu_ic_ihr_set(SCU_IC_INTERRUPT_LEVEL_2_DMA_END, _old_level2_handler);

	scu_dma_illegal_clear();

	for (scu_dma_level_t level = 0; level <= 2; level++) {
		_level_state.flags[level] = LEVEL_STATE_IDLING;

		callback_init(&_level_state.callbacks[level]);
	}

	scu_ic_mask_chg(SCU_MASK_UNMASK, SCU_IC_MASK_NONE);
}

/* da3bd122's: every end request taken sets the level idle and calls its callback */
static void
_old_level0_handler(void)
{
	_level_state.flags[0] = LEVEL_STATE_IDLING;

	callback_call(&_level_state.callbacks[0]);
}

static void
_old_level1_handler(void)
{
	_level_state.flags[1] = LEVEL_STATE_IDLING;

	callback_call(&_level_state.callbacks[1]);
}

static void
_old_level2_handler(void)
{
	_level_state.flags[2] = LEVEL_STATE_IDLING;

	callback_call(&_level_state.callbacks[2]);
}
