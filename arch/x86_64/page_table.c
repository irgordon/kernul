/* Construct entries in exclusively owned detached x86_64 paging structures. */
#include "page_table.h"
#include <kernul/arch.h>
#include <kernul/errors.h>
#include <kernul/mm.h>

/* Zero is reserved for an invalid mode. Every supported leaf is present. */
static u64 leaf_flags(arch_leaf_permission_t permission)
{
    switch (permission) {
    case ARCH_LEAF_SUPERVISOR_RX:
        return UINT64_C(0x1);
    case ARCH_LEAF_SUPERVISOR_RO_XD:
        return UINT64_C(0x8000000000000001);
    case ARCH_LEAF_SUPERVISOR_RW_XD:
        return UINT64_C(0x8000000000000003);
    default:
        return 0;
    }
}

KERN_STATIC_ASSERT(ARCH_LEAF_ENTRY_COUNT * sizeof(u64) == MM_PAGE_SIZE, "one leaf table per frame");

#define NONLEAF_FLAGS UINT64_C(0x3)
KERN_STATIC_ASSERT(ARCH_PAGE_DIRECTORY_ENTRY_COUNT * sizeof(u64) == MM_PAGE_SIZE,
                   "one directory per frame");

static bool valid_frame(phys_addr_t frame)
{
    return frame != 0 && mm_is_page_aligned(frame) &&
           frame < (UINT64_C(1) << ARCH_SUPPORTED_PHYS_BITS);
}

static kern_err_t replace_word(phys_addr_t parent, size_t slot, u64 expected, u64 replacement)
{
    u64 *entries = arch_phys_page_view(parent);
    if (entries[slot] != expected)
        return KERN_EINVAL;

    entries[slot] = replacement;
    return KERN_OK;
}

static kern_err_t replace_entry(phys_addr_t parent, size_t slot, size_t count,
                                phys_addr_t target, u64 expected, u64 replacement)
{
    if (slot >= count || !valid_frame(parent) || !valid_frame(target) || parent == target)
        return KERN_EINVAL;

    return replace_word(parent, slot, expected, replacement);
}

kern_err_t arch_direct_map_install_self(phys_addr_t table_frame, size_t slot)
{
    if (slot >= ARCH_LEAF_ENTRY_COUNT || !valid_frame(table_frame))
        return KERN_EINVAL;
    return replace_word(table_frame, slot, 0, table_frame | leaf_flags(ARCH_LEAF_SUPERVISOR_RW_XD));
}

kern_err_t arch_direct_map_clear_self(phys_addr_t table_frame, size_t slot)
{
    if (slot >= ARCH_LEAF_ENTRY_COUNT || !valid_frame(table_frame))
        return KERN_EINVAL;
    return replace_word(table_frame, slot, table_frame | leaf_flags(ARCH_LEAF_SUPERVISOR_RW_XD), 0);
}

kern_err_t arch_page_table_install_leaf(phys_addr_t table_frame, size_t slot,
                                       phys_addr_t data_frame)
{
    return arch_page_table_install_leaf_with_permissions(
        table_frame, slot, data_frame, ARCH_LEAF_SUPERVISOR_RW_XD);
}

kern_err_t arch_page_directory_install_table(phys_addr_t directory_frame,
                                             size_t slot, phys_addr_t table_frame)
{
    return replace_entry(directory_frame, slot, ARCH_PAGE_DIRECTORY_ENTRY_COUNT,
                         table_frame, 0, table_frame | NONLEAF_FLAGS);
}

KERN_STATIC_ASSERT(ARCH_PDPT_ENTRY_COUNT * sizeof(u64) == MM_PAGE_SIZE,
                   "one PDPT per frame");

kern_err_t arch_pdpt_install_directory(phys_addr_t pdpt_frame, size_t slot,
                                       phys_addr_t directory_frame)
{
    return replace_entry(pdpt_frame, slot, ARCH_PDPT_ENTRY_COUNT,
                         directory_frame, 0, directory_frame | NONLEAF_FLAGS);
}

KERN_STATIC_ASSERT(ARCH_PML4_ENTRY_COUNT * sizeof(u64) == MM_PAGE_SIZE,
                   "one PML4 per frame");

kern_err_t arch_pml4_install_pdpt(phys_addr_t pml4_frame, size_t slot,
                                  phys_addr_t pdpt_frame)
{
    return replace_entry(pml4_frame, slot, ARCH_PML4_ENTRY_COUNT, pdpt_frame,
                         0, pdpt_frame | NONLEAF_FLAGS);
}

kern_err_t arch_pml4_clear_pdpt(phys_addr_t pml4_frame, size_t slot,
                                phys_addr_t pdpt_frame)
{
    return replace_entry(pml4_frame, slot, ARCH_PML4_ENTRY_COUNT, pdpt_frame,
                         pdpt_frame | NONLEAF_FLAGS, 0);
}

kern_err_t arch_pdpt_clear_directory(phys_addr_t pdpt_frame, size_t slot,
                                     phys_addr_t directory_frame)
{
    return replace_entry(pdpt_frame, slot, ARCH_PDPT_ENTRY_COUNT,
                         directory_frame, directory_frame | NONLEAF_FLAGS, 0);
}

kern_err_t arch_page_directory_clear_table(phys_addr_t directory_frame, size_t slot,
                                           phys_addr_t table_frame)
{
    return replace_entry(directory_frame, slot, ARCH_PAGE_DIRECTORY_ENTRY_COUNT,
                         table_frame, table_frame | NONLEAF_FLAGS, 0);
}

kern_err_t arch_page_table_clear_leaf(phys_addr_t table_frame, size_t slot,
                                      phys_addr_t data_frame)
{
    return arch_page_table_clear_leaf_with_permissions(
        table_frame, slot, data_frame, ARCH_LEAF_SUPERVISOR_RW_XD);
}

kern_err_t arch_page_table_install_leaf_with_permissions(
    phys_addr_t table_frame, size_t slot, phys_addr_t data_frame,
    arch_leaf_permission_t permission)
{
    u64 flags = leaf_flags(permission);
    if (!flags)
        return KERN_EINVAL;
    return replace_entry(table_frame, slot, ARCH_LEAF_ENTRY_COUNT,
                         data_frame, 0, data_frame | flags);
}

kern_err_t arch_page_table_clear_leaf_with_permissions(
    phys_addr_t table_frame, size_t slot, phys_addr_t data_frame,
    arch_leaf_permission_t permission)
{
    u64 flags = leaf_flags(permission);
    if (!flags)
        return KERN_EINVAL;
    return replace_entry(table_frame, slot, ARCH_LEAF_ENTRY_COUNT,
                         data_frame, data_frame | flags, 0);
}
