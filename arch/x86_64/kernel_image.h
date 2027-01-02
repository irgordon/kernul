/* x86_64 image page classification for early bootstrap. */
#ifndef X86_64_KERNEL_IMAGE_H
#define X86_64_KERNEL_IMAGE_H

#include "page_table.h"

#define ARCH_KERNEL_IMAGE_REGION_COUNT 4u

/* Integer linker addresses in requests, text, rodata, writable, end order. */
struct arch_kernel_image_bounds {
    virt_addr_t start[ARCH_KERNEL_IMAGE_REGION_COUNT + 1];
};

struct arch_kernel_image_region {
    virt_addr_t virt_start;
    phys_addr_t phys_start;
    u64 page_count;
    arch_leaf_permission_t permission;
};

struct arch_kernel_image_layout {
    struct arch_kernel_image_region regions[ARCH_KERNEL_IMAGE_REGION_COUNT];
};

/*
 * Classify an image using its validated physical extent [phys_start, phys_end).
 * Single boot CPU, exclusive non-aliasing output. Inputs are borrowed.
 * No locks, sleep, allocation, ownership transfer or mapping changes.
 * KERN_OK fills all four caller-owned ranges. KERN_EINVAL preserves output
 * on null arguments, invalid bounds, unsupported addresses or unequal spans.
 */
kern_err_t arch_kernel_image_build(const struct arch_kernel_image_bounds *bounds,
                                   phys_addr_t phys_start, phys_addr_t phys_end,
                                   struct arch_kernel_image_layout *out);

/*
 * Borrow the image-owned layout after successful architecture handoff.
 * Immutable for kernel lifetime. Boot CPU only, no locks, allocation, sleep
 * or failure after initialization.
 */
const struct arch_kernel_image_layout *arch_kernel_image_layout(void);

#endif
