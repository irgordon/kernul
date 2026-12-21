/* Encode one ordinary RAM leaf in an exclusively owned detached x86_64 table. */
#include "page_table.h"
#include <kernul/arch.h>
#include <kernul/errors.h>
#include <kernul/mm.h>

/* All bits except XD, RW and Present start clear. */
#define LEAF_FLAGS UINT64_C(0x8000000000000003)
KERN_STATIC_ASSERT(ARCH_LEAF_ENTRY_COUNT * sizeof(u64) == MM_PAGE_SIZE, "one leaf table per frame");

static bool valid_frame(phys_addr_t frame)
{
    return frame != 0 && mm_is_page_aligned(frame) &&
           frame < (UINT64_C(1) << ARCH_SUPPORTED_PHYS_BITS);
}

kern_err_t arch_page_table_install_leaf(phys_addr_t table_frame, size_t slot,
                                       phys_addr_t data_frame)
{
    if (slot >= ARCH_LEAF_ENTRY_COUNT || !valid_frame(table_frame) ||
        !valid_frame(data_frame) || table_frame == data_frame)
        return KERN_EINVAL;

    u64 *entries = arch_phys_page_view(table_frame);
    if (entries[slot] != 0)
        return KERN_EINVAL;

    entries[slot] = data_frame | LEAF_FLAGS;
    return KERN_OK;
}
