/* Hosted image geometry and failure atomicity checks. */
#include "kernel_image.h"
#include <kernul/errors.h>
#include <kernul/mm.h>
#include <assert.h>

#define BASE UINT64_C(0xffffffff80000000)
#define PHYS UINT64_C(0x400000)
#define LIMIT (UINT64_C(1) << ARCH_SUPPORTED_PHYS_BITS)
#define SPAN (10 * MM_PAGE_SIZE)

static const struct arch_kernel_image_bounds valid = {
    .start = {BASE, BASE + 0x1000, BASE + 0x4000, BASE + 0x6000, BASE + SPAN},
};

static void verify_layout(phys_addr_t physical)
{
    const u64 pages[] = {1, 3, 2, 4};
    const arch_leaf_permission_t modes[] = {
        ARCH_LEAF_SUPERVISOR_RW_XD, ARCH_LEAF_SUPERVISOR_RX,
        ARCH_LEAF_SUPERVISOR_RO_XD, ARCH_LEAF_SUPERVISOR_RW_XD,
    };
    struct arch_kernel_image_layout layout;
    assert(arch_kernel_image_build(&valid, physical, physical + SPAN, &layout) == KERN_OK);
    phys_addr_t next = physical;
    for (size_t i = 0; i < ARCH_KERNEL_IMAGE_REGION_COUNT; ++i) {
        const struct arch_kernel_image_region *region = &layout.regions[i];
        assert(region->virt_start == valid.start[i]);
        assert(region->phys_start == next);
        assert(region->page_count == pages[i]);
        assert(region->permission == modes[i]);
        next += pages[i] * MM_PAGE_SIZE;
    }
    assert(next == physical + SPAN);
}

static void reject(const struct arch_kernel_image_bounds *bounds, phys_addr_t start,
                   phys_addr_t end)
{
    struct arch_kernel_image_layout layout;
    struct arch_kernel_image_layout before;
    __builtin_memset(&layout, 0xa5, sizeof(layout));
    __builtin_memcpy(&before, &layout, sizeof(layout));
    assert(arch_kernel_image_build(bounds, start, end, &layout) == KERN_EINVAL);
    assert(__builtin_memcmp(&before, &layout, sizeof(layout)) == 0);
}

int main(void)
{
    verify_layout(PHYS);
    verify_layout(LIMIT - SPAN);
    assert(arch_kernel_image_build(&valid, PHYS, PHYS + SPAN, NULL) == KERN_EINVAL);
    reject(NULL, PHYS, PHYS + SPAN);
    reject(&valid, 0, SPAN);
    reject(&valid, PHYS, PHYS);
    reject(&valid, PHYS, PHYS - MM_PAGE_SIZE);
    reject(&valid, PHYS + 1, PHYS + SPAN + 1);
    reject(&valid, PHYS, PHYS + SPAN - 1);
    reject(&valid, PHYS, PHYS + SPAN + MM_PAGE_SIZE);
    reject(&valid, LIMIT - SPAN + MM_PAGE_SIZE, LIMIT + MM_PAGE_SIZE);
    for (size_t i = 0; i <= ARCH_KERNEL_IMAGE_REGION_COUNT; ++i) {
        struct arch_kernel_image_bounds bad = valid;
        ++bad.start[i];
        reject(&bad, PHYS, PHYS + SPAN);
        if (i != 0) {
            bad.start[i] = valid.start[i - 1];
            reject(&bad, PHYS, PHYS + SPAN);
            bad.start[i] -= MM_PAGE_SIZE;
            reject(&bad, PHYS, PHYS + SPAN);
        }
    }
    struct arch_kernel_image_bounds low = valid;
    for (size_t i = 0; i <= ARCH_KERNEL_IMAGE_REGION_COUNT; ++i)
        low.start[i] -= MM_PAGE_SIZE;
    reject(&low, PHYS, PHYS + SPAN);
    struct arch_kernel_image_bounds wrapped = valid;
    wrapped.start[ARCH_KERNEL_IMAGE_REGION_COUNT] = 0;
    reject(&wrapped, PHYS, PHYS + SPAN);
    return 0;
}
