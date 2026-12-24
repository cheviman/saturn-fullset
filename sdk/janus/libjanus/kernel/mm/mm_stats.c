#include <sys/cdefs.h>

#include <mm/mm_stats.h>

/* One heap's blocks (#605): a walk reads every block's header, and the cartridge's go over the A-bus, so a caller that
 * wants one heap doesn't pay for the four */
void
mm_stats_type_walk(mm_stats_type_t type, mm_stats_walker_t walker, void *work)
{
    extern void __mm_stats_walk(mm_stats_walker_t walker, void *work);
    extern void __mm_stats_private_walk(mm_stats_walker_t walker, void *work);
    extern void __mm_stats_lwram_walk(mm_stats_walker_t walker, void *work);
    extern void __mm_stats_dram_cart_walk(mm_stats_walker_t walker, void *work);

    switch (type) {
    case MM_STATS_TYPE_USER:
        __mm_stats_walk(walker, work);
        break;
    case MM_STATS_TYPE_JANUS:
        __mm_stats_private_walk(walker, work);
        break;
    case MM_STATS_TYPE_LWRAM:
        __mm_stats_lwram_walk(walker, work);
        break;
    case MM_STATS_TYPE_DRAM_CART:
        __mm_stats_dram_cart_walk(walker, work);
        break;
    default:
        break;
    }
}

void __weak
mm_stats_walk(mm_stats_walker_t walker, void *work)
{
    mm_stats_type_walk(MM_STATS_TYPE_USER, walker, work);
    mm_stats_type_walk(MM_STATS_TYPE_JANUS, walker, work);
    mm_stats_type_walk(MM_STATS_TYPE_LWRAM, walker, work);
    mm_stats_type_walk(MM_STATS_TYPE_DRAM_CART, walker, work);
}
