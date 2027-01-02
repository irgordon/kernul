/* Classify consecutive linker intervals without dereferencing linker symbols. */
#include "kernel_image.h"
#include <kernul/errors.h>
#include <kernul/mm.h>

#define IMAGE_MIN_VIRTUAL UINT64_C(0xffffffff80000000)
#define IMAGE_PHYSICAL_LIMIT (UINT64_C(1) << ARCH_SUPPORTED_PHYS_BITS)

/* Padding belongs to the preceding region. Data and BSS share one interval. */
static const arch_leaf_permission_t permissions[ARCH_KERNEL_IMAGE_REGION_COUNT] = {
    ARCH_LEAF_SUPERVISOR_RW_XD,
    ARCH_LEAF_SUPERVISOR_RX,
    ARCH_LEAF_SUPERVISOR_RO_XD,
    ARCH_LEAF_SUPERVISOR_RW_XD,
};

kern_err_t arch_kernel_image_build(const struct arch_kernel_image_bounds *bounds,
                                   phys_addr_t phys_start, phys_addr_t phys_end,
                                   struct arch_kernel_image_layout *out)
{
    if (!bounds || !out || !phys_start || phys_start >= phys_end ||
        phys_end > IMAGE_PHYSICAL_LIMIT || !mm_is_page_aligned(phys_start | phys_end))
        return KERN_EINVAL;

    const virt_addr_t *edges = bounds->start;
    if (edges[0] < IMAGE_MIN_VIRTUAL || !mm_is_page_aligned(edges[0]))
        return KERN_EINVAL;
    for (size_t i = 1; i <= ARCH_KERNEL_IMAGE_REGION_COUNT; ++i) {
        if (edges[i] <= edges[i - 1] || !mm_is_page_aligned(edges[i]))
            return KERN_EINVAL;
    }
    if (edges[ARCH_KERNEL_IMAGE_REGION_COUNT] - edges[0] != phys_end - phys_start)
        return KERN_EINVAL;

    /* Every offset is now strictly below the checked physical span. */
    for (size_t i = 0; i < ARCH_KERNEL_IMAGE_REGION_COUNT; ++i) {
        struct arch_kernel_image_region *region = &out->regions[i];
        region->virt_start = edges[i];
        region->phys_start = phys_start + (edges[i] - edges[0]);
        region->page_count = (edges[i + 1] - edges[i]) / MM_PAGE_SIZE;
        region->permission = permissions[i];
    }
    return KERN_OK;
}
